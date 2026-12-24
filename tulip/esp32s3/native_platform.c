/* SPDX-License-Identifier: MIT */
#include "native_platform.h"
#include "esp_event.h"
#include "esp_ota_ops.h"
#include "esp_psram.h"
#include "nvs_flash.h"

enum {
    REQUIRED_CHECKS = MODULA_STARTUP_DISPLAY | MODULA_STARTUP_AUDIO | MODULA_STARTUP_MIDI |
                      MODULA_STARTUP_USB_HOST | MODULA_STARTUP_TOUCH | MODULA_STARTUP_SYSTEM_STORAGE |
                      MODULA_STARTUP_USER_STORAGE | MODULA_STARTUP_APPLICATION,
};

static enum {
    STARTUP_NEW, STARTUP_INITIALIZED, STARTUP_FAILED, STARTUP_ACCEPTED,
    PLATFORM_STOPPING, PLATFORM_STOPPED,
} phase;
static unsigned passed_checks;
static esp_err_t failure;
static bool nvs_initialized;
static bool event_loop_owned;

static esp_err_t fail_startup(esp_err_t err) {
    failure = err;
    phase = STARTUP_FAILED;
    return err;
}

esp_err_t modula_platform_init(void) {
    if (phase == STARTUP_FAILED) return failure;
    if (phase != STARTUP_NEW) return ESP_ERR_INVALID_STATE;

    // The R11 SDK initializes PSRAM during boot. Display and AMY require it.
    if (!esp_psram_is_initialized()) return fail_startup(ESP_ERR_INVALID_STATE);
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) return fail_startup(err);
    nvs_initialized = true;

    // ESP-IDF returns INVALID_STATE if the default event loop already exists.
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return fail_startup(err);
    event_loop_owned = err == ESP_OK;
    phase = STARTUP_INITIALIZED;
    return ESP_OK;
}

esp_err_t modula_platform_report_startup(modula_startup_check check, esp_err_t result) {
    if (phase == STARTUP_FAILED) return failure;
    if (phase != STARTUP_INITIALIZED) return ESP_ERR_INVALID_STATE;

    unsigned bit = (unsigned)check;
    if (bit == 0 || (bit & (bit - 1)) || (bit & ~REQUIRED_CHECKS)) {
        return fail_startup(ESP_ERR_INVALID_ARG);
    }
    if (result != ESP_OK) return fail_startup(result);
    passed_checks |= bit;
    return ESP_OK;
}

bool modula_platform_ready(void) {
    return (phase == STARTUP_INITIALIZED || phase == STARTUP_ACCEPTED) && passed_checks == REQUIRED_CHECKS;
}

static esp_err_t release_owned_resources(void) {
    if (event_loop_owned) {
        esp_err_t err = esp_event_loop_delete_default();
        if (err != ESP_OK) return err;
        event_loop_owned = false;
    }
    if (nvs_initialized) {
        esp_err_t err = nvs_flash_deinit();
        if (err != ESP_OK) return err;
        nvs_initialized = false;
    }
    return ESP_OK;
}

esp_err_t modula_platform_cleanup_failed_startup(void) {
    if (phase != STARTUP_FAILED) return ESP_ERR_INVALID_STATE;
    return release_owned_resources();
}

esp_err_t modula_platform_shutdown(void) {
    if (phase == PLATFORM_STOPPED) return ESP_OK;
    if (phase != STARTUP_INITIALIZED && phase != STARTUP_ACCEPTED && phase != PLATFORM_STOPPING) {
        return ESP_ERR_INVALID_STATE;
    }
    phase = PLATFORM_STOPPING;
    esp_err_t result = release_owned_resources();
    if (result == ESP_OK) phase = PLATFORM_STOPPED;
    return result;
}

static esp_err_t confirm_pending_image(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running) return ESP_ERR_NOT_FOUND;
    if (running->type != ESP_PARTITION_TYPE_APP) return ESP_ERR_INVALID_STATE;
    if (running->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY ||
        running->subtype == ESP_PARTITION_SUBTYPE_APP_TEST) return ESP_OK;
    if (running->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        running->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX) return ESP_ERR_NOT_SUPPORTED;

    esp_ota_img_states_t state;
    esp_err_t err = esp_ota_get_state_partition(running, &state);
    if (err != ESP_OK) return err;
    if (state == ESP_OTA_IMG_VALID || state == ESP_OTA_IMG_UNDEFINED) return ESP_OK;
    if (state != ESP_OTA_IMG_PENDING_VERIFY) return ESP_ERR_INVALID_STATE;

    // IDF 5.4.1 updates the active otadata entry when marking an image valid.
    // Require the configured boot slot to be the one whose code is running.
    const esp_partition_t *boot = esp_ota_get_boot_partition();
    if (!boot || boot->type != running->type || boot->subtype != running->subtype ||
        boot->address != running->address || boot->size != running->size ||
        boot->flash_chip != running->flash_chip) return ESP_ERR_INVALID_STATE;
    return esp_ota_mark_app_valid_cancel_rollback();
}

esp_err_t modula_platform_confirm_boot(void) {
    if (phase == STARTUP_FAILED) return failure;
    if (phase == STARTUP_ACCEPTED) return ESP_OK;
    if (!modula_platform_ready()) return ESP_ERR_INVALID_STATE;

    esp_err_t err = confirm_pending_image();
    if (err != ESP_OK) return fail_startup(err);
    phase = STARTUP_ACCEPTED;
    return ESP_OK;
}
