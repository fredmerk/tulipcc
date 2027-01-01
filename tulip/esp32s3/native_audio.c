/* SPDX-License-Identifier: MIT */
#include "native_audio.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "modula/module.h"
#include "modula/noju_presets.h"
#include "native_ui.h"
#include "pins.h"

_Static_assert(CONFIG_I2S_LRCLK >= 0 && CONFIG_I2S_BCLK >= 0 && CONFIG_I2S_DOUT >= 0,
               "Native audio requires the board's I2S output pins");

struct fault_target {
    TaskHandle_t task;
    uint32_t bits;
};

static struct fault_target fault_target;
static native_audio_state state = NATIVE_AUDIO_STOPPED;
static bool want_running, terminal;
static bool backend_owned, module_loaded, module_active;
static amy_err_t first_fault = AMY_OK;
static unsigned restarts, release_attempts;

// Runs on an AMY audio task, once per backend start: notify only.
static void notify_owner(amy_err_t fault, void *context) {
    (void)fault;
    const struct fault_target *target = context;
    xTaskNotify(target->task, target->bits, eSetBits);
}

static amy_config_t native_config(void) {
    amy_config_t config = amy_default_config();
    config.amy_external_overload_hook = amy_esp_audio_overload;
    config.audio = AMY_AUDIO_IS_I2S;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = 1;
    config.platform.multithread = 1;
    config.features.audio_in = 0;
    config.features.default_synths = 0;
    config.features.startup_bleep = 0;
    config.i2s_lrc = CONFIG_I2S_LRCLK;
    config.i2s_bclk = CONFIG_I2S_BCLK;
    config.i2s_dout = CONFIG_I2S_DOUT;
    config.i2s_din = CONFIG_I2S_DIN;
    config.i2s_mclk = CONFIG_I2S_MCLK;
    return config;
}

#ifndef MODULA_PRODUCT
static bool find_instrument(size_t *index) {
    for (size_t i = 0; i < modula_module_count(); ++i) {
        const modula_module_descriptor *module = modula_module_at(i);
        if (module && !strcmp(module->identifier, "noju")) {
            *index = i;
            return true;
        }
    }
    return false;
}

static void deactivate_instrument(void) {
    // Bounded by the instrument's render-lock timeout. On failure the module
    // stays active and keeps its core pin.
    if (module_active && modula_module_deactivate() == MODULA_MODULE_OK) module_active = false;
}

#else
static void deactivate_instrument(void) {}
#endif

// Releases in dependency order and keeps whatever cannot be confirmed.
static amy_err_t release_all(void) {
    amy_err_t result = AMY_OK;
    // First while the render task can still apply the instrument release.
    deactivate_instrument();
    if (backend_owned) {
        result = amy_esp_audio_stop();
        if (result == AMY_OK) backend_owned = false;
    }
    // With both audio tasks deleted, nothing else holds the render lock.
    if (module_active && !amy_esp_platform_owned()) deactivate_instrument();
#ifndef MODULA_PRODUCT
    if (!module_active && module_loaded && modula_module_unload() == MODULA_MODULE_OK) {
        module_loaded = false;
    }
#endif
    if (backend_owned && !module_active && !amy_esp_platform_owned()) {
        result = amy_esp_audio_stop();  // The core is no longer pinned.
        if (result == AMY_OK) backend_owned = false;
    }
    if (!backend_owned && !module_loaded) return AMY_OK;
    if (result == AMY_ESP_ERR_DRIVER_STATE) terminal = true;
    return result != AMY_OK ? result : AMY_CORE_ERR_BUSY;
}

