/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "native_platform.h"
#include "native_storage.h"
#ifdef MODULA_PLAYABLE
#include "native_play.h"
#include "esp_heap_caps.h"
#endif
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

#if defined(MODULA_PLAY_WRITES) || defined(MODULA_TEST_NATIVE_STARTUP)
// Only the initial startup owner crosses this boundary, never audio recovery.
esp_err_t native_accept_writes(bool control, esp_err_t ui, bool audio) {
    if (ui != ESP_OK) return modula_platform_report_startup(MODULA_STARTUP_DISPLAY, ui);
    if (!audio) return modula_platform_report_startup(MODULA_STARTUP_AUDIO, ESP_FAIL);
    if (!control) return modula_platform_report_startup(MODULA_STARTUP_APPLICATION, ESP_FAIL);
    return modula_platform_confirm_boot();
}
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
#elif !defined(MODULA_PLAYABLE)
static const TickType_t audio_healthy_wait = portMAX_DELAY;
#endif

// Failed startup or terminal UI. Share the outstanding release budget.
static bool release_audio(amy_err_t result) {
    for (unsigned attempt = native_audio_release_attempts(); attempt < NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS; ++attempt) {
        if (result == AMY_ESP_ERR_DRIVER_STATE) return false;
        if (attempt) vTaskDelay(pdMS_TO_TICKS(AUDIO_RETRY_MS));
        result = native_audio_stop();
        if (result == AMY_OK) return true;
    }
    return false;
}

#endif

// A terminal UI fault takes priority over a simultaneous audio restart. Never restart the panel.
static void terminal_ui(bool audio_terminal) {
    esp_err_t cause = native_ui_fault();
    (void)modula_platform_report_startup(MODULA_STARTUP_DISPLAY, cause);
    bool audio_released = true;
    int audio_fault = 0;
#ifdef MODULA_NATIVE_AUDIO
    audio_fault = native_audio_first_fault();
    // A terminal backend has already spent its budget or lost ownership.
    audio_released = audio_terminal ? native_audio_get_state() == NATIVE_AUDIO_STOPPED
                                    : release_audio(amy_esp_audio_fault());
#else
    (void)audio_terminal;
#endif
    bool released = audio_released && native_ui_shutdown();
    native_ui_status ui = native_ui_get_status();
    printf("Native UI terminal cause=%d audio_fault=%d audio_released=%d panel=%d touch=%d released=%d\n",
           cause, audio_fault, audio_released, ui.display_released, ui.touch_released, released);
    if (released && unmount_storage(MODULA_STORAGE_USER, "vfs") &&
        unmount_storage(MODULA_STORAGE_SYSTEM, "system"))
        (void)modula_platform_cleanup_failed_startup();
}

#ifdef MODULA_PLAYABLE
#ifndef MODULA_PRODUCT
static void report_exit(const char *reason, amy_err_t recovery) {
    native_ui_status ui = native_ui_get_status();
    printf("Play exit reason=%s ui=%d panel=%d touch=%d audio=%d recovery=%d hold=%d "
           "moves_merged=%u touch_overflows=%u touch_resets=%u\n",
           reason, native_ui_fault(), ui.scanout_error, ui.touch_result, native_audio_first_fault(),
           recovery, play_stopping(), (unsigned)ui.moves_merged, (unsigned)ui.touch_overflows,
           (unsigned)ui.touch_resets);
    trs_midi_report();
}

