/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MIDI_INPUTS_H
#define MODULA_MIDI_INPUTS_H

#include <stdbool.h>
#include <stdint.h>

enum { MODULA_MIDI_NAME_BYTES = 128, MODULA_MIDI_INPUT_LIMIT = 32 };
enum { MODULA_MIDI_OMNI = 0, MODULA_MIDI_DEFAULT_CHANNEL = 1, MODULA_MIDI_LAST_CHANNEL = 16 };

typedef enum {
    MODULA_MIDI_UNASSIGNED,
    MODULA_MIDI_ACTIVE,
    MODULA_MIDI_UNAVAILABLE,
} modula_midi_input_state;

typedef enum {
    MODULA_MIDI_CHANGE_IDLE, MODULA_MIDI_CHANGE_PENDING, MODULA_MIDI_CHANGE_APPLIED,
    MODULA_MIDI_CHANGE_STALE, MODULA_MIDI_CHANGE_DRIVER_FAILED,
    MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED, MODULA_MIDI_CHANGE_CANCELLED,
    MODULA_MIDI_CHANGE_DISCONNECTED
} modula_midi_change_result;

typedef struct {
    modula_midi_change_result result;
    int requested_port, active_port;
    uint32_t active_revision; /* Catalog that acknowledged the indexed selection, if known. */
    modula_midi_input_state active_state;
    bool ready, preferred_available, settings_failed;
    char preferred[MODULA_MIDI_NAME_BYTES];
} modula_midi_change_status;

/* Ordinals describe this scan only. Names are NUL-terminated UTF-8.
 * A blank name means the port could not be queried. The active name comes
 * from the opened session. Revision zero means no completed scan. */
typedef struct {
    uint32_t revision;
    unsigned total;
    uint32_t blocked; // Rows without a unique usable identity
    char names[MODULA_MIDI_INPUT_LIMIT][MODULA_MIDI_NAME_BYTES];
    char active_name[MODULA_MIDI_NAME_BYTES];
} modula_midi_inputs;

#endif