static amy_err_t start_once(void) {
#ifndef MODULA_PRODUCT
    size_t index;
    if (!find_instrument(&index)) return NATIVE_AUDIO_ERR_MODULE;
#endif
    amy_err_t result = amy_esp_audio_set_fault_notifier(notify_owner, &fault_target);
    if (result != AMY_OK) return result;
    result = amy_esp_audio_start(native_config());
    if (result != AMY_OK) {
        // A failed start released everything or retains an unconfirmed backend.
        backend_owned = amy_esp_platform_owned();
        state = backend_owned ? NATIVE_AUDIO_RETAINED : NATIVE_AUDIO_STOPPED;
        // Ambiguous driver ownership needs external recovery, not a retry.
        if (result == AMY_ESP_ERR_DRIVER_STATE) terminal = true;
        return result;
    }
    backend_owned = true;
#ifndef MODULA_PRODUCT
    modula_module_result module = modula_module_load(index);
    if (module == MODULA_MODULE_OK) {
        module_loaded = true;
        module = modula_module_activate();
        if (module == MODULA_MODULE_OK) module_active = true;
    }
    if (module != MODULA_MODULE_OK) {
        amy_err_t cleanup = release_all();
        state = cleanup == AMY_OK ? NATIVE_AUDIO_STOPPED : NATIVE_AUDIO_RETAINED;
        return cleanup == AMY_OK ? NATIVE_AUDIO_ERR_MODULE : cleanup;
    }
#endif
    // A fault may have arrived while the control owner was activating.
    state = NATIVE_AUDIO_RUNNING;
    return native_ui_fault() == ESP_OK ? amy_esp_audio_status() : NATIVE_AUDIO_ERR_TERMINAL;
}

amy_err_t native_audio_start(TaskHandle_t owner, uint32_t fault_bits) {
    if (state != NATIVE_AUDIO_STOPPED) return AMY_CORE_ERR_BUSY;
    if (native_ui_fault() != ESP_OK) return NATIVE_AUDIO_ERR_TERMINAL;
    if (!owner || !fault_bits) return AMY_ESP_ERR_CONFIG;
    fault_target.task = owner;
    fault_target.bits = fault_bits;
#ifndef MODULA_PRODUCT
    modula_noju_resume_on_activation(false);
#endif
    want_running = true;
    terminal = false;
    first_fault = AMY_OK;
    restarts = 0;
    release_attempts = 0;
    return start_once();
}

amy_err_t native_audio_recover(void) {
    if (!want_running) return AMY_OK;
    if (terminal) return NATIVE_AUDIO_ERR_TERMINAL;
    amy_err_t fault = amy_esp_audio_fault();
    if (state == NATIVE_AUDIO_RUNNING && fault == AMY_OK && native_ui_fault() == ESP_OK) return AMY_OK;  // Stale wake.
    if (first_fault == AMY_OK && fault != AMY_OK) {
        first_fault = fault;
        printf("Native audio fault %d; releasing audio\n", fault);
    }
    // Activation consumes the RAM selection before backend health is known.
    // Re-arm on each fault of an active instance, regardless of fault order.
#ifndef MODULA_PRODUCT
    if (state == NATIVE_AUDIO_RUNNING && module_active && fault != AMY_OK)
        modula_noju_resume_on_activation(true);
#endif
    if (state != NATIVE_AUDIO_STOPPED) {
        if (release_attempts >= NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS) {
            terminal = true;
            return NATIVE_AUDIO_ERR_TERMINAL;
        }
        ++release_attempts;
        amy_err_t result = release_all();
        if (result != AMY_OK) {
            state = NATIVE_AUDIO_RETAINED;
            return result;
        }
        state = NATIVE_AUDIO_STOPPED;
        release_attempts = 0;
    }
    if (native_ui_fault() != ESP_OK || restarts >= NATIVE_AUDIO_MAX_RESTARTS) {
        terminal = true;
        return NATIVE_AUDIO_ERR_TERMINAL;
    }
    ++restarts;
    return start_once();
}

unsigned native_audio_release_attempts(void) {
    return release_attempts;
}

amy_err_t native_audio_stop(void) {
    if (state == NATIVE_AUDIO_RUNNING && first_fault == AMY_OK) first_fault = amy_esp_audio_fault();
    want_running = false;
#ifndef MODULA_PRODUCT
    modula_noju_resume_on_activation(false);
#endif
    if (state == NATIVE_AUDIO_STOPPED) return AMY_OK;
    amy_err_t result = release_all();
    state = result == AMY_OK ? NATIVE_AUDIO_STOPPED : NATIVE_AUDIO_RETAINED;
    return result;
}

native_audio_state native_audio_get_state(void) {
    if (state == NATIVE_AUDIO_RUNNING && (amy_esp_audio_status() != AMY_OK || native_ui_fault() != ESP_OK))
        return NATIVE_AUDIO_FAULTED;
    return state;
}

amy_err_t native_audio_first_fault(void) {
    return first_fault == AMY_OK && state == NATIVE_AUDIO_RUNNING ? amy_esp_audio_fault() : first_fault;
}
