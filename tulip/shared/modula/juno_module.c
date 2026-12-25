/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "amy.h"
#include "amy_connector.h"

enum { JUNO_CHANNEL = 1 };
enum { JUNO_OSCS_PER_VOICE = 6 };
extern uint16_t *voice_to_base_osc;
/* Far above one render block on either target, but bounded for the control
 * owner when a render worker stalls while holding the render lock. */
enum { JUNO_LOCK_TIMEOUT_MS = 100 };

static bool juno_init(unsigned char *state) {
    *state = JUNO_CHANNEL;
    return true;
}

static bool juno_has_voices(uint8_t channel) {
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    if (instrument_get_num_voices(channel, voices) != TULIP_JUNO_VOICES) return false;
    // osc_to_voice is allocated by AMY's patch init and cleared on its deinit.
    if (osc_to_voice == NULL || voice_to_base_osc == NULL ||
        instrument_get_oscs_per_voice(channel) != JUNO_OSCS_PER_VOICE) return false;

    // AMY can register a voice even when no oscillator block was available for it.
    for (size_t voice = 0; voice < TULIP_JUNO_VOICES; ++voice) {
        uint16_t id = voices[voice];
        if (id >= amy_global.config.max_voices) return false;
        for (size_t prior = 0; prior < voice; ++prior) {
            if (voices[prior] == id) return false;
        }
        size_t base = voice_to_base_osc[id];
        if (base + JUNO_OSCS_PER_VOICE > AMY_OSCS) return false;
        for (size_t osc = 0; osc < AMY_OSCS; ++osc) {
            bool in_block = osc >= base && osc < base + JUNO_OSCS_PER_VOICE;
            if ((osc_to_voice[osc] == id) != in_block) return false;
        }
    }
    return true;
}

static void juno_load_initial_patch(uint8_t channel) {
    /* Modula-authored initialization patch (MIT). A single sine at 0.30 gain,
     * 12 ms attack, 90 ms decay to 0.78 sustain and 110 ms release. The silent
     * oscillator at index 5 reserves the existing six-oscillator voice. */
    char patch[] = "v0w0a0.30A12,1,90,0.78,110,0Zv5w0a0Z";
    amy_event event = amy_default_event();
    event.synth = channel;
    event.num_voices = TULIP_JUNO_VOICES;
    patches_store_patch(&event, patch);
    if (AMY_IS_SET(event.patch_number)) amy_add_event(&event);
}

static void juno_release(uint8_t channel) {
    amy_event event = amy_default_event();
    event.synth = channel;
    event.num_voices = 0;
    amy_add_event(&event);
}

static bool juno_activate(unsigned char *state) {
    uint8_t channel = *state;
    // The render lock exists only while the core is initialized. The pin
    // keeps ESP core teardown away until this instrument is released.
    if (amy_core_pin() != AMY_OK) return false;
    if (!amy_try_grab_render_lock(JUNO_LOCK_TIMEOUT_MS)) {
        amy_core_unpin();
        return false;
    }
    bool activated = false;
    if (!instrument_number_exists(channel, NULL)) {
        juno_load_initial_patch(channel);
        activated = juno_has_voices(channel);
        if (!activated) juno_release(channel);
    }
    amy_release_render_lock();
    if (!activated) amy_core_unpin();
    return activated;
}

static bool juno_deactivate(unsigned char *state) {
    // The active pin keeps the core and its render lock valid here.
    if (!amy_try_grab_render_lock(JUNO_LOCK_TIMEOUT_MS)) return false;
    juno_release(*state);
    amy_release_render_lock();
    amy_core_unpin();
    return true;
}

static void juno_deinit(unsigned char *state) {
    // AMY owns the voices for the active lifetime. The slot owns the channel byte.
    (void)state;
}

const modula_module_descriptor modula_juno_module = {
    .identifier = "juno",
    .name = "Juno-6",
    .version = "1",
    .state_size = sizeof(unsigned char),
    .state_alignment = 1,
    .init = juno_init,
    .deinit = juno_deinit,
    .activate = juno_activate,
    .deactivate = juno_deactivate,
};
