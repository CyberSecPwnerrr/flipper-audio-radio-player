#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <dialogs/dialogs.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include "sound.h"
#include "scan.h"
#include "audio.h"
#include "preview.h"
#include "dsp.h"
#include "fmtx_rf.h"

typedef enum { Menu, Info, Freq, Play, Settings, Credits, FreqMenu, Regions, Channels, Saved, SoundMenu, ScanMenu, Scanner, ScanRegions, RangeMenu, Recent } Screen;

typedef struct {
    Screen screen;
    FuriString* path;
    uint32_t size, hz;
    uint8_t cursor, digit, set_row, gain;
    bool tx, running, morse, autovol;
    uint8_t tone, look;
    char text[32];
    Fx fx;
    Scan scan;
    char recent[5][256];
    Range range;
    uint8_t edit, step_index;
    uint32_t out;
    uint8_t env[32];
    volatile bool stop, done;
    volatile uint8_t progress;
    const char* status;
    const char* module;
    char err[40];
    uint8_t busy, sel, region, timer;
    bool paused, held, waiting;
    uint8_t clear;
    uint32_t hint;
    uint32_t air, last;
    uint64_t decoded, position;
    uint32_t fav[8];
    volatile uint8_t speed;
    uint32_t checked;
    const char* saved;
    uint8_t radio;
    FuriThread* thread;
    Rf rf;
    Dsp dsp;
} App;

static const char* const menu[] = {
    "Select Sound", "Select Frequency", "Audio Preview", "Transmit", "Listen", "Settings", "Credits"};

static const uint32_t steps[] = {100000000, 10000000, 1000000, 100000, 10000, 1000, 100, 10};

typedef struct {
    const char* name;
    uint32_t hz;
} Preset;

static const Preset eu[] = {
    {"LPD ch1", 433075000},   {"LPD ch35", 433925000}, {"LPD ch69", 434775000},
    {"Ham FM", 433400000},    {"Ham FM", 433450000},   {"SRD 868", 868350000}};
static const Preset na[] = {
    {"Ham FM", 433400000},    {"Ham FM", 433550000},   {"ISM 915", 915000000},
    {"ISM 927.5", 927500000}};
static const Preset world[] = {
    {"SRD 312", 312500000},   {"SRD 315", 315000000},  {"SRD 922", 922000000}};

static const struct {
    const char* name;
    const Preset* list;
    uint8_t count;
} regions[] = {{"EU", eu, 6}, {"North America", na, 4}, {"Rest of world", world, 3}};

#define FAV_PATH APP_DATA_PATH("favorites.bin")

static void favorites(App* a, bool write) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(
           f, FAV_PATH, write ? FSAM_WRITE : FSAM_READ,
           write ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING)) {
        if(write)
            storage_file_write(f, a->fav, sizeof(a->fav));
        else if(storage_file_read(f, a->fav, sizeof(a->fav)) != sizeof(a->fav))
            memset(a->fav, 0, sizeof(a->fav));
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    for(int i = 0; i < 8; i++)
        if(a->fav[i] > 999999990) a->fav[i] = 0;
}

static const uint8_t set_icons[7][8] = {
    {0x18, 0x18, 0x3C, 0x18, 0x18, 0x18, 0x3C, 0x3C},
    {0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x18, 0x18, 0x18},
    {0x08, 0x4C, 0xAF, 0xAF, 0xAF, 0xAF, 0x4C, 0x08},
    {0x0E, 0x11, 0x11, 0x11, 0x0E, 0x10, 0x20, 0x40},
    {0x3C, 0x42, 0xC1, 0xA1, 0x91, 0x85, 0x46, 0x3C},
    {0x7F, 0xDD, 0x9D, 0x81, 0xBD, 0xA5, 0xA5, 0xFF},
    {0x3C, 0x42, 0x89, 0x89, 0xB9, 0x81, 0x42, 0x3C}};
static const uint8_t icon_globe[8] = {0x3C, 0x5A, 0xA5, 0xFF, 0xA5, 0xFF, 0x5A, 0x3C};
static const uint8_t icon_pencil[8] = {0x60, 0xF0, 0x78, 0x3C, 0x1E, 0x0F, 0x07, 0x03};
static const uint8_t icon_star[8] = {0x18, 0x18, 0xFF, 0x7E, 0x3C, 0x7E, 0x66, 0xC3};

static void draw_row(Canvas* c, int y, bool selected, const uint8_t* icon, const char* text);

static const uint32_t scan_steps[] = {6250, 12500, 25000, 100000};

#define RECENT_PATH APP_DATA_PATH("recent.bin")

static void recent_io(App* a, bool write) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(
           f, RECENT_PATH, write ? FSAM_WRITE : FSAM_READ,
           write ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING)) {
        if(write)
            storage_file_write(f, a->recent, sizeof(a->recent));
        else if(storage_file_read(f, a->recent, sizeof(a->recent)) != sizeof(a->recent))
            memset(a->recent, 0, sizeof(a->recent));
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    for(int i = 0; i < 5; i++)
        a->recent[i][255] = 0;
}

static void recent_add(App* a, const char* path) {
    if(strlen(path) > 255) return;
    char copy[256];
    strlcpy(copy, path, sizeof(copy));
    int at = 0;
    while(at < 4 && strcmp(a->recent[at], copy))
        at++;
    memmove(a->recent[1], a->recent[0], at * sizeof(a->recent[0]));
    strlcpy(a->recent[0], copy, sizeof(a->recent[0]));
    recent_io(a, true);
}

