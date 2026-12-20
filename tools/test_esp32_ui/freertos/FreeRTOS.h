/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_FREERTOS_H
#define TEST_UI_FREERTOS_H
#include <stdint.h>
#include <windows.h>
typedef uint32_t TickType_t;
typedef int BaseType_t;
typedef int portMUX_TYPE;
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY UINT32_MAX
#define configTICK_RATE_HZ 1000
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#endif
