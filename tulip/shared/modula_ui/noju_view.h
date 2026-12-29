/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_VIEW_H
#define MODULA_NOJU_VIEW_H

#include "lvgl.h"
#include "noju_control.h"

/* All functions run on the LVGL owner. Only snapshots update readouts. */
bool modula_noju_view_key(const char *text, int key);
/* Optional producer gate. NULL uses the LVGL shield for desktop input. */
bool modula_noju_view_create(lv_obj_t *screen, lv_obj_t **midi_input, lv_obj_t **midi_channel,
                             void (*panic)(void), void (*gate_touch)(bool loading));
bool modula_noju_view_loading(void);
/* NULL cancels an outstanding transaction when the owner goes offline. */
void modula_noju_view_sync(const noju_control_snapshot *state);
bool modula_noju_view_take_request(noju_control_request *request);

#endif
