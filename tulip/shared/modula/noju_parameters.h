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
} noju_parameter_id;

typedef enum {
    NOJU_PARAM_OK,
    NOJU_PARAM_INVALID,
    NOJU_PARAM_INACTIVE,
    NOJU_PARAM_BUSY,
    NOJU_PARAM_QUEUE_FULL,
    NOJU_PARAM_FAILED,
    NOJU_PARAM_BYPASSED,
} noju_parameter_result;

/* Serialized instrument owner only, with the AMY control lock on Windows.
 * Call outside the engine's render and queue locks. Pan is 0–100 percent,
 * with 50 at center. Level is 0–40 percent. Enabled cutoff is 100–8000 Hz
 * and resonance is Q times 100, from 50 to 120, default 70. A bypassed
 * filter reads cutoff zero and rejects cutoff and resonance edits.
 * Readback reports the last accepted target. Pan uses AMY's timed queue.
 * Level, cutoff and resonance use a render-boundary ramp. A new accepted
 * target replaces a pending one and starts at the applied coefficient.
 * Render-lock contention returns BUSY before acceptance. */
bool modula_noju_get_parameter(noju_parameter_id id, unsigned *value);
bool modula_noju_is_edited(void);
noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int value);

#endif
