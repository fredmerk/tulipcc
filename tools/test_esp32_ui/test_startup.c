/* SPDX-License-Identifier: MIT */
#include "native_ui.h"
#include "native_platform.h"
#include "display.h"
#include "gt911_touchscreen.h"
#include "tasks.h"
#include <assert.h>
#include <string.h>

_Static_assert(DISPLAY_TASK_STACK_SIZE == 4096, "Keep the legacy display stack at 4 KiB");

/* Run the actual startup coordinator against a deterministic scheduler and
 * mocked UI/driver boundaries. The separate UI and GT911 tests execute the
 * actual lifecycle and polling implementations. */
enum scenario {
    SUCCESS, ALLOCATION, PREPARE, DISPLAY_CREATE, DISPLAY_ERROR,
    DISPLAY_TIMEOUT, DISPLAY_STOP_ERROR, DISPLAY_STOP_TIMEOUT,
    TOUCH_CREATE, TOUCH_ERROR, TOUCH_TIMEOUT, TOUCH_STOP_TIMEOUT,
    UI_FAILED_DURING_TOUCH, SPURIOUS_WAKE,
};

struct mock_task { int unused; };
static struct mock_task startup, display_task;
TaskHandle_t display_handle;
static enum scenario test;
static TickType_t ticks;
static TickType_t stop_tick;
static native_ui_status status = {
    .state = NATIVE_UI_STARTING, .touch_result = ESP_ERR_NOT_FINISHED,
};
static bool buffers, prepared, display_created, touch_created, stop_requested;
static unsigned teardown_calls, reports, waits, failed_creates;
static esp_err_t report_error;
static modula_startup_check last_check;

bool display_init(void) {
    assert(!buffers && !prepared);
    if (test == ALLOCATION) return false;
    buffers = true;
    return true;
}

void display_teardown(void) {
    assert(buffers);
    if (display_created) {
        assert(status.state == NATIVE_UI_STOPPED || status.state == NATIVE_UI_FAILED);
        assert(status.display_released);
        assert(!touch_created || status.touch_released);
    }
    buffers = false;
    teardown_calls++;
}

esp_err_t native_ui_prepare(void) {
    assert(buffers && !display_created);
    if (test == PREPARE) return ESP_ERR_NO_MEM;
    prepared = true;
    return ESP_OK;
}

esp_err_t native_ui_start_failed(esp_err_t error) {
    assert(prepared && !display_created && test == DISPLAY_CREATE);
    assert(error == ESP_ERR_NO_MEM);
    failed_creates++;
    status.state = NATIVE_UI_FAILED;
    status.error = error;
    status.display_released = true;
    return ESP_OK;
}

void run_esp32s3_display(void *param) { (void)param; assert(!"Mock scheduler owns task execution"); }
void run_gt911(void *param) { (void)param; assert(!"Mock scheduler owns task execution"); }

TaskHandle_t xTaskGetCurrentTaskHandle(void) { return &startup; }
TickType_t xTaskGetTickCount(void) { return ticks; }

BaseType_t xTaskCreatePinnedToCore(void (*entry)(void *), const char *name,
                                  uint32_t stack, void *arg, unsigned priority,
                                  TaskHandle_t *handle, BaseType_t core) {
    assert(arg == &startup && buffers && prepared);
    if (entry == run_esp32s3_display) {
        assert(!display_created && !touch_created && !reports);
        assert(!strcmp(name, DISPLAY_TASK_NAME) && stack == 8192u);
        assert(priority == DISPLAY_TASK_PRIORITY && core == DISPLAY_TASK_COREID);
        assert(handle == &display_handle);
        if (test == DISPLAY_CREATE) return 0;
        display_created = true;
        *handle = &display_task;
    } else {
        assert(entry == run_gt911 && display_created && !touch_created);
        assert(status.state == NATIVE_UI_READY && reports == 1 && report_error == ESP_OK);
        assert(!strcmp(name, TOUCHSCREEN_TASK_NAME) && stack == TOUCHSCREEN_TASK_STACK_SIZE);
        assert(priority == TOUCHSCREEN_TASK_PRIORITY && core == TOUCHSCREEN_TASK_COREID);
        assert(!handle);
        if (test == TOUCH_CREATE) return 0;
        touch_created = true;
    }
    return pdPASS;
}

native_ui_status native_ui_get_status(void) { return status; }

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t timeout) {
    assert(clear == pdTRUE && display_created && !stop_requested);
    assert(timeout > 0 && timeout <= (touch_created ? 15000u : 10000u));
    waits++;
    if (!touch_created) {
        if (test == DISPLAY_TIMEOUT || test == DISPLAY_STOP_TIMEOUT || test == DISPLAY_STOP_ERROR) {
            ticks += timeout;
            return 0;
        }
        if (test == SPURIOUS_WAKE && waits == 1) {
            ticks += 10;
            return 1;  // A count alone cannot establish readiness.
        }
        if (test == SPURIOUS_WAKE) assert(timeout == 9990);
        if (test == DISPLAY_ERROR) {
            status.state = NATIVE_UI_FAILED;
            status.error = ESP_FAIL;
            status.display_released = true;
        } else status.state = NATIVE_UI_READY;
    } else {
        if (test == TOUCH_TIMEOUT || test == TOUCH_STOP_TIMEOUT) {
            ticks += timeout;
            return 0;
        }
        if (test == UI_FAILED_DURING_TOUCH) {
            status.state = NATIVE_UI_FAILED;
            status.error = ESP_ERR_NO_MEM;
            status.display_released = true;
        } else {
            status.touch_result = test == TOUCH_ERROR ? ESP_FAIL : ESP_OK;
        }
    }
    ticks++;
    return 1;
}

