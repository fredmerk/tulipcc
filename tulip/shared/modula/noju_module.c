/* SPDX-License-Identifier: MIT */
#include "modula/module.h"
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"
#include "amy_voice_control.h"
#include <stdio.h>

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

static noju_preset_id current_preset;
static uint16_t current_targets[TONE_CONTROL_COUNT][2];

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
    return current_preset;
}

bool modula_noju_get_parameter(noju_parameter_id id, unsigned *value) {
    unsigned field = (unsigned)id - NOJU_PARAM_TONE_A_PAN;
    if (field >= 2 * TONE_CONTROL_COUNT || !value || current_preset == NOJU_PRESET_NONE)
        return false;
    *value = current_targets[field / 2][field % 2];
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
    const noju_patch *preset = noju_find_patch(current_preset);
    if (!preset) return false;
    for (unsigned control = 0; control < TONE_CONTROL_COUNT; ++control)
        for (unsigned tone = 0; tone < 2; ++tone)
            if (current_targets[control][tone] != noju_preset_default(preset, control, tone))
                return true;
    return false;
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

noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int value) {
    const noju_range *range = modula_noju_range(id);
    if (!range || value < range->min || value > range->max) return NOJU_PARAM_INVALID;
    if (current_preset == NOJU_PRESET_NONE) return NOJU_PARAM_INACTIVE;
    unsigned index = (unsigned)id - 1, tone = index % 2, control = index / 2;
    unsigned wave = current_targets[TONE_WAVE][tone];
    noju_edit_mode mode = modula_noju_mode(id, wave, current_targets[TONE_CUTOFF][tone]);
    if (mode == NOJU_BYPASS) return NOJU_PARAM_BYPASSED;
    if (mode == NOJU_UNAVAILABLE) return NOJU_PARAM_INAPPLICABLE;

    amy_voice_edit edit = {.field = controls[control].field, .slot = tone,
                           .expected_wave = wire_wave[wave], .value = (float)value};
    if (control == TONE_PITCH || control == TONE_DETUNE) {
        int pitch = control == TONE_PITCH ? value : current_targets[TONE_PITCH][tone];
        int detune = control == TONE_DETUNE ? value : current_targets[TONE_DETUNE][tone];
        edit.value = (float)noju_bank[current_preset].tones[tone].hz;
        edit.cents = 100 * (pitch - NOJU_PITCH_CENTER) + detune - NOJU_DETUNE_CENTER;
        if (mode == NOJU_IDLE_ONLY) edit.field = AMY_TUNE_HZ;
    } else if (control == TONE_WAVE) {
        edit.wave = wire_wave[value];
    } else if (range->unit == NOJU_PERCENT || range->unit == NOJU_PAN || range->unit == NOJU_Q100) {
        edit.value /= 100.0f;
    }
    switch (amy_voice_apply(&edit)) {
    case AMY_EDIT_OK:
        current_targets[control][tone] = (uint16_t)value;
        return NOJU_PARAM_OK;
    case AMY_EDIT_BUSY: return NOJU_PARAM_BUSY;
    case AMY_EDIT_FULL: return NOJU_PARAM_QUEUE_FULL;
    default: return NOJU_PARAM_FAILED;
    }
}

static bool noju_format_patch(const noju_patch *patch, char *wire, size_t capacity) {
    // Factory wire uses two fractional digits for sustain and gain.
    if (patch->sustain > 99) return false;
    for (unsigned i = 0; i < 2; ++i) {
        const noju_tone *tone = &patch->tones[i];
        if (tone->hz < 20 || tone->hz > 20000) return false;
        for (unsigned c = 0; c < TONE_CONTROL_COUNT; ++c) {
            unsigned value = noju_preset_default(patch, c, i);
            if (c == TONE_CUTOFF && !value) continue;
            if (value < controls[c].range.min || value > controls[c].range.max) return false;
        }
        int length = snprintf(wire, capacity,
            "v%uw%uf%u,1,0,0,0,0,1a0.%02u,0,1,1Q%u.%02uG%uF%uR0.%02uA%u,1,%u,0.%02u,%u,0Z",
            (unsigned)layout.offsets[i], (unsigned)wire_wave[tone->wave], tone->hz,
            tone->gain,
            tone->pan / 100, tone->pan % 100,
            tone->cutoff ? 1u : 0u, tone->cutoff ? tone->cutoff : 1000u,
            NOJU_DEFAULT_RESONANCE,
            patch->attack, patch->decay, patch->sustain, patch->release);
        if (length < 0 || (size_t)length >= capacity) return false;
        wire += length;
        capacity -= (size_t)length;
    }
    /* Synth Note On fans out to the whole block. Default oscillators are
     * sine waves, so explicitly mute every reserved, unused oscillator. */
    int length = snprintf(wire, capacity, "v1a0,0,0,0Zv2a0,0,0,0Zv3a0,0,0,0Zv4a0,0,0,0Z");
    return length >= 0 && (size_t)length < capacity;
}

static noju_recall_result load_sound(noju_preset_id id, bool startup) {
    const noju_patch *patch = noju_find_patch(id);
    if (!patch) return NOJU_RECALL_INVALID;
    if (!startup && current_preset == NOJU_PRESET_NONE) return NOJU_RECALL_INACTIVE;
    char wire[256];
    if (!noju_format_patch(patch, wire, sizeof(wire))) return NOJU_RECALL_FAILED;
    if (startup) {
        if (!amy_voice_open(&layout, wire)) return NOJU_RECALL_FAILED;
    } else {
        amy_edit_result result = amy_voice_recall(wire);
        if (result == AMY_EDIT_BUSY) return NOJU_RECALL_BUSY;
        if (result == AMY_EDIT_LOST) current_preset = NOJU_PRESET_NONE;
        if (result != AMY_EDIT_OK) return NOJU_RECALL_FAILED;
    }
    for (unsigned control = 0; control < TONE_CONTROL_COUNT; ++control)
        for (unsigned tone = 0; tone < 2; ++tone)
            current_targets[control][tone] = (uint16_t)noju_preset_default(patch, control, tone);
    current_preset = id;
    return NOJU_RECALL_OK;
}

noju_recall_result modula_noju_recall(noju_preset_id id) {
    return load_sound(id, false);
}

static bool noju_init(unsigned char *state) {
    (void)state;
    current_preset = NOJU_PRESET_NONE;
    return true;
}

static bool noju_activate(unsigned char *state) {
    (void)state;
    return load_sound(NOJU_PRESET_INIT, true) == NOJU_RECALL_OK;
}

static bool noju_deactivate(unsigned char *state) {
    (void)state;
    if (!amy_voice_close()) return false;
    current_preset = NOJU_PRESET_NONE;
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
