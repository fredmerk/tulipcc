/* SPDX-License-Identifier: MIT */
#ifndef MODULA_SESSION_H
#define MODULA_SESSION_H
#include "module_v1.h"
#include "modula/midi_settings.h"

typedef struct {
    midi_settings route;
    uint8_t controls[128]; /* parameter ID for each CC, zero means unassigned */
} mx_mapping;

/* Serialized storage owner only. Neither path updates startup preferences. */
bool mx_save_session(const preset_store *, const mx_mapping *, const modula_sound_v1 *);
bool mx_load_session(const preset_store *, mx_mapping *, modula_sound_v1 *, uint32_t identity);
#endif
