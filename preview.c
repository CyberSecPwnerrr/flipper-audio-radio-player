#include "preview.h"
#include <furi_hal.h>
#include <furi_hal_bus.h>
#include <stm32wbxx_ll_tim.h>
#include <stm32wbxx_ll_dma.h>
#define DMA_CH DMA1, LL_DMA_CHANNEL_1

static uint16_t* ring;
static uint16_t head;
static bool started;
static bool paused;

bool preview_start(void) {
    if(!furi_hal_speaker_acquire(500)) return false;
    ring = malloc(PREVIEW_SIZE * sizeof(uint16_t));
    for(int i = 0; i < PREVIEW_SIZE; i++) ring[i] = 128;
    head = 0;
    started = false;
    paused = false;

    furi_hal_speaker_start(1000, 1.0f);
    LL_TIM_SetPrescaler(TIM16, 1);
    LL_TIM_SetAutoReload(TIM16, 255);
    LL_TIM_OC_SetCompareCH1(TIM16, 128);
    LL_TIM_GenerateEvent_UPDATE(TIM16);

    LL_DMA_InitTypeDef dma = {0};
    dma.PeriphOrM2MSrcAddress = (uint32_t)&TIM16->CCR1;
    dma.MemoryOrM2MDstAddress = (uint32_t)ring;
    dma.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
    dma.Mode = LL_DMA_MODE_CIRCULAR;
    dma.PeriphOrM2MSrcIncMode = LL_DMA_PERIPH_NOINCREMENT;
    dma.MemoryOrM2MDstIncMode = LL_DMA_MEMORY_INCREMENT;
    dma.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_HALFWORD;
    dma.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_HALFWORD;
    dma.NbData = PREVIEW_SIZE;
    dma.PeriphRequest = LL_DMAMUX_REQ_TIM2_UP;
    dma.Priority = LL_DMA_PRIORITY_VERYHIGH;
    LL_DMA_Init(DMA_CH, &dma);
    LL_DMA_EnableChannel(DMA_CH);

    furi_hal_bus_enable(FuriHalBusTIM2);
    LL_TIM_SetPrescaler(TIM2, 0);
    LL_TIM_SetAutoReload(TIM2, SystemCoreClock / 8000 - 1);
    LL_TIM_EnableDMAReq_UPDATE(TIM2);
    return true;
}

bool preview_put(int16_t sample) {
    uint16_t playing = (PREVIEW_SIZE - LL_DMA_GetDataLength(DMA_CH)) % PREVIEW_SIZE;
    uint16_t next = (head + 1) % PREVIEW_SIZE;
    if(next == playing) return false;
    ring[head] = (sample + 32768) >> 8;
    head = next;
    if(!paused && !started && head >= PREVIEW_SIZE / 2) {
        LL_TIM_EnableCounter(TIM2);
        started = true;
    }
    return true;
}

void preview_pause(bool pause) {
    paused = pause;
    if(!started) return;
    if(pause)
        LL_TIM_DisableCounter(TIM2);
    else
        LL_TIM_EnableCounter(TIM2);
}

uint16_t preview_used(void) {
    if(!ring) return 0;
    uint16_t playing = (PREVIEW_SIZE - LL_DMA_GetDataLength(DMA_CH)) % PREVIEW_SIZE;
    return (head + PREVIEW_SIZE - playing) % PREVIEW_SIZE;
}

void preview_stop(void) {
    LL_TIM_DisableCounter(TIM2);
    LL_DMA_DisableChannel(DMA_CH);
    furi_hal_bus_disable(FuriHalBusTIM2);
    furi_hal_speaker_stop();
    furi_hal_speaker_release();
    free(ring);
    ring = NULL;
}
