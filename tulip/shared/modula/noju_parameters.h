/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_PARAMETERS_H
#define MODULA_NOJU_PARAMETERS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    NOJU_PARAM_TONE_A_PAN = 1,
    NOJU_PARAM_TONE_B_PAN = 2,
    NOJU_PARAM_TONE_A_LEVEL = 3,
    NOJU_PARAM_TONE_B_LEVEL = 4,
    NOJU_PARAM_TONE_A_CUTOFF_HZ = 5,
    NOJU_PARAM_TONE_B_CUTOFF_HZ = 6,
    NOJU_PARAM_TONE_A_RESONANCE_Q100 = 7,
    NOJU_PARAM_TONE_B_RESONANCE_Q100 = 8,
    NOJU_PARAM_TONE_A_DETUNE = 9,
    NOJU_PARAM_TONE_B_DETUNE = 10,
    NOJU_PARAM_TONE_A_PULSE_WIDTH = 11,
    NOJU_PARAM_TONE_B_PULSE_WIDTH = 12,
    NOJU_PARAM_TONE_A_PITCH = 13,
    NOJU_PARAM_TONE_B_PITCH = 14,
    NOJU_PARAM_TONE_A_WAVEFORM = 15,
    NOJU_PARAM_TONE_B_WAVEFORM = 16,
    NOJU_PARAM_TONE_A_ATTACK_MS = 17,
    NOJU_PARAM_TONE_B_ATTACK_MS = 18,
    NOJU_PARAM_TONE_A_DECAY_MS = 19,
    NOJU_PARAM_TONE_B_DECAY_MS = 20,
    NOJU_PARAM_TONE_A_SUSTAIN = 21,
    NOJU_PARAM_TONE_B_SUSTAIN = 22,
    NOJU_PARAM_TONE_A_RELEASE_MS = 23,
    NOJU_PARAM_TONE_B_RELEASE_MS = 24,
    NOJU_PARAM_NOISE = 25,
} noju_parameter_id;

typedef enum {
    NOJU_WAVE_SINE = 0,
    NOJU_WAVE_TRIANGLE = 1,
    NOJU_WAVE_PULSE = 2,
} noju_waveform;

enum { NOJU_PITCH_CENTER = 12, NOJU_DETUNE_CENTER = 50 };

typedef enum {
    NOJU_PARAM_OK,
    NOJU_PARAM_INVALID,
    NOJU_PARAM_INACTIVE,
    NOJU_PARAM_BUSY,
    NOJU_PARAM_QUEUE_FULL,
    NOJU_PARAM_FAILED,
    NOJU_PARAM_BYPASSED,
    NOJU_PARAM_INAPPLICABLE,
} noju_parameter_result;

/* Immutable musical schema. UI reads this with its own acknowledged
 * waveform and filter snapshot. Bypass is independent of cutoff. */
typedef enum {
    NOJU_PERCENT, NOJU_PAN, NOJU_HZ, NOJU_Q100, NOJU_CENTS, NOJU_SEMITONES,
    NOJU_WAVE_ID, NOJU_MS
} noju_unit;

typedef struct {
    unsigned short min, max, center;
    noju_unit unit;
} noju_range;

typedef enum {
    NOJU_LIVE, NOJU_BYPASS, NOJU_UNAVAILABLE
} noju_edit_mode;

const noju_range *modula_noju_range(noju_parameter_id id);
unsigned modula_noju_initial(noju_parameter_id id);
noju_edit_mode modula_noju_mode(noju_parameter_id id, unsigned wave, unsigned cutoff);

/* Serialized owner only. Readback is the last accepted target. Pitch and
 * detune are offsets from factory tuning. Applicable edits work during
 * playback. Recall preserves held voices. Contention can return BUSY. */
bool modula_noju_get_parameter(noju_parameter_id id, unsigned *value);
#ifdef MODULA_LIVE_TRIAL
bool modula_noju_noise_percent(unsigned percent);
#endif
bool modula_noju_is_edited(void);
noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int64_t value);

#endif
