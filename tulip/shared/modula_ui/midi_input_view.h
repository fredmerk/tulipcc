/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MIDI_INPUT_VIEW_H
#define MODULA_MIDI_INPUT_VIEW_H

#include "lvgl.h"
#include "midi_inputs.h"

/* LVGL owner only. Refresh submits an asynchronous backend request. */
bool modula_midi_input_view_create(lv_obj_t *screen, lv_obj_t *button, bool (*refresh)(void));
void modula_midi_input_view_sync(const modula_midi_inputs *inputs, modula_midi_input_state state,
                                 int port, bool discovery_ready);

#endif
