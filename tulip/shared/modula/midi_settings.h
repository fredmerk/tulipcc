/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MIDI_SETTINGS_H
#define MODULA_MIDI_SETTINGS_H
#include "preset.h" // Existing bounded file callbacks only.
#include "../modula_ui/midi_inputs.h"

enum { MIDI_ID_UNITS = 512 };
// MM v1 transport 0 is channel-only, 1 carries a WinMM identity.
enum { MIDI_R11_DEFAULT = 0, MIDI_R11_TRS = 2, MIDI_R11_USB, MIDI_R11_UNASSIGNED };
typedef struct {
    uint8_t channel;
    uint8_t r11_source;
    uint16_t id[MIDI_ID_UNITS]; // WinMM interface, UTF-16, never an ordinal
    char label[MODULA_MIDI_NAME_BYTES]; // Display only
} midi_settings;

#define MIDI_SETTINGS_FILE "midi-v1.bin"
preset_result midi_settings_load(const preset_store *store, midi_settings *out);
bool midi_settings_write(const preset_store *store, const midi_settings *value);

// The control owner serializes updates to current and pending. After staging,
// only the storage worker reads snapshot and writes ok, until completion.
typedef struct {
    midi_settings current, snapshot;
    bool pending, failed, ok;
} midi_preferences;
bool midi_preferences_stage(midi_preferences *p);
void midi_preferences_complete(midi_preferences *p);
#endif
