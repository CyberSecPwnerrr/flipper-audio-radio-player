#pragma once
#include "audio.h"
typedef struct {
    float low, peak;
} Fx;
int16_t fx_run(Fx* fx, int16_t sample, bool bass, bool level);
void morse_run(
    const char* text,
    AudioSink sink,
    void* ctx,
    volatile uint8_t* progress,
    const volatile uint8_t* speed);
