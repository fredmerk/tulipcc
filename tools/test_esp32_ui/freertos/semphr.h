/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_SEMPHR_H
#define TEST_UI_SEMPHR_H
#include "FreeRTOS.h"
typedef CRITICAL_SECTION StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *storage) {
    InitializeCriticalSection(storage);
    return storage;
}
static inline void xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t ticks) {
    (void)ticks;
    EnterCriticalSection(mutex);
}
static inline void xSemaphoreGive(SemaphoreHandle_t mutex) {
    LeaveCriticalSection(mutex);
}
#endif