static int recent_count(App* a) {
    int n = 0;
    while(n < 5 && a->recent[n][0])
        n++;
    return n;
}

static int list_count(App* a) {
    if(a->screen == SoundMenu) return 3;
    if(a->screen == Recent) return recent_count(a) ? recent_count(a) : 1;
    if(a->screen == ScanMenu || a->screen == RangeMenu) return 4;
    if(a->screen == ScanRegions) return 3;
    if(a->screen == FreqMenu || a->screen == Regions) return 3;
    if(a->screen == Channels) return regions[a->region].count;
    return 9;
}

static const uint8_t icon_file[8] = {0x3E, 0x62, 0xC2, 0x82, 0xBA, 0x82, 0xBA, 0xFE};
static const uint8_t icon_morse[8] = {0x00, 0x00, 0xF3, 0x00, 0xCF, 0x00, 0x00, 0x00};
static const uint8_t icon_walkie[8] = {0x04, 0x04, 0x04, 0x7E, 0x42, 0x7E, 0x5A, 0x7E};
static const uint8_t icon_step[8] = {0x00, 0x00, 0xC0, 0xC0, 0xD8, 0xD8, 0xDB, 0xDB};
static const uint8_t icon_go[8] = {0x02, 0x06, 0x0E, 0x1E, 0x1E, 0x0E, 0x06, 0x02};

static void draw_list(Canvas* c, App* a) {
    static const char* const modes[] = {"Manual", "Preset", "Saved"};
    char t[40];
    int count = list_count(a);
    int first = a->sel > 4 ? a->sel - 4 : 0;
    canvas_draw_str(
        c, 2, 9,
        a->screen == Recent      ? "Recent files" :
        a->screen == ScanMenu    ? "Listen: what to scan" :
        a->screen == ScanRegions ? "Scan region bands" :
        a->screen == RangeMenu   ? "Custom range" :
        a->screen == SoundMenu ? "Select Sound" :
        a->screen == FreqMenu ? "Select Frequency" :
        a->screen == Regions  ? "Preset region" :
        a->screen == Channels ? regions[a->region].name :
                                "Saved (hold OK: delete)");
    for(int i = first; i < count && i < first + 5; i++) {
        if(a->screen == ScanMenu) {
            static const char* const scans[] = {
                "Walkie channels", "70 cm: 430-440", "Region bands", "Custom range"};
            strlcpy(t, scans[i], sizeof(t));
        } else if(a->screen == ScanRegions) {
            strlcpy(t, regions[i].name, sizeof(t));
        } else if(a->screen == RangeMenu) {
            if(i < 2) {
                uint32_t hz = i ? a->range.to : a->range.from;
                snprintf(
                    t, sizeof(t), "%s %lu.%05lu", i ? "To" : "From", hz / 1000000,
                    (hz % 1000000) / 10);
            } else if(i == 2) {
                uint32_t step = scan_steps[a->step_index];
                snprintf(t, sizeof(t), "Step %lu.%02lu kHz", step / 1000, (step % 1000) / 10);
            } else {
                strlcpy(t, "Start scan", sizeof(t));
            }
        } else if(a->screen == SoundMenu) {
            static const char* const sounds[] = {
                "WAV / MP3 file", "Text to Morse", "Recent files"};
            strlcpy(t, sounds[i], sizeof(t));
        } else if(a->screen == Recent) {
            const char* slash = strrchr(a->recent[i], '/');
            strlcpy(t, slash ? slash + 1 : "No recent files", sizeof(t));
        } else if(a->screen == FreqMenu) {
            strlcpy(t, modes[i], sizeof(t));
        } else if(a->screen == Regions) {
            strlcpy(t, regions[i].name, sizeof(t));
        } else if(a->screen == Saved && i == 0) {
            strlcpy(t, "+ Save current", sizeof(t));
        } else {
            uint32_t hz = a->screen == Channels ? regions[a->region].list[i].hz : a->fav[i - 1];
            const char* name = a->screen == Channels ? regions[a->region].list[i].name : "";
            if(hz)
                snprintf(
                    t, sizeof(t), "%lu.%05lu %s", hz / 1000000, (hz % 1000000) / 10, name);
            else
                strlcpy(t, "(empty)", sizeof(t));
        }
        const uint8_t* icon = icon_star;
        if(a->screen == FreqMenu)
            icon = i == 0 ? icon_pencil : i == 1 ? icon_globe : icon_star;
        else if(a->screen != Saved)
            icon = icon_globe;
        if(a->screen == SoundMenu)
            icon = i == 0 ? icon_file : i == 1 ? icon_morse : set_icons[6];
        else if(a->screen == Recent)
            icon = icon_file;
        else if(a->screen == ScanMenu && i != 2)
            icon = i == 0 ? icon_walkie : i == 1 ? set_icons[0] : icon_pencil;
        else if(a->screen == RangeMenu)
            icon = i < 2 ? icon_pencil : i == 2 ? icon_step : icon_go;
        draw_row(c, 12 + (i - first) * 10, i == a->sel, icon, t);
    }
}

