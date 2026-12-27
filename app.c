#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <dialogs/dialogs.h>
#include <core/memmgr.h>
#include <core/memmgr_heap.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <notification/notification_messages.h>
#include <math.h>
#include "sound.h"
#include "scan.h"
#include "audio.h"
#include "preview.h"
#include "dsp.h"
#include "fmtx_rf.h"

typedef enum { Menu, Info, Freq, Play, Settings, Credits, FreqMenu, Regions, Channels, Saved, SoundMenu, ScanMenu, Scanner, ScanRegions, RangeMenu, Recent, MorseList, Meter, MorseMenu } Screen;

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
    FuriMutex* lock;
    bool low;
    uint8_t ui[14];
    char messages[5][32];
    volatile bool restart;
    uint64_t seek_to;
    float meter;
    bool test, enforced, was_held, was_found;
    uint32_t count_until;
    NotificationApp* notify;
    uint8_t tab;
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
    {0x04, 0x04, 0x3E, 0x22, 0x3E, 0x2A, 0x2A, 0x3E},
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
    if(a->screen == MorseMenu) return 2;
    if(a->screen == MorseList) {
        int n = 0;
        while(n < 5 && a->messages[n][0])
            n++;
        return n ? n : 1;
    }
    if(a->screen == Recent) return recent_count(a) ? recent_count(a) : 1;
    if(a->screen == ScanMenu) return 5;
    if(a->screen == RangeMenu) return 4;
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
        a->screen == MorseMenu   ? "Text to Morse" :
        a->screen == MorseList   ? "Saved Morse (hold: delete)" :
        a->screen == Recent      ? "Recent files" :
        a->screen == ScanMenu    ? "Listen: what to scan" :
        a->screen == ScanRegions ? "Scan region bands" :
        a->screen == RangeMenu   ? "Custom range" :
        a->screen == SoundMenu ? (a->low ? "Low memory - reboot" : "Select Sound") :
        a->screen == FreqMenu ? "Select Frequency" :
        a->screen == Regions  ? "Preset region" :
        a->screen == Channels ? regions[a->region].name :
                                "Saved (hold OK: delete)");
    for(int i = first; i < count && i < first + 5; i++) {
        if(a->screen == ScanMenu) {
            static const char* const scans[] = {
                "Walkie channels", "70 cm: 430-440", "Region bands", "Custom range", "Signal meter"};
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
        } else if(a->screen == MorseMenu) {
            strlcpy(t, i ? "Saved Morse" : "New message", sizeof(t));
        } else if(a->screen == MorseList) {
            strlcpy(t, a->messages[i][0] ? a->messages[i] : "Nothing saved yet", sizeof(t));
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
        else if(a->screen == MorseMenu)
            icon = i ? set_icons[6] : icon_morse;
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
        a->screen = a->screen == MorseList ? MorseMenu :
                    a->screen == Recent || a->screen == MorseMenu ? SoundMenu :
                    a->screen == ScanRegions || a->screen == RangeMenu ? ScanMenu :
                    a->screen == FreqMenu || a->screen == SoundMenu || a->screen == ScanMenu ? Menu : a->screen == Channels ? Regions : FreqMenu;
        a->sel = 0;
    }
    if(k != InputKeyOk) return;
    if(a->screen == MorseList) {
        if(!a->messages[a->sel][0]) return;
        strlcpy(a->text, a->messages[a->sel], sizeof(a->text));
        a->morse = true;
        a->test = false;
        a->screen = Menu;
        return;
    }
    if(a->screen == Recent) {
        if(!a->recent[a->sel][0]) return;
        Storage* storage = furi_record_open(RECORD_STORAGE);
        bool exists = storage_common_stat(storage, a->recent[a->sel], NULL) == FSE_OK;
        furi_record_close(RECORD_STORAGE);
        if(exists) {
            furi_string_set(a->path, a->recent[a->sel]);
            a->morse = false;
            a->test = false;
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

#define UI_PATH APP_DATA_PATH("menu.bin")

static void ui_io(App* a, bool write) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    uint8_t data[14];
    memcpy(data, a->ui, sizeof(data));
    if(storage_file_open(
           f, UI_PATH, write ? FSAM_WRITE : FSAM_READ,
           write ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING)) {
        if(write)
            storage_file_write(f, data, sizeof(data));
        else if(storage_file_read(f, data, sizeof(data)) >= 4) {
            static const uint8_t max[14] = {5, 1, 1, 1, 1, 2, 1, 1, 1, 3, 1, 1, 1, 1};
            bool valid = true;
            for(int i = 0; i < 14; i++)
                if(data[i] > max[i]) valid = false;
            if(valid) memcpy(a->ui, data, sizeof(data));
        }
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static bool save(App* a) {
    ui_io(a, true);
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
    if(a->test) return "Test tone 1 kHz";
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
    {0x3C, 0x42, 0x99, 0xA5, 0x44, 0x28, 0x14, 0x0C},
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
    static const uint8_t body[36] = {0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x84, 0x01, 0xFE, 0x03, 0x01, 0x04, 0xFD, 0x05, 0x05, 0x05, 0x05, 0x05, 0xFD, 0x05, 0x01, 0x04, 0xF9, 0x04, 0x01, 0x04, 0xF9, 0x04, 0x01, 0x04, 0xF9, 0x04, 0x01, 0x04, 0xFE, 0x03};
    canvas_draw_xbm(c, 59, 32, 11, 18, body);
    if(muted) {
        canvas_set_color(c, ColorWhite);
        for(int d = -1; d <= 1; d += 2) {
            canvas_draw_line(c, 55 + d, 33, 73 + d, 49);
            canvas_draw_line(c, 73 + d, 33, 55 + d, 49);
        }
        canvas_set_color(c, ColorBlack);
        canvas_draw_line(c, 55, 33, 73, 49);
        canvas_draw_line(c, 73, 33, 55, 49);
    } else if(active) {
        int waves = (furi_get_tick() / furi_ms_to_ticks(200)) % 4;
        for(int i = 0; i < waves; i++) {
            int h = 2 + i * 2, left = 55 - i * 5, right = 73 + i * 5;
            canvas_draw_line(c, left, 42 - h, left, 40 + h);
            canvas_draw_dot(c, left + 1, 41 - h);
            canvas_draw_dot(c, left + 1, 41 + h);
            canvas_draw_line(c, right, 42 - h, right, 40 + h);
            canvas_draw_dot(c, right - 1, 41 - h);
            canvas_draw_dot(c, right - 1, 41 + h);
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

    bool custom = a->ui[9] == 3;
    bool full = a->ui[9] == 0;
    const char* name = file_name(a);
    size_t len = strlen(name);
    if(len > 20) name += (furi_get_tick() / furi_ms_to_ticks(350)) % (len - 18);
    if(full || (custom && a->ui[10])) canvas_draw_str(c, 2, 20, name);
    canvas_draw_line(c, 0, 11, a->progress * 127 / 100, 11);
    uint32_t sec = a->position / 800000;
    if(full || (custom && a->ui[11])) {
        snprintf(t, sizeof(t), "%lu.%05lu", a->hz / 1000000, (a->hz % 1000000) / 10);
        canvas_draw_str(c, 2, 29, t);
    }
    if(full || (custom && a->ui[12])) {
        snprintf(t, sizeof(t), "%lu:%02lu", sec / 60, sec % 60);
        canvas_draw_str_aligned(c, 84, 29, AlignCenter, AlignBottom, t);
    }
    if(a->tx && a->timer && (full || (custom && a->ui[13]))) {
        uint32_t used = a->air / furi_ms_to_ticks(1000);
        uint32_t left = used < timers[a->timer] ? timers[a->timer] - used : 0;
        snprintf(t, sizeof(t), "%lus", left);
        canvas_draw_str_aligned(c, 126, 29, AlignRight, AlignBottom, t);
    }
    if(a->ui[9] == 2 && !a->held && !a->waiting) {
        canvas_set_font(c, FontBigNumbers);
        snprintf(t, sizeof(t), "%lu.%05lu", a->hz / 1000000, (a->hz % 1000000) / 10);
        canvas_draw_str_aligned(c, 64, 30, AlignCenter, AlignBottom, t);
        snprintf(t, sizeof(t), "%lu:%02lu", sec / 60, sec % 60);
        canvas_draw_str_aligned(c, 64, 49, AlignCenter, AlignBottom, t);
        canvas_set_font(c, FontSecondary);
    } else if(a->held || a->waiting || a->look == 0) {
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

static const uint8_t tab_rows[5][6] = {
    {1, 2, 8, 13, 14, 19}, {0, 3, 4, 6}, {7, 9, 10, 11, 12}, {20, 21, 22, 23, 24},
    {5, 15, 16, 17, 18}};

static int tab_count(App* a) {
    if(a->tab == 2) return a->ui[0] == 2 ? 5 : 2;
    if(a->tab == 3) return a->ui[9] == 3 ? 5 : 1;
    return a->tab == 0 ? 6 : a->tab == 1 ? 4 : 5;
}

static const uint8_t moving[7][3][8] = {
    {{0x7C, 0x46, 0x43, 0x41, 0x5D, 0x41, 0x41, 0x7F}, {0x7C, 0x46, 0x43, 0x5D, 0x41, 0x5D, 0x41, 0x7F}, {0x7C, 0x46, 0x43, 0x4D, 0x41, 0x5D, 0x41, 0x7F}},
    {{0x7C, 0x46, 0x43, 0x41, 0x5D, 0x41, 0x41, 0x7F}, {0x7C, 0x46, 0x43, 0x5D, 0x41, 0x5D, 0x41, 0x7F}, {0x7C, 0x46, 0x43, 0x4D, 0x41, 0x5D, 0x41, 0x7F}},
    {{0x08, 0x0C, 0x0F, 0x0F, 0x0F, 0x0F, 0x0C, 0x08}, {0x08, 0x0C, 0x2F, 0x4F, 0x4F, 0x2F, 0x0C, 0x08}, {0x88, 0x4C, 0xAF, 0xCF, 0xCF, 0xAF, 0x4C, 0x88}},
    {{0x04, 0x04, 0x04, 0x7E, 0x42, 0x7E, 0x5A, 0x7E}, {0x14, 0x24, 0x14, 0x7E, 0x42, 0x7E, 0x5A, 0x7E}, {0x54, 0xA4, 0x54, 0x7E, 0x42, 0x7E, 0x5A, 0x7E}},
    {{0x3C, 0x42, 0x99, 0xA5, 0x44, 0x28, 0x14, 0x0C}, {0x3C, 0x42, 0x99, 0xA4, 0x45, 0x28, 0x14, 0x0C}, {0x3C, 0x42, 0x99, 0xA4, 0x44, 0x29, 0x14, 0x0C}},
    {{0x18, 0x5A, 0x3C, 0xE7, 0xE7, 0x3C, 0x5A, 0x18}, {0x06, 0x76, 0xBC, 0x66, 0x66, 0x3D, 0x6E, 0x60}, {0x18, 0x5A, 0x3C, 0xE7, 0xE7, 0x3C, 0x5A, 0x18}},
    {{0x3C, 0x42, 0x99, 0x81, 0x99, 0x99, 0x42, 0x3C}, {0x3C, 0x5A, 0x81, 0x99, 0x99, 0x81, 0x42, 0x3C}, {0x3C, 0x42, 0x99, 0x81, 0x99, 0x99, 0x42, 0x3C}}};

static const uint8_t* menu_icon(int i) {
    static uint8_t frame[8];
    static const uint8_t wave[8] = {3, 1, 0, 1, 3, 5, 6, 5};
    if(i != 1) return moving[i][(furi_get_tick() / furi_ms_to_ticks(300)) % 3];
    uint32_t phase = furi_get_tick() / furi_ms_to_ticks(120);
    memset(frame, 0, sizeof(frame));
    for(int col = 0; col < 8; col++) {
        int y = wave[(col + phase) % 8];
        frame[y] |= 1 << col;
        frame[y + 1] |= 1 << col;
    }
    return frame;
}

static const uint8_t big_art[7][3][150] = {
    {{0,0,0,0,0,0,240,255,0,0,0,16,128,1,0,0,16,128,2,0,0,16,128,4,0,0,16,128,8,0,0,16,128,31,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,24,16,0,0,16,104,16,0,0,16,136,17,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,15,16,0,0,144,8,16,0,0,144,8,16,0,0,16,7,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,240,255,31,0,0,0,0,0,0},
     {0,0,0,0,0,0,240,255,0,0,0,16,128,1,0,0,16,128,2,0,0,16,128,4,0,0,16,128,8,0,0,16,128,31,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,24,16,0,0,16,104,16,0,0,16,136,17,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,15,16,0,0,144,8,16,0,0,144,8,16,0,0,16,7,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,240,255,31,0,0,0,0,0,0},
     {0,0,0,0,0,0,240,255,0,0,0,16,128,1,0,0,16,128,2,0,0,16,128,4,0,0,16,128,8,0,0,16,128,31,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,24,16,0,0,16,104,16,0,0,16,136,17,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,8,16,0,0,16,15,16,0,0,144,8,16,0,0,144,8,16,0,0,16,7,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,16,0,16,0,0,240,255,31,0,0,0,0,0,0}},
    {{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,96,0,128,1,0,144,0,64,2,0,16,1,64,4,0,8,1,32,4,0,8,1,32,4,0,4,2,16,8,0,4,2,16,8,0,4,2,16,8,0,2,4,8,16,0,2,4,8,16,0,2,4,8,16,0,1,8,4,32,0,1,8,4,32,0,1,8,4,0,128,0,16,2,0,128,0,16,2,0,128,0,32,2,0,72,0,32,1,0,48,0,192,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,128,1,0,6,0,64,2,0,9,0,64,4,0,17,0,32,4,128,16,0,32,4,128,16,0,16,8,64,32,0,16,8,64,32,0,16,8,64,32,0,8,16,32,64,0,8,16,32,64,0,0,16,32,64,0,0,32,16,128,0,0,32,16,128,0,0,32,16,128,0,0,64,8,0,1,0,64,8,0,33,0,128,8,0,34,0,128,4,0,18,0,0,3,0,12,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,24,0,32,8,0,36,0,16,16,0,68,0,16,16,0,66,0,8,16,0,66,0,8,32,0,129,0,4,32,0,129,0,4,32,0,129,0,4,64,128,0,1,2,64,128,0,1,2,64,128,0,1,2,128,64,0,2,1,128,64,0,2,1,128,64,0,2,1,0,33,0,132,0,0,33,0,132,0,0,34,0,136,0,0,18,0,72,0,0,12,0,48,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    {{0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,16,0,0,0,0,24,0,0,0,0,20,0,0,0,0,18,0,0,0,0,17,0,0,0,128,16,0,0,0,64,16,0,0,0,63,16,1,0,0,1,16,1,0,0,1,16,2,0,0,1,16,2,0,0,1,16,2,0,0,1,16,2,0,0,1,16,2,0,0,1,16,1,0,0,63,16,1,0,0,64,16,0,0,0,128,16,0,0,0,0,17,0,0,0,0,18,0,0,0,0,20,0,0,0,0,24,0,0,0,0,16,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,16,0,0,0,0,24,0,0,0,0,20,0,0,0,0,18,0,0,0,0,17,0,0,0,128,16,8,0,0,64,16,16,0,0,63,16,17,0,0,1,16,33,0,0,1,16,34,0,0,1,16,34,0,0,1,16,34,0,0,1,16,34,0,0,1,16,34,0,0,1,16,33,0,0,63,16,17,0,0,64,16,16,0,0,128,16,8,0,0,0,17,0,0,0,0,18,0,0,0,0,20,0,0,0,0,24,0,0,0,0,16,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,16,0,0,0,0,24,0,0,0,0,20,0,0,0,0,18,64,0,0,0,17,128,0,0,128,16,136,0,0,64,16,16,1,0,63,16,17,1,0,1,16,33,2,0,1,16,34,2,0,1,16,34,2,0,1,16,34,2,0,1,16,34,2,0,1,16,34,2,0,1,16,33,2,0,63,16,17,1,0,64,16,16,1,0,128,16,136,0,0,0,17,128,0,0,0,18,64,0,0,0,20,0,0,0,0,24,0,0,0,0,16,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}},
    {{0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,194,0,0,0,0,194,0,0,0,128,255,1,0,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,0,64,66,2,0,0,64,66,2,0,0,64,66,2,0,0,64,66,2,0,0,68,126,34,0,0,68,0,34,0,0,68,0,34,0,0,64,126,2,0,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,0,64,0,2,0,0,64,0,2,0,0,128,255,1,0},
     {0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,194,0,0,0,0,194,0,0,0,128,255,1,0,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,0,64,66,2,0,128,64,66,2,1,128,64,66,2,1,64,64,66,2,2,64,68,126,34,2,64,68,0,34,2,64,68,0,34,2,64,64,126,2,2,128,64,0,2,1,128,64,0,2,1,0,64,126,2,0,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,0,64,0,2,0,0,64,0,2,0,0,128,255,1,0},
     {0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,2,0,0,0,0,194,0,0,0,0,194,0,0,0,128,255,1,0,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,8,64,66,2,16,136,64,66,2,17,132,64,66,2,33,68,64,66,2,34,68,68,126,34,34,68,68,0,34,34,68,68,0,34,34,68,64,126,2,34,132,64,0,2,33,136,64,0,2,17,8,64,126,2,16,0,64,0,2,0,0,64,0,2,0,0,64,126,2,0,0,64,0,2,0,0,64,0,2,0,0,128,255,1,0}},
    {{0,0,0,0,0,0,0,0,0,0,0,0,248,0,0,0,0,6,3,0,0,128,1,12,0,0,64,0,16,0,0,64,248,16,0,0,32,4,33,0,0,32,2,34,0,0,16,1,68,0,0,16,1,68,0,0,16,1,68,0,0,16,1,68,0,0,16,1,64,0,0,0,3,32,0,0,0,12,32,0,0,0,8,16,0,0,0,8,8,0,0,0,8,4,0,0,0,4,4,0,0,0,2,2,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1,0,0,0,128,0,0,0,128,128,0,0,0,0,129,0,0,0,0,97,0,0,0,0,30,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,248,0,0,0,0,6,3,0,0,128,1,12,0,0,64,0,16,0,0,64,248,16,0,0,32,4,33,0,0,32,2,34,0,128,16,1,68,0,64,16,1,68,0,64,16,1,68,0,64,16,1,68,0,64,16,1,64,0,64,0,3,32,0,128,0,12,32,0,0,0,8,16,0,0,0,8,8,0,0,0,8,4,0,0,0,4,4,0,0,0,2,2,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1,0,0,0,128,0,0,0,128,128,0,0,0,0,129,0,0,0,0,97,0,0,0,0,30,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,248,0,0,0,0,6,3,0,0,128,1,12,0,0,64,0,16,0,8,64,248,16,0,8,32,4,33,0,8,32,2,34,0,132,16,1,68,0,68,16,1,68,0,68,16,1,68,0,68,16,1,68,0,68,16,1,64,0,68,0,3,32,0,132,0,12,32,0,8,0,8,16,0,8,0,8,8,0,8,0,8,4,0,0,0,4,4,0,0,0,2,2,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1,0,0,0,128,0,0,0,128,128,0,0,0,0,129,0,0,0,0,97,0,0,0,0,30,0,0,0,0,0,0,0}},
    {{0,0,0,0,0,0,0,0,0,0,0,0,124,0,0,0,0,68,0,0,0,0,68,0,0,0,16,68,16,0,0,104,198,44,0,0,132,1,67,0,0,8,0,32,0,0,8,0,32,0,0,16,0,16,0,0,16,56,16,0,0,8,198,32,0,128,15,130,224,3,128,0,1,1,2,128,0,1,1,2,128,0,1,1,2,128,15,130,224,3,0,8,198,32,0,0,16,56,16,0,0,16,0,16,0,0,8,0,32,0,0,8,0,32,0,0,132,1,67,0,0,104,198,44,0,0,16,68,16,0,0,0,68,0,0,0,0,68,0,0,0,0,124,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,192,0,0,0,128,64,3,0,0,96,33,2,0,0,16,33,1,0,0,32,30,1,0,0,32,0,65,0,0,64,0,182,0,0,32,0,136,0,0,35,0,0,1,0,29,56,192,0,128,0,198,32,0,128,1,130,32,0,0,6,1,33,0,0,8,1,33,0,0,8,1,193,0,0,8,130,0,3,0,8,198,0,2,0,6,56,112,1,0,1,0,136,1,0,34,0,8,0,0,218,0,4,0,0,4,1,8,0,0,0,241,8,0,0,0,9,17,0,0,128,8,13,0,0,128,5,2,0,0,0,6,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,6,0,0,0,128,9,2,0,0,128,8,13,0,0,128,16,17,0,0,0,241,8,0,0,4,1,8,0,0,218,0,4,0,0,34,0,8,0,0,1,0,200,1,0,6,56,48,1,0,8,198,0,2,0,8,130,0,2,0,8,1,129,1,0,12,1,97,0,0,3,1,33,0,128,0,130,32,0,128,0,198,32,0,0,25,56,192,0,0,39,0,0,1,0,32,0,136,0,0,64,0,182,0,0,32,0,65,0,0,32,30,1,0,0,16,17,2,0,0,96,33,2,0,0,128,32,3,0,0,0,192,0,0,0,0,0,0,0}},
    {{0,0,0,0,0,0,0,0,0,0,0,0,254,0,0,0,192,1,7,0,0,32,0,8,0,0,16,0,16,0,0,8,0,32,0,0,4,0,64,0,0,2,24,128,0,0,1,24,0,1,0,1,0,0,1,0,1,0,0,1,128,0,0,0,2,128,0,28,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,0,1,16,0,1,0,1,16,0,1,0,1,16,0,1,0,2,124,128,0,0,4,0,64,0,0,8,0,32,0,0,16,0,16,0,0,32,0,8,0,0,192,1,7,0,0,0,254,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,254,0,0,0,192,1,7,0,0,32,0,8,0,0,16,0,16,0,0,8,0,32,0,0,4,24,64,0,0,2,24,128,0,0,1,0,0,1,0,1,0,0,1,0,1,0,0,1,128,0,0,0,2,128,0,28,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,0,1,16,0,1,0,1,16,0,1,0,1,16,0,1,0,2,124,128,0,0,4,0,64,0,0,8,0,32,0,0,16,0,16,0,0,32,0,8,0,0,192,1,7,0,0,0,254,0,0,0,0,0,0,0},
     {0,0,0,0,0,0,0,0,0,0,0,0,254,0,0,0,192,1,7,0,0,32,0,8,0,0,16,0,16,0,0,8,0,32,0,0,4,0,64,0,0,2,24,128,0,0,1,24,0,1,0,1,0,0,1,0,1,0,0,1,128,0,0,0,2,128,0,28,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,128,0,16,0,2,0,1,16,0,1,0,1,16,0,1,0,1,16,0,1,0,2,124,128,0,0,4,0,64,0,0,8,0,32,0,0,16,0,16,0,0,32,0,8,0,0,192,1,7,0,0,0,254,0,0,0,0,0,0,0}}};

static void draw_scaled(Canvas* c, int x, int y, const uint8_t* icon, int scale) {
    for(int row = 0; row < 8; row++)
        for(int col = 0; col < 8; col++)
            if(icon[row] & (1 << col))
                canvas_draw_box(c, x + col * scale, y + row * scale, scale, scale);
}

static bool draw_alternate(Canvas* c, App* a) {
    char t[32];
    snprintf(t, sizeof(t), "%lu.%05lu MHz", a->hz / 1000000, (a->hz % 1000000) / 10);
    bool hint = a->hint && furi_get_tick() - a->hint < furi_ms_to_ticks(1500);
    if(a->ui[0] == 3) {
        int first = a->cursor > 2 ? a->cursor - 2 : 0;
        for(int i = first; i < first + 3; i++) {
            int y = (i - first) * 21;
            if(i == a->cursor) {
                canvas_draw_box(c, 0, y, 128, 21);
                canvas_set_color(c, ColorWhite);
            }
            draw_scaled(c, 4, y + 2, menu_icon(i), 2);
            canvas_set_font(c, FontPrimary);
            canvas_draw_str(c, 26, y + 15, i == 0 ? "Sound" : i == 1 ? "Frequency" : menu[i]);
            canvas_set_font(c, FontSecondary);
            canvas_set_color(c, ColorBlack);
        }
    } else if(a->ui[0] == 4) {
        canvas_set_font(c, FontKeyboard);
        for(int i = 0; i < 7; i++) {
            if(i == a->cursor) {
                canvas_draw_box(c, 0, i * 8, 128, 8);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_str(c, 4, i * 8 + 7, menu[i]);
            canvas_set_color(c, ColorBlack);
        }
        canvas_draw_str(c, 4, 64, t);
        canvas_set_font(c, FontSecondary);
    } else if(a->ui[0] == 5) {
        canvas_draw_xbm(
            c, 44, 1, 40, 30, big_art[a->cursor][(furi_get_tick() / furi_ms_to_ticks(250)) % 3]);
        canvas_draw_str(c, 8, 20, "<");
        canvas_draw_str(c, 116, 20, ">");
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 47, AlignCenter, AlignBottom, menu[a->cursor]);
        canvas_set_font(c, FontSecondary);
        for(int i = 0; i < 7; i++) canvas_draw_box(c, 44 + i * 6, i == a->cursor ? 49 : 51, 3, i == a->cursor ? 4 : 1);
        canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, t);
    } else {
        return false;
    }
    if(hint) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 0, 52, 128, 12);
        canvas_set_color(c, ColorBlack);
        canvas_draw_str(c, 2, 62, "Hold Back to exit");
    }
    return true;
}

static void draw_menu(Canvas* c, App* a) {
    if(draw_alternate(c, a)) return;
    static const char* const brief[] = {
        "Sound", "Freq", "Preview", "Send", "Listen", "Settings", "Credits"};
    uint8_t style = a->ui[0];
    bool icons_on = style != 2 || a->ui[1];
    bool frame = style == 2 && a->ui[2];
    bool footer = style != 2 || a->ui[3];
    bool hint = a->hint && furi_get_tick() - a->hint < furi_ms_to_ticks(1500);
    int rows = footer ? 5 : 7;
    int first = a->cursor >= rows ? a->cursor - rows + 1 : 0;
    for(int i = 0; i < 7; i++) {
        int x = 0, y = (i - first) * 9, w = 128, h = 9;
        if(style == 1) {
            x = (i / 4) * 64;
            y = (i % 4) * 11;
            w = 64;
            h = 11;
        } else if(i < first || i >= first + rows) {
            continue;
        }
        if(i == a->cursor) {
            if(frame) {
                canvas_draw_frame(c, x, y, w, h);
            } else {
                canvas_draw_box(c, x, y, w, h);
                canvas_set_color(c, ColorWhite);
            }
        }
        if(icons_on) canvas_draw_xbm(c, x + 3, y + (h - 8) / 2, 8, 8, menu_icon(i));
        canvas_draw_str(
            c, x + (icons_on ? 15 : 4), y + h - (style == 1 ? 2 : 1),
            style == 1 ? brief[i] : menu[i]);
        canvas_set_color(c, ColorBlack);
    }
    if(!footer && !hint) return;
    char t[32];
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 0, 46, 128, 18);
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 0, 46, 127, 46);
    canvas_draw_str(c, 2, 55, hint ? "Hold Back to exit" : file_name(a));
    snprintf(t, sizeof(t), "%lu.%05lu MHz", a->hz / 1000000, (a->hz % 1000000) / 10);
    canvas_draw_str(c, 2, 63, t);
}

static void draw_screen(Canvas* c, App* a) {
    char t[64];
    canvas_clear(c);
    canvas_set_font(c, FontSecondary);
    if(a->screen == Menu) {
        draw_menu(c, a);
    } else if(a->screen == Meter) {
        char t[40];
        canvas_draw_str(c, 2, 10, "Signal meter");
        snprintf(t, sizeof(t), "%lu.%05lu MHz", a->hz / 1000000, (a->hz % 1000000) / 10);
        canvas_draw_str(c, 2, 22, t);
        int w = CLAMP((int)((a->meter + 110.0f) * 1.5f), 122, 0);
        canvas_draw_frame(c, 2, 27, 124, 12);
        canvas_draw_box(c, 3, 28, w, 10);
        if(a->busy) {
            int mark = 3 + (int)((limits[a->busy] + 110.0f) * 1.5f);
            canvas_draw_line(c, mark, 24, mark, 42);
            snprintf(t, sizeof(t), "%d dBm   busy at %d", (int)a->meter, (int)limits[a->busy]);
        } else {
            snprintf(t, sizeof(t), "%d dBm   busy stop off", (int)a->meter);
        }
        canvas_draw_str(c, 2, 51, t);
        canvas_draw_str(c, 2, 62, "OK: change busy level");
    } else if(a->screen == Scanner) {
        draw_scan(c, a);
    } else if(a->screen >= FreqMenu) {
        draw_list(c, a);
        if(a->screen == SoundMenu) elements_button_right(c, a->running ? "Stop" : "Tone");
    } else if(a->screen == Credits) {
        static const char* const lines[] = {
            "Audio Radio Player v2.8",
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
        static char rows[25][32];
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
        static const char* const styles[] = {
            "List", "Compact", "Custom", "Large", "Small", "Carousel"};
        snprintf(rows[9], 32, "Menu style: %s", styles[a->ui[0]]);
        snprintf(rows[10], 32, "Menu icons: %s", a->ui[1] ? "On" : "Off");
        snprintf(rows[11], 32, "Highlight: %s", a->ui[2] ? "Frame" : "Solid");
        snprintf(rows[12], 32, "Info bar: %s", a->ui[3] ? "On" : "Off");
        static const char* const delays[] = {"Off", "3 s", "5 s"};
        snprintf(rows[13], 32, "Repeat: %s", a->ui[4] ? "On" : "Off");
        snprintf(rows[14], 32, "Start delay: %s", delays[a->ui[5]]);
        snprintf(rows[15], 32, "Screen always on: %s", a->ui[6] ? "Yes" : "No");
        snprintf(rows[16], 32, "Vibrate alerts: %s", a->ui[7] ? "On" : "Off");
        snprintf(rows[17], 32, "Reset settings");
        snprintf(rows[18], 32, "Free RAM: %u KB", (unsigned)(memmgr_get_free_heap() / 1024));
        static const char* const huds[] = {"Standard", "Clean", "Big", "Custom"};
        static const char* const parts[] = {"File name", "Frequency", "Time", "TX timer"};
        snprintf(rows[19], 32, "Play folder: %s", a->ui[8] ? "On" : "Off");
        snprintf(rows[20], 32, "HUD: %s", huds[a->ui[9]]);
        for(int i = 0; i < 4; i++)
            snprintf(rows[21 + i], 32, "%s: %s", parts[i], a->ui[10 + i] ? "Show" : "Hide");
        static const uint8_t set_map[25] = {0, 1, 2, 3, 4, 5, 6, 0, 2, 3, 3, 3, 3,
                                            6, 6, 0, 4, 5, 3, 2, 0, 3, 0, 6, 6};
        static const char* const tabs[] = {"Audio", "Radio", "Look", "HUD", "Sys"};
        for(int i = 0; i < 5; i++) {
            if(i == a->tab) {
                canvas_draw_rbox(c, i * 26, 0, 25, 11, 2);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_str_aligned(c, i * 26 + 12, 9, AlignCenter, AlignBottom, tabs[i]);
            canvas_set_color(c, ColorBlack);
        }
        canvas_draw_line(c, 0, 11, 127, 11);
        int top = a->set_row > 4 ? a->set_row - 4 : 0;
        for(int i = top; i < top + 5 && i < tab_count(a); i++) {
            int id = tab_rows[a->tab][i];
            draw_row(c, 13 + (i - top) * 10, i == a->set_row, set_icons[set_map[id]], rows[id]);
        }
    }
}

static void draw(Canvas* c, void* ctx) {
    App* a = ctx;
    if(furi_mutex_acquire(a->lock, 100) != FuriStatusOk) return;
    draw_screen(c, a);
    furi_mutex_release(a->lock);
}

static bool memory_ok(size_t total, size_t block) {
    return memmgr_get_free_heap() >= total + 6 * 1024 &&
           memmgr_heap_get_max_free_block() >= block + 1024;
}

static size_t decoder_stack(App* a) {
    if(a->morse || a->test) return 3 * 1024;
    const char* path = furi_string_get_cstr(a->path);
    size_t n = strlen(path);
    if(a->ui[8]) return 20 * 1024;
    return n > 4 && !strcasecmp(path + n - 4, ".mp3") ? 20 * 1024 : 5 * 1024;
}

static bool sink(void* ctx, int16_t s) {
    App* a = ctx;
    if(a->restart || a->stop) return false;
    if(a->decoded < a->seek_to) {
        a->decoded += a->speed;
        return true;
    }
    s = dspsample(&a->dsp, s);
    s = fx_run(&a->fx, s, a->tone == 2, a->autovol);
    uint32_t slot = (a->out / 800) % 32;
    uint8_t level = MIN(abs(s) / 2000, 9);
    if(a->out % 800 == 0 || level > a->env[slot]) a->env[slot] = level;
    if(!a->tx) s = CLAMP(s * a->gain / 2, 32767, -32768);
    while(!a->stop && !a->restart) {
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

static bool next_file(App* a) {
    char current[256];
    strlcpy(current, furi_string_get_cstr(a->path), sizeof(current));
    char* slash = strrchr(current, '/');
    if(!slash) return false;
    *slash = 0;
    const char* name = slash + 1;
    char best[128] = "", first[128] = "", item[128];
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* dir = storage_file_alloc(storage);
    if(storage_dir_open(dir, current)) {
        FileInfo info;
        while(storage_dir_read(dir, &info, item, sizeof(item))) {
            if(file_info_is_dir(&info) || !audio_supported(item)) continue;
            if(!first[0] || strcmp(item, first) < 0) strlcpy(first, item, sizeof(first));
            if(strcmp(item, name) > 0 && (!best[0] || strcmp(item, best) < 0))
                strlcpy(best, item, sizeof(best));
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    const char* pick = best[0] ? best : a->ui[4] ? first : "";
    if(!pick[0]) return false;
    while(furi_mutex_acquire(a->lock, 20) != FuriStatusOk)
        if(a->stop) return false;
    furi_string_printf(a->path, "%s/%s", current, pick);
    a->decoded = a->position = a->seek_to = 0;
    furi_mutex_release(a->lock);
    return true;
}

static void seek(App* a, bool forward) {
    if(!a->running || a->restart) return;
    uint64_t jump = 8000000;
    a->seek_to = forward ? a->position + jump : a->position > jump ? a->position - jump : 0;
    a->position = a->seek_to;
    if(!forward) a->restart = true;
}

static int32_t worker(void* ctx) {
    App* a = ctx;
    const char* err = NULL;
    bool again;
    do {
        if(a->test) {
            for(int i = 0; i < 40000; i++)
                if(!sink(a, sinf(6.2831853f * (i % 8) / 8.0f) * 14000.0f)) break;
            a->progress = 100;
        } else if(a->morse) {
            morse_run(a->text, sink, a, &a->progress, &a->speed);
        } else {
            err = audio_run(
                furi_string_get_cstr(a->path), sink, a, &a->progress, &a->speed);
        }
        if(a->restart) {
            a->decoded = 0;
            a->restart = false;
            again = !a->stop;
            continue;
        }
        again = !err && !a->stop && (!a->tx || a->timer);
        a->seek_to = 0;
        if(again) again = a->test       ? false :
                              a->ui[8] && !a->morse ? next_file(a) :
                                                      a->ui[4];
        for(int i = 0; again && i < 8000; i++)
            again = sink(a, 0);
    } while(again);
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
    a->test = false;
    a->paused = false;
    a->held = false;
}

static void start(App* a) {
    a->waiting = false;
    if(!a->morse && !a->test && furi_string_empty(a->path)) {
        a->status = "Select a file first";
        return;
    }
    size_t stack = decoder_stack(a);
    size_t speaker = a->tx ? 0 : PREVIEW_SIZE * sizeof(uint16_t);
    size_t decoder = a->morse || a->test ? 0 : stack > 8 * 1024 ? 16 * 1024 : 5 * 1024;
    if(!memory_ok(stack + speaker + decoder, MAX(stack, speaker))) {
        a->status = "Low memory - reboot Flipper";
        return;
    }
    a->stop = a->done = false;
    a->progress = 0;
    a->paused = false;
    a->air = 0;
    a->decoded = a->position = a->seek_to = 0;
    a->restart = false;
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
    a->thread = furi_thread_alloc_ex("ArpDecode", stack, worker, a);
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

static void message_add(App* a);

static void morse_input(App* a) {
    a->low = !memory_ok(10 * 1024, 4 * 1024);
    if(a->low) return;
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
    furi_mutex_release(a->lock);
    view_dispatcher_run(e.dispatcher);
    furi_mutex_acquire(a->lock, FuriWaitForever);
    view_dispatcher_remove_view(e.dispatcher, 0);
    text_input_free(input);
    view_dispatcher_free(e.dispatcher);
    furi_record_close(RECORD_GUI);
    if(e.done && draft[0]) {
        strlcpy(a->text, draft, sizeof(a->text));
        a->morse = true;
        a->test = false;
        a->screen = Menu;
        message_add(a);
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

static void meter_start(App* a);

static void scan_choose(App* a) {
    if(a->screen == ScanMenu) {
        if(a->sel == 0) {
            scan_start(a, NULL, 0, 25000);
        } else if(a->sel == 1) {
            scan_start(a, band70, 1, 25000);
        } else if(a->sel == 4) {
            meter_start(a);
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
    if(a->running && !a->paused && !a->restart) {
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

#define MESSAGE_PATH APP_DATA_PATH("morse.bin")

static void messages_io(App* a, bool write) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(
           f, MESSAGE_PATH, write ? FSAM_WRITE : FSAM_READ,
           write ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING)) {
        if(write)
            storage_file_write(f, a->messages, sizeof(a->messages));
        else if(storage_file_read(f, a->messages, sizeof(a->messages)) != sizeof(a->messages))
            memset(a->messages, 0, sizeof(a->messages));
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    for(int i = 0; i < 5; i++)
        a->messages[i][31] = 0;
}

static void message_add(App* a) {
    int at = 0;
    while(at < 4 && strcmp(a->messages[at], a->text))
        at++;
    memmove(a->messages[1], a->messages[0], at * sizeof(a->messages[0]));
    strlcpy(a->messages[0], a->text, sizeof(a->messages[0]));
    messages_io(a, true);
}

static const char* file_warning(const char* path) {
    if(!audio_supported(path)) return "Unsupported format";
    size_t n = strlen(path);
    if(!strcasecmp(path + n - 4, ".mp3"))
        return memory_ok(42 * 1024, 20 * 1024) ? "MP3: high rates may stutter" : "Low RAM for MP3";
    uint8_t h[64] = {0};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING))
        storage_file_read(f, h, sizeof(h));
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    for(int i = 12; i + 24 <= 64; i++) {
        if(memcmp(h + i, "fmt ", 4)) continue;
        uint32_t format = h[i + 8] | h[i + 9] << 8;
        uint32_t rate = h[i + 16] | h[i + 17] << 8 | (uint32_t)h[i + 18] << 16;
        uint32_t bits = h[i + 22] | h[i + 23] << 8;
        if(format != 1) return "Not PCM: will not play";
        if(bits != 8 && bits != 16) return "Only 8/16-bit will play";
        return rate * h[i + 10] * bits / 8 > 48000 ? "Big WAV: may stutter" : "WAV looks good";
    }
    return "WAV header not checked";
}

static void meter_start(App* a) {
    if(!furi_hal_subghz_is_frequency_valid(a->hz)) return;
    rfinit(&a->rf, a->hz);
    rfselect(&a->rf, a->radio);
    if(!rfscanopen(&a->rf)) return;
    furi_hal_power_insomnia_enter();
    a->meter = -120.0f;
    a->screen = Meter;
}

static void meter_stop(App* a) {
    rfscanclose(&a->rf);
    furi_hal_power_insomnia_exit();
    a->screen = ScanMenu;
    a->sel = 0;
}

static void pick_file(App* a) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogsFileBrowserOptions o;
    dialog_file_browser_set_basic_options(&o, "*", NULL);
    o.base_path = "/ext";
    FuriString* result = furi_string_alloc_set("/ext");
    furi_mutex_release(a->lock);
    bool picked = dialog_file_browser_show(dialogs, result, result, &o);
    furi_mutex_acquire(a->lock, FuriWaitForever);
    if(picked) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        FileInfo info;
        furi_string_set(a->path, result);
        a->test = false;
        a->morse = false;
        a->size = 0;
        if(storage_common_stat(storage, furi_string_get_cstr(result), &info) == FSE_OK)
            a->size = info.size;
        furi_record_close(RECORD_STORAGE);
        a->status = file_warning(furi_string_get_cstr(result));
        if(audio_supported(furi_string_get_cstr(result)))
            recent_add(a, furi_string_get_cstr(result));
        a->screen = Info;
    }
    furi_string_free(result);
    furi_record_close(RECORD_DIALOGS);
}

static void apply_screen(App* a) {
    bool want = a->ui[6];
    if(want == a->enforced) return;
    notification_message(
        a->notify,
        want ? &sequence_display_backlight_enforce_on : &sequence_display_backlight_enforce_auto);
    a->enforced = want;
}

static void defaults(App* a) {
    static const uint8_t ui[14] = {0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1};
    memcpy(a->ui, ui, sizeof(a->ui));
    a->radio = FmtxRadioAuto;
    a->tone = 1;
    a->gain = 2;
    a->busy = 2;
    a->speed = 100;
    a->timer = 2;
    a->look = 0;
    a->autovol = false;
    a->saved = "- reset";
}

static void countdown(App* a) {
    if(!a->count_until) return;
    uint32_t now = furi_get_tick();
    if(now >= a->count_until) {
        a->count_until = 0;
        start(a);
        return;
    }
    snprintf(
        a->err, sizeof(a->err), "Starting in %lu",
        (a->count_until - now) / furi_ms_to_ticks(1000) + 1);
    a->status = a->err;
}

static void alerts(App* a, bool was_running) {
    bool found = a->screen == Scanner && a->scan.found;
    if(a->ui[7] &&
       ((a->held && !a->was_held) || (found && !a->was_found) || (was_running && !a->running)))
        notification_message(a->notify, &sequence_single_vibro);
    a->was_held = a->held;
    a->was_found = found;
}

static bool handle(App* a, InputKey k) {
    if(a->screen == Menu) {
        if(k == InputKeyBack) {
            a->hint = furi_get_tick();
            return true;
        }
        if(a->ui[0] == 5 && (k == InputKeyLeft || k == InputKeyRight)) {
            a->cursor = (a->cursor + (k == InputKeyLeft ? 6 : 1)) % 7;
        }
        if(a->ui[0] == 1 && (k == InputKeyLeft || k == InputKeyRight)) {
            uint8_t other = a->cursor < 4 ? a->cursor + 4 : a->cursor - 4;
            if(other < 7) a->cursor = other;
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
            a->status = "Ready - v2.8";
            a->screen = Play;
        }
    } else if(a->screen == Meter) {
        if(k == InputKeyBack) meter_stop(a);
        if(k == InputKeyOk) a->busy = (a->busy + 1) % 4;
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
    } else if(a->screen == SoundMenu && k == InputKeyRight) {
        if(a->running) {
            stop(a);
        } else {
            a->test = true;
            a->tx = false;
            start(a);
            if(!a->running) a->test = false;
        }
    } else if(a->screen == SoundMenu && k == InputKeyOk) {
        stop(a);
        if(a->sel == 0) {
            pick_file(a);
        } else {
            a->screen = a->sel == 1 ? MorseMenu : Recent;
            a->sel = 0;
        }
    } else if(a->screen == MorseMenu && k == InputKeyOk) {
        if(a->sel == 0) {
            morse_input(a);
        } else {
            a->screen = MorseList;
            a->sel = 0;
        }
    } else if(a->screen == SoundMenu && k == InputKeyBack) {
        stop(a);
        list_key(a, k);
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
        a->count_until = 0;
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
            else if(a->count_until) {
                a->count_until = 0;
                a->status = "Cancelled";
            } else if(a->ui[5])
                a->count_until =
                    furi_get_tick() + furi_ms_to_ticks(a->ui[5] == 1 ? 3000 : 5000);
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
        if(k == InputKeyLeft || k == InputKeyRight) {
            a->tab = (a->tab + (k == InputKeyLeft ? 4 : 1)) % 5;
            a->set_row = 0;
        }
        if(k == InputKeyUp) a->set_row = (a->set_row + tab_count(a) - 1) % tab_count(a);
        if(k == InputKeyDown) a->set_row = (a->set_row + 1) % tab_count(a);
        if(k == InputKeyOk) {
            int id = tab_rows[a->tab][a->set_row];
            if(id == 0) a->radio = (a->radio + 1) % 3;
            if(id == 1) a->tone = (a->tone + 1) % 3;
            if(id == 7) a->look = (a->look + 1) % 3;
            if(id == 8) a->autovol = !a->autovol;
            if(id == 9) a->ui[0] = (a->ui[0] + 1) % 6;
            if(id > 9 && id < 13) a->ui[id - 9] = !a->ui[id - 9];
            if(id == 13) a->ui[4] = !a->ui[4];
            if(id == 14) a->ui[5] = (a->ui[5] + 1) % 3;
            if(id == 15) a->ui[6] = !a->ui[6];
            if(id == 16) a->ui[7] = !a->ui[7];
            if(id == 17) defaults(a);
            if(id == 19) a->ui[8] = !a->ui[8];
            if(id == 20) a->ui[9] = (a->ui[9] + 1) % 4;
            if(id > 20) a->ui[id - 11] = !a->ui[id - 11];
            apply_screen(a);
            if(id == 2) a->gain = a->gain % 8 + 1;
            a->saved = "";
            if(id == 6) a->timer = (a->timer + 1) % 4;
            if(id == 4) a->busy = (a->busy + 1) % 4;
            if(id == 5) a->saved = save(a) ? "- done" : "- failed";
            if(id == 3) {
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
    a->lock = furi_mutex_alloc(FuriMutexTypeNormal);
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
    a->notify = furi_record_open(RECORD_NOTIFICATION);
    load(a);
    a->ui[1] = a->ui[3] = 1;
    a->ui[10] = a->ui[11] = a->ui[12] = a->ui[13] = 1;
    ui_io(a, false);
    apply_screen(a);
    favorites(a, false);
    recent_io(a, false);
    messages_io(a, false);
    FuriMessageQueue* q = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, a);
    view_port_input_callback_set(vp, input, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    InputEvent e;
    bool run = true;
    while(run) {
        bool got = furi_message_queue_get(
                       q, &e, a->screen == Scanner && !a->scan.found ? 5 : 50) == FuriStatusOk;
        furi_mutex_acquire(a->lock, FuriWaitForever);
        if(got &&
           (e.type == InputTypeShort ||
            (e.type == InputTypeRepeat &&
             !(a->screen == Play && e.key != InputKeyOk && e.key != InputKeyBack) &&
             !(a->screen == SoundMenu && e.key == InputKeyRight))))
            run = handle(a, e.key);
        else if(got && a->screen == Menu && e.type == InputTypeLong && e.key == InputKeyBack)
            run = false;
        else if(
            got && a->screen == MorseList && e.type == InputTypeLong && e.key == InputKeyOk) {
            memmove(a->messages[a->sel], a->messages[a->sel + 1], (4 - a->sel) * 32);
            a->messages[4][0] = 0;
            a->sel = 0;
            messages_io(a, true);
        } else if(
            got && a->screen == Saved && e.type == InputTypeLong && e.key == InputKeyOk && a->sel) {
            memmove(&a->fav[a->sel - 1], &a->fav[a->sel], (8 - a->sel) * sizeof(uint32_t));
            a->fav[7] = 0;
            favorites(a, true);
        } else if(got && a->screen == Play && e.type == InputTypeLong && e.key == InputKeyOk) {
            a->tone = (a->tone + 1) % 3;
            a->dsp.on = a->tone == 1;
        } else if(got && a->screen == Play && e.type == InputTypeLong) {
            if(e.key == InputKeyLeft) seek(a, false);
            if(e.key == InputKeyRight) seek(a, true);
            if(e.key == InputKeyUp && a->speed < 200) a->speed += 25;
            if(e.key == InputKeyDown && a->speed > 50) a->speed -= 25;
        }
        bool was_running = a->running;
        countdown(a);
        tick(a);
        if(a->running && a->done) stop(a);
        watch_channel(a);
        if(a->screen == Meter) a->meter = rfscanread(&a->rf, a->hz);
        if(a->screen == Scanner && !a->scan.found) scan_step(&a->scan, &a->rf);
        alerts(a, was_running);
        furi_mutex_release(a->lock);
        view_port_update(vp);
    }
    if(a->screen == Scanner) scan_stop(a);
    if(a->screen == Meter) meter_stop(a);
    stop(a);
    save(a);
    a->ui[6] = 0;
    apply_screen(a);
    furi_record_close(RECORD_NOTIFICATION);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(q);
    furi_string_free(a->path);
    furi_mutex_free(a->lock);
    free(a);
    return 0;
}
