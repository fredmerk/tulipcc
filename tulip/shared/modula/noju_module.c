/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"
#include "amy_voice_control.h"
#include <stdio.h>
#include <string.h>

#ifndef NOJU_SMOOTH_MS
#define NOJU_SMOOTH_MS 100
#endif
_Static_assert(NOJU_SMOOTH_MS > 0 && NOJU_SMOOTH_MS <= UINT16_MAX, "Invalid ramp duration");
static const amy_voice_layout layout = {
    .channel = 1, .voices = NOJU_VOICE_COUNT, .stride = 6,
    .offsets = {0, 5}, .smooth_ms = NOJU_SMOOTH_MS
};
static const amy_wire_wave wire_wave[] = {AMY_WIRE_SINE, AMY_WIRE_TRIANGLE, AMY_WIRE_PULSE};

typedef struct {
    unsigned wave, hz, gain, pan, cutoff;
} noju_tone;

enum {
    TONE_PAN, TONE_LEVEL, TONE_CUTOFF, TONE_RESONANCE, TONE_DETUNE, TONE_WIDTH,
    TONE_PITCH, TONE_WAVE, TONE_ATTACK, TONE_DECAY, TONE_SUSTAIN, TONE_RELEASE, TONE_CONTROL_COUNT
};

/* Stable public IDs are consecutive A/B pairs, starting at one. */
static const struct {
    noju_range range;
    amy_voice_field field;
} controls[TONE_CONTROL_COUNT] = {
    [TONE_PAN]       = {{0, 100, 0, NOJU_PAN}, AMY_PAN},
    [TONE_LEVEL]     = {{0, 40, 0, NOJU_PERCENT}, AMY_GAIN},
    [TONE_CUTOFF]    = {{100, 8000, 0, NOJU_HZ}, AMY_LPF_HZ},
    [TONE_RESONANCE] = {{50, 120, 0, NOJU_Q100}, AMY_LPF_Q},
    [TONE_DETUNE]    = {{0, 100, NOJU_DETUNE_CENTER, NOJU_CENTS}, AMY_GLIDE_HZ},
    [TONE_WIDTH]     = {{10, 90, 0, NOJU_PERCENT}, AMY_DUTY},
    [TONE_PITCH]     = {{0, 24, NOJU_PITCH_CENTER, NOJU_SEMITONES}, AMY_TUNE_HZ},
    [TONE_WAVE]      = {{NOJU_WAVE_SINE, NOJU_WAVE_PULSE, 0, NOJU_WAVE_ID}, AMY_WAVE},
    [TONE_ATTACK]    = {{1, 5000, 0, NOJU_MS}, AMY_ATTACK_MS},
    [TONE_DECAY]     = {{1, 5000, 0, NOJU_MS}, AMY_DECAY_MS},
    [TONE_SUSTAIN]   = {{0, 100, 0, NOJU_PERCENT}, AMY_SUSTAIN},
    [TONE_RELEASE]   = {{1, 5000, 0, NOJU_MS}, AMY_RELEASE_MS},
};
enum { NOJU_DEFAULT_RESONANCE = 70, NOJU_DEFAULT_WIDTH = 50 };

typedef struct {
    const char *name;
    unsigned attack, decay, sustain, release;
    noju_tone tones[2];
} noju_patch;

/* Original Modula patches, MIT. Times are milliseconds, gain/pan/sustain
 * are percentages, and cutoff 0 bypasses the filter. Each tone is confined
 * to oscillator 0 or 5 within the existing six-oscillator voice. */
static const noju_patch noju_bank[] = {
    [NOJU_PRESET_INIT] = {
        "Init", 12, 90, 78, 110, {{NOJU_WAVE_SINE, 440, 30, 50, 0}, {NOJU_WAVE_SINE, 440, 0, 50, 0}},
    },
    [NOJU_PRESET_BASS] = {
        "Bass", 7, 140, 66, 85, {{NOJU_WAVE_TRIANGLE, 440, 28, 50, 980}, {NOJU_WAVE_SINE, 220, 21, 50, 0}},
    },
    [NOJU_PRESET_PLUCK] = {
        "Pluck", 3, 155, 0, 75, {{NOJU_WAVE_PULSE, 440, 23, 42, 3400}, {NOJU_WAVE_TRIANGLE, 880, 10, 58, 0}},
    },
    [NOJU_PRESET_PAD] = {
        "Pad", 480, 730, 73, 820, {{NOJU_WAVE_TRIANGLE, 439, 21, 19, 1900}, {NOJU_WAVE_TRIANGLE, 442, 19, 81, 2300}},
    },
};

