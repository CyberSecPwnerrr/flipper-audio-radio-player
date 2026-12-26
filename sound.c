#include "sound.h"
#include <math.h>
#include <string.h>

int16_t fx_run(Fx* fx, int16_t sample, bool bass, bool level) {
    float x = sample;
    if(bass) {
        fx->low += 0.18f * (x - fx->low);
        x = (x + 1.5f * fx->low) * 0.6f;
    }
    if(level) {
        float a = fabsf(x);
        fx->peak = a > fx->peak ? a : fx->peak * 0.9995f;
        float g = 20000.0f / (fx->peak > 5000.0f ? fx->peak : 5000.0f);
        x *= g;
    }
    return CLAMP(x, 32767.0f, -32767.0f);
}

static bool tone(AudioSink sink, void* ctx, uint32_t count, bool on) {
    for(uint32_t i = 0; i < count; i++) {
        float edge = MIN(MIN(i, count - i) / 40.0f, 1.0f);
        int16_t s = on ? sinf(6.2831853f * 700.0f * i / 8000.0f) * 16000.0f * edge : 0;
        if(!sink(ctx, s)) return false;
    }
    return true;
}

void morse_run(
    const char* text,
    AudioSink sink,
    void* ctx,
    volatile uint8_t* progress,
    const volatile uint8_t* speed) {
    static const char* const letters[] = {
        ".-",   "-...", "-.-.", "-..",  ".",    "..-.", "--.",  "....", "..",
        ".---", "-.-",  ".-..", "--",   "-.",   "---",  ".--.", "--.-", ".-.",
        "...",  "-",    "..-",  "...-", ".--",  "-..-", "-.--", "--.."};
    static const char* const digits[] = {
        "-----", ".----", "..---", "...--", "....-",
        ".....", "-....", "--...", "---..", "----."};
    size_t len = strlen(text);
    for(size_t i = 0; i < len; i++) {
        char c = text[i];
        const char* code = NULL;
        if(c >= 'a' && c <= 'z') code = letters[c - 'a'];
        if(c >= 'A' && c <= 'Z') code = letters[c - 'A'];
        if(c >= '0' && c <= '9') code = digits[c - '0'];
        uint32_t unit = 640 * 100 / *speed;
        if(!code) {
            if(!tone(sink, ctx, unit * 4, false)) return;
        } else {
            for(; *code; code++) {
                if(!tone(sink, ctx, *code == '-' ? unit * 3 : unit, true)) return;
                if(!tone(sink, ctx, unit, false)) return;
            }
            if(!tone(sink, ctx, unit * 2, false)) return;
        }
        *progress = (i + 1) * 100 / len;
    }
}
