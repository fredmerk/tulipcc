/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "native_platform.h"
#include "native_storage.h"
#include "native_ui.h"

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

static void unmount_storage(modula_storage_volume volume, const char *label) {
    int result = modula_storage_unmount(volume);
    if (result != 0) printf("Storage unmount %s failed (%d)\n", label, result);
}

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
    if (err != ESP_OK) {
        if (!quiesced) {
            puts("UI shutdown unconfirmed. Retaining display, storage and platform resources.");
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
    esp_err_t result = start_native();
    if (result == ESP_OK) {
        puts("Modula platform, storage, display and touch ready. Remaining startup pending.");
    } else {
        printf("Modula startup failed (%d)\n", result);
    }

    // Keep the SDK main task as the serialized storage/startup owner.
    // Future startup stages continue here before parking the owner.
    for (;;) vTaskSuspend(NULL);
}
