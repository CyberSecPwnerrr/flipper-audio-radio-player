#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <dialogs/dialogs.h>
#include "audio.h"
#include "preview.h"
#include "dsp.h"
#include "fmtx_rf.h"

typedef enum { Menu, Info, Freq, Play, Settings, Credits } Screen;

typedef struct {
    Screen screen;
    FuriString* path;
    uint32_t size, hz;
    uint8_t cursor, digit, set_row, gain;
    bool filter, tx, running;
    volatile bool stop, done;
    volatile uint8_t progress;
    const char* status;
    const char* module;
    char err[40];
    uint8_t radio;
    FuriThread* thread;
    Rf rf;
    Dsp dsp;
} App;

static const char* const menu[] = {
    "Select Audio File", "Select Frequency", "Audio Preview", "Transmit", "Settings", "Credits"};

static const uint32_t steps[] = {100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10};

static const char* freq_state(uint32_t hz) {

    switch(furi_hal_subghz_check_tx(hz)) {
    case SubGhzTxUnsupported:
        return "Not supported by CC1101";
    case SubGhzTxBlockedRegionNotProvisioned:
        return "Region not set on Flipper";
    case SubGhzTxBlockedRegion:
        return "TX blocked by region";
    case SubGhzTxBlockedDefault:
        return "TX outside default range";
    default:
        break;
    }
    if(!furi_hal_subghz_is_tx_allowed(hz)) return "TX blocked by firmware";
    if(!furi_hal_region_is_frequency_allowed(hz)) return "TX blocked by region";
    return "TX allowed";
}

static const char* file_name(App* a) {
    const char* p = furi_string_get_cstr(a->path);
    const char* s = strrchr(p, '/');
    return s ? s + 1 : "(no file)";
}

static void draw(Canvas* c, void* ctx) {
    App* a = ctx;
    char t[64];
    canvas_clear(c);
    canvas_set_font(c, FontSecondary);
    if(a->screen == Menu) {
        int first = a->cursor == 5 ? 1 : 0;
        for(int i = first; i < first + 5; i++) {
            snprintf(t, sizeof(t), "%s %s", i == a->cursor ? ">" : "  ", menu[i]);
            canvas_draw_str(c, 4, 8 + (i - first) * 9, t);
        }
        canvas_draw_line(c, 0, 46, 127, 46);
        canvas_draw_str(c, 2, 55, file_name(a));
        snprintf(t, sizeof(t), "%lu.%05lu MHz", a->hz / 1000000, (a->hz % 1000000) / 10);
        canvas_draw_str(c, 2, 63, t);
    } else if(a->screen == Credits) {
        static const char* const lines[] = {
            "Audio Radio Player v1.5",
            "by Cybersecpwnerrr",
            "Inspired by, with code from:",
            "github.com/yo3gnd/fmtx",
            "MP3: minimp3 by lieff",
            "License: GPL-3.0"};
        for(int i = 0; i < 6; i++) canvas_draw_str(c, 2, 9 + i * 10, lines[i]);
    } else if(a->screen == Info) {
        canvas_draw_str(c, 2, 10, file_name(a));
        snprintf(t, sizeof(t), "Size: %lu KB", (a->size + 1023) / 1024);
        canvas_draw_str(c, 2, 24, t);
        canvas_draw_str(c, 2, 36, a->status);
        elements_button_center(c, "Confirm");
    } else if(a->screen == Freq) {
        snprintf(t, sizeof(t), "%03lu.%05lu", a->hz / 1000000, (a->hz % 1000000) / 10);
        canvas_set_font(c, FontBigNumbers);
        for(int i = 0; t[i]; i++) {
            char one[2] = {t[i], 0};
            canvas_draw_str(c, 2 + i * 11, 30, one);
        }
        int pos = a->digit < 3 ? a->digit : a->digit + 1;
        canvas_draw_box(c, 2 + pos * 11, 33, 10, 2);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 106, 30, "MHz");
        canvas_draw_str(c, 4, 45, freq_state(a->hz));

        uint32_t real = (uint64_t)a->hz * 65536 / 26000000 * 26000000 / 65536;
        snprintf(t, sizeof(t), "Tunes %lu.%06lu", real / 1000000, real % 1000000);
        canvas_draw_str(c, 4, 54, t);
        canvas_draw_str(c, 4, 63, "< > digit   up/down change");
    } else if(a->screen == Play) {
        canvas_draw_str(c, 2, 9, file_name(a));
        snprintf(
            t, sizeof(t), "%lu.%05lu MHz %s", a->hz / 1000000, (a->hz % 1000000) / 10,
            !a->tx                        ? "PRE" :
            a->running                    ? (a->rf.external ? "EXT" : "INT") :
            a->radio == FmtxRadioAuto     ? "AUTO" :
            a->radio == FmtxRadioExternal ? "EXT" :
                                            "INT");
        canvas_draw_str(c, 2, 19, t);
        snprintf(t, sizeof(t), "Gain %u/8  Filter %s", a->gain, a->filter ? "on" : "off");
        canvas_draw_str(c, 2, 29, t);
        canvas_draw_str(c, 2, 39, a->status);
        elements_progress_bar(c, 2, 41, 124, a->progress / 100.0f);
        elements_button_center(c, a->running ? "Stop" : "Start");
        if(a->tx) {
            elements_button_left(c, "-1k");
            elements_button_right(c, "+1k");
        }
    } else {
        static const char* const radios[] = {"Auto", "External CC1101", "Internal"};
        char rows[4][32];
        snprintf(rows[0], 32, "Radio: %s", radios[a->radio]);
        snprintf(rows[1], 32, "Voice filter: %s", a->filter ? "On" : "Off");
        snprintf(rows[2], 32, "Audio gain: %u/8", a->gain);
        snprintf(rows[3], 32, "Find module: %s", a->module);
        for(int i = 0; i < 4; i++) {
            if(i == a->set_row) canvas_draw_str(c, 2, 12 + i * 13, ">");
            canvas_draw_str(c, 10, 12 + i * 13, rows[i]);
        }
        canvas_draw_str(c, 2, 63, "OK: change / scan");
    }
}

