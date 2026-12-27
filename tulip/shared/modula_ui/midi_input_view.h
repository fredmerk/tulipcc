/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MIDI_INPUT_VIEW_H
#define MODULA_MIDI_INPUT_VIEW_H

#include "lvgl.h"
#include "midi_inputs.h"

/* LVGL owner only. Refresh submits an asynchronous backend request. */
bool modula_midi_input_view_create(lv_obj_t *screen, lv_obj_t *button, lv_obj_t *channel,
                                   bool (*refresh)(void), bool (*select_input)(uint32_t, int),
                                   void (*select_channel)(unsigned));
void modula_midi_input_view_sync(const modula_midi_inputs *inputs,
                                 const modula_midi_change_status *status);
void modula_midi_channel_view_sync(uint8_t channel);

#endif