static void list_key(App* a, InputKey k) {
    int count = list_count(a);
    if(k == InputKeyUp) a->sel = (a->sel + count - 1) % count;
    if(k == InputKeyDown) a->sel = (a->sel + 1) % count;
    if(k == InputKeyBack) {
        a->screen = a->screen == Recent ? SoundMenu :
                    a->screen == ScanRegions || a->screen == RangeMenu ? ScanMenu :
                    a->screen == FreqMenu || a->screen == SoundMenu || a->screen == ScanMenu ? Menu : a->screen == Channels ? Regions : FreqMenu;
        a->sel = 0;
    }
    if(k != InputKeyOk) return;
    if(a->screen == Recent) {
        if(!a->recent[a->sel][0]) return;
        Storage* storage = furi_record_open(RECORD_STORAGE);
        bool exists = storage_common_stat(storage, a->recent[a->sel], NULL) == FSE_OK;
        furi_record_close(RECORD_STORAGE);
        if(exists) {
            furi_string_set(a->path, a->recent[a->sel]);
            a->morse = false;
            recent_add(a, furi_string_get_cstr(a->path));
            a->screen = Menu;
        } else {
            memmove(a->recent[a->sel], a->recent[a->sel + 1], (4 - a->sel) * sizeof(a->recent[0]));
            a->recent[4][0] = 0;
            recent_io(a, true);
            a->sel = 0;
        }
        return;
    }
    if(a->screen == FreqMenu) {
        a->screen = a->sel == 0 ? Freq : a->sel == 1 ? Regions : Saved;
        a->sel = 0;
    } else if(a->screen == Regions) {
        a->region = a->sel;
        a->screen = Channels;
        a->sel = 0;
    } else if(a->screen == Channels) {
        a->hz = regions[a->region].list[a->sel].hz;
        a->screen = Freq;
    } else if(a->sel) {
        if(a->fav[a->sel - 1]) {
            a->hz = a->fav[a->sel - 1];
            a->screen = Freq;
        }
    } else {
        for(int i = 0; i < 8; i++) {
            if(a->fav[i] == a->hz) break;
            if(!a->fav[i]) {
                a->fav[i] = a->hz;
                favorites(a, true);
                break;
            }
        }
    }
}

static const float limits[] = {0.0f, -90.0f, -80.0f, -70.0f};

#define SAVE_PATH APP_DATA_PATH("settings.bin")
#define SAVE_MAGIC 0x41525034

typedef struct {
    uint32_t magic, hz;
    uint8_t radio, tone, gain, busy, speed, timer, look, autovol, morse;
    char text[32];
    char path[256];
} Save;

