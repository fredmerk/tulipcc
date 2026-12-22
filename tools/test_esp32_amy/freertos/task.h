/* SPDX-License-Identifier: MIT */
#ifndef TEST_AMY_TASK_H
#define TEST_AMY_TASK_H
#include "FreeRTOS.h"
typedef struct mock_task *TaskHandle_t;
typedef enum { eRunning, eReady, eBlocked, eSuspended, eDeleted } eTaskState;
typedef enum { eNoAction, eSetBits } eNotifyAction;
TaskHandle_t xTaskGetCurrentTaskHandle(void);
BaseType_t xTaskCreatePinnedToCore(void (*entry)(void *), const char *name,
                                  uint32_t stack, void *arg, unsigned priority,
                                  TaskHandle_t *handle, BaseType_t core);
void xTaskNotifyGive(TaskHandle_t task);
BaseType_t xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks);
BaseType_t xTaskNotifyWait(uint32_t clear_entry, uint32_t clear_exit, uint32_t *value,
                           TickType_t ticks);
void vTaskDelay(TickType_t ticks);
void vTaskSuspend(TaskHandle_t task);
void vTaskDelete(TaskHandle_t task);
eTaskState eTaskGetState(TaskHandle_t task);
TickType_t xTaskGetTickCount(void);
#endif
