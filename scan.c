#include "scan.h"
#include <furi_hal.h>
#include <string.h>

static uint32_t count(const Scan* s) {
    if(!s->ranges) return 107;
    uint32_t total = 0;
    for(uint8_t r = 0; r < s->range_count; r++)
        total += (s->ranges[r].to - s->ranges[r].from) / s->step + 1;
    return total;
}

static uint32_t channel(const Scan* s, uint32_t i, char* name) {
    if(s->ranges) {
        snprintf(name, 16, "Range");
        for(uint8_t r = 0; r < s->range_count; r++) {
            uint32_t size = (s->ranges[r].to - s->ranges[r].from) / s->step + 1;
            if(i < size) return s->ranges[r].from + i * s->step;
            i -= size;
        }
        return 0;
    }
    if(i < 69) {
        snprintf(name, 16, "LPD ch%lu", i + 1);
        return 433075000 + i * 25000;
    }
    i -= 69;
    if(i < 16) {
        snprintf(name, 16, "PMR ch%lu", i + 1);
        return 446006250 + i * 12500;
    }
    i -= 16;
    snprintf(name, 16, "FRS/GMRS");
    if(i < 7) return 462562500 + i * 25000;
    if(i < 14) return 467562500 + (i - 7) * 25000;
    return 462550000 + (i - 14) * 25000;
}

void scan_reset(Scan* s, const Range* ranges, uint8_t range_count, uint32_t step) {
    memset(s, 0, sizeof(*s));
    s->ranges = ranges;
    s->range_count = range_count;
    s->step = step;
    s->note = "";
}

void scan_next(Scan* s) {
    s->ignore = s->hz;
    s->ignore_until = furi_get_tick() + furi_ms_to_ticks(5000);
    s->found = false;
}

static bool ignored(Scan* s, uint32_t hz) {
    uint32_t gap = hz > s->ignore ? hz - s->ignore : s->ignore - hz;
    return s->ignore && gap <= 50000 && furi_get_tick() < s->ignore_until;
}

void scan_step(Scan* s, Rf* rf) {
    char name[16];
    for(int n = 0; n < 12 && !s->found; n++) {
        uint32_t i = s->pos;
        s->pos = (s->pos + 1) % count(s);
        uint32_t hz = channel(s, i, name);
        s->current = hz;
        if(!furi_hal_subghz_is_frequency_valid(hz) || ignored(s, hz)) continue;
        if(rfscanread(rf, hz) < -70.0f) continue;
        float best = -200.0f;
        for(int j = (int)i - 3; j <= (int)i + 3; j++) {
            if(j < 0 || j >= (int)count(s)) continue;
            uint32_t near = channel(s, j, name);
            if(!furi_hal_subghz_is_frequency_valid(near)) continue;
            float rssi = rfscanread(rf, near);
            if(rssi > best) {
                best = rssi;
                s->hz = near;
                s->rssi = rssi;
                strlcpy(s->name, name, sizeof(s->name));
            }
        }
        s->found = best >= -70.0f && !ignored(s, s->hz);
    }
}
