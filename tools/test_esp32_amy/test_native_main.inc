/* SPDX-License-Identifier: MIT */
/* Actual audio-enabled native_main.c over the actual native_audio.c, module
 * slot and patched backend. Included by test_backend.c; one mode per process. */
#include <setjmp.h>
#include "native_platform.h"
#include "native_storage.h"
#include "native_ui.h"
#include "modula/noju_presets.h"
const preset_store native_preset_store = {0};
void modula_noju_storage(const preset_store *store) { assert(store == &native_preset_store); }

#define MAIN_FAULT_BIT (1u << 31)

enum {
    BASE_CHECKS = MODULA_STARTUP_DISPLAY | MODULA_STARTUP_TOUCH |
                  MODULA_STARTUP_SYSTEM_STORAGE | MODULA_STARTUP_USER_STORAGE,
};

void app_main(void);

/* Platform, storage and UI boundaries. The disabled default path and the real
 * platform module are covered by tools/test_esp32_platform. */
static jmp_buf main_parked;
static unsigned passed_checks, mounted_volumes, platform_cleanups, ui_shutdowns;
static bool platform_failed, ui_running;
static unsigned owner_step;
static bool late_ui;
static unsigned late_waits, late_reports;
static bool retain_runtime, fail_restart;
static bool ui_stall;
static bool panel_retained, runtime_ui, runtime_overload, simultaneous;
esp_err_t native_ui_fault(void) { return ui_fault; }
native_ui_status native_ui_get_status(void) {
    return (native_ui_status){.state=NATIVE_UI_FAILED, .error=ui_fault,
                              .touch_released=true, .display_released=!panel_retained};
}
void modula_noju_resume_on_activation(bool retain) { keep_sound = retain; }

esp_err_t modula_platform_init(void) { return ESP_OK; }

esp_err_t modula_platform_report_startup(modula_startup_check check, esp_err_t result) {
    if (platform_failed) {
        assert(late_ui && check == MODULA_STARTUP_DISPLAY && result == ESP_ERR_NO_MEM);
        ++late_reports;
        return ESP_FAIL;
    }
    if (result != ESP_OK) {
        platform_failed = true;
        return result;
    }
    if (check == MODULA_STARTUP_AUDIO) {
        assert(passed_checks == BASE_CHECKS && ui_running && mounted_volumes);
        assert(native_audio_get_state() == NATIVE_AUDIO_RUNNING);
        assert(amy_esp_audio_status() == AMY_OK && read_long(&instrument_active));
        assert(read_long(&submissions) > 0);
    }
    passed_checks |= check;
    return ESP_OK;
}

esp_err_t modula_platform_cleanup_failed_startup(void) {
    assert(platform_failed && !ui_running && !mounted_volumes);
    ++platform_cleanups;
    return ESP_OK;
}

int modula_storage_mount(modula_storage_volume volume) {
    mounted_volumes |= 1u << volume;
    return 0;
}

int modula_storage_unmount(modula_storage_volume volume) {
    assert(platform_failed && !ui_running);
    mounted_volumes &= ~(1u << volume);
    return 0;
}

esp_err_t native_ui_startup(bool *quiesced) {
    *quiesced = false;
    ui_running = true;
    assert(modula_platform_report_startup(MODULA_STARTUP_DISPLAY, ESP_OK) == ESP_OK);
    return modula_platform_report_startup(MODULA_STARTUP_TOUCH, ESP_OK);
}

bool native_ui_shutdown(void) {
    // Audio is fully released before any earlier stage is unwound.
    assert(platform_failed && ui_running);
    assert(native_audio_get_state() == NATIVE_AUDIO_STOPPED && !amy_esp_platform_owned());
    ++ui_shutdowns;
    if (panel_retained) return false;
    ui_running = false;
    return true;
}

static void reset_main_mocks(void) {
    passed_checks = mounted_volumes = platform_cleanups = ui_shutdowns = owner_step = 0;
    platform_failed = ui_running = false;
}

void park_main(void) { longjmp(main_parked, 1); }

static DWORD WINAPI release_later(LPVOID arg) {
    struct delayed_release *release = arg;
    Sleep(3000);  // After the first release attempt, before the next one.
    release_gate(release->gate, release->hold);
    return 0;
}