static bool save(App* a) {
    Save v = {
        .magic = SAVE_MAGIC, .hz = a->hz, .radio = a->radio,
        .tone = a->tone, .gain = a->gain, .busy = a->busy, .speed = a->speed, .timer = a->timer,
        .look = a->look, .autovol = a->autovol, .morse = a->morse};
    strlcpy(v.text, a->text, sizeof(v.text));
    strlcpy(v.path, furi_string_get_cstr(a->path), sizeof(v.path));
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    bool ok = storage_file_open(f, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(f, &v, sizeof(v)) == sizeof(v);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static void load(App* a) {
    Save v;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, &v, sizeof(v)) == sizeof(v) && v.magic == SAVE_MAGIC &&
       v.hz <= 999999990 && v.radio < 3 && v.gain >= 1 && v.gain <= 8 && v.busy < 4 && v.speed >= 50 && v.speed <= 200 && v.timer < 4 && v.tone < 3 && v.look < 3) {
        v.path[sizeof(v.path) - 1] = 0;
        a->hz = v.hz;
        a->radio = v.radio;
        a->tone = v.tone;
        a->look = v.look;
        a->autovol = v.autovol;
        v.text[sizeof(v.text) - 1] = 0;
        strlcpy(a->text, v.text, sizeof(a->text));
        a->morse = v.morse && a->text[0];
        a->gain = v.gain;
        a->busy = v.busy;
        a->speed = v.speed;
        a->timer = v.timer;
        if(storage_common_stat(storage, v.path, NULL) == FSE_OK) furi_string_set(a->path, v.path);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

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

static const Range band70[] = {{430000000, 440000000}};
static const Range bands_eu[] = {{433050000, 434790000}, {868150000, 868550000}};
static const Range bands_na[] = {
    {304100000, 321950000}, {433050000, 434790000}, {915000000, 928000000}};
static const Range bands_world[] = {{312000000, 315250000}, {920500000, 923500000}};

static uint32_t* target(App* a) {
    return a->edit == 1 ? &a->range.from : a->edit == 2 ? &a->range.to : &a->hz;
}

static const char* file_name(App* a) {
    if(a->morse) return a->text;
    const char* p = furi_string_get_cstr(a->path);
    const char* s = strrchr(p, '/');
    return s ? s + 1 : "(no file)";
}

static const uint16_t timers[] = {0, 30, 60, 120};

static const uint8_t icons[7][8] = {
    {0xF8, 0x88, 0x88, 0x88, 0x8E, 0xEF, 0xEF, 0x06},
    {0x00, 0x06, 0x09, 0x09, 0x48, 0x48, 0x30, 0x00},
    {0x08, 0x0C, 0x4F, 0x8F, 0x8F, 0x4F, 0x0C, 0x08},
    {0x04, 0x04, 0x04, 0x7E, 0x42, 0x7E, 0x5A, 0x7E},
    {0x0E, 0x11, 0x11, 0x11, 0x0E, 0x10, 0x20, 0x40},
    {0x18, 0x5A, 0x3C, 0xE7, 0xE7, 0x3C, 0x5A, 0x18},
    {0x3C, 0x42, 0x99, 0x81, 0x99, 0x99, 0x42, 0x3C}};
static const uint8_t icon_play[8] = {0x02, 0x06, 0x0E, 0x1E, 0x1E, 0x0E, 0x06, 0x02};
static const uint8_t icon_pause[8] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x66};
static const uint8_t icon_stop[8] = {0x00, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x00};

static void draw_row(Canvas* c, int y, bool selected, const uint8_t* icon, const char* text) {
    if(selected) {
        canvas_draw_box(c, 0, y, 128, 10);
        canvas_set_color(c, ColorWhite);
    }
    canvas_draw_xbm(c, 3, y + 1, 8, 8, icon);
    canvas_draw_str(c, 15, y + 9, text);
    canvas_set_color(c, ColorBlack);
}

static void draw_radio(Canvas* c, bool muted, bool active) {
    canvas_draw_line(c, 60, 31, 60, 36);
    canvas_draw_line(c, 61, 31, 61, 36);
    canvas_draw_rframe(c, 57, 36, 14, 15, 2);
    canvas_draw_frame(c, 60, 39, 8, 4);
    for(int x = 60; x < 68; x += 3)
        for(int y = 45; y < 49; y += 2) canvas_draw_dot(c, x, y);
    if(muted) {
        for(int d = 0; d < 2; d++) {
            canvas_draw_line(c, 53 + d, 32, 73 + d, 50);
            canvas_draw_line(c, 73 + d, 32, 53 + d, 50);
        }
    } else if(active) {
        int waves = (furi_get_tick() / furi_ms_to_ticks(200)) % 4;
        for(int i = 0; i < waves; i++) {
            int h = 3 + i * 2, left = 52 - i * 7, right = 75 + i * 7;
            canvas_draw_line(c, left, 43 - h, left, 43 + h);
            canvas_draw_line(c, left, 43 - h, left + 2, 43 - h - 2);
            canvas_draw_line(c, left, 43 + h, left + 2, 43 + h + 2);
            canvas_draw_line(c, right, 43 - h, right, 43 + h);
            canvas_draw_line(c, right, 43 - h, right - 2, 43 - h - 2);
            canvas_draw_line(c, right, 43 + h, right - 2, 43 + h + 2);
        }
    }
}

static void draw_wave(Canvas* c, App* a) {
    uint32_t queued = !a->running ? 0 : a->tx ? rfused(&a->rf) : preview_used();
    int32_t now = (a->out > queued ? a->out - queued : 0) / 800;
    for(int i = 0; i < 20; i++) {
        int32_t block = now - 19 + i;
        int h = block >= 0 && a->running ? a->env[block % 32] : 0;
        canvas_draw_box(c, 4 + i * 6, 42 - h, 4, 1 + h * 2);
    }
}

static void draw_scan(Canvas* c, App* a) {
    char t[40];
    if(!a->scan.found) {
        canvas_draw_str(c, 2, 10, "Listening...");
        snprintf(
            t, sizeof(t), "%lu.%05lu MHz", a->scan.current / 1000000,
            (a->scan.current % 1000000) / 10);
        canvas_draw_str(c, 2, 24, t);
        int x = (furi_get_tick() / furi_ms_to_ticks(20)) % 120;
        canvas_draw_frame(c, 2, 32, 124, 7);
        canvas_draw_box(c, 3 + x, 33, 3, 5);
        canvas_draw_str(c, 2, 52, "Talk on your handheld");
        canvas_draw_str(c, 2, 63, a->scan.note);
        return;
    }
    snprintf(t, sizeof(t), "%s  %d dBm", a->scan.name, (int)a->scan.rssi);
    canvas_draw_str(c, 2, 10, t);
    canvas_set_font(c, FontPrimary);
    snprintf(
        t, sizeof(t), "%lu.%05lu MHz", a->scan.hz / 1000000, (a->scan.hz % 1000000) / 10);
    canvas_draw_str(c, 2, 26, t);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 39, freq_state(a->scan.hz));
    canvas_draw_str(c, 2, 50, a->scan.note);
    elements_button_left(c, "Skip");
    elements_button_center(c, "Use");
    elements_button_right(c, "Save");
}