static bool sink(void* ctx, int16_t s) {
    App* a = ctx;
    s = dspsample(&a->dsp, s);
    if(!a->tx) s = CLAMP(s * a->gain / 2, 32767, -32768);
    while(!a->stop) {
        if(a->tx) {
            if(a->rf.on && rfused(&a->rf) < RINGSZ - 1) return rfput(&a->rf, s);
        } else if(preview_put(s)) {
            return true;
        }
        furi_delay_ms(2);
    }
    return false;
}

static int32_t worker(void* ctx) {
    App* a = ctx;
    const char* err = audio_run(furi_string_get_cstr(a->path), sink, a, &a->progress);
    if(!err && !a->stop) {
        if(a->tx)
            rfdrain(&a->rf, 2000);
        else
            for(int i = 0; i < PREVIEW_SIZE && !a->stop;) {
                if(preview_put(0)) i++; else furi_delay_ms(5);
            }
    }
    a->status = err ? err : a->stop ? "Stopped" : "Finished";
    a->done = true;
    return 0;
}

static void stop(App* a) {
    if(!a->running) return;
    a->stop = true;
    furi_thread_join(a->thread);
    furi_thread_free(a->thread);
    if(a->tx)
        rfstop(&a->rf);
    else
        preview_stop();
    a->running = false;
}

static void start(App* a) {
    if(furi_string_empty(a->path)) {
        a->status = "Select a file first";
        return;
    }
    a->stop = a->done = false;
    a->progress = 0;
    dspinit(&a->dsp);
    a->dsp.on = a->filter;
    if(a->tx) {
        rfinit(&a->rf, a->hz);
        rfhold(&a->rf, 6);
        rfgain(&a->rf, a->gain);
        rfselect(&a->rf, a->radio);
        a->status = freq_state(a->hz);
        if(strcmp(a->status, "TX allowed")) return;
        if(!rfstart(&a->rf)) {
            snprintf(
                a->err, sizeof(a->err), "Fail E:%s I:%s", a->rf.ext_err ? a->rf.ext_err : "-",
                a->rf.int_err ? a->rf.int_err : "-");
            a->status = a->err;
            return;
        }
        a->status = a->rf.external ? "TX via external module" : "TX via internal radio";
    } else {
        if(!preview_start()) {
            a->status = "Speaker busy";
            return;
        }
        a->status = "Playing";
    }
    a->running = true;
    a->thread = furi_thread_alloc_ex("ArpDecode", 20 * 1024, worker, a);
    furi_thread_start(a->thread);
}

