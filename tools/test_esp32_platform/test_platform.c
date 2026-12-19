/* SPDX-License-Identifier: MIT */
#include "native_platform.h"
#include "esp_event.h"
#include "esp_ota_ops.h"
#include "esp_psram.h"
#include "nvs_flash.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Each scenario is a separate process, matching the boot-lifetime state.
// The SDK mocks count calls and inject results; they never access flash.
static bool psram_ok = true;
static esp_err_t nvs_result, event_result, state_result, mark_result;
static esp_ota_img_states_t image_state = ESP_OTA_IMG_PENDING_VERIFY;
static int flash_chip;
static esp_partition_t running_slot = {&flash_chip, ESP_PARTITION_TYPE_APP,
                                       ESP_PARTITION_SUBTYPE_APP_OTA_MIN, 0x10000, 0x390000};
static esp_partition_t other_slot = {&flash_chip, ESP_PARTITION_TYPE_APP,
                                     ESP_PARTITION_SUBTYPE_APP_OTA_MIN + 1, 0x3a0000, 0x390000};
static const esp_partition_t *running = &running_slot;
static const esp_partition_t *boot = &running_slot;
static unsigned psram_calls, nvs_calls, event_calls, running_calls, state_calls, boot_calls, mark_calls;

static const modula_startup_check checks[] = {
    MODULA_STARTUP_DISPLAY, MODULA_STARTUP_AUDIO, MODULA_STARTUP_MIDI,
    MODULA_STARTUP_USB_HOST, MODULA_STARTUP_TOUCH, MODULA_STARTUP_SYSTEM_STORAGE,
    MODULA_STARTUP_USER_STORAGE, MODULA_STARTUP_APPLICATION,
};

bool esp_psram_is_initialized(void) {
    ++psram_calls;
    return psram_ok;
}

esp_err_t nvs_flash_init(void) {
    assert(psram_calls == 1 && psram_ok);
    ++nvs_calls;
    return nvs_result;
}

esp_err_t esp_event_loop_create_default(void) {
    assert(nvs_calls == 1 && nvs_result == ESP_OK);
    ++event_calls;
    return event_result;
}

const esp_partition_t *esp_ota_get_running_partition(void) {
    assert(modula_platform_ready());
    ++running_calls;
    return running;
}

const esp_partition_t *esp_ota_get_boot_partition(void) {
    assert(modula_platform_ready());
    ++boot_calls;
    return boot;
}

esp_err_t esp_ota_get_state_partition(const esp_partition_t *partition, esp_ota_img_states_t *state) {
    assert(modula_platform_ready() && partition == running);
    ++state_calls;
    if (state_result == ESP_OK) *state = image_state;
    return state_result;
}

esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) {
    assert(modula_platform_ready() && running == boot && image_state == ESP_OTA_IMG_PENDING_VERIFY);
    ++mark_calls;
    if (mark_result == ESP_OK) image_state = ESP_OTA_IMG_VALID;
    return mark_result;
}

static void assert_no_ota(void) {
    assert(running_calls == 0 && state_calls == 0 && boot_calls == 0 && mark_calls == 0);
}

static void init_success(void) {
    assert(!modula_platform_ready());
    assert(modula_platform_confirm_boot() == ESP_ERR_INVALID_STATE);
    assert(modula_platform_report_startup(MODULA_STARTUP_DISPLAY, ESP_OK) == ESP_ERR_INVALID_STATE);
    assert_no_ota();
    assert(modula_platform_init() == ESP_OK);
    assert(psram_calls == 1 && nvs_calls == 1 && event_calls == 1);
    assert(modula_platform_init() == ESP_ERR_INVALID_STATE);
    assert(!modula_platform_ready());
    assert(modula_platform_confirm_boot() == ESP_ERR_INVALID_STATE);
    assert_no_ota();
}

static void report_all(void) {
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); ++i) {
        assert(modula_platform_report_startup(checks[i], ESP_OK) == ESP_OK);
    }
    assert(modula_platform_ready());
    assert_no_ota();
}

static void expect_failure(esp_err_t expected) {
    assert(!modula_platform_ready());
    assert(modula_platform_report_startup(MODULA_STARTUP_DISPLAY, ESP_OK) == expected);
    assert(modula_platform_init() == expected);
    assert(modula_platform_confirm_boot() == expected);
}

static void test_missing_check(unsigned missing) {
    assert(missing < sizeof(checks) / sizeof(checks[0]));
    init_success();
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); ++i) {
        if (i == missing) continue;
        assert(modula_platform_report_startup(checks[i], ESP_OK) == ESP_OK);
        // Repeating a successful check cannot stand in for another one.
        assert(modula_platform_report_startup(checks[i], ESP_OK) == ESP_OK);
        assert(!modula_platform_ready());
        assert(modula_platform_confirm_boot() == ESP_ERR_INVALID_STATE);
        assert_no_ota();
    }
    assert(modula_platform_report_startup(checks[missing], ESP_OK) == ESP_OK);
    assert(modula_platform_ready());
    assert(modula_platform_confirm_boot() == ESP_OK);
    assert(modula_platform_confirm_boot() == ESP_OK);
    assert(running_calls == 1 && state_calls == 1 && boot_calls == 1 && mark_calls == 1);
    assert(modula_platform_report_startup(checks[missing], ESP_OK) == ESP_ERR_INVALID_STATE);
}

static void test_init_failure(esp_err_t expected, unsigned expected_nvs, unsigned expected_event) {
    assert(modula_platform_init() == expected);
    expect_failure(expected);
    assert(psram_calls == 1 && nvs_calls == expected_nvs && event_calls == expected_event);
    assert_no_ota();
}

