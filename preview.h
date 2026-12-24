#pragma once
#include <stdbool.h>
#include <stdint.h>

bool preview_start(void);
bool preview_put(int16_t sample);
void preview_stop(void);
#define PREVIEW_SIZE 8192
