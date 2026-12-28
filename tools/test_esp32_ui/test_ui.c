/* SPDX-License-Identifier: MIT */
#include "native_ui.h"
#include "display.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Actual host threads and condition variables model notification counting
 * and blocking. Only the hardware and LVGL API calls are replaced. */
struct mock_task {
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE cv;
    unsigned pending;
    bool alive;
};
static struct mock_task startup, ui;
static _Thread_local TaskHandle_t current;
static HANDLE wait_entered, wait_gate, cleanup_entered, cleanup_gate;
static volatile LONG waits, handlers, observed_count, timeouts;
static TickType_t first_wait, last_wait;
static uint32_t first_delay = LV_NO_TIMER_READY;
static bool panel_started, lvgl_started, panel_stopped;
static esp_err_t panel_error, stop_error, run_result;
static bool display_error, input_error;
static lv_display_t display;
static lv_indev_t input;
static lv_timer_t read_timer;
static void (*reader)(lv_indev_t *, lv_indev_data_t *);
static bool input_due;
static lv_indev_data_t observed[128];
static lv_indev_data_t last = {.state = LV_INDEV_STATE_RELEASED};

static void init_task(TaskHandle_t task) {
    InitializeCriticalSection(&task->lock);
    InitializeConditionVariable(&task->cv);
    task->alive = true;
}
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return current; }
void xTaskNotifyGive(TaskHandle_t task) {
    EnterCriticalSection(&task->lock);
    assert(task->alive);
    task->pending++;
    WakeConditionVariable(&task->cv);
    LeaveCriticalSection(&task->lock);
}
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks) {
    assert(current && clear);
    if (current == &ui) {
        last_wait = ticks;
        if (InterlockedIncrement(&waits) == 1) first_wait = ticks;
        SetEvent(wait_entered);
        assert(WaitForSingleObject(wait_gate, 2000) == WAIT_OBJECT_0);
    }
    EnterCriticalSection(&current->lock);
    if (!current->pending && ticks) {
        BOOL ok = SleepConditionVariableCS(&current->cv, &current->lock,
                                          ticks == portMAX_DELAY ? INFINITE : ticks);
        assert(ok || GetLastError() == ERROR_TIMEOUT);
        if (!ok && current == &ui) InterlockedIncrement(&timeouts);
    }
    unsigned count = current->pending;
    current->pending = 0;
    LeaveCriticalSection(&current->lock);
    return count;
}
static void check_owner(void) { assert(current == &ui); }
#ifdef MODULA_DIRECT_PSRAM
static bool scanout_error;
int display_scanout_failed(void) { check_owner(); return scanout_error ? ESP_FAIL : ESP_OK; }
#endif
esp_err_t native_display_start(void) {
    check_owner();
    panel_started = true;
    return panel_error;
}
esp_err_t native_display_stop(void) {
    check_owner();
    assert(!lvgl_started);
    panel_stopped = true;
    return stop_error;
}
void lv_init(void) { check_owner(); assert(panel_started); lvgl_started = true; }
void lv_deinit(void) {
    check_owner();
    assert(lvgl_started && !panel_stopped);
    SetEvent(cleanup_entered);
    assert(WaitForSingleObject(cleanup_gate, 2000) == WAIT_OBJECT_0);
    lvgl_started = false;
}
static uint32_t time_offset;
uint32_t get_ticks_ms(void) { return (uint32_t)GetTickCount64() + time_offset; }
void lv_tick_set_cb(uint32_t (*cb)(void)) { check_owner(); assert(cb == get_ticks_ms); }
lv_display_t *display_create_lvgl(void) { check_owner(); return display_error ? NULL : &display; }
lv_indev_t *lv_indev_create(void) { check_owner(); return input_error ? NULL : &input; }
static volatile LONG resets;
void lv_indev_reset(lv_indev_t *p, void *obj) {
    check_owner();
    assert(p == &input && !obj);
    InterlockedIncrement(&resets);
}
void lv_indev_set_type(lv_indev_t *p, int type) { check_owner(); assert(p == &input && type == LV_INDEV_TYPE_POINTER); }
void lv_indev_set_display(lv_indev_t *p, lv_display_t *d) { check_owner(); assert(p == &input && d == &display); }
void lv_indev_set_read_cb(lv_indev_t *p, void (*cb)(lv_indev_t *, lv_indev_data_t *)) {
    check_owner(); assert(p == &input); reader = cb;
}
lv_timer_t *lv_indev_get_read_timer(lv_indev_t *p) { check_owner(); assert(p == &input); return &read_timer; }
void lv_timer_ready(lv_timer_t *timer) { check_owner(); assert(timer == &read_timer); input_due = true; }
uint32_t lv_timer_handler(void) {
    check_owner();
    assert(lvgl_started && reader);
    LONG pass = InterlockedIncrement(&handlers);
    if (input_due) {
        do {
            lv_indev_data_t data = {0};
            reader(&input, &data);
            if (data.state != last.state || data.point.x != last.point.x || data.point.y != last.point.y) {
                LONG index = observed_count;
                assert(index < 128);
                observed[index] = data;
                InterlockedIncrement(&observed_count);
                last = data;
            }
            if (!data.continue_reading) break;
        } while (true);
        input_due = false;
    }
    return pass == 1 ? first_delay : LV_NO_TIMER_READY;
}