static void run_app_main(void) {
    if (!setjmp(main_parked)) app_main();
}

static void expect_audio_running(void) {
    expect_native(NATIVE_AUDIO_RUNNING);
    assert(passed_checks == (BASE_CHECKS | MODULA_STARTUP_AUDIO) && !platform_failed);
    const amy_config_t *config = &amy_global.config;
    assert(config->i2s_lrc == 2 && config->i2s_bclk == 8 && config->i2s_dout == 5);
    assert(config->i2s_din == -1 && config->i2s_mclk == -1);
    assert(config->audio == AMY_AUDIO_IS_I2S && config->midi == AMY_MIDI_IS_NONE);
    assert(config->platform.multithread && config->platform.multicore);
    assert(!config->features.audio_in && !config->features.default_synths && !config->features.startup_bleep);
    assert(!read_long(&midi_starts) && !read_long(&transfers));
}

static BaseType_t deliver_fault(uint32_t *value) {
    assert((uint32_t)read_long(&fault_bits) == MAIN_FAULT_BIT);
    assert(read_long(&fault_notifications) == 1);
    *value = MAIN_FAULT_BIT;
    return pdTRUE;
}

static void inject_write_fault(void) {
    reset_fault_notifications();
    InterlockedExchange(&fault, WRITE_SHORT);
    wait_event(fault_event);
    InterlockedExchange(&fault, NONE);
}

/* Scripts the owner's waits; each step checks the previous recovery. */
BaseType_t xTaskNotifyWait(uint32_t clear_entry, uint32_t clear_exit, uint32_t *value,
                           TickType_t ticks) {
    assert(xTaskGetCurrentTaskHandle() == &owner);
    assert(!clear_entry && clear_exit == MAIN_FAULT_BIT);
    if (runtime_ui || runtime_overload) {
        assert(owner_step++ < 3);
        expect_audio_running();
        assert(ticks == portMAX_DELAY);
        if (runtime_overload) {
            if (owner_step > 1) {
                assert(keep_sound && native_audio_first_fault() == AMY_ESP_ERR_OVERLOAD);
                assert(native_audio_recover() == AMY_OK); // stale wake
            }
            reset_fault_notifications();
            InterlockedExchange(&trip_overload, 1);
            wait_event(fault_event);
            assert(amy_esp_audio_fault() == AMY_ESP_ERR_OVERLOAD);
            assert(native_audio_get_state() == NATIVE_AUDIO_FAULTED);
            return deliver_fault(value);
        }
        if (ui_stall) stall_render_and_wait_fault();
        else if (simultaneous || lose_ui_on_release) inject_write_fault();
        if (lose_ui_on_release) return deliver_fault(value);
        ui_fault = ESP_ERR_NO_MEM;
        assert(native_audio_get_state() == NATIVE_AUDIO_FAULTED);
        *value = simultaneous ? MAIN_FAULT_BIT | 2 : 1;
        return pdTRUE;
    }
    switch (owner_step++) {
    case 0:  // A counting UI notification is not a fault.
        expect_audio_running();
        assert(ticks == portMAX_DELAY);
        *value = 1;
        return pdTRUE;
    case 1:
        assert(ticks == portMAX_DELAY);
        if (retain_runtime) {
            stall_render_and_wait_fault();
            return deliver_fault(value);
        }
        inject_write_fault();
        if (fail_restart) InterlockedExchange(&fault, CREATE_FILL);
        return deliver_fault(value);
    case 2:
        if (fail_restart) {
            assert(ticks == 1000 && native_audio_get_state() == NATIVE_AUDIO_STOPPED);
            check_released();
            InterlockedExchange(&fault, NONE);
            return pdFALSE;
        }
        if (retain_runtime) {
            assert(ticks == 1000);
            expect_retained_instrument();
            return pdFALSE;
        }
        expect_audio_running();
        assert(ticks == portMAX_DELAY && native_audio_first_fault() == AMY_ESP_ERR_IO);
        stall_render_and_wait_fault();
        return deliver_fault(value);
    case 3:  // Retained: a timed wait, and nothing restarted.
        if (fail_restart) {
            expect_audio_running();
            inject_write_fault();
            return deliver_fault(value);
        }
        assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED && ticks == 1000);
        assert(read_long(&instrument_active) && read_long(&core_allocated));
        assert(read_long(&tasks) == 2);
        if (!retain_runtime) release_gate(render_gate, &hold_render);
        return pdFALSE;
    case 4:
        if (retain_runtime) {
            assert(ticks == 1000);
            expect_retained_instrument();
            return pdFALSE;
        }
        expect_audio_running();
        assert(ticks == portMAX_DELAY);
        inject_write_fault();  // The restart budget is now exhausted.
        return deliver_fault(value);
    default:
        assert(!"Owner waited after the terminal result");
        return pdFALSE;
    }
}

