/* SPDX-License-Identifier: MIT */
#ifndef TEST_AMY_SEMPHR_H
#define TEST_AMY_SEMPHR_H
#include "FreeRTOS.h"
typedef HANDLE SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateBinary(void);
BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks);
BaseType_t xSemaphoreGive(SemaphoreHandle_t sem);
void vSemaphoreDelete(SemaphoreHandle_t sem);
#endif
