/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MIDI_INPUTS_H
#define MODULA_MIDI_INPUTS_H

#include <stdint.h>

enum { MODULA_MIDI_NAME_BYTES = 128, MODULA_MIDI_INPUT_LIMIT = 32 };
enum { MODULA_MIDI_OMNI = 0, MODULA_MIDI_DEFAULT_CHANNEL = 1, MODULA_MIDI_LAST_CHANNEL = 16 };

typedef enum {
    MODULA_MIDI_UNASSIGNED,
    MODULA_MIDI_ACTIVE,
    MODULA_MIDI_UNAVAILABLE,
} modula_midi_input_state;

/* Ordinals describe this scan only. Names are NUL-terminated UTF-8.
 * A blank name means the port could not be queried. The active name comes
 * from the opened session. Revision zero means no completed scan. */
typedef struct {
    uint32_t revision;
    unsigned total;
    char names[MODULA_MIDI_INPUT_LIMIT][MODULA_MIDI_NAME_BYTES];
    char active_name[MODULA_MIDI_NAME_BYTES];
} modula_midi_inputs;

#endif
