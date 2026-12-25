/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_PARAMETERS_H
#define MODULA_NOJU_PARAMETERS_H

#include <stdbool.h>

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

/* Serialized instrument owner only, with the AMY control lock on Windows.
 * Call outside the engine's render and queue locks. Pan is 0–100 percent,
 * with 50 at center. Level is 0–40 percent. Enabled cutoff is 100–8000 Hz
 * and resonance is Q times 100, from 50 to 120, default 70. A bypassed
 * filter reads cutoff zero and rejects cutoff and resonance edits.
 * Readback reports the last accepted target. Pan uses AMY's timed queue.
 * Level, cutoff, resonance, pulse width and live detune use a render-boundary
 * ramp. A new accepted target starts at the applied coefficient.
 * Pitch is 0–24 semitones centered at 12. Detune is 0–100 cents centered at
 * 50. Both are offsets from the preset tone's tuning. Only sine detune can
 * change during playback. Pulse width is 10–90 percent and applies to pulse.
 * Waveform, pitch and envelope changes require silence, release of keys and
 * sustain, and an empty event queue. They apply to subsequent notes. Attack,
 * decay and release are 1–5000 ms. Sustain is 0–100 percent. Active notes or
 * lock contention can return BUSY before acceptance. */
bool modula_noju_get_parameter(noju_parameter_id id, unsigned *value);
bool modula_noju_is_edited(void);
noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int value);

#endif