static void draw_play(Canvas* c, App* a) {
    char t[48];
    canvas_draw_box(c, 0, 0, 128, 11);
    canvas_set_color(c, ColorWhite);
    canvas_draw_xbm(c, 2, 2, 8, 8, icons[a->tx ? 3 : 2]);
    canvas_draw_str(
        c, 13, 9,
        a->held || a->waiting ? "BUSY" :
        a->paused  ? "PAUSED" :
        !a->tx     ? "PREVIEW" :
        a->running ? "ON AIR" :
                     "TRANSMIT");
    canvas_draw_str_aligned(
        c, 126, 9, AlignRight, AlignBottom,
        !a->tx                        ? "SPK" :
        a->running                    ? (a->rf.external ? "EXT" : "INT") :
        a->radio == FmtxRadioAuto     ? "AUTO" :
        a->radio == FmtxRadioExternal ? "EXT" :
                                        "INT");
    canvas_set_color(c, ColorBlack);

    const char* name = file_name(a);
    size_t len = strlen(name);
    if(len > 20) name += (furi_get_tick() / furi_ms_to_ticks(350)) % (len - 18);
    canvas_draw_str(c, 2, 20, name);

    canvas_draw_line(c, 0, 11, a->progress * 127 / 100, 11);
    uint32_t sec = a->position / 800000;
    snprintf(
        t, sizeof(t), "%lu.%05lu  %lu:%02lu", a->hz / 1000000, (a->hz % 1000000) / 10, sec / 60,
        sec % 60);
    canvas_draw_str(c, 2, 29, t);
    if(a->tx && a->timer) {
        uint32_t used = a->air / furi_ms_to_ticks(1000);
        uint32_t left = used < timers[a->timer] ? timers[a->timer] - used : 0;
        snprintf(t, sizeof(t), "%lus", left);
        canvas_draw_str_aligned(c, 126, 29, AlignRight, AlignBottom, t);
    }
    if(a->held || a->waiting || a->look == 0) {
        draw_radio(c, a->held || a->waiting, a->running && !a->paused);
    } else if(a->look == 1) {
        draw_wave(c, a);
    } else {
        canvas_draw_frame(c, 2, 34, 124, 5);
        canvas_draw_box(c, 3, 35, a->progress * 122 / 100, 3);
        snprintf(
            t, sizeof(t), "Vol %u  %u%%  %s", a->gain, a->speed,
            a->tone == 0 ? "Flat" : a->tone == 1 ? "Voice" : "Bass");
        canvas_draw_str(c, 2, 49, t);
    }

    canvas_draw_line(c, 0, 52, 127, 52);
    canvas_draw_xbm(
        c, 2, 55, 8, 8,
        a->paused ? icon_pause : a->running ? icon_play : icon_stop);
    canvas_draw_str(c, 13, 62, a->status);
}

