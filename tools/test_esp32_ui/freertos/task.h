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
#endif
