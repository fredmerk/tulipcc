/* SPDX-License-Identifier: MIT */
#include "native_ui.h"
#include "native_platform.h"
#include "display.h"
#include "gt911_touchscreen.h"
#include "tasks.h"

enum {
    NATIVE_DISPLAY_TASK_STACK_BYTES = 8 * 1024,
    DISPLAY_START_TIMEOUT_MS = 10000,
    TOUCH_START_TIMEOUT_MS = 15000,
    UI_STOP_TIMEOUT_MS = 15000,
    UI_STOP_CHECK_MS = 10,
};

static esp_err_t wait_for_ready(bool touch) {
    TickType_t timeout = pdMS_TO_TICKS(touch ? TOUCH_START_TIMEOUT_MS : DISPLAY_START_TIMEOUT_MS);
    TickType_t start = xTaskGetTickCount();
    for (;;) {
        TickType_t elapsed = xTaskGetTickCount() - start;
        if (elapsed >= timeout || !ulTaskNotifyTake(pdTRUE, timeout - elapsed)) {
            return ESP_ERR_TIMEOUT;
        }

        native_ui_status state = native_ui_get_status();
        if (state.state == NATIVE_UI_READY) {
            if (!touch) return ESP_OK;
            if (state.touch_result != ESP_ERR_NOT_FINISHED) return state.touch_result;
        } else if (state.state != NATIVE_UI_STARTING || touch) {
            return state.error != ESP_OK ? state.error : ESP_ERR_INVALID_STATE;
        }
    }
}

static bool stop_ui(bool touch_started) {
    // Closing publication also wakes the display owner. GT911 observes the
    // closed UI and releases its own I2C resources before publishing release.
    native_ui_request_stop();
    TickType_t start = xTaskGetTickCount();
    TickType_t timeout = pdMS_TO_TICKS(UI_STOP_TIMEOUT_MS);
    for (;;) {
        native_ui_status state = native_ui_get_status();
        if (state.state == NATIVE_UI_STOPPED || state.state == NATIVE_UI_FAILED) {
            display_handle = NULL;
            if (!touch_started || state.touch_released) {
                if (!state.display_released) return false;
                display_teardown();
                return true;
            }
        }
        TickType_t elapsed = xTaskGetTickCount() - start;
        if (elapsed >= timeout) return false;
        TickType_t delay = pdMS_TO_TICKS(UI_STOP_CHECK_MS);
        vTaskDelay(delay < timeout - elapsed ? delay : timeout - elapsed);
    }
}

bool native_ui_shutdown(void) {
    return stop_ui(true);
}

esp_err_t native_ui_startup(bool *quiesced) {
    *quiesced = true;
    if (!display_init()) {
        return modula_platform_report_startup(MODULA_STARTUP_DISPLAY, ESP_ERR_NO_MEM);
    }

    esp_err_t result = native_ui_prepare();
    TaskHandle_t startup_task = xTaskGetCurrentTaskHandle();
    if (result == ESP_OK && xTaskCreatePinnedToCore(run_esp32s3_display, DISPLAY_TASK_NAME,
            NATIVE_DISPLAY_TASK_STACK_BYTES, startup_task, DISPLAY_TASK_PRIORITY,
            &display_handle, DISPLAY_TASK_COREID) != pdPASS) {
        result = ESP_ERR_NO_MEM;
        native_ui_start_failed(result);
    }
    if (result != ESP_OK) {
        // No display task could access the buffers.
        display_handle = NULL;
        display_teardown();
        return modula_platform_report_startup(MODULA_STARTUP_DISPLAY, result);
    }

    *quiesced = false;
    result = modula_platform_report_startup(MODULA_STARTUP_DISPLAY, wait_for_ready(false));
    bool touch_started = false;
    if (result == ESP_OK) {
        touch_started = xTaskCreatePinnedToCore(run_gt911, TOUCHSCREEN_TASK_NAME,
            TOUCHSCREEN_TASK_STACK_SIZE, startup_task, TOUCHSCREEN_TASK_PRIORITY,
            NULL, TOUCHSCREEN_TASK_COREID) == pdPASS;
        result = modula_platform_report_startup(MODULA_STARTUP_TOUCH,
            touch_started ? wait_for_ready(true) : ESP_ERR_NO_MEM);
    }

    if (result != ESP_OK) {
        *quiesced = stop_ui(touch_started);
    }
    return result;
}
