/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "native_platform.h"
#include "native_storage.h"
#include "native_ui.h"
#ifdef MODULA_NATIVE_AUDIO
#include "native_audio.h"
#include "../shared/modula/noju_presets.h"
extern const preset_store native_preset_store;
#endif
#ifdef MODULA_NATIVE_VALIDATION
#include "esp_ota_ops.h"
#include "native_validation.h"
#endif
#ifdef MODULA_NATIVE_QUALIFICATION
#include "esp_timer.h"
#include "native_qualification.h"
#endif

TaskHandle_t display_handle;

/* The compositor's pointer state is zero-initialized until the native USB
 * host integration owns it. USB input is inactive during this startup stage. */
int16_t mouse_x_pos;
int16_t mouse_y_pos;

static esp_err_t mount_storage(modula_storage_volume volume, modula_startup_check check,
                               const char *label, bool *mounted) {
    int result = modula_storage_mount(volume);
    *mounted = result == 0;
    if (!*mounted) printf("Storage mount %s failed (%d)\n", label, result);
    return modula_platform_report_startup(check, *mounted ? ESP_OK : ESP_FAIL);
}

static bool unmount_storage(modula_storage_volume volume, const char *label) {
    int result = modula_storage_unmount(volume);
    if (result != 0) printf("Storage unmount %s failed (%d)\n", label, result);
    return result == 0;
}

#ifdef MODULA_NATIVE_AUDIO
/* The main task is the only audio control owner. The fault bit is out of reach
 * of the counting notifications that UI startup sends to the same task. */
#define AUDIO_FAULT_BIT (UINT32_C(1) << 31)
enum { AUDIO_RETRY_MS = 1000 };
#ifdef MODULA_NATIVE_VALIDATION
static const TickType_t audio_healthy_wait = pdMS_TO_TICKS(5000);
#else
static const TickType_t audio_healthy_wait = portMAX_DELAY;
#endif

// Releases a failed startup without restarting. False retains everything.
static bool release_audio(amy_err_t result) {
    for (unsigned attempt = 0; attempt < NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS; ++attempt) {
        if (result == AMY_ESP_ERR_DRIVER_STATE) return false;
        if (attempt) vTaskDelay(pdMS_TO_TICKS(AUDIO_RETRY_MS));
        result = native_audio_stop();
        if (result == AMY_OK) return true;
    }
    return false;
}

// Returns only after the service's recovery budget is exhausted.
static void own_audio(void) {
    TickType_t wait = audio_healthy_wait;
    for (;;) {
        uint32_t events = 0;
        BaseType_t notified = xTaskNotifyWait(0, AUDIO_FAULT_BIT, &events, wait);
        if (notified == pdTRUE && !(events & AUDIO_FAULT_BIT)) continue;
#ifdef MODULA_NATIVE_VALIDATION
        if (notified != pdTRUE && wait == audio_healthy_wait &&
            amy_esp_audio_status() == AMY_OK) {
            native_validation_report();
#ifdef MODULA_NATIVE_QUALIFICATION
            if (native_qualification_poll()) {
                amy_err_t audio = native_audio_stop();
                bool ui_released = audio == AMY_OK && native_ui_shutdown();
                printf("B3C qualification stop audio=%d ui_released=%d\n", audio, ui_released);
                if (ui_released && unmount_storage(MODULA_STORAGE_USER, "vfs") &&
                    unmount_storage(MODULA_STORAGE_SYSTEM, "system")) {
                    esp_err_t platform = modula_platform_shutdown();
                    printf("B3C qualification stop platform=%d\n", platform);
                } else {
                    puts("B3C qualification stop platform retained: dependent release unconfirmed");
                }
                native_validation_heap("qualification-stopped");
                return;
            }
#else
            native_validation_note();
#endif
            continue;
        }
#endif
        // The service never restarts while earlier resources are retained.
#ifdef MODULA_NATIVE_QUALIFICATION
        native_validation_before_recovery();
        unsigned recovery_start = (unsigned)esp_timer_get_time();
#endif
        amy_err_t result = native_audio_recover();
#ifdef MODULA_NATIVE_QUALIFICATION
        printf("B3C qualification recovery result=%d state=%d first_fault=%d elapsed_us=%u\n",
               result, (int)native_audio_get_state(), native_audio_first_fault(),
               (unsigned)esp_timer_get_time() - recovery_start);
#endif
        if (result == NATIVE_AUDIO_ERR_TERMINAL || result == AMY_ESP_ERR_DRIVER_STATE) break;
        wait = result == AMY_OK ? audio_healthy_wait : pdMS_TO_TICKS(AUDIO_RETRY_MS);
    }
    printf("Native audio recovery ended after fault %d (%s)\n", native_audio_first_fault(),
           native_audio_get_state() == NATIVE_AUDIO_RETAINED ? "resources retained" : "released");
    (void)modula_platform_report_startup(MODULA_STARTUP_AUDIO, ESP_FAIL);
}
#endif

