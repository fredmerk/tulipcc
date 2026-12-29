/* SPDX-License-Identifier: MIT */
// Drive the actual R11 queue and LVGL reader from the Playable host bench.
// Only the display task, hardware and existing fault injection are mocked.
#include <assert.h>
#define MODULA_PLAYABLE
#define configTICK_RATE_HZ 1000
#define ESP_ERR_NOT_FINISHED 0x10c
#define xSemaphoreCreateMutexStatic(s) ((s)->pending = TRUE, (s))
#define xTaskNotifyGive(task) ((void)(task))
#define ulTaskNotifyTake(clear, ticks) ((void)(ticks))
#define native_ui_fault touch_task_fault
#define native_ui_hold_inside touch_task_hold_inside
#include "native_ui.c"

esp_err_t native_display_start(void) { return ESP_FAIL; }
esp_err_t native_display_stop(void) { return ESP_OK; }

void start_touch(lv_indev_t *input) {
    assert(native_ui_prepare() == ESP_OK);
    status.state = NATIVE_UI_READY;
    lv_indev_set_read_cb(input, read_touch);
}

// The deterministic bench has no concurrent writer. Check before LVGL
// can consume anything, including contacts injected at the ACK barrier.
void assert_touch_empty(void) {
    assert(count == 0 && !published.pressed);
}

void pump_touch(lv_indev_t *input) {
    read_budget = TOUCH_CAPACITY;
    lv_indev_read(input);
}
