/* SPDX-License-Identifier: MIT */
#ifndef TEST_UI_TASK_H
#define TEST_UI_TASK_H
#include "FreeRTOS.h"
typedef struct mock_task *TaskHandle_t;
TaskHandle_t xTaskGetCurrentTaskHandle(void);
void xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks);
void vTaskDelay(TickType_t ticks);
void vTaskDelete(TaskHandle_t task);
TickType_t xTaskGetTickCount(void);
BaseType_t xTaskCreatePinnedToCore(void (*entry)(void *), const char *name,
                                  uint32_t stack, void *arg, unsigned priority,
                                  TaskHandle_t *handle, BaseType_t core);
#endif
