/* SPDX-License-Identifier: MIT */
#ifndef TEST_FREERTOS_TASK_H
#define TEST_FREERTOS_TASK_H

typedef void *TaskHandle_t;
TaskHandle_t xTaskGetCurrentTaskHandle(void);
void vTaskSuspend(TaskHandle_t task);
#ifdef MODULA_TEST_NATIVE_STARTUP
#include <stdint.h>
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
uint32_t ulTaskNotifyTake(int clear, uint32_t ticks);
#endif

#endif