/* Version 1 stores two base frequencies followed by A/B pairs in
 * parameter ID order. All 26 values are little-endian unsigned words. */
typedef struct {
    uint16_t hz[2];
    uint16_t values[TONE_CONTROL_COUNT][2];
} noju_sound;
enum { SOUND_BYTES = 52 };
_Static_assert(4 + TONE_CONTROL_COUNT * 4 == SOUND_BYTES, "Review NOJU schema version");
static noju_sound sound, saved;
static preset_bank bank;
static preset_result restore_status;

static const noju_patch *noju_find_patch(noju_preset_id id) {
    if ((unsigned)id >= sizeof(noju_bank) / sizeof(noju_bank[0]) || !noju_bank[id].name)
        return NULL;
    return &noju_bank[id];
}

const char *modula_noju_preset_name(noju_preset_id id) {
    const noju_patch *patch = noju_find_patch(id);
    return patch ? patch->name : NULL;
}

noju_preset_id modula_noju_current_preset(void) {
    if (bank.selected == PRESET_NONE) return NOJU_PRESET_NONE;
    return bank.selected < PRESET_USER ? bank.selected + NOJU_PRESET_INIT : bank.selected;
}

bool modula_noju_get_parameter(noju_parameter_id id, unsigned *value) {
    unsigned field = (unsigned)id - NOJU_PARAM_TONE_A_PAN;
    if (field >= 2 * TONE_CONTROL_COUNT || !value || bank.selected == PRESET_NONE)
        return false;
    *value = sound.values[field / 2][field % 2];
    return true;
}

static unsigned noju_preset_default(const noju_patch *patch, unsigned control, unsigned tone) {
    const noju_tone *osc = &patch->tones[tone];
    switch (control) {
    case TONE_PAN: return osc->pan;
    case TONE_LEVEL: return osc->gain;
    case TONE_CUTOFF: return osc->cutoff;
    case TONE_RESONANCE: return NOJU_DEFAULT_RESONANCE;
    case TONE_PITCH:
    case TONE_DETUNE: return controls[control].range.center;
    case TONE_WIDTH: return NOJU_DEFAULT_WIDTH;
    case TONE_WAVE: return osc->wave;
    case TONE_ATTACK: return patch->attack;
    case TONE_DECAY: return patch->decay;
    case TONE_SUSTAIN: return patch->sustain;
    default: return patch->release;
    }
}

bool modula_noju_is_edited(void) {
    return bank.selected != PRESET_NONE && memcmp(sound.values, saved.values, sizeof(sound.values));
}

const noju_range *modula_noju_range(noju_parameter_id id) {
    unsigned control = ((unsigned)id - 1) / 2;
    return control < TONE_CONTROL_COUNT ? &controls[control].range : NULL;
}

unsigned modula_noju_initial(noju_parameter_id id) {
    unsigned index = (unsigned)id - 1;
    return modula_noju_range(id) ? noju_preset_default(&noju_bank[NOJU_PRESET_INIT],
                                                      index / 2, index % 2) : 0;
}

noju_edit_mode modula_noju_mode(noju_parameter_id id, unsigned wave, unsigned cutoff) {
    unsigned control = ((unsigned)id - 1) / 2;
    if (control >= TONE_CONTROL_COUNT) return NOJU_UNAVAILABLE;
    if ((control == TONE_CUTOFF || control == TONE_RESONANCE) && !cutoff) return NOJU_BYPASS;
    if (control == TONE_WIDTH && wave != NOJU_WAVE_PULSE) return NOJU_UNAVAILABLE;
    if (control == TONE_DETUNE && wave != NOJU_WAVE_SINE) return NOJU_IDLE_ONLY;
    return control <= TONE_WIDTH ? NOJU_LIVE : NOJU_IDLE_ONLY;
}

noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int64_t requested) {
    const noju_range *range = modula_noju_range(id);
    if (!range || requested < range->min || requested > range->max) return NOJU_PARAM_INVALID;
    int value = (int)requested;
    if (bank.selected == PRESET_NONE) return NOJU_PARAM_INACTIVE;
    unsigned index = (unsigned)id - 1, tone = index % 2, control = index / 2;
    unsigned wave = sound.values[TONE_WAVE][tone];
    noju_edit_mode mode = modula_noju_mode(id, wave, sound.values[TONE_CUTOFF][tone]);
    if (mode == NOJU_BYPASS) return NOJU_PARAM_BYPASSED;
    if (mode == NOJU_UNAVAILABLE) return NOJU_PARAM_INAPPLICABLE;

    amy_voice_edit edit = {.field = controls[control].field, .slot = tone,
                           .expected_wave = wire_wave[wave], .value = (float)value};
    if (control == TONE_PITCH || control == TONE_DETUNE) {
        int pitch = control == TONE_PITCH ? value : sound.values[TONE_PITCH][tone];
        int detune = control == TONE_DETUNE ? value : sound.values[TONE_DETUNE][tone];
        edit.value = (float)sound.hz[tone];
        edit.cents = 100 * (pitch - NOJU_PITCH_CENTER) + detune - NOJU_DETUNE_CENTER;
        if (mode == NOJU_IDLE_ONLY) edit.field = AMY_TUNE_HZ;
    } else if (control == TONE_WAVE) {
        edit.wave = wire_wave[value];
    } else if (range->unit == NOJU_PERCENT || range->unit == NOJU_PAN || range->unit == NOJU_Q100) {
        edit.value /= 100.0f;
    }
    switch (amy_voice_apply(&edit)) {
    case AMY_EDIT_OK:
        sound.values[control][tone] = (uint16_t)value;
        return NOJU_PARAM_OK;
    case AMY_EDIT_BUSY: return NOJU_PARAM_BUSY;
    case AMY_EDIT_FULL: return NOJU_PARAM_QUEUE_FULL;
    default: return NOJU_PARAM_FAILED;
    }
}

static void encode(const noju_sound *src, uint8_t *data) {
    for (unsigned i = 0; i < SOUND_BYTES / 2; ++i) {
        unsigned word = i < 2 ? src->hz[i] : src->values[i / 2 - 1][i % 2];
        data[2 * i] = (uint8_t)word;
        data[2 * i + 1] = (uint8_t)(word >> 8);
    }
}

static bool factory(unsigned slot, uint8_t *data) {
    const noju_patch *patch = noju_find_patch(slot + NOJU_PRESET_INIT);
    if (!patch) return false;
    noju_sound initial;
    for (unsigned i = 0; i < 2; ++i) {
        initial.hz[i] = patch->tones[i].hz;
        for (unsigned c = 0; c < TONE_CONTROL_COUNT; ++c)
            initial.values[c][i] = noju_preset_default(patch, c, i);
    }
    encode(&initial, data);
    return true;
}

static bool decode(const uint8_t *data, noju_sound *out, uint8_t *repair) {
    for (unsigned i = 0; i < SOUND_BYTES / 2; ++i) {
        unsigned value = data[2 * i] | (data[2 * i + 1] << 8);
        if (i < 2) {
            if (value < 20 || value > 20000) return false;
            if (out) out->hz[i] = value;
        } else {
            unsigned c = i / 2 - 1;
            const noju_range *range = &controls[c].range;
            if (!(c == TONE_CUTOFF && !value) && (value < range->min || value > range->max)) {
                // Waveform and cutoff determine applicability of other fields.
                if (!repair || c == TONE_WAVE || c == TONE_CUTOFF) return false;
                value = modula_noju_initial(2 * c + i % 2 + 1);
                repair[2 * i] = (uint8_t)value;
                repair[2 * i + 1] = (uint8_t)(value >> 8);
                repair = NULL; // a second invalid field rejects the whole record
            }
            if (out) out->values[c][i % 2] = value;
        }
    }
    return true;
}

static bool valid_sound(const uint8_t *data) {
    return decode(data, NULL, NULL);
}

static bool recover_sound(uint8_t *data) {
    return decode(data, NULL, data);
}

static bool format_patch(const noju_sound *src, amy_voice_patch *patch) {
    char *wire = patch->wire;
    size_t capacity = sizeof(patch->wire);
    const uint16_t (*v)[2] = src->values;
    for (unsigned i = 0; i < 2; ++i) {
        unsigned pan = v[TONE_PAN][i], q = v[TONE_RESONANCE][i];
        unsigned cutoff = v[TONE_CUTOFF][i], sustain = v[TONE_SUSTAIN][i];
        patch->cents[i] = 100 * (v[TONE_PITCH][i] - NOJU_PITCH_CENTER) +
                          v[TONE_DETUNE][i] - NOJU_DETUNE_CENTER;
        int length = snprintf(wire, capacity,
            "v%uw%uf%u,1,0,0,0,0,1a0.%02u,0,1,1Q%u.%02uG%uF%uR%u.%02u"
            "d0.%02uA%u,1,%u,%u.%02u,%u,0Z",
            (unsigned)layout.offsets[i], (unsigned)wire_wave[v[TONE_WAVE][i]], (unsigned)src->hz[i],
            (unsigned)v[TONE_LEVEL][i], pan / 100, pan % 100, cutoff ? 1u : 0u,
            cutoff ? cutoff : 1000u, q / 100, q % 100, (unsigned)v[TONE_WIDTH][i],
            (unsigned)v[TONE_ATTACK][i], (unsigned)v[TONE_DECAY][i],
            sustain / 100, sustain % 100, (unsigned)v[TONE_RELEASE][i]);
        if (length < 0 || (size_t)length >= capacity) return false;
        wire += length;
        capacity -= (size_t)length;
    }
    // Note On fans out across each block. Mute the four unused oscillators.
    int n = snprintf(wire, capacity, "v1a0,0,0,0Zv2a0,0,0,0Zv3a0,0,0,0Zv4a0,0,0,0Z");
    return n >= 0 && (size_t)n < capacity;
}

