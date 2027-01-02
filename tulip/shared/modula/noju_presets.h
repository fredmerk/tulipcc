/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NOJU_PRESETS_H
#define MODULA_NOJU_PRESETS_H

#include "preset.h"

#define NOJU_MARK { .suffix = "JU", .accent = 0xa04000 }

enum { NOJU_VOICE_COUNT = 6, NOJU_NAME = PRESET_NAME_MAX };
enum { NOJU_BANK_ID = 0x4e4f4a55, NOJU_V1_SIZE = 52, NOJU_V2_SIZE = NOJU_V1_SIZE + NOJU_NAME,
       NOJU_V3_SIZE = NOJU_V2_SIZE + 1 };
typedef struct {
    char name[NOJU_NAME + 1];
    preset_result status;
} noju_entry;
void modula_noju_entry(unsigned slot, noju_entry *entry);
const char *modula_noju_name(void);
bool modula_noju_name_valid(const char *name);
preset_result modula_noju_save_named(unsigned slot, const char *name);
bool modula_noju_filter(unsigned lane, bool enabled);
unsigned modula_noju_filters(void);
bool modula_noju_recovered(void);
/* Serialized owner only, before fault release. Retry the same RAM sound
 * until successful activation or explicit cancellation on stop. */
void modula_noju_resume_on_activation(bool retain);


/* Public catalog IDs are independent of AMY's temporary patch slots. */
typedef enum {
    NOJU_PRESET_NONE = 0,
    NOJU_PRESET_INIT = 1,
    NOJU_PRESET_BASS = 2,
    NOJU_PRESET_PLUCK = 3,
    NOJU_PRESET_PAD = 4,
    NOJU_PRESET_LOW_TIDE = 5,
    NOJU_PRESET_COPPER = 6,
    NOJU_PRESET_DRIFT_LEAD = 7,
    NOJU_PRESET_HOLLOW_LEAD = 8,
    NOJU_PRESET_SOFT_KEYS = 9,
    NOJU_PRESET_GLASS_KEYS = 10,
    NOJU_PRESET_WOOD_PLUCK = 11,
    NOJU_PRESET_BELL_DUST = 12,
    NOJU_PRESET_VELVET = 13,
    NOJU_PRESET_AIR_CHOIR = 14,
    NOJU_PRESET_AMBER_STRING = 15,
    NOJU_PRESET_NIGHT_BLOOM = 16,
    NOJU_FACTORY_COUNT = NOJU_PRESET_NIGHT_BLOOM,
} noju_preset_id;

typedef enum {
    NOJU_RECALL_OK,
    NOJU_RECALL_INVALID,
    NOJU_RECALL_INACTIVE,
    NOJU_RECALL_BUSY,
    NOJU_RECALL_FAILED,
    NOJU_RECALL_EMPTY,
    NOJU_RECALL_STORAGE,
    NOJU_RECALL_NOT_REMEMBERED,
} noju_recall_result;

/* Bind before activation. Original IDs 1..4 map to slots 0..3.
 * User IDs equal user slots 64..127. */
void modula_noju_storage(const preset_store *store);
/* Attach after activation, detach with NULL after draining the worker.
 * Submit accepts a named snapshot. Deliver each completed Save exactly once. */
bool modula_noju_session(preset_session *session);
preset_result modula_noju_submit(unsigned slot, const char *name, bool overwrite);
void modula_noju_saved(const preset_job *job);
preset_result modula_noju_restore_status(void);
const char *modula_noju_preset_name(noju_preset_id id);

/* Call from the serialized instrument control owner. On Windows hold its
 * AMY control lock, just as when routing MIDI. Never call from render or UI. */
noju_preset_id modula_noju_current_preset(void);
preset_result modula_noju_save(unsigned slot);
noju_recall_result modula_noju_program(unsigned slot);
noju_recall_result modula_noju_reset(void);
noju_recall_result modula_noju_recall(noju_preset_id id);

#endif