static void draw(Canvas* c, void* ctx) {
    App* a = ctx;
    char t[64];
    canvas_clear(c);
    canvas_set_font(c, FontSecondary);
    if(a->screen == Menu) {
        int first = a->cursor > 4 ? a->cursor - 4 : 0;
        for(int i = first; i < first + 5; i++) {
            int y = (i - first) * 9;
            if(i == a->cursor) {
                canvas_draw_box(c, 0, y, 128, 9);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_xbm(c, 3, y, 8, 8, icons[i]);
            canvas_draw_str(c, 15, y + 8, menu[i]);
            canvas_set_color(c, ColorBlack);
        }
        canvas_draw_line(c, 0, 46, 127, 46);
        canvas_draw_str(
            c, 2, 55,
            a->hint && furi_get_tick() - a->hint < furi_ms_to_ticks(1500) ? "Hold Back to exit" :
                                                                            file_name(a));
        snprintf(t, sizeof(t), "%lu.%05lu MHz", a->hz / 1000000, (a->hz % 1000000) / 10);
        canvas_draw_str(c, 2, 63, t);
    } else if(a->screen == Scanner) {
        draw_scan(c, a);
    } else if(a->screen >= FreqMenu) {
        draw_list(c, a);
    } else if(a->screen == Credits) {
        static const char* const lines[] = {
            "Audio Radio Player v2.1",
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
        uint32_t hz = *target(a);
        snprintf(t, sizeof(t), "%03lu.%05lu", hz / 1000000, (hz % 1000000) / 10);
        canvas_set_font(c, FontBigNumbers);
        for(int i = 0; t[i]; i++) {
            char one[2] = {t[i], 0};
            canvas_draw_str(c, 2 + i * 11, 30, one);
        }
        int pos = a->digit < 3 ? a->digit : a->digit + 1;
        canvas_draw_box(c, 2 + pos * 11, 33, 10, 2);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 106, 30, "MHz");
        canvas_draw_str(
            c, 4, 45,
            a->edit == 1 ? "Scan from" : a->edit == 2 ? "Scan to" : freq_state(hz));

        uint32_t real = (uint64_t)hz * 65536 / 26000000 * 26000000 / 65536;
        snprintf(t, sizeof(t), "Tunes %lu.%06lu", real / 1000000, real % 1000000);
        canvas_draw_str(c, 4, 54, t);
        canvas_draw_str(c, 4, 63, "< > digit   up/down change");
    } else if(a->screen == Play) {
        draw_play(c, a);
    } else {
        static const char* const radios[] = {"Auto", "External", "Internal"};
        char rows[9][32];
        snprintf(rows[0], 32, "Radio: %s", radios[a->radio]);
        snprintf(rows[1], 32, "Sound: %s", a->tone == 0 ? "Flat" : a->tone == 1 ? "Voice" : "Bass boost");
        snprintf(rows[2], 32, "Audio gain: %u/8", a->gain);
        snprintf(rows[3], 32, "Find module: %s", a->module);
        if(a->busy)
            snprintf(rows[4], 32, "Busy stop: %d dBm", (int)limits[a->busy]);
        else
            snprintf(rows[4], 32, "Busy stop: Off");
        snprintf(rows[5], 32, "Save settings %s", a->saved);
        if(a->timer)
            snprintf(rows[6], 32, "TX timer: %u s", timers[a->timer]);
        else
            snprintf(rows[6], 32, "TX timer: Off");
        static const char* const looks[] = {"Radio", "Waveform", "Minimal"};
        snprintf(rows[7], 32, "Look: %s", looks[a->look]);
        snprintf(rows[8], 32, "Auto volume: %s", a->autovol ? "On" : "Off");
        int first = a->set_row > 5 ? a->set_row - 5 : 0;
        for(int i = first; i < first + 6; i++)
            draw_row(
                c, 1 + (i - first) * 10, i == a->set_row, set_icons[i < 7 ? i : i == 7 ? 0 : 2],
                rows[i]);
    }
}

static bool sink(void* ctx, int16_t s) {
    App* a = ctx;
    s = dspsample(&a->dsp, s);
    s = fx_run(&a->fx, s, a->tone == 2, a->autovol);
    uint32_t slot = (a->out / 800) % 32;
    uint8_t level = MIN(abs(s) / 2000, 9);
    if(a->out % 800 == 0 || level > a->env[slot]) a->env[slot] = level;
    if(!a->tx) s = CLAMP(s * a->gain / 2, 32767, -32768);
    while(!a->stop) {
        if(a->tx) {
            if(a->rf.on && rfused(&a->rf) < RINGSZ - 1 && rfput(&a->rf, s)) {
                a->decoded += a->speed;
                a->out++;
                return true;
            }
        } else if(preview_put(s)) {
            a->decoded += a->speed;
            a->out++;
            return true;
        }
        furi_delay_ms(2);
    }
    return false;
}

static int32_t worker(void* ctx) {
    App* a = ctx;
    const char* err = NULL;
    if(a->morse)
        morse_run(a->text, sink, a, &a->progress, &a->speed);
    else
        err = audio_run(furi_string_get_cstr(a->path), sink, a, &a->progress, &a->speed);
    if(!err && !a->stop) {
        if(a->tx) {
            while(!a->rf.on && !a->stop) furi_delay_ms(5);
            rfdrain(&a->rf, 2000);
        }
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
    a->paused = false;
    a->held = false;
}

static void start(App* a) {
    a->waiting = false;
    if(!a->morse && furi_string_empty(a->path)) {
        a->status = "Select a file first";
        return;
    }
    a->stop = a->done = false;
    a->progress = 0;
    a->paused = false;
    a->air = 0;
    a->decoded = a->position = 0;
    a->last = furi_get_tick();
    dspinit(&a->dsp);
    memset(&a->fx, 0, sizeof(a->fx));
    a->out = 0;
    a->dsp.on = a->tone == 1;
    if(a->tx) {
        rfinit(&a->rf, a->hz);
        rfhold(&a->rf, 6);
        rfgain(&a->rf, a->gain);
        rfselect(&a->rf, a->radio);
        a->rf.limit = limits[a->busy];
        a->checked = furi_get_tick();
        a->status = freq_state(a->hz);
        if(strcmp(a->status, "TX allowed")) return;
        if(!rfstart(&a->rf)) {
            if(a->rf.busy) {
                a->waiting = true;
                a->status = "Busy - waiting";
                return;
            }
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

typedef struct {
    ViewDispatcher* dispatcher;
    bool done;
} Entry;

static void entry_done(void* ctx) {
    Entry* e = ctx;
    e->done = true;
    view_dispatcher_stop(e->dispatcher);
}

static bool entry_back(void* ctx) {
    Entry* e = ctx;
    view_dispatcher_stop(e->dispatcher);
    return true;
}

static void morse_input(App* a) {
    char draft[sizeof(a->text)];
    strlcpy(draft, a->text, sizeof(draft));
    Entry e = {.dispatcher = view_dispatcher_alloc()};
    TextInput* input = text_input_alloc();
    text_input_set_header_text(input, "Morse message");
    text_input_set_result_callback(input, entry_done, &e, draft, sizeof(draft), false);
    view_dispatcher_set_event_callback_context(e.dispatcher, &e);
    view_dispatcher_set_navigation_event_callback(e.dispatcher, entry_back);
    view_dispatcher_add_view(e.dispatcher, 0, text_input_get_view(input));
    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(e.dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(e.dispatcher, 0);
    view_dispatcher_run(e.dispatcher);
    view_dispatcher_remove_view(e.dispatcher, 0);
    text_input_free(input);
    view_dispatcher_free(e.dispatcher);
    furi_record_close(RECORD_GUI);
    if(e.done && draft[0]) {
        strlcpy(a->text, draft, sizeof(a->text));
        a->morse = true;
        a->screen = Menu;
    }
}

static void scan_start(App* a, const Range* ranges, uint8_t count, uint32_t step) {
    rfinit(&a->rf, a->hz);
    rfselect(&a->rf, a->radio);
    scan_reset(&a->scan, ranges, count, step);
    if(!rfscanopen(&a->rf)) return;
    furi_hal_power_insomnia_enter();
    a->screen = Scanner;
}

static void scan_stop(App* a) {
    rfscanclose(&a->rf);
    furi_hal_power_insomnia_exit();
    a->screen = ScanMenu;
    a->sel = 0;
}

static void scan_save(App* a) {
    a->scan.note = "List full";
    for(int i = 0; i < 8; i++) {
        if(a->fav[i] && a->fav[i] != a->scan.hz) continue;
        a->fav[i] = a->scan.hz;
        favorites(a, true);
        a->scan.note = "Saved";
        break;
    }
}

static void scan_key(App* a, InputKey k) {
    if(k == InputKeyBack) {
        scan_stop(a);
        return;
    }
    if(!a->scan.found) return;
    if(k == InputKeyLeft) {
        a->scan.note = "Skipped";
        scan_next(&a->scan);
    } else if(k == InputKeyRight) {
        scan_save(a);
        scan_next(&a->scan);
    } else if(k == InputKeyOk) {
        a->hz = a->scan.hz;
        scan_stop(a);
        a->screen = Freq;
    }
}

static void scan_choose(App* a) {
    if(a->screen == ScanMenu) {
        if(a->sel == 0) {
            scan_start(a, NULL, 0, 25000);
        } else if(a->sel == 1) {
            scan_start(a, band70, 1, 25000);
        } else {
            a->screen = a->sel == 2 ? ScanRegions : RangeMenu;
            a->sel = 0;
        }
    } else if(a->screen == ScanRegions) {
        if(a->sel == 0) scan_start(a, bands_eu, 2, 25000);
        else if(a->sel == 1) scan_start(a, bands_na, 3, 25000);
        else scan_start(a, bands_world, 2, 25000);
    } else if(a->sel < 2) {
        a->edit = a->sel + 1;
        a->digit = 2;
        a->screen = Freq;
    } else if(a->sel == 2) {
        a->step_index = (a->step_index + 1) % 4;
    } else {
        if(a->range.from > a->range.to) {
            uint32_t swap = a->range.from;
            a->range.from = a->range.to;
            a->range.to = swap;
        }
        scan_start(a, &a->range, 1, scan_steps[a->step_index]);
    }
}

static void toggle_pause(App* a) {
    if(a->held) {
        a->held = false;
        a->status = "Paused";
        return;
    }
    if(!a->paused) {
        if(a->tx)
            rfpause(&a->rf);
        else
            preview_pause(true);
        a->paused = true;
        a->status = "Paused";
    } else if(!a->tx) {
        preview_pause(false);
        a->paused = false;
        a->status = "Playing";
    } else if(a->busy && rfbusy(&a->rf)) {
        a->held = true;
        a->clear = 0;
        a->status = "Busy - waiting";
    } else if(rfresume(&a->rf)) {
        a->paused = false;
        a->checked = furi_get_tick();
        a->status = a->rf.external ? "TX via external module" : "TX via internal radio";
    } else {
        stop(a);
        a->status = "Radio resume failed";
    }
}

static void tick(App* a) {
    uint32_t now = furi_get_tick();
    if(a->running && !a->paused) {
        if(a->tx) a->air += now - a->last;
        uint64_t queued = (uint64_t)(a->tx ? rfused(&a->rf) : preview_used()) * a->speed;
        if(a->decoded > queued && a->decoded - queued > a->position)
            a->position = a->decoded - queued;
    }
    a->last = now;
    if(a->running && a->tx && a->timer &&
       a->air >= furi_ms_to_ticks(timers[a->timer] * 1000)) {
        stop(a);
        a->status = "Time limit reached";
    }
}

static void watch_channel(App* a) {
    uint32_t now = furi_get_tick();
    if(a->waiting) {
        if(now - a->checked >= furi_ms_to_ticks(300)) start(a);
        return;
    }
    if(!a->running || !a->tx || !a->busy) return;
    bool playing = !a->paused && a->rf.on;
    if(!playing && !a->held) return;
    if(now - a->checked < furi_ms_to_ticks(playing ? 500 : 100)) return;
    if(rfbusy(&a->rf)) {
        a->paused = a->held = true;
        a->clear = 0;
        a->status = "Busy - waiting";
    } else if(playing || ++a->clear >= 3) {
        if(rfresume(&a->rf)) {
            a->paused = a->held = false;
            a->status = a->rf.external ? "TX via external module" : "TX via internal radio";
        } else {
            stop(a);
            a->status = "Radio resume failed";
        }
    }
    a->checked = furi_get_tick();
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
        a->morse = false;
        a->size = 0;
        if(storage_common_stat(storage, furi_string_get_cstr(result), &info) == FSE_OK)
            a->size = info.size;
        furi_record_close(RECORD_STORAGE);
        a->status = audio_supported(furi_string_get_cstr(result)) ? "WAV/MP3 file" :
                                                                    "Unsupported format";
        if(audio_supported(furi_string_get_cstr(result)))
            recent_add(a, furi_string_get_cstr(result));
        a->screen = Info;
    }
    furi_string_free(result);
    furi_record_close(RECORD_DIALOGS);
}

static bool handle(App* a, InputKey k) {
    if(a->screen == Menu) {
        if(k == InputKeyBack) {
            a->hint = furi_get_tick();
            return true;
        }
        if(k == InputKeyUp) a->cursor = (a->cursor + 6) % 7;
        if(k == InputKeyDown) a->cursor = (a->cursor + 1) % 7;
        if(k != InputKeyOk) return true;
        if(a->cursor == 0) {
            a->screen = SoundMenu;
            a->sel = 0;
        }
        else if(a->cursor == 1) {
            a->screen = FreqMenu;
            a->sel = 0;
        }
        else if(a->cursor == 4) {
            a->screen = ScanMenu;
            a->sel = 0;
        } else if(a->cursor == 5) a->screen = Settings;
        else if(a->cursor == 6) a->screen = Credits;
        else {
            a->tx = a->cursor == 3;
            a->progress = 0;
            a->status = "Ready - v2.1";
            a->screen = Play;
        }
    } else if(a->screen == Scanner) {
        scan_key(a, k);
    } else if(
        (a->screen == ScanMenu || a->screen == ScanRegions || a->screen == RangeMenu) &&
        k == InputKeyOk) {
        scan_choose(a);
    } else if(a->screen == Freq && a->edit && k == InputKeyBack) {
        a->screen = RangeMenu;
        a->sel = a->edit - 1;
        a->edit = 0;
    } else if(a->screen == SoundMenu && k == InputKeyOk) {
        if(a->sel == 0) {
            pick_file(a);
        } else if(a->sel == 1) {
            morse_input(a);
        } else {
            a->screen = Recent;
            a->sel = 0;
        }
    } else if(a->screen >= FreqMenu) {
        list_key(a, k);
    } else if(k == InputKeyOk && a->screen == Play && a->waiting) {
        a->waiting = false;
        a->status = "Cancelled";
    } else if(k == InputKeyBack && a->screen == Play && a->running) {
        stop(a);
        a->status = "Stopped";
    } else if(k == InputKeyBack) {
        a->waiting = false;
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
        uint32_t* value = target(a);
        if(k == InputKeyUp && *value + step <= 999999990) *value += step;
        if(k == InputKeyDown && *value >= step) *value -= step;
    } else if(a->screen == Play) {
        if((k == InputKeyUp && a->gain < 8) || (k == InputKeyDown && a->gain > 1)) {
            a->gain += k == InputKeyUp ? 1 : -1;
            if(a->running && a->tx) rfgain(&a->rf, a->gain);
        }
        if(k == InputKeyOk) {
            if(a->running)
                toggle_pause(a);
            else
                start(a);
        } else if(a->tx && (k == InputKeyLeft || k == InputKeyRight)) {
            uint32_t next = k == InputKeyLeft ? a->hz - 1000 : a->hz + 1000;
            if(strcmp(freq_state(next), "TX allowed")) return true;
            a->hz = next;
            a->rf.hz = next;
            if(a->running && !a->paused) {
                rfpause(&a->rf);
                a->rf.hz = next;
                if(!rfresume(&a->rf)) {
                    stop(a);
                    a->status = "Retune failed";
                }
            }
        }
    } else {
        if(k == InputKeyUp) a->set_row = (a->set_row + 8) % 9;
        if(k == InputKeyDown) a->set_row = (a->set_row + 1) % 9;
        if(k == InputKeyOk) {
            if(a->set_row == 0) a->radio = (a->radio + 1) % 3;
            if(a->set_row == 1) a->tone = (a->tone + 1) % 3;
            if(a->set_row == 7) a->look = (a->look + 1) % 3;
            if(a->set_row == 8) a->autovol = !a->autovol;
            if(a->set_row == 2) a->gain = a->gain % 8 + 1;
            a->saved = "";
            if(a->set_row == 6) a->timer = (a->timer + 1) % 4;
            if(a->set_row == 4) a->busy = (a->busy + 1) % 4;
            if(a->set_row == 5) a->saved = save(a) ? "- done" : "- failed";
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
    a->status = "";
    a->module = "press OK";
    a->radio = FmtxRadioAuto;
    a->busy = 2;
    a->speed = 100;
    a->tone = 1;
    a->range.from = 433000000;
    a->range.to = 435000000;
    a->step_index = 2;
    a->timer = 2;
    a->saved = "";
    load(a);
    favorites(a, false);
    recent_io(a, false);
    FuriMessageQueue* q = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, a);
    view_port_input_callback_set(vp, input, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    InputEvent e;
    bool run = true;
    while(run) {
        if(furi_message_queue_get(q, &e, a->screen == Scanner && !a->scan.found ? 5 : 50) == FuriStatusOk &&
           (e.type == InputTypeShort ||
            (e.type == InputTypeRepeat &&
             !(a->screen == Play && (e.key == InputKeyUp || e.key == InputKeyDown)))))
            run = handle(a, e.key);
        else if(a->screen == Menu && e.type == InputTypeLong && e.key == InputKeyBack)
            run = false;
        else if(
            a->screen == Saved && e.type == InputTypeLong && e.key == InputKeyOk && a->sel) {
            memmove(&a->fav[a->sel - 1], &a->fav[a->sel], (8 - a->sel) * sizeof(uint32_t));
            a->fav[7] = 0;
            favorites(a, true);
        } else if(a->screen == Play && e.type == InputTypeLong && e.key == InputKeyOk) {
            a->tone = (a->tone + 1) % 3;
            a->dsp.on = a->tone == 1;
        } else if(a->screen == Play && e.type == InputTypeLong) {
            if(e.key == InputKeyUp && a->speed < 200) a->speed += 25;
            if(e.key == InputKeyDown && a->speed > 50) a->speed -= 25;
        }
        tick(a);
        if(a->running && a->done) stop(a);
        watch_channel(a);
        if(a->screen == Scanner && !a->scan.found) scan_step(&a->scan, &a->rf);
        view_port_update(vp);
    }
    if(a->screen == Scanner) scan_stop(a);
    stop(a);
    save(a);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(q);
    furi_string_free(a->path);
    free(a);
    return 0;
}