static esp_err_t start_native(void) {
    bool system_mounted = false;
    bool user_mounted = false;
    bool quiesced = true;
    esp_err_t err = modula_platform_init();
    if (err == ESP_OK) {
        err = mount_storage(MODULA_STORAGE_SYSTEM, MODULA_STARTUP_SYSTEM_STORAGE,
                            "system", &system_mounted);
    }
    if (err == ESP_OK) {
        err = mount_storage(MODULA_STORAGE_USER, MODULA_STARTUP_USER_STORAGE,
                            "vfs", &user_mounted);
    }
    if (err == ESP_OK) {
        err = native_ui_startup(&quiesced);
    }
#ifdef MODULA_NATIVE_AUDIO
    if (err == ESP_OK) {
#ifdef MODULA_NATIVE_VALIDATION
        native_validation_heap("platform-storage-display-touch-ready");
#endif
#ifdef MODULA_NATIVE_QUALIFICATION
        // Factory recalls must never update the player's last-used slot.
        modula_noju_storage(NULL);
        puts("B3C-RESUME-001 NOJU lab: volatile presets, manual notes");
#else
        modula_noju_storage(&native_preset_store);
#endif
        // AMY_OK means a submitted first block and an active instrument.
        amy_err_t audio_result = native_audio_start(xTaskGetCurrentTaskHandle(), AUDIO_FAULT_BIT);
        if (audio_result != AMY_OK) printf("Native audio startup failed (%d)\n", audio_result);
        err = modula_platform_report_startup(MODULA_STARTUP_AUDIO,
                                             audio_result == AMY_OK ? ESP_OK : ESP_FAIL);
        // Unwind in reverse order, only past resources confirmed released.
        if (err != ESP_OK) quiesced = release_audio(audio_result) && native_ui_shutdown();
    }
#endif
    if (err != ESP_OK) {
        if (!quiesced) {
            puts("Shutdown unconfirmed. Retaining resources, storage and platform.");
            return err;
        }
        if (user_mounted) unmount_storage(MODULA_STORAGE_USER, "vfs");
        if (system_mounted) unmount_storage(MODULA_STORAGE_SYSTEM, "system");
        esp_err_t cleanup = modula_platform_cleanup_failed_startup();
        if (cleanup != ESP_OK) printf("Platform cleanup failed (%d)\n", cleanup);
    }
    return err;
}

void app_main(void) {
#ifdef MODULA_NATIVE_VALIDATION
    const esp_partition_t *running = esp_ota_get_running_partition();
    printf("BEGIN M1-012B3C-2c TULIP4_R11 integrated validation slot=%s\n",
           running ? running->label : "unknown");
    printf("B3C-2c workload=%s\n", native_validation_workload());
#ifdef MODULA_DISPLAY_NO_OVERLAYS
    puts("B3C-2c display_profile=background-only");
#endif
#ifdef MODULA_DIRECT_PSRAM
    puts("B3C-2c scanout=direct-psram");
#endif
#ifdef MODULA_NATIVE_QUALIFICATION
    native_qualification_boot();
#endif
    native_validation_heap("boot");
#endif
    esp_err_t result = start_native();
    if (result == ESP_OK) {
#ifdef MODULA_NATIVE_AUDIO
        puts("Modula platform, storage, display, touch and audio ready. Remaining startup pending.");
#ifdef MODULA_NATIVE_VALIDATION
        native_validation_report();
#ifndef MODULA_NATIVE_QUALIFICATION
        native_validation_note();
#endif
#endif
        own_audio();
#else
        puts("Modula platform, storage, display and touch ready. Remaining startup pending.");
#endif
    } else {
        printf("Modula startup failed (%d)\n", result);
    }

    // Keep the SDK main task as the serialized storage/startup owner.
    // Future startup stages continue here before parking the owner.
    for (;;) vTaskSuspend(NULL);
}
