/* SPDX-License-Identifier: MIT */
#include "midi_settings.h"
#include "record.h"
#include <string.h>

// MM, version, channel, transport, label bytes, identity units (LE16).
// The variable payload is followed by the same checksum used for bank records.
enum { HEADER = 8, CHECK = 4, WINMM = 1,
       MAX_BYTES = HEADER + (MIDI_ID_UNITS - 1) * 2 + MODULA_MIDI_NAME_BYTES - 1 + CHECK };

static bool valid(const midi_settings *s, size_t units, size_t label) {
    if (s->r11_source && (units || s->r11_source < MIDI_R11_TRS ||
                          s->r11_source > MIDI_R11_UNASSIGNED)) return false;
    if (s->channel > MODULA_MIDI_LAST_CHANNEL || units >= MIDI_ID_UNITS ||
        label >= sizeof(s->label) || (!units != !label)) return false;
    for (size_t i = 0; i < label; ++i)
        if ((unsigned char)s->label[i] < 32) return false;
    for (size_t i = 0; i < units; ++i) {
        uint16_t c = s->id[i];
        if (!c) return false;
        if (c >= 0xd800 && c <= 0xdfff) {
            if (c >= 0xdc00 || ++i == units || s->id[i] < 0xdc00 || s->id[i] > 0xdfff)
                return false;
        }
    }
    return true;
}

preset_result midi_settings_load(const preset_store *store, midi_settings *out) {
    *out = (midi_settings){.channel = MODULA_MIDI_DEFAULT_CHANNEL};
    if (!store) return PRESET_EMPTY;
    uint8_t bytes[MAX_BYTES + 1], check[CHECK];
    size_t n = 0;
    preset_result result = store->read(MIDI_SETTINGS_FILE, bytes, sizeof(bytes), &n);
    if (result != PRESET_OK) return result;
    if (n < HEADER + CHECK || n > MAX_BYTES || memcmp(bytes, "MM", 2)) return PRESET_CORRUPT;
    if (bytes[2] != 1) return PRESET_INCOMPATIBLE;
    size_t units = bytes[6] + 256u * bytes[7], label = bytes[5];
    if ((bytes[4] == WINMM) != (units != 0) || units >= MIDI_ID_UNITS || label >= sizeof(out->label) ||
        n != HEADER + units * 2 + label + CHECK) return PRESET_CORRUPT;
    record_put32(check, record_checksum(bytes, n - CHECK));
    if (memcmp(check, bytes + n - CHECK, CHECK)) return PRESET_CORRUPT;
    out->channel = bytes[3];
    out->r11_source = units ? MIDI_R11_DEFAULT : bytes[4];
    for (size_t i = 0; i < units; ++i)
        out->id[i] = bytes[HEADER + i * 2] | (bytes[HEADER + i * 2 + 1] << 8);
    memcpy(out->label, bytes + HEADER + units * 2, label);
    if (valid(out, units, label)) return PRESET_OK;
    *out = (midi_settings){.channel = MODULA_MIDI_DEFAULT_CHANNEL};
    return PRESET_CORRUPT;
}

bool midi_settings_write(const preset_store *store, const midi_settings *s) {
    size_t units = 0, label = 0;
    while (units < MIDI_ID_UNITS && s->id[units]) ++units;
    while (label < sizeof(s->label) && s->label[label]) ++label;
    if (!store || !valid(s, units, label)) return false;
    uint8_t bytes[MAX_BYTES] = {'M','M',1,s->channel,units ? WINMM : s->r11_source,
                                (uint8_t)label,(uint8_t)units,(uint8_t)(units >> 8)};
    for (size_t i = 0; i < units; ++i) {
        bytes[HEADER + i * 2] = (uint8_t)s->id[i];
        bytes[HEADER + i * 2 + 1] = (uint8_t)(s->id[i] >> 8);
    }
    size_t n = HEADER + units * 2;
    memcpy(bytes + n, s->label, label);
    n += label;
    record_put32(bytes + n, record_checksum(bytes, n));
    return store->replace(MIDI_SETTINGS_FILE, bytes, n + CHECK);
}

bool midi_preferences_stage(midi_preferences *p) {
    if (!p->pending) return false;
    p->snapshot = p->current;
    p->pending = p->ok = false;
    return true;
}

void midi_preferences_complete(midi_preferences *p) {
    // If the player returned to the in-flight choice, a successful commit
    // already covers it. Never replace current from a completion.
    if (p->ok && p->current.channel == p->snapshot.channel &&
        p->current.r11_source == p->snapshot.r11_source &&
        !memcmp(p->current.id, p->snapshot.id, sizeof(p->current.id))) p->pending = false;
    if (!p->pending) p->failed = !p->ok;
}
