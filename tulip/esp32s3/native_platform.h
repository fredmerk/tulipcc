/* SPDX-License-Identifier: MIT */
#ifndef MODULA_ESP32_NATIVE_PLATFORM_H
#define MODULA_ESP32_NATIVE_PLATFORM_H

#include <stdbool.h>
#include "esp_err.h"

/* Report only after the named service has actually initialized and passed
 * its startup check. Task creation alone is insufficient for readiness. */
typedef enum {
    MODULA_STARTUP_DISPLAY = 1u << 0,        // Display buffers and panel ready.
    MODULA_STARTUP_AUDIO = 1u << 1,          // I2S and AMY render ready.
    MODULA_STARTUP_MIDI = 1u << 2,           // Native MIDI service ready.
    MODULA_STARTUP_USB_HOST = 1u << 3,       // Host and client initialized.
    MODULA_STARTUP_TOUCH = 1u << 4,          // Touch controller initialized.
    MODULA_STARTUP_SYSTEM_STORAGE = 1u << 5, // System volume mounted.
    MODULA_STARTUP_USER_STORAGE = 1u << 6,   // User volume mounted.
    MODULA_STARTUP_APPLICATION = 1u << 7,    // Native UI and instrument ready.
} modula_startup_check;

/* One serialized native startup owner calls these functions. Initialize the
 * platform once, then report the individual required checks. An initialization
 * or reported service failure is latched until reboot. No automatic recovery
 * or erasure is attempted. A readiness query is free of device I/O. */
esp_err_t modula_platform_init(void);
esp_err_t modula_platform_report_startup(modula_startup_check check, esp_err_t result);
bool modula_platform_ready(void);

/* The startup owner calls this after a latched failure, once dependent
 * services are quiescent. Release only the event loop it created and the NVS
 * it initialized. Report cleanup errors separately; the original failure
 * stays latched. The startup owner must exclusively own NVS initialization. */
esp_err_t modula_platform_cleanup_failed_startup(void);

/* Terminal orderly shutdown. The same owner must first stop all dependent
 * services and unmount storage. Readiness is revoked before releasing owned
 * resources. Retry a release failure once its cause is resolved. Restart
 * requires a reboot. Failed startup has its own cleanup entry point. */
esp_err_t modula_platform_shutdown(void);

/* Accept the boot only after all required checks succeed. Pending OTA images
 * are confirmed using the existing ESP-IDF API. Already-valid images and
 * factory/test applications succeed without a confirmation write. Failures
 * are explicit; the startup owner must keep OTA selection changes serialized
 * until this operation completes. Repeated successful calls are idempotent. */
esp_err_t modula_platform_confirm_boot(void);

#endif
