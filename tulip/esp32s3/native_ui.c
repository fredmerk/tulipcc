/* SPDX-License-Identifier: MIT */
#include "native_ui.h"
#ifdef MODULA_MAINTENANCE
#include "native_maintenance.h"
#endif
#ifdef MODULA_PLAYABLE
#include "native_play.h"
#include "modula_ui/header.h"
#endif
#include "display.h"
#include "polyfills.h"
#include "freertos/semphr.h"
#ifdef MODULA_NATIVE_VALIDATION
#include "esp_timer.h"
#include "native_validation.h"
#endif

enum { TOUCH_CAPACITY = 32 };
typedef struct {
    int16_t x, y;
    bool pressed;
} touch_sample;

static StaticSemaphore_t mutex_storage;
static SemaphoreHandle_t mutex;
static TaskHandle_t owner, supervisor;
static esp_err_t fault;

esp_err_t native_ui_fault(void) {
    return __atomic_load_n(&fault, __ATOMIC_ACQUIRE);
}

// UI mutex held. Publish before any synchronous LVGL/panel cleanup.
static void report_fault(esp_err_t error) {
    if (error != ESP_OK && native_ui_fault() == ESP_OK) {
        __atomic_store_n(&fault, error, __ATOMIC_RELEASE);
        xTaskNotifyGive(supervisor);
    }
}
static native_ui_status status;
static touch_sample samples[TOUCH_CAPACITY];
static unsigned head, count;
static touch_sample published, consumed;
static unsigned read_budget;
static bool reset_input, wait_release;
static int16_t origin_x, origin_y;
static uint32_t last_contact;

esp_err_t native_ui_prepare(void) {
    if (mutex) return ESP_ERR_INVALID_STATE;
    status = (native_ui_status) {
        .state = NATIVE_UI_STARTING,
        .touch_result = ESP_ERR_NOT_FINISHED,
    };
    mutex = xSemaphoreCreateMutexStatic(&mutex_storage);
    return mutex ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t native_ui_start_failed(esp_err_t error) {
    if (!mutex || error == ESP_OK) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex, portMAX_DELAY);
    esp_err_t result = ESP_ERR_INVALID_STATE;
    if (!owner && (status.state == NATIVE_UI_STARTING || status.state == NATIVE_UI_STOPPING)) {
        status.error = error;
        status.state = NATIVE_UI_FAILED;
        status.display_released = true;
        result = ESP_OK;
    }
    xSemaphoreGive(mutex);
    return result;
}

native_ui_status native_ui_get_status(void) {
    if (!mutex) return (native_ui_status) {
        .state = NATIVE_UI_FAILED, .error = ESP_ERR_INVALID_STATE,
        .touch_result = ESP_ERR_NOT_FINISHED,
    };
    xSemaphoreTake(mutex, portMAX_DELAY);
    native_ui_status result = status;
    xSemaphoreGive(mutex);
    return result;
}

esp_err_t native_ui_request_stop(void) {
    if (!mutex) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex, portMAX_DELAY);
    esp_err_t result = ESP_OK;
    if (status.state == NATIVE_UI_STARTING || status.state == NATIVE_UI_READY) {
        status.state = NATIVE_UI_STOPPING;
        if (owner) xTaskNotifyGive(owner);
    } else if (status.state != NATIVE_UI_STOPPING) {
        result = ESP_ERR_INVALID_STATE;
    }
    xSemaphoreGive(mutex);
    return result;
}

void native_ui_report_touch(esp_err_t result) {
    if (!mutex) return;
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (status.state == NATIVE_UI_READY && status.touch_result == ESP_ERR_NOT_FINISHED) {
        status.touch_result = result;
    }
    xSemaphoreGive(mutex);
}

void native_ui_touch_released(void) {
    if (!mutex) return;
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (!status.touch_released && native_ui_fault() != ESP_OK) xTaskNotifyGive(supervisor);
    status.touch_released = true;
    xSemaphoreGive(mutex);
}

// Never turn a lost transition into a click. Only the LVGL task resets
// the pointer, before it reports released or admits the next gesture.
static void cancel_gesture(bool still_down) {
    count = 0;
    reset_input = true;
    wait_release = still_down;
    published.pressed = false;
    xTaskNotifyGive(owner);
}

void native_ui_cancel_touch(void) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (status.state == NATIVE_UI_READY) cancel_gesture(true);
    xSemaphoreGive(mutex);
}

