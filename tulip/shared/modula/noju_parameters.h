/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_PARAMETERS_H
#define MODULA_NOJU_PARAMETERS_H

#include <stdbool.h>

typedef enum {
    NOJU_PARAM_TONE_A_PAN = 1,
    NOJU_PARAM_TONE_B_PAN = 2,
} noju_parameter_id;

typedef enum {
    NOJU_PARAM_OK,
    NOJU_PARAM_INVALID,
    NOJU_PARAM_INACTIVE,
    NOJU_PARAM_BUSY,
    NOJU_PARAM_QUEUE_FULL,
    NOJU_PARAM_FAILED,
} noju_parameter_result;

/* Serialized instrument owner only, with the AMY control lock on Windows.
 * Call outside the engine's render and queue locks. Pan is 0–100 percent,
 * with 50 at center. Readback is the last accepted target, applied by AMY
 * at a render boundary. */
bool modula_noju_get_parameter(noju_parameter_id id, unsigned *percent);
bool modula_noju_is_edited(void);
noju_parameter_result modula_noju_set_parameter(noju_parameter_id id, int percent);

#endif
