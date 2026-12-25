/* SPDX-License-Identifier: MIT */
#ifndef TEST_MIDI_SEMPHR_H
#define TEST_MIDI_SEMPHR_H

#include "FreeRTOS.h"

typedef struct {
    SRWLOCK lock;
    CONDITION_VARIABLE available;
    BOOL pending;
} StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage);
int xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t wait);
int xSemaphoreGive(SemaphoreHandle_t semaphore);

#endif
