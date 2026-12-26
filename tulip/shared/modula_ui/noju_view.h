/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_VIEW_H
#define MODULA_NOJU_VIEW_H

#include "lvgl.h"

typedef struct {
    lv_obj_t *slider;
    lv_obj_t *value;
    lv_obj_t *reset;
} modula_noju_master_controls;

/* Build the 1024 x 600 view on the LVGL owner. Tone values are local to its
 * widgets. Return the existing platform master-volume controls for binding. */
bool modula_noju_view_create(lv_obj_t *screen, modula_noju_master_controls *master);

#endif
