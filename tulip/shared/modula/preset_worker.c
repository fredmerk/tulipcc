/* SPDX-License-Identifier: MIT */
#include "preset_worker.h"

/* One writer, one reader. The platform event/notification publishes current,
 * and the completion event/semaphore hands back the result and snapshot. */
static void (*current)(void);
static bool stopping;
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static SemaphoreHandle_t done;
static StaticSemaphore_t done_storage;
static TaskHandle_t worker, owner;

static void run(void *unused) {
    (void)unused;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!current) {
            xSemaphoreGive(done);
            vTaskDelete(NULL);
            return;
        }
        current();
        xSemaphoreGive(done);
        xTaskNotify(owner, 0, eNoAction);
    }
}

bool preset_worker_start(void *owner_event) {
    if (worker || !owner_event) return false;
    stopping = false;
    owner = owner_event;
    done = xSemaphoreCreateBinaryStatic(&done_storage);
#ifdef MODULA_PLAYABLE
    enum { stack_bytes = 8192 }; // Validate the old preference while encoding its replacement.
#else
    enum { stack_bytes = 4096 };
#endif
    return done && xTaskCreatePinnedToCore(run, "preset", stack_bytes, NULL, 1, &worker, 0) == pdPASS;
}

bool preset_worker_send(void (*job)(void)) {
    current = job;
    return xTaskNotifyGive(worker) == pdPASS;
}

bool preset_worker_take(unsigned timeout_ms) {
    return xSemaphoreTake(done, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

bool preset_worker_stop(unsigned timeout_ms) {
    if (!stopping) stopping = preset_worker_send(NULL);
    if (!stopping || !preset_worker_take(timeout_ms)) return false;
    worker = NULL;
    return true;
}
#else
#include <windows.h>

static HANDLE worker, ready, done, owner;

static DWORD WINAPI run(void *unused) {
    (void)unused;
    while (WaitForSingleObject(ready, INFINITE) == WAIT_OBJECT_0 && current) {
        current();
        SetEvent(done);
        SetEvent(owner);
    }
    return 0;
}

static void release_handles(void) {
    if (worker) CloseHandle(worker);
    if (ready) CloseHandle(ready);
    if (done) CloseHandle(done);
    if (owner) CloseHandle(owner);
    worker = ready = done = owner = NULL;
}

bool preset_worker_start(void *owner_event) {
    if (worker || !owner_event) return false;
    stopping = false;
    ready = CreateEvent(NULL, FALSE, FALSE, NULL);
    done = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (ready && done && DuplicateHandle(GetCurrentProcess(), owner_event,
            GetCurrentProcess(), &owner, EVENT_MODIFY_STATE, FALSE, 0))
        worker = CreateThread(NULL, 65536, run, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!worker) release_handles();
    return worker != NULL;
}

bool preset_worker_send(void (*job)(void)) {
    current = job;
    return SetEvent(ready) != 0;
}

bool preset_worker_take(unsigned timeout_ms) {
    return WaitForSingleObject(done, timeout_ms) == WAIT_OBJECT_0;
}

bool preset_worker_stop(unsigned timeout_ms) {
    if (!stopping) stopping = preset_worker_send(NULL);
    if (!stopping || WaitForSingleObject(worker, timeout_ms) != WAIT_OBJECT_0)
        return false;
    release_handles();
    return true;
}
#endif
