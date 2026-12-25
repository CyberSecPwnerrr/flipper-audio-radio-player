#pragma once
#include <stdbool.h>
#include <stdint.h>

bool preview_start(void);
bool preview_put(int16_t sample);
void preview_stop(void);
void preview_pause(bool pause);
uint16_t preview_used(void);
#define PREVIEW_SIZE 8192