static DWORD WINAPI ui_thread(void *unused) {
    (void)unused;
    current = &ui;
    run_result = native_ui_run(&startup);
    EnterCriticalSection(&ui.lock);
    ui.alive = false;
    LeaveCriticalSection(&ui.lock);
    return 0;
}
static void await_count(volatile LONG *value, LONG target) {
    for (unsigned i = 0; i < 2000 && InterlockedCompareExchange(value, 0, 0) < target; ++i) Sleep(1);
    assert(InterlockedCompareExchange(value, 0, 0) >= target);
}
static void publish(int x, bool pressed) {
    assert(native_ui_publish_touch(x, 10, pressed) == ESP_OK);
}
static DWORD WINAPI concurrent_writer(void *arg) {
    int base = (int)(intptr_t)arg;
    for (int i = 0; i < 8; ++i) publish(base + i, true);
    return 0;
}
static HANDLE race_started;
static DWORD WINAPI racing_writer(void *arg) {
    (void)arg;
    publish(300, true);
    SetEvent(race_started);
    esp_err_t result;
    do {
        result = native_ui_publish_touch(300, 10, true);
        SwitchToThread();
    } while (result == ESP_OK);
    assert(result == ESP_ERR_INVALID_STATE);
    return 0;
}
static void join(HANDLE thread) {
    assert(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0);
    CloseHandle(thread);
}
static void ready(void) {
    assert(ulTaskNotifyTake(pdTRUE, 2000) == 1);
    assert(native_ui_get_status().state == NATIVE_UI_READY);
}
static void finish(HANDLE thread, esp_err_t expected, bool released) {
    join(thread);
    native_ui_status status = native_ui_get_status();
    assert(status.state == (expected == ESP_OK ? NATIVE_UI_STOPPED : NATIVE_UI_FAILED));
    assert(status.error == expected && status.display_released == released && run_result == expected);
    assert(panel_stopped);
    assert(native_ui_publish_touch(1, 1, true) == ESP_ERR_INVALID_STATE);
    assert(native_ui_request_stop() == ESP_ERR_INVALID_STATE);
    assert(native_ui_run(&startup) == ESP_ERR_INVALID_STATE);
}

static bool supported_scenario(const char *name) {
    const char *const scenarios[] = {
        "deadline", "zero-deadline", "ordering", "concurrent", "race-stop",
        "overflow", "panel-error", "display-error", "input-error", "stop-error",
        "early-stop", "task-create-error", "touch-error",
#ifdef MODULA_DIRECT_PSRAM
        "writeback-error", "writeback-stop-error", "runtime-panel",
#endif
    };
    for (size_t i = 0; i < sizeof(scenarios) / sizeof(scenarios[0]); ++i) {
        if (strcmp(name, scenarios[i]) == 0) return true;
    }
    return false;
}