static void test_runtime_faults(bool overload, bool retain) {
    reset_main_mocks();
    runtime_overload = overload;
    runtime_ui = !overload;
    panel_retained = simultaneous = retain;
    run_app_main();
    if (ui_stall) {
        assert(platform_failed && owner_step == 1 && !ui_shutdowns && mounted_volumes);
        expect_retained_instrument();
        release_gate(render_gate, &hold_render);
        assert(native_audio_stop() == AMY_OK && native_audio_recover() == AMY_OK);
        check_released();
        puts("Owner UI stall retained until explicit release passed");
        return;
    }
    assert(platform_failed && native_audio_get_state() == NATIVE_AUDIO_STOPPED);
    check_released();
    if (overload) {
        assert(owner_step == 3 && !ui_shutdowns && ui_running && mounted_volumes);
        assert(native_audio_first_fault() == AMY_ESP_ERR_OVERLOAD);
        puts("Owner overload via fill task: two restarts and terminal stop passed");
    } else {
        assert(owner_step == 1 && ui_shutdowns == 1);
        assert(!!mounted_volumes == retain && !!platform_cleanups == !retain);
        assert(ui_fault == ESP_ERR_NO_MEM);
        if (lose_ui_on_release) {
            assert(native_audio_first_fault() == AMY_ESP_ERR_IO);
            puts("Owner shutdown during recovery suppressed restart");
        } else {
            printf("Owner terminal UI: cooperative stop, retention=%d passed\n", retain);
        }
    }
}

static uint32_t wait_for_late_ui(void) {
    assert(platform_failed && ui_running && mounted_volumes && !ui_shutdowns);
    if (!late_ui) park_main();
    assert(++late_waits <= 2);
    if (retain_runtime) {
        expect_retained_instrument();
        assert(native_audio_release_attempts() == NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS);
    } else {
        expect_native(NATIVE_AUDIO_STOPPED);
        check_released();
    }
    if (late_waits == 1) return MAIN_FAULT_BIT; // stale backend wake
    ui_fault = ESP_ERR_NO_MEM;
    return 2;
}

static void test_late_ui(bool retained) {
    reset_main_mocks();
    late_ui = true;
    retain_runtime = retained;
    run_app_main();
    assert(owner_step == 5 && late_waits == 2 && late_reports == 1);
    assert(native_audio_first_fault() == (retained ? AMY_ESP_ERR_TIMEOUT : AMY_ESP_ERR_IO));
    if (retained) {
        assert(!ui_shutdowns && !platform_cleanups && mounted_volumes);
        expect_retained_instrument();
        assert(native_audio_release_attempts() == NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS);
        release_gate(render_gate, &hold_render);
        assert(native_audio_stop() == AMY_OK);
    } else {
        assert(ui_shutdowns == 1 && platform_cleanups == 1 && !mounted_volumes);
    }
    check_released();
    printf("Late UI after terminal audio retained=%d passed\n", retained);
}

static void test_mixed_fault(void) {
    mixed_fault = true;
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_OK);
    reset_fault_notifications();
    InterlockedExchange(&trip_overload, 1);
    wait_event(fault_event);
    assert(amy_esp_audio_fault() == AMY_ESP_ERR_OVERLOAD);
    assert(native_audio_recover() == AMY_ESP_ERR_IO && resumed == 1);
    assert(native_audio_get_state() == NATIVE_AUDIO_FAULTED);
    assert(native_audio_recover() == AMY_OK);
    assert(resumed == 2 && !keep_sound);
    expect_native(NATIVE_AUDIO_RUNNING);
    assert(native_audio_first_fault() == AMY_ESP_ERR_OVERLOAD);
    inject_runtime_fault();
    assert(native_audio_recover() == NATIVE_AUDIO_ERR_TERMINAL);
    check_released();
    puts("Overload then short write before confirmation: RAM retry passed");
}

