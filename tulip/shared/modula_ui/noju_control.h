/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_CONTROL_H
#define MODULA_NOJU_CONTROL_H

#include <stdint.h>
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"

enum { NOJU_CONTROL_COUNT = NOJU_PARAM_NOISE };
_Static_assert(NOJU_CONTROL_COUNT < 32, "Master requires a distinct edit bit");
#define NOJU_MASTER_EDIT (UINT32_C(1) << NOJU_CONTROL_COUNT)

/* Slots are stable parameter IDs minus one. Requests contain the latest
 * desired value per slot. Only the instrument owner publishes readback. */
typedef struct {
    uint32_t edits, token, generation, source_revision;
    char name[NOJU_NAME + 1];
    uint8_t filter_mask, filters;
    bool overwrite;
    int32_t values[NOJU_CONTROL_COUNT];
    unsigned recall; // zero-based slot for Load/Save, acknowledged ID for Reset
    enum { NOJU_EDIT, NOJU_LOAD, NOJU_SAVE, NOJU_RESET } operation;
    int32_t master;
} noju_control_request;

typedef struct {
    uint32_t revision, acknowledged, generation;
    noju_entry users[PRESET_COUNT - PRESET_USER];
    char name[NOJU_NAME + 1];
    uint8_t filters, cursor;
    enum { NAV_OK, NAV_EMPTY, NAV_INVALID, NAV_ERROR, NAV_FAILED } navigation;
    bool recovered, midi, filter_failed, noise_failed, noise_pending;
    uint16_t values[NOJU_CONTROL_COUNT];
    uint8_t results[NOJU_CONTROL_COUNT];
    noju_preset_id preset;
    noju_recall_result recall_result;
    preset_result storage_result;
    uint32_t save_completed;
    preset_result save_result;
    bool saving, remember_failed, read_only;
    uint8_t master;
    bool edited, invalid_request;
} noju_control_snapshot;

#endif