#endif
#ifdef MODULA_PRODUCT
#include "product.h"
#include "esp_timer.h"
#include "esp_ota_ops.h"
static int64_t switching;
static void margins(const char *phase) {
    unsigned exec=MALLOC_CAP_EXEC|MALLOC_CAP_INTERNAL|MALLOC_CAP_32BIT;
    printf("MOD %s bank=%u internal=%u exec=%u largest=%u psram=%u stack=%u ui_stack=%u\n",phase,
        mx_current_bank(),(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_free_size(exec),(unsigned)heap_caps_get_largest_free_block(exec),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
        (unsigned)uxTaskGetStackHighWaterMark(NULL),
        display_handle?(unsigned)uxTaskGetStackHighWaterMark(display_handle):0);
    fflush(stdout);
}
static bool detach_view(void) {
    switching=esp_timer_get_time();
    return mx_screen_detach();
}
extern void play_module_route(midi_settings *,bool);
static bool streams;

static bool start_engine(void) {
    amy_err_t result=native_audio_start(xTaskGetCurrentTaskHandle(),AUDIO_FAULT_BIT);
    return result==AMY_OK;
}
static bool stop_engine(void) {
    if (streams && !play_quiesce(false)) return false;
    streams=false;
    bool ok=release_audio(amy_esp_audio_fault());
    if (!ok) puts("MOD stop failed");
    return ok;
}

static void own_audio(void) {
    const mx_device device={start_engine,stop_engine,play_panic,play_module_route,
                            xTaskGetCurrentTaskHandle(),detach_view,play_capture};
    bool confirmed=false;
    margins("boot");
    bool active=mx_boot(&native_preset_store,&device);
    bool prior=mx_playing();
    if (!prior) margins("maintenance");
    while (active && native_ui_fault()==ESP_OK && !play_stopping()) {
        if (mx_playing()) {
            if (native_audio_get_state()!=NATIVE_AUDIO_RUNNING) break;
            if (!streams && !mx_screen_ready()) { mx_tick(); vTaskDelay(1); continue; }
            if (!streams) {
                if (!confirmed && modula_platform_report_startup(MODULA_STARTUP_AUDIO,ESP_OK)!=ESP_OK)
                    break;
                streams=play_start();
                if (!streams || !play_services_ready()) break;
                if (!confirmed) {
                    if (native_accept_writes(play_services_ready(),native_ui_fault(),
                        native_audio_get_state()==NATIVE_AUDIO_RUNNING &&
                        native_audio_first_fault()==AMY_OK)!=ESP_OK) break;
                    confirmed=true;
                    const esp_partition_t *app=esp_ota_get_running_partition();
                    esp_ota_img_states_t state;
                    if (app && esp_ota_get_state_partition(app,&state)==ESP_OK)
                        printf("MOD confirmed %s state=%d\n",app->label,(int)state);
                }
                if (switching) printf("MOD switch_us=%u\n",(unsigned)(esp_timer_get_time()-switching));
                switching=0;
                margins("play");
            }
            play_service();
        } else if (mx_learning()) play_capture_poll();
        mx_tick();
        if (prior && !mx_playing()) {
            switching=0;
            margins("maintenance");
        }
        prior=mx_playing();
        uint32_t bits;
        xTaskNotifyWait(0,UINT32_MAX,&bits,1);
    }
    if (!active || !mx_shutdown() || !play_quiesce(true) || !play_drain() ||
        !trs_midi_stop() || !play_usb_stop() || !native_ui_shutdown() ||
        !unmount_storage(MODULA_STORAGE_USER,"vfs") ||
        !unmount_storage(MODULA_STORAGE_SYSTEM,"system")) {
        play_stop_failed();
        return;
    }
    puts("MOD stopped");
    fflush(stdout);
    if (confirmed) modula_platform_shutdown();
    else modula_platform_cleanup_failed_startup();
}
#else
static void own_audio(void) {
    amy_err_t recovery = AMY_OK;
    bool active = play_start();
#ifdef MODULA_PLAY_WRITES
    esp_err_t accepted = native_accept_writes(active && play_services_ready(),
                                              native_ui_fault(),
                                              native_audio_get_state() == NATIVE_AUDIO_RUNNING &&
                                              native_audio_first_fault() == AMY_OK);
    if (accepted != ESP_OK) {
        printf("Writes startup rejected (%d)\n", accepted);
        active = false; // Existing silence fence, drain and reverse-order shutdown.
    }
#endif
    bool terminal = false;
    while (active && native_ui_fault() == ESP_OK && !play_stopping()) {
        if (native_audio_get_state() != NATIVE_AUDIO_RUNNING) {
            if (!play_quiesce(false)) {
                play_stop_failed();
                report_exit("recovery-silence", recovery);
                puts("Play recovery retained: silence not confirmed");
                return;
            }
            while (!play_drain()) vTaskDelay(1);
            active = false;
            while (native_ui_fault() == ESP_OK && !play_stopping()) {
                recovery = native_audio_recover();
                if (recovery == AMY_OK) {
                    if (native_ui_fault() == ESP_OK && !play_stopping()) active = play_start();
                    break;
                }
                terminal = recovery == NATIVE_AUDIO_ERR_TERMINAL || recovery == AMY_ESP_ERR_DRIVER_STATE;
                if (terminal) break;
                // Ordinary notifications must not consume a retry early.
                vTaskDelay(pdMS_TO_TICKS(AUDIO_RETRY_MS));
            }
            continue;
        }
        if (play_service()) continue;
        uint32_t events;
        TickType_t timeout = play_control_pending() ? pdMS_TO_TICKS(2) : portMAX_DELAY;
#ifdef NOJU_SOUND_TRIAL
#ifdef MODULA_LIVE_TRIAL
        // A five-tick retry can repeatedly land inside the render lock.
        if (play_trial_active()) timeout = pdMS_TO_TICKS(play_trial_wait_ms());
#else
        if (play_trial_active()) timeout = pdMS_TO_TICKS(5);
#endif
#endif
        xTaskNotifyWait(0, UINT32_MAX, &events, timeout);
    }
    const char *reason = native_ui_fault() != ESP_OK ? "ui-fault" : terminal ? "audio-terminal" :
                         play_stopping() ? "hold-stop" : "play-start";
    bool silent = play_quiesce(true);
    report_exit(reason, recovery);
    if (!silent) {
        play_stop_failed();
        puts("Play stopped with unconfirmed silence. Retaining dependencies.");
        return;
    }
    // The renderer is silent. Never release the session under a late writer.
    while (!play_drain()) vTaskDelay(1);
    bool audio = terminal ? native_audio_get_state() == NATIVE_AUDIO_STOPPED
                          : release_audio(amy_esp_audio_fault());
    bool trs = trs_midi_stop();
#ifdef NOJU_SOUND_TRIAL
    extern void sound_probe_report(void);
    if (audio) {
        printf("Sound gesture steps=%u\n", play_trial_steps());
#ifdef MODULA_LIVE_TRIAL
        play_trial_report();
#endif
        sound_probe_report();
    }
#endif
    bool usb = play_usb_stop();
    printf("Play end audio=%d usb=%d first_fault=%d trs=%d main_stack_free=%u internal_heap_low=%u\n",
           audio, usb, native_audio_first_fault(), trs, (unsigned)uxTaskGetStackHighWaterMark(NULL),
           (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (terminal || !active) modula_platform_report_startup(MODULA_STARTUP_AUDIO, ESP_FAIL);
    if (native_ui_fault() != ESP_OK) modula_platform_report_startup(MODULA_STARTUP_DISPLAY, native_ui_fault());
    if (audio && usb && trs && native_ui_shutdown() &&
        unmount_storage(MODULA_STORAGE_USER, "vfs") &&
        unmount_storage(MODULA_STORAGE_SYSTEM, "system")) {
        esp_err_t result = modula_platform_ready() ? modula_platform_shutdown()
                                                  : modula_platform_cleanup_failed_startup();
        printf("Play platform shutdown result=%d\n", result);
    } else {
        play_stop_failed();
        puts("Play shutdown unconfirmed. Retaining dependencies.");
    }
}
#endif
#else
// The main task still owns the UI after audio recovery ends. Notifications
// can include a stale backend bit, so only the sticky UI error ends the wait.
static void supervise_ui_only(void) {
    while (native_ui_fault() == ESP_OK) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    terminal_ui(true);
}

#ifdef MODULA_NATIVE_AUDIO
static void own_audio(void) {
    TickType_t wait = audio_healthy_wait;
    for (;;) {
        if (native_ui_fault() != ESP_OK) {
            terminal_ui(false);
            return;
        }
        uint32_t events = 0;
        BaseType_t notified = xTaskNotifyWait(0, AUDIO_FAULT_BIT, &events, wait);
        if (native_ui_fault() != ESP_OK) {
            terminal_ui(false);
            return;
        }
        if (notified == pdTRUE && !(events & AUDIO_FAULT_BIT)) continue;
#ifdef MODULA_NATIVE_VALIDATION
        if (notified != pdTRUE && wait == audio_healthy_wait &&
            amy_esp_audio_status() == AMY_OK) {
            native_validation_report();
#ifdef MODULA_NATIVE_QUALIFICATION
            if (native_qualification_poll()) {
                amy_err_t audio = native_audio_stop();
                bool ui_released = audio == AMY_OK && native_ui_shutdown();
                if (native_ui_fault() != ESP_OK)
                    printf("Native UI fault during stop cause=%d\n", native_ui_fault());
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
        native_qualification_after_recovery();
        printf("B3C qualification recovery result=%d state=%d first_fault=%d elapsed_us=%u\n",
               result, (int)native_audio_get_state(), native_audio_first_fault(),
               (unsigned)esp_timer_get_time() - recovery_start);
#endif
        bool ended = result == NATIVE_AUDIO_ERR_TERMINAL || result == AMY_ESP_ERR_DRIVER_STATE;
        if (native_ui_fault() != ESP_OK) {
            terminal_ui(ended);
            return;
        }
        if (ended) break;
        wait = result == AMY_OK ? audio_healthy_wait : pdMS_TO_TICKS(AUDIO_RETRY_MS);
    }
    printf("Native audio recovery ended after fault %d (%s)\n", native_audio_first_fault(),
           native_audio_get_state() == NATIVE_AUDIO_RETAINED ? "resources retained" : "released");
    (void)modula_platform_report_startup(MODULA_STARTUP_AUDIO, ESP_FAIL);
    supervise_ui_only();
}
#endif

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
#ifdef MODULA_PROBE_BOOT
        extern bool native_module_probe(void);
        if (!native_module_probe()) {
            puts("MX failed, retaining dependencies. Reset for rollback.");
            return ESP_FAIL;
        }
#endif
#ifdef MODULA_PLAYABLE
        play_init();
#endif
        err = native_ui_startup(&quiesced);
    }
#if defined(MODULA_NATIVE_AUDIO) && !defined(MODULA_PRODUCT)
    if (err == ESP_OK && native_ui_fault() == ESP_OK) {
#ifdef MODULA_NATIVE_VALIDATION
        native_validation_heap("platform-storage-display-touch-ready");
#endif
#ifdef MODULA_NATIVE_QUALIFICATION
        // Factory recalls must never update the player's last-used slot.
        modula_noju_storage(NULL);
        puts("B3C-RESUME-001 NOJU lab: volatile presets, manual notes");
#elif !defined(MODULA_PLAYABLE)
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
    if (result == ESP_OK && native_ui_fault() != ESP_OK) {
        terminal_ui(false);
    } else if (result == ESP_OK) {
#ifdef MODULA_NATIVE_AUDIO
#ifdef MODULA_PRODUCT
        puts("Modular storage and display ready. Audio and confirmation pending.");
#else
        puts("Modula platform, storage, display, touch and audio ready. Remaining startup pending.");
#endif
#ifdef MODULA_NATIVE_VALIDATION
        native_validation_report();
#ifndef MODULA_NATIVE_QUALIFICATION
        native_validation_note();
#endif
#endif
        own_audio();
#else
        puts("Modula platform, storage, display and touch ready. Remaining startup pending.");
        supervise_ui_only();
#endif
    } else {
        printf("Modula startup failed (%d)\n", result);
    }

    // Keep the SDK main task as the serialized storage/startup owner.
    // Future startup stages continue here before parking the owner.
    for (;;) vTaskSuspend(NULL);
}