static void test_main_runtime(void) {
    reset_main_mocks();
    run_app_main();
    assert(owner_step == 5);
    assert(native_audio_get_state() == NATIVE_AUDIO_STOPPED);
    check_released();
    // The audio gate closes; a runtime failure does not unwind UI or storage.
    assert(platform_failed && ui_running && !ui_shutdowns && !platform_cleanups);
    assert(mounted_volumes);
    puts("Main owner: fault wake, no restart while retained, terminal stop passed");
}

static void test_main_runtime_retained(void) {
    retain_runtime = true;
    reset_main_mocks();
    run_app_main();
    assert(owner_step == 5 && platform_failed && ui_running && mounted_volumes);
    assert(!ui_shutdowns && !platform_cleanups);
    expect_retained_instrument();
    assert(native_audio_first_fault() == AMY_ESP_ERR_TIMEOUT);
    release_gate(render_gate, &hold_render);
    assert(native_audio_stop() == AMY_OK);
    check_released();
    puts("Main runtime release budget exhausted with resources retained");
}

static void test_main_restart_failure(void) {
    fail_restart = true;
    reset_main_mocks();
    run_app_main();
    assert(owner_step == 4 && platform_failed && ui_running && mounted_volumes);
    assert(native_audio_first_fault() == AMY_ESP_ERR_IO);
    expect_native(NATIVE_AUDIO_STOPPED);
    check_released();
    puts("Main failed restart retried within the restart budget");
}

static void expect_unwound(void) {
    assert(native_audio_get_state() == NATIVE_AUDIO_STOPPED);
    check_released();
    assert(platform_failed && !(passed_checks & MODULA_STARTUP_AUDIO));
    assert(!ui_running && ui_shutdowns == 1 && !mounted_volumes && platform_cleanups == 1);
    assert(!owner_step);
}

static void test_main_start_failure(void) {
    reset_main_mocks();
    InterlockedExchange(&fault, CREATE_FILL);
    run_app_main();
    InterlockedExchange(&fault, NONE);
    expect_unwound();

    reset_main_mocks();
    InterlockedExchange(&fail_instrument_activate, 1);
    run_app_main();
    InterlockedExchange(&fail_instrument_activate, 0);
    expect_unwound();
    puts("Main startup failure released audio, then UI, storage and platform");
}

static void test_main_start_retained(void) {
    reset_main_mocks();
    reset_gate(write_gate, write_entered, &hold_write);
    run_app_main();
    assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED);
    check_retained();
    assert(platform_failed && ui_running && !ui_shutdowns && mounted_volumes);
    assert(!platform_cleanups && !owner_step);
    release_gate(write_gate, &hold_write);
    assert(native_audio_stop() == AMY_OK);
    check_released();

    // Released between bounded attempts: the normal unwind then runs.
    reset_main_mocks();
    reset_gate(write_gate, write_entered, &hold_write);
    struct delayed_release release = { .gate = write_gate, .hold = &hold_write };
    HANDLE helper = CreateThread(NULL, 0, release_later, &release, 0, NULL);
    assert(helper);
    run_app_main();
    wait_event(helper);
    CloseHandle(helper);
    expect_unwound();
    puts("Main startup timeout retained everything until release was confirmed");
}

static void test_main_start_ambiguous(void) {
    reset_main_mocks();
    InterlockedExchange(&fault, INIT_PM_OOM);
    run_app_main();
    assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED);
    check_retained();
    assert(!read_long(&tasks) && !completion && read_long(&channels) == 1);
    assert(platform_failed && ui_running && mounted_volumes);
    assert(!ui_shutdowns && !platform_cleanups && !owner_step);
    puts("Main ambiguous driver ownership retained for external recovery");
}
