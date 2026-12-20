/* SPDX-License-Identifier: MIT */
#ifndef TEST_AMY_FREERTOS_H
#define TEST_AMY_FREERTOS_H
#include <stdint.h>
#include <windows.h>
typedef uint32_t TickType_t;
typedef int BaseType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY UINT32_MAX
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define portNUM_PROCESSORS 2
#endif