static void pick_file(App* a) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogsFileBrowserOptions o;
    dialog_file_browser_set_basic_options(&o, "*", NULL);
    o.base_path = "/ext";
    FuriString* result = furi_string_alloc_set("/ext");
    if(dialog_file_browser_show(dialogs, result, result, &o)) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        FileInfo info;
        furi_string_set(a->path, result);
        a->size = 0;
        if(storage_common_stat(storage, furi_string_get_cstr(result), &info) == FSE_OK)
            a->size = info.size;
        furi_record_close(RECORD_STORAGE);
        a->status = audio_supported(furi_string_get_cstr(result)) ? "WAV/MP3 file" :
                                                                    "Unsupported format";
        a->screen = Info;
    }
    furi_string_free(result);
    furi_record_close(RECORD_DIALOGS);
}

static bool handle(App* a, InputKey k) {
    if(a->screen == Menu) {
        if(k == InputKeyBack) return false;
        if(k == InputKeyUp) a->cursor = (a->cursor + 5) % 6;
        if(k == InputKeyDown) a->cursor = (a->cursor + 1) % 6;
        if(k != InputKeyOk) return true;
        if(a->cursor == 0) pick_file(a);
        else if(a->cursor == 1) a->screen = Freq;
        else if(a->cursor == 4) a->screen = Settings;
        else if(a->cursor == 5) a->screen = Credits;
        else {
            a->tx = a->cursor == 3;
            a->progress = 0;
            a->status = "v1.5 Ready";
            a->screen = Play;
        }
    } else if(k == InputKeyBack) {
        stop(a);
        a->screen = Menu;
    } else if(a->screen == Credits) {

    } else if(a->screen == Info) {
        if(k == InputKeyOk) {
            if(!audio_supported(furi_string_get_cstr(a->path))) furi_string_reset(a->path);
            a->screen = Menu;
        }
    } else if(a->screen == Freq) {
        if(k == InputKeyLeft && a->digit) a->digit--;
        if(k == InputKeyRight && a->digit < 7) a->digit++;
        uint32_t step = steps[a->digit];
        if(k == InputKeyUp && a->hz + step <= 999999990) a->hz += step;
        if(k == InputKeyDown && a->hz >= step) a->hz -= step;
    } else if(a->screen == Play) {
        if((k == InputKeyUp && a->gain < 8) || (k == InputKeyDown && a->gain > 1)) {
            a->gain += k == InputKeyUp ? 1 : -1;
            if(a->running && a->tx) rfgain(&a->rf, a->gain);
        }
        if(k == InputKeyOk) {
            if(a->running)
                stop(a);
            else
                start(a);
        } else if(a->tx && (k == InputKeyLeft || k == InputKeyRight)) {
            uint32_t next = k == InputKeyLeft ? a->hz - 1000 : a->hz + 1000;
            if(strcmp(freq_state(next), "TX allowed")) return true;
            a->hz = next;
            if(a->running) {
                rfpause(&a->rf);
                a->rf.hz = next;
                if(!rfresume(&a->rf)) {
                    stop(a);
                    a->status = "Retune failed";
                }
            }
        }
    } else {
        if(k == InputKeyUp) a->set_row = (a->set_row + 3) % 4;
        if(k == InputKeyDown) a->set_row = (a->set_row + 1) % 4;
        if(k == InputKeyOk) {
            if(a->set_row == 0) a->radio = (a->radio + 1) % 3;
            if(a->set_row == 1) a->filter = !a->filter;
            if(a->set_row == 2) a->gain = a->gain % 8 + 1;
            if(a->set_row == 3) {
                rfinit(&a->rf, a->hz);
                a->module = rfexternal(&a->rf) ? "CC1101 OK" : "none";
            }
        }
    }
    return true;
}

static void input(InputEvent* e, void* ctx) {
    furi_message_queue_put(ctx, e, 0);
}

int32_t audio_radio_app(void* p) {
    UNUSED(p);
    App* a = malloc(sizeof(App));
    a->path = furi_string_alloc();
    a->hz = 433500000;
    a->gain = 2;
    a->filter = true;
    a->status = "";
    a->module = "press OK";
    a->radio = FmtxRadioAuto;
    FuriMessageQueue* q = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, a);
    view_port_input_callback_set(vp, input, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    InputEvent e;
    bool run = true;
    while(run) {
        if(furi_message_queue_get(q, &e, 100) == FuriStatusOk &&
           (e.type == InputTypeShort || e.type == InputTypeRepeat))
            run = handle(a, e.key);
        else if(a->screen == Play && e.type == InputTypeLong && e.key == InputKeyOk) {
            a->filter = !a->filter;
            a->dsp.on = a->filter;
        }
        if(a->running && a->done) stop(a);
        view_port_update(vp);
    }
    stop(a);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(q);
    furi_string_free(a->path);
    free(a);
    return 0;
}