bool native_ui_hold_inside(int x1, int y1, int x2, int y2) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    bool valid = status.state == NATIVE_UI_READY && !reset_input && !count &&
        published.pressed && (uint32_t)(get_ticks_ms() - last_contact) <= NATIVE_TOUCH_TIMEOUT_MS &&
        origin_x >= x1 && origin_x <= x2 && origin_y >= y1 && origin_y <= y2 &&
        published.x >= x1 && published.x <= x2 && published.y >= y1 && published.y <= y2;
    xSemaphoreGive(mutex);
    return valid;
}

#ifdef MODULA_PLAYABLE
static bool loading;

static bool panic_at(int x, int y) {
    return x >= PANIC_X && x < PANIC_X + PANIC_WIDTH &&
           y >= PANIC_Y && y < PANIC_Y + PANIC_HEIGHT;
}

void native_ui_set_loading(bool busy) {
    bool panic = false;
    xSemaphoreTake(mutex, portMAX_DELAY);
    loading = busy;
    if (busy && (count || published.pressed)) {
        // The selecting release was just consumed. Preserve a queued
        // PANIC press, never a drag into PANIC, when cancelling the tail.
        bool down = consumed.pressed;
        for (unsigned i = 0; i < count; ++i) {
            touch_sample sample = samples[(head + i) % TOUCH_CAPACITY];
            if (!down && sample.pressed && panic_at(sample.x, sample.y)) panic = true;
            down = sample.pressed;
        }
        cancel_gesture(wait_release || published.pressed);
    }
    xSemaphoreGive(mutex);
    if (panic) play_panic();
}
#endif

esp_err_t native_ui_publish_touch(int16_t x, int16_t y, bool pressed) {
    if (!mutex) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex, portMAX_DELAY);
    esp_err_t result = ESP_OK;
    if (status.state != NATIVE_UI_READY) {
        result = ESP_ERR_INVALID_STATE;
    } else if (wait_release) {
        wait_release = pressed;
#ifdef MODULA_PLAYABLE
    } else if (loading) {
        // Only a fresh press can trigger PANIC. A held contact stays
        // excluded across reopening until the physical release arrives.
        wait_release = pressed;
        xSemaphoreGive(mutex);
        if (pressed && panic_at(x, y)) play_panic();
        return ESP_OK;
#endif
    } else {
        if (pressed) last_contact = get_ticks_ms();
        bool move = pressed && published.pressed;
        if (pressed && !published.pressed) {
            origin_x = x;
            origin_y = y;
        }
        if (pressed != published.pressed || (move && (x != published.x || y != published.y))) {
            // Keep the initial press position and every release.
            if (move && count >= TOUCH_CAPACITY / 2 &&
                samples[(head + count - 2) % TOUCH_CAPACITY].pressed) {
                --count;
                ++status.moves_merged;
            }
            if (count == TOUCH_CAPACITY) {
                ++status.touch_overflows;
                cancel_gesture(pressed);
            } else {
                published = (touch_sample){x, y, pressed};
                samples[(head + count++) % TOUCH_CAPACITY] = published;
                xTaskNotifyGive(owner);
            }
        }
    }
    xSemaphoreGive(mutex);
    return result;
}

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data) {
    xSemaphoreTake(mutex, portMAX_DELAY);
    bool reset = reset_input;
    if (reset) {
        reset_input = false;
        ++status.touch_resets;
        consumed.pressed = false;
    } else if (count && read_budget) {
        consumed = samples[head];
        head = (head + 1) % TOUCH_CAPACITY;
        count--;
        read_budget--;
    }
    data->point.x = consumed.x;
    data->point.y = consumed.y;
    data->state = consumed.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->continue_reading = count && read_budget;
    xSemaphoreGive(mutex);
    if (reset) lv_indev_reset(indev, NULL);
}

static TickType_t wait_ticks(uint32_t delay_ms) {
    if (delay_ms == LV_NO_TIMER_READY) return portMAX_DELAY;
    uint64_t ticks = ((uint64_t)delay_ms * configTICK_RATE_HZ + 999) / 1000;
    if (!ticks) return 1;
    return ticks >= portMAX_DELAY ? portMAX_DELAY - 1 : (TickType_t)ticks;
}