esp_err_t native_ui_request_stop(void) {
    assert(display_created && !stop_requested && report_error != ESP_OK);
    stop_requested = true;
    stop_tick = ticks;
    if (status.state == NATIVE_UI_FAILED) return ESP_ERR_INVALID_STATE;
    status.state = NATIVE_UI_STOPPING;
    return ESP_OK;
}

void vTaskDelay(TickType_t delay) {
    assert(stop_requested && buffers && delay > 0 && delay <= 10);
    ticks += delay;
    if (ticks - stop_tick >= 10 && test != DISPLAY_STOP_TIMEOUT) {
        if (status.state == NATIVE_UI_STOPPING) {
            status.state = test == DISPLAY_STOP_ERROR ? NATIVE_UI_FAILED : NATIVE_UI_STOPPED;
            status.display_released = test != DISPLAY_STOP_ERROR;
        }
    }
    // The controller can still be initializing or running its shutdown after
    // panel deletion. This deliberately completes later than display release.
    if (touch_created && ticks - stop_tick >= 30 && test != TOUCH_STOP_TIMEOUT) {
        status.touch_released = true;
    }
}

esp_err_t modula_platform_report_startup(modula_startup_check check, esp_err_t result) {
    assert(!stop_requested && report_error == ESP_OK);
    assert(check == (reports == 0 ? MODULA_STARTUP_DISPLAY : MODULA_STARTUP_TOUCH));
    if (result == ESP_OK) {
        assert(status.state == NATIVE_UI_READY);
        if (check == MODULA_STARTUP_TOUCH) assert(touch_created && status.touch_result == ESP_OK);
    }
    reports++;
    last_check = check;
    report_error = result;
    return report_error;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *names[] = {"success", "allocation", "prepare", "display-create",
        "display-error", "display-timeout", "display-stop-error", "display-stop-timeout",
        "touch-create", "touch-error", "touch-timeout", "touch-stop-timeout",
        "ui-failed-during-touch", "spurious-wake"};
    unsigned i;
    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i) if (!strcmp(argv[1], names[i])) break;
    assert(i < sizeof(names) / sizeof(names[0]));
    test = (enum scenario)i;

    bool quiesced = false;
    esp_err_t result = native_ui_startup(&quiesced);
    const esp_err_t expected[] = {ESP_OK, ESP_ERR_NO_MEM, ESP_ERR_NO_MEM, ESP_ERR_NO_MEM,
        ESP_FAIL, ESP_ERR_TIMEOUT, ESP_ERR_TIMEOUT, ESP_ERR_TIMEOUT,
        ESP_ERR_NO_MEM, ESP_FAIL, ESP_ERR_TIMEOUT, ESP_ERR_TIMEOUT, ESP_ERR_NO_MEM, ESP_OK};
    assert(result == expected[i]);
    assert(failed_creates == (test == DISPLAY_CREATE));
    if (test == DISPLAY_CREATE) {
        assert(!display_handle && !touch_created && !waits);
    }
    if (result == ESP_OK) {
        assert(!quiesced && buffers && !teardown_calls && !stop_requested && reports == 2);
        assert(display_created && touch_created);
    } else {
        bool retained = test == DISPLAY_STOP_ERROR || test == DISPLAY_STOP_TIMEOUT || test == TOUCH_STOP_TIMEOUT;
        assert(quiesced == !retained && buffers == retained);
        assert(teardown_calls == (test != ALLOCATION && !retained));
        assert(stop_requested == display_created);
        assert(last_check == (test >= TOUCH_CREATE ? MODULA_STARTUP_TOUCH : MODULA_STARTUP_DISPLAY));
        assert(reports == (test >= TOUCH_CREATE ? 2u : 1u));
        if (test == DISPLAY_STOP_TIMEOUT || test == TOUCH_STOP_TIMEOUT) assert(ticks - stop_tick == 15000);
    }
    printf("UI startup %s passed (result %d, quiesced %d, ticks %u)\n", argv[1], result, quiesced, (unsigned)ticks);

    // A later startup stage can fail after a successful UI startup.
    if (test == SUCCESS || test == SPURIOUS_WAKE) {
        bool retain = test == SPURIOUS_WAKE;
        if (retain) test = TOUCH_STOP_TIMEOUT;
        report_error = ESP_FAIL;
        assert(native_ui_shutdown() == !retain);
        assert(stop_requested && buffers == retain && teardown_calls == !retain);
        if (retain) assert(ticks - stop_tick == 15000);
        printf("UI shutdown after later failure passed (retained %d)\n", retain);
    }
    return 0;
}
