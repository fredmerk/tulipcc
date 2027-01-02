/* SPDX-License-Identifier: MIT */
#pragma once
#include "product.h"
#include "modula_ui/header.h"

bool mx_preset_view_create(lv_obj_t *root, modula_header *bar, const mx_view *view,
                           bool (*submit)(unsigned, unsigned, const char *, bool));
void mx_preset_view_sync(bool waiting);
void mx_preset_view_close(void);
bool mx_preset_view_key(const char *text, int key);
