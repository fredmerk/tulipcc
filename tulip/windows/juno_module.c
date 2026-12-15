/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "amy.h"
#include "amy_connector.h"

enum { JUNO_CHANNEL = 1 };

static bool juno_init(unsigned char *state) {
    *state = JUNO_CHANNEL;
    return true;
}

static bool juno_has_voices(uint8_t channel) {
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    if (instrument_get_num_voices(channel, voices) != TULIP_JUNO_VOICES) return false;
    // osc_to_voice is allocated by AMY's patch init and cleared on its deinit.
    if (osc_to_voice == NULL) return false;

    // AMY can register a voice even when no oscillator block was available for it.
    for (size_t voice = 0; voice < TULIP_JUNO_VOICES; ++voice) {
        size_t osc = 0;
        while (osc < AMY_OSCS && osc_to_voice[osc] != voices[voice]) ++osc;
        if (osc == AMY_OSCS) return false;
    }
    return true;
}

static void juno_release(uint8_t channel) {
    amy_event event = amy_default_event();
    event.synth = channel;
    event.num_voices = 0;
    amy_add_event(&event);
}

static bool juno_activate(unsigned char *state) {
    uint8_t channel = *state;
    amy_grab_render_lock();
    bool activated = false;
    if (!instrument_number_exists(channel, NULL)) {
        tulip_start_juno(channel);
        activated = juno_has_voices(channel);
        if (!activated) juno_release(channel);
    }
    amy_release_render_lock();
    return activated;
}

static void juno_deactivate(unsigned char *state) {
    amy_grab_render_lock();
    juno_release(*state);
    amy_release_render_lock();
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
