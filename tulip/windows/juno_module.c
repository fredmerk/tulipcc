/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "amy.h"
#include "amy_connector.h"

enum { JUNO_CHANNEL = 1 };

static bool juno_init(unsigned char *state) {
    if (instrument_number_exists(JUNO_CHANNEL, NULL)) return false;
    *state = JUNO_CHANNEL;
    return true;
}

static void juno_activate(unsigned char *state) {
    amy_grab_render_lock();
    tulip_start_juno(*state);
    amy_release_render_lock();
}

static void juno_deactivate(unsigned char *state) {
    amy_event event = amy_default_event();
    event.synth = *state;
    event.num_voices = 0;
    amy_grab_render_lock();
    amy_add_event(&event);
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
