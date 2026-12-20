/* SPDX-License-Identifier: MIT */
#ifndef TEST_FREERTOS_TASK_H
#define TEST_FREERTOS_TASK_H

typedef void *TaskHandle_t;
TaskHandle_t xTaskGetCurrentTaskHandle(void);
void vTaskSuspend(TaskHandle_t task);

#endif