static preset_result apply_sound(const uint8_t *data) {
    noju_sound next;
    amy_voice_patch patch;
    if (!decode(data, &next, NULL) || !format_patch(&next, &patch)) return PRESET_CORRUPT;
    if (bank.selected == PRESET_NONE) {
        if (!amy_voice_open(&layout, &patch)) return PRESET_FAILED;
    } else {
        amy_edit_result result = amy_voice_recall(&patch);
        if (result == AMY_EDIT_BUSY) return PRESET_BUSY;
        if (result == AMY_EDIT_LOST) return PRESET_LOST;
        if (result != AMY_EDIT_OK) return PRESET_FAILED;
    }
    sound = saved = next;
    return PRESET_OK;
}

static preset_bank bank = {
    .identity = 0x4e4f4a55, .schema = 1, .size = SOUND_BYTES,
    .factory = factory, .valid = valid_sound, .apply = apply_sound, .selected = PRESET_NONE
};

void modula_noju_storage(const preset_store *store) {
    bank.store = store;
}

preset_result modula_noju_restore_status(void) {
    return restore_status;
}

preset_result modula_noju_save(unsigned slot) {
    if (bank.selected == PRESET_NONE) return PRESET_INVALID;
    uint8_t data[SOUND_BYTES];
    encode(&sound, data);
    preset_result result = preset_save(&bank, slot, data, sizeof(data));
    if (result == PRESET_OK) saved = sound;
    return result;
}

static noju_recall_result recall_result(preset_result result) {
    switch (result) {
    case PRESET_OK: return NOJU_RECALL_OK;
    case PRESET_BUSY: return NOJU_RECALL_BUSY;
    case PRESET_EMPTY: return NOJU_RECALL_EMPTY;
    case PRESET_NOT_REMEMBERED: return NOJU_RECALL_NOT_REMEMBERED;
    case PRESET_IO: case PRESET_INCOMPATIBLE: case PRESET_CORRUPT: return NOJU_RECALL_STORAGE;
    default: return NOJU_RECALL_FAILED;
    }
}

noju_recall_result modula_noju_reset(void) {
    if (bank.selected == PRESET_NONE) return NOJU_RECALL_INACTIVE;
    return recall_result(preset_reset(&bank));
}

noju_recall_result modula_noju_recall(noju_preset_id id) {
    unsigned slot;
    if (noju_find_patch(id)) slot = id - NOJU_PRESET_INIT;
    else if ((unsigned)id >= PRESET_USER && (unsigned)id < PRESET_COUNT) slot = id;
    else return NOJU_RECALL_INVALID;
    if (bank.selected == PRESET_NONE) return NOJU_RECALL_INACTIVE;
    return recall_result(preset_recall(&bank, slot));
}

static bool noju_init(unsigned char *state) {
    (void)state;
    bank.selected = PRESET_NONE;
    return true;
}

static bool noju_activate(unsigned char *state) {
    (void)state;
    restore_status = preset_restore(&bank, 0, recover_sound);
    if (restore_status == PRESET_OK || restore_status == PRESET_RECOVERED) return true;
    if (restore_status == PRESET_FAILED || restore_status == PRESET_LOST) return false;
    // A damaged or inaccessible bank must not block Init or rewrite storage.
    const preset_store *store = bank.store;
    bank.store = NULL;
    preset_result fallback = preset_restore(&bank, 0, NULL);
    bank.store = store;
    return fallback == PRESET_OK;
}

static bool noju_deactivate(unsigned char *state) {
    (void)state;
    if (!amy_voice_close()) return false;
    bank.selected = PRESET_NONE;
    return true;
}

static void noju_deinit(unsigned char *state) {
    (void)state;
}

const modula_module_descriptor modula_noju_module = {
    .identifier = "noju",
    .name = "NOJU",
    .version = "1",
    .state_size = sizeof(unsigned char),
    .state_alignment = 1,
    .init = noju_init,
    .deinit = noju_deinit,
    .activate = noju_activate,
    .deactivate = noju_deactivate,
};