esp_err_t native_ui_run(TaskHandle_t startup_task) {
    if (!mutex || !startup_task) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(mutex, portMAX_DELAY);
    if (owner || (status.state != NATIVE_UI_STARTING && status.state != NATIVE_UI_STOPPING)) {
        xSemaphoreGive(mutex);
        return ESP_ERR_INVALID_STATE;
    }
    supervisor = startup_task;
    owner = xTaskGetCurrentTaskHandle();
    bool start = status.state == NATIVE_UI_STARTING;
    xSemaphoreGive(mutex);

    esp_err_t result = ESP_OK;
    bool lvgl_started = false;
    lv_indev_t *input = NULL;
    bool startup_notified = false;
    if (start) {
        // The panel uses the already-allocated display surfaces. Failures
        // here are recoverable, before any LVGL object construction.
        result = native_display_start();
        if (result == ESP_OK) {
            lv_init();
            lvgl_started = true;
            lv_tick_set_cb(get_ticks_ms);
            lv_display_t *display = display_create_lvgl();
            if (display) input = lv_indev_create();
            if (!input) {
                result = ESP_ERR_NO_MEM;
            } else {
                lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
                lv_indev_set_display(input, display);
                lv_indev_set_read_cb(input, read_touch);
#ifdef MODULA_PLAYABLE
#ifdef MODULA_MAINTENANCE
                if (maintenance_message()) {
                    lv_obj_t *label = lv_label_create(lv_screen_active());
                    if (!label) {
                        result = ESP_ERR_NO_MEM;
                    } else {
                        lv_obj_set_style_text_font(label, &lv_font_montserrat_24, 0);
                        lv_label_set_text_static(label, maintenance_message());
                        lv_obj_center(label);
                    }
                } else
#endif
                if (!play_create_ui()) result = ESP_ERR_NO_MEM;
#endif
#ifdef MODULA_NATIVE_VALIDATION
                native_validation_create_ui(display);
#endif
                // Read timer mode retains held/long-press processing even
                // if the GT911 samples have stopped changing.
            }
        }
    }

    if (result == ESP_OK && input) {
#ifdef MODULA_NATIVE_VALIDATION
        native_validation_display_initialized();
#endif
        // Complete the initial handler pass before publishing UI readiness.
        for (;;) {
            xSemaphoreTake(mutex, portMAX_DELAY);
            bool stopping = status.state == NATIVE_UI_STOPPING;
            bool pending = reset_input || count != 0;
            xSemaphoreGive(mutex);
            if (stopping) break;
            read_budget = TOUCH_CAPACITY;
            if (pending) lv_timer_ready(lv_indev_get_read_timer(input));
#ifdef MODULA_NATIVE_VALIDATION
            unsigned handler_start_us = (unsigned)esp_timer_get_time();
#endif
            uint32_t delay = lv_timer_handler();
#ifdef MODULA_NATIVE_VALIDATION
            native_validation_display_handler_done(handler_start_us);
#endif
#ifdef MODULA_DIRECT_PSRAM
            result = display_scanout_failed();
            if (result != ESP_OK) {
                xSemaphoreTake(mutex, portMAX_DELAY);
                status.scanout_error = result;
                xSemaphoreGive(mutex);
                break;
            }
#endif

            xSemaphoreTake(mutex, portMAX_DELAY);
            if (status.state == NATIVE_UI_STARTING) {
                status.state = NATIVE_UI_READY;
                xTaskNotifyGive(startup_task);
                startup_notified = true;
            }
            stopping = status.state == NATIVE_UI_STOPPING;
            xSemaphoreGive(mutex);
            if (stopping) break;
            // A notification published during the handler or before this
            // wait remains pending. No polling fallback or VSYNC wakeup.
            ulTaskNotifyTake(pdTRUE, wait_ticks(delay));
        }
    }

    xSemaphoreTake(mutex, portMAX_DELAY);
    status.state = NATIVE_UI_STOPPING;
    if (status.error != ESP_OK) result = status.error;
    status.error = result;
    if (startup_notified) report_fault(result);
    count = 0;
    xSemaphoreGive(mutex);
    if (lvgl_started) lv_deinit();
    esp_err_t panel_result = native_display_stop();
    if (result == ESP_OK) result = panel_result;

    xSemaphoreTake(mutex, portMAX_DELAY);
    owner = NULL;
    status.error = result;
    status.display_released = panel_result == ESP_OK;
    status.state = result == ESP_OK ? NATIVE_UI_STOPPED : NATIVE_UI_FAILED;
    if (startup_notified) report_fault(result);
    if (!startup_notified || result != ESP_OK) xTaskNotifyGive(startup_task);
    xSemaphoreGive(mutex);
    return result;
}