static void test_ota(esp_err_t expected, unsigned expected_state, unsigned expected_boot, unsigned expected_mark) {
    init_success();
    report_all();
    assert(modula_platform_confirm_boot() == expected);
    if (expected != ESP_OK) expect_failure(expected);
    else {
        assert(modula_platform_ready());
        assert(modula_platform_confirm_boot() == ESP_OK);
    }
    assert(running_calls == 1 && state_calls == expected_state && boot_calls == expected_boot && mark_calls == expected_mark);
}

int main(int argc, char **argv) {
    assert(argc >= 2);
    const char *scenario = argv[1];
    if (strcmp(scenario, "missing") == 0) {
        assert(argc == 3);
        test_missing_check((unsigned)atoi(argv[2]));
    } else if (strcmp(scenario, "psram") == 0) {
        psram_ok = false;
        test_init_failure(ESP_ERR_INVALID_STATE, 0, 0);
    } else if (strcmp(scenario, "nvs-full") == 0) {
        nvs_result = ESP_ERR_NVS_NO_FREE_PAGES;
        test_init_failure(nvs_result, 1, 0);
    } else if (strcmp(scenario, "nvs-version") == 0) {
        nvs_result = ESP_ERR_NVS_NEW_VERSION_FOUND;
        test_init_failure(nvs_result, 1, 0);
    } else if (strcmp(scenario, "nvs-error") == 0) {
        nvs_result = ESP_ERR_NOT_FOUND;
        test_init_failure(nvs_result, 1, 0);
    } else if (strcmp(scenario, "event-error") == 0) {
        event_result = ESP_ERR_NO_MEM;
        test_init_failure(event_result, 1, 1);
    } else if (strcmp(scenario, "event-exists") == 0) {
        event_result = ESP_ERR_INVALID_STATE;
        test_ota(ESP_OK, 1, 1, 1);
    } else if (strcmp(scenario, "service-failure") == 0) {
        init_success();
        report_all();
        assert(modula_platform_report_startup(MODULA_STARTUP_AUDIO, ESP_FAIL) == ESP_FAIL);
        expect_failure(ESP_FAIL);
        assert_no_ota();
    } else if (strcmp(scenario, "invalid-check") == 0) {
        init_success();
        assert(modula_platform_report_startup((modula_startup_check)(MODULA_STARTUP_AUDIO | MODULA_STARTUP_DISPLAY), ESP_OK) == ESP_ERR_INVALID_ARG);
        expect_failure(ESP_ERR_INVALID_ARG);
        assert_no_ota();
    } else if (strcmp(scenario, "factory") == 0) {
        running_slot.subtype = ESP_PARTITION_SUBTYPE_APP_FACTORY;
        test_ota(ESP_OK, 0, 0, 0);
    } else if (strcmp(scenario, "test-app") == 0) {
        running_slot.subtype = ESP_PARTITION_SUBTYPE_APP_TEST;
        test_ota(ESP_OK, 0, 0, 0);
    } else if (strcmp(scenario, "valid") == 0) {
        image_state = ESP_OTA_IMG_VALID;
        test_ota(ESP_OK, 1, 0, 0);
    } else if (strcmp(scenario, "undefined") == 0) {
        image_state = ESP_OTA_IMG_UNDEFINED;
        test_ota(ESP_OK, 1, 0, 0);
    } else if (strcmp(scenario, "state-missing") == 0) {
        state_result = ESP_ERR_NOT_FOUND;
        test_ota(state_result, 1, 0, 0);
    } else if (strcmp(scenario, "state-error") == 0) {
        state_result = ESP_FAIL;
        test_ota(state_result, 1, 0, 0);
    } else if (strcmp(scenario, "new") == 0) {
        image_state = ESP_OTA_IMG_NEW;
        test_ota(ESP_ERR_INVALID_STATE, 1, 0, 0);
    } else if (strcmp(scenario, "invalid") == 0) {
        image_state = ESP_OTA_IMG_INVALID;
        test_ota(ESP_ERR_INVALID_STATE, 1, 0, 0);
    } else if (strcmp(scenario, "aborted") == 0) {
        image_state = ESP_OTA_IMG_ABORTED;
        test_ota(ESP_ERR_INVALID_STATE, 1, 0, 0);
    } else if (strcmp(scenario, "unknown-state") == 0) {
        image_state = (esp_ota_img_states_t)7;
        test_ota(ESP_ERR_INVALID_STATE, 1, 0, 0);
    } else if (strcmp(scenario, "slot-mismatch") == 0) {
        boot = &other_slot;
        test_ota(ESP_ERR_INVALID_STATE, 1, 1, 0);
    } else if (strcmp(scenario, "boot-missing") == 0) {
        boot = NULL;
        test_ota(ESP_ERR_INVALID_STATE, 1, 1, 0);
    } else if (strcmp(scenario, "running-missing") == 0) {
        running = NULL;
        test_ota(ESP_ERR_NOT_FOUND, 0, 0, 0);
    } else if (strcmp(scenario, "wrong-type") == 0) {
        running_slot.type = ESP_PARTITION_TYPE_DATA;
        test_ota(ESP_ERR_INVALID_STATE, 0, 0, 0);
    } else if (strcmp(scenario, "mark-failure") == 0) {
        mark_result = ESP_FAIL;
        test_ota(mark_result, 1, 1, 1);
    } else {
        assert(!"Unknown test scenario");
    }
    printf("Platform test passed: %s%s%s\n", scenario, argc > 2 ? " " : "", argc > 2 ? argv[2] : "");
    return 0;
}