int main(int argc, char **argv) {
    if (argc != 2 || !supported_scenario(argv[1])) {
        fputs("Expected one supported ESP32 UI scenario for this build\n", stderr);
        return 2;
    }
    const char *test = argv[1];
    init_task(&startup);
    init_task(&ui);
    current = &startup;
    wait_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    wait_gate = CreateEvent(NULL, TRUE, TRUE, NULL);
    cleanup_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    cleanup_gate = CreateEvent(NULL, TRUE, TRUE, NULL);
    assert(native_ui_request_stop() == ESP_ERR_INVALID_STATE);
    assert(native_ui_prepare() == ESP_OK);
    assert(native_ui_prepare() == ESP_ERR_INVALID_STATE);
    assert(native_ui_publish_touch(1, 1, true) == ESP_ERR_INVALID_STATE);

    if (!strcmp(test, "task-create-error")) {
        assert(native_ui_start_failed(ESP_ERR_NO_MEM) == ESP_OK);
        native_ui_status status = native_ui_get_status();
        assert(status.state == NATIVE_UI_FAILED && status.error == ESP_ERR_NO_MEM && status.display_released);
        assert(native_ui_run(&startup) == ESP_ERR_INVALID_STATE);
        assert(!panel_started && !panel_stopped);
        puts(test);
        return 0;
    }

    if (!strcmp(test, "deadline")) first_delay = 25;
    if (!strcmp(test, "zero-deadline")) first_delay = 0;
    if (!strcmp(test, "panel-error")) panel_error = ESP_FAIL;
    if (!strcmp(test, "display-error")) display_error = true;
    if (!strcmp(test, "input-error")) input_error = true;
    if (!strcmp(test, "stop-error")) stop_error = ESP_FAIL;
#ifdef MODULA_DIRECT_PSRAM
    if (!strcmp(test, "writeback-error") || !strcmp(test, "writeback-stop-error")) {
        scanout_error = true;
        if (!strcmp(test, "writeback-stop-error")) stop_error = ESP_FAIL;
    }
#endif
    if (!strcmp(test, "early-stop")) assert(native_ui_request_stop() == ESP_OK);
    bool gate = !strcmp(test, "ordering") || !strcmp(test, "concurrent") || !strcmp(test, "overflow");
    if (gate) ResetEvent(wait_gate);
    HANDLE thread = CreateThread(NULL, 0, ui_thread, NULL, 0, NULL);
    assert(thread);

#ifdef MODULA_DIRECT_PSRAM
    if (scanout_error) {
        assert(ulTaskNotifyTake(pdTRUE, 2000) == 1);
        finish(thread, ESP_FAIL, stop_error == ESP_OK);
        assert(native_ui_get_status().scanout_error == ESP_FAIL);
        puts(test);
        return 0;
    }
#endif
    if (panel_error || display_error || input_error || !strcmp(test, "early-stop")) {
        assert(ulTaskNotifyTake(pdTRUE, 2000) == 1);
        finish(thread, panel_error ? ESP_FAIL : (display_error || input_error ? ESP_ERR_NO_MEM : ESP_OK), true);
    } else {
        ready();
        assert(native_ui_get_status().touch_result == ESP_ERR_NOT_FINISHED);
        esp_err_t touch_result = !strcmp(test, "touch-error") ? ESP_FAIL : ESP_OK;
        native_ui_report_touch(touch_result);
        native_ui_report_touch(touch_result == ESP_OK ? ESP_FAIL : ESP_OK);
        assert(native_ui_get_status().touch_result == touch_result);
        assert(!native_ui_get_status().touch_released);
        assert(native_ui_start_failed(ESP_ERR_NO_MEM) == ESP_ERR_INVALID_STATE);
        assert(native_ui_run(&startup) == ESP_ERR_INVALID_STATE);
        await_count(&waits, 1);
#ifdef MODULA_DIRECT_PSRAM
        if (!strcmp(test, "runtime-panel")) {
            ResetEvent(cleanup_gate);
            stop_error = ESP_ERR_NO_MEM;
            scanout_error = true;
            publish(50, true);
            assert(ulTaskNotifyTake(pdTRUE, 2000) == 1);
            assert(native_ui_fault() == ESP_FAIL);
            assert(WaitForSingleObject(cleanup_entered, 2000) == WAIT_OBJECT_0);
            assert(!native_ui_get_status().display_released);
            assert(native_ui_publish_touch(9, 8, true) == ESP_ERR_INVALID_STATE);
            native_ui_report_touch(ESP_OK);
            SetEvent(cleanup_gate);
            finish(thread, ESP_FAIL, false);
            assert(native_ui_fault() == ESP_FAIL && startup.pending == 1);
            native_ui_touch_released();
            native_ui_touch_released();
            assert(startup.pending == 2 && native_ui_get_status().touch_released);
            puts("Runtime panel first cause, delayed cleanup and retention passed");
            return 0;
        }
#endif
        if (first_delay != LV_NO_TIMER_READY) {
            await_count(&waits, 2);
            assert(first_wait == (first_delay ? first_delay : 1));
            assert(timeouts == 1);
            assert(last_wait == portMAX_DELAY);
            LONG before = handlers;
            Sleep(60);
            assert(handlers == before);
            publish(50, true);
            await_count(&observed_count, 1);
            assert(observed[0].point.x == 50);
        } else if (!strcmp(test, "ordering")) {
            publish(10, true); publish(10, true);
            publish(11, true); publish(11, false);
            publish(20, true); publish(20, false);
            SetEvent(wait_gate);
            await_count(&observed_count, 5);
            int expected[] = {10, 11, 11, 20, 20};
            int states[] = {LV_INDEV_STATE_PRESSED, LV_INDEV_STATE_PRESSED, LV_INDEV_STATE_RELEASED,
                            LV_INDEV_STATE_PRESSED, LV_INDEV_STATE_RELEASED};
            for (int i = 0; i < 5; ++i) {
                assert(observed[i].point.x == expected[i] && observed[i].state == states[i]);
            }
            assert(observed_count == 5);
        } else if (!strcmp(test, "concurrent")) {
            HANDLE a = CreateThread(NULL, 0, concurrent_writer, (void *)(intptr_t)100, 0, NULL);
            HANDLE b = CreateThread(NULL, 0, concurrent_writer, (void *)(intptr_t)200, 0, NULL);
            join(a); join(b);
            publish(999, false);
            SetEvent(wait_gate);
            await_count(&observed_count, 17);
            int a_count = 0, b_count = 0;
            for (int i = 0; i < 16; ++i) {
                int x = observed[i].point.x;
                if (x < 200) assert(x == 100 + a_count++);
                else assert(x == 200 + b_count++);
            }
            assert(a_count == 8 && b_count == 8 && observed[16].state == LV_INDEV_STATE_RELEASED);
        } else if (!strcmp(test, "overflow")) {
            for (int i = 0; i < 96; ++i) publish(i, true);
            assert(native_ui_get_status().moves_merged == 80);
            publish(95, false);
            for (int i = 0; i < 8; ++i) { publish(20, true); publish(20, false); }
            assert(native_ui_get_status().touch_overflows == 1);
            assert(native_ui_get_status().state == NATIVE_UI_READY);
            SetEvent(wait_gate);
            await_count(&resets, 1);
            assert(!observed_count && native_ui_fault() == ESP_OK);
            publish(40, true);
            await_count(&observed_count, 1);
            assert(native_ui_hold_inside(35, 5, 45, 15));
            time_offset += 151;
            assert(!native_ui_hold_inside(35, 5, 45, 15));
            publish(80, true);
            await_count(&observed_count, 2);
            assert(!native_ui_hold_inside(75, 5, 85, 15)); // dragged into STOP
            native_ui_cancel_touch();
            await_count(&resets, 2);
            publish(81, true); publish(81, false);
            publish(90, true); publish(90, false);
            await_count(&observed_count, 5);
            assert(observed[2].state == LV_INDEV_STATE_RELEASED && observed[3].point.x == 90);
            assert(native_ui_get_status().touch_resets == 2 && native_ui_fault() == ESP_OK);
            puts("PASS: motion pressure, transition overflow, cancelled hold and fresh touch");
        }
        HANDLE racer = NULL;
        if (!strcmp(test, "race-stop")) {
            race_started = CreateEvent(NULL, TRUE, FALSE, NULL);
            racer = CreateThread(NULL, 0, racing_writer, NULL, 0, NULL);
            assert(WaitForSingleObject(race_started, 2000) == WAIT_OBJECT_0);
        }
        ResetEvent(cleanup_gate);
        assert(native_ui_request_stop() == ESP_OK);
        assert(native_ui_request_stop() == ESP_OK);
        assert(WaitForSingleObject(cleanup_entered, 2000) == WAIT_OBJECT_0);
        assert(native_ui_get_status().state == NATIVE_UI_STOPPING);
        assert(!native_ui_get_status().display_released);
        assert(native_ui_publish_touch(1, 1, true) == ESP_ERR_INVALID_STATE);
        assert(native_ui_run(&startup) == ESP_ERR_INVALID_STATE);
        if (racer) join(racer);
        SetEvent(cleanup_gate);
        finish(thread, stop_error, stop_error == ESP_OK);
        if (!strcmp(test, "touch-error")) {
            // A late controller cleanup acknowledgement remains observable
            // even after the display owner has exited.
            assert(!native_ui_get_status().touch_released);
            native_ui_touch_released();
            assert(native_ui_get_status().touch_released);
        }
    }
    puts(test);
    return 0;
}
