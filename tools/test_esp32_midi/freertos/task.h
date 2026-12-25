/* SPDX-License-Identifier: MIT */
#ifndef TEST_MIDI_TASK_H
#define TEST_MIDI_TASK_H

#include "FreeRTOS.h"

typedef void *TaskHandle_t;
TickType_t xTaskGetTickCount(void);
static inline TaskHandle_t xTaskGetCurrentTaskHandle(void) {
    return (TaskHandle_t)(uintptr_t)GetCurrentThreadId();
}

#endif
