#pragma once
#include <furi.h>
#include <storage/storage.h>

typedef bool (*AudioSink)(void* ctx, int16_t sample);

const char* audio_run(const char* path, AudioSink sink, void* ctx, volatile uint8_t* progress,
    const volatile uint8_t* speed);
bool audio_supported(const char* path);
