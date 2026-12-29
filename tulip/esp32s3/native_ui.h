/* SPDX-License-Identifier: MIT */
#ifndef MODULA_ESP32_NATIVE_UI_H
#define MODULA_ESP32_NATIVE_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

typedef enum {
    NATIVE_UI_STARTING,
    NATIVE_UI_READY,
    NATIVE_UI_STOPPING,
    NATIVE_UI_STOPPED,
    NATIVE_UI_FAILED,
} native_ui_state;

typedef struct {
    native_ui_state state;
    esp_err_t error, scanout_error;
    esp_err_t touch_result;
    bool display_released;
    bool touch_released;
    uint32_t moves_merged, touch_overflows, touch_resets;
} native_ui_status;

/* The startup owner allocates buffers, starts display and then touch, and
 * reports their actual readiness. On failure, quiesced indicates whether
 * buffers and both consumers have been safely released. */
esp_err_t native_ui_startup(bool *quiesced);

/* Startup owner only, after a successful native_ui_startup(), when a later
 * startup stage fails. False retains the buffers for unconfirmed consumers. */
bool native_ui_shutdown(void);

/* All functions use non-audio task context. Once per boot, before creating
 * the existing display task. The startup caller owns the shared display
 * buffers and initializes them first. */
esp_err_t native_ui_prepare(void);
/* The startup owner calls this only if display task creation failed and
 * no task can enter native_ui_run. Publishes a terminal failure. */
esp_err_t native_ui_start_failed(esp_err_t error);
/* First runtime failure, sticky until reboot. Release flags are separate. */
esp_err_t native_ui_fault(void);
/* Display task only. The main task remains alive for startup, terminal
 * fault and release notifications. Counts are hints, status is authoritative. */
esp_err_t native_ui_run(TaskHandle_t startup_task);
native_ui_status native_ui_get_status(void);
/* Task context only. Stop is asynchronous; wait for a terminal status and
 * display_released before freeing buffers. Also quiesce other consumers
 * (USB, etc.) before calling display_teardown(). */
esp_err_t native_ui_request_stop(void);
/* Called by the existing GT911 polling task. No LVGL calls on that task.
 * Preserve edges, merge motion under pressure and cancel ambiguous gestures. */
#define NATIVE_TOUCH_TIMEOUT_MS 150u
void native_ui_cancel_touch(void);
/* Display owner only. Gate ordinary contacts at the producer during recall. */
void native_ui_set_loading(bool loading);
bool native_ui_hold_inside(int x1, int y1, int x2, int y2);
esp_err_t native_ui_publish_touch(int16_t x, int16_t y, bool pressed);
void native_ui_report_touch(esp_err_t result);
/* GT911 calls this after releasing its resources and making its final
 * startup notification, before deleting itself. No further publication. */
void native_ui_touch_released(void);

/* Platform implementation in esp32s3_display.c. Only native_ui_run calls
 * these, on the task/core that owns the panel. */
esp_err_t native_display_start(void);
esp_err_t native_display_stop(void);

#endif
