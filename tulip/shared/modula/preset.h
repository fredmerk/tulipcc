/* SPDX-License-Identifier: MIT */
#ifndef MODULA_PRESET_H
#define MODULA_PRESET_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { PRESET_USER = 64, PRESET_COUNT = 128, PRESET_NONE = 128, PRESET_MAX = 65, PRESET_NAME_MAX = 12 };

/* Existing named records use printable ASCII and reserve '*' for the edit marker. */
static inline bool preset_name_valid(const char *name) {
    if (!name || !*name || *name == ' ') return false;
    for (unsigned i = 0; i <= PRESET_NAME_MAX; ++i) {
        unsigned char c = name[i];
        if (!c) return name[i-1] != ' ';
        if (c < ' ' || c > '~' || c == '*') return false;
    }
    return false;
}
typedef enum {
    PRESET_OK, PRESET_EMPTY, PRESET_READ_ONLY, PRESET_INVALID, PRESET_INCOMPATIBLE,
    PRESET_CORRUPT, PRESET_IO, PRESET_BUSY, PRESET_FAILED, PRESET_LOST,
    PRESET_NOT_REMEMBERED, // applied, but startup selection could not be committed
    PRESET_RECOVERED // applied a corrected startup copy without writing it
} preset_result;

/* One serialized owner per directory. Read up to capacity, report bytes read.
 * Missing file = EMPTY. Replace must publish a complete file or retain the old one. */
typedef struct {
    preset_result (*read)(const char *name, uint8_t *bytes, size_t capacity, size_t *length);
    bool (*replace)(const char *name, const uint8_t *bytes, size_t length);
} preset_store;

/* Records are canonical instrument-defined bytes. Callbacks know their fixed
 * size. Apply returns OK only after acceptance, LOST if no sound remains. */
typedef struct {
    uint32_t identity;
    uint16_t schema;
    size_t size;
    bool (*factory)(unsigned slot, uint8_t *data);
    bool (*valid)(const uint8_t *data);
    preset_result (*apply)(const uint8_t *data);
    const preset_store *store; // NULL for factory-only offline use
    unsigned selected; // initialize to PRESET_NONE
    // Optional additive record upgrade. Keep the original catalog header.
    uint8_t legacy_size;
    uint16_t legacy_schema;
    bool (*upgrade)(unsigned slot, uint8_t *record);
    // An exact older prefix can be extended with zeroes without conversion.
    uint16_t prefix_schema;
    uint8_t prefix_size;
} preset_bank;

preset_result preset_get(const preset_bank *bank, unsigned slot, void *data, size_t size);
preset_result preset_save(preset_bank *bank, unsigned slot, const void *data, size_t size);
/* Exclusive maintenance owner. Merge a validated set of user records.
 * The bitmap is relative to PRESET_USER. Unset slots are preserved. */
preset_result preset_import(preset_bank *bank, const uint8_t mask[8],
                            const uint8_t *records, size_t size);
preset_result preset_recall(preset_bank *bank, unsigned slot);
preset_result preset_reset(preset_bank *bank);
/* Optional recovery sees a local copy only after structural validation.
 * A corrected record must pass normal instrument validation before apply. */
preset_result preset_restore(preset_bank *bank, unsigned first_boot, bool (*recover)(uint8_t *));

/* Owner-only cache. The storage worker receives only the detached job.
 * One active bank per session, from startup until the worker has joined. */
typedef struct {
    preset_bank bank;
    unsigned slot;
    const uint8_t *data; // Immutable session snapshot until completion
    bool save;
    preset_result result;
} preset_job;

typedef struct {
    preset_bank *bank;
    const preset_job *active; // Unique completion identity until the storage owner hands it back.
    uint8_t records[PRESET_COUNT - PRESET_USER][PRESET_MAX];
    preset_result status[PRESET_COUNT - PRESET_USER];
    uint8_t snapshot[PRESET_MAX];
    unsigned target, remember;
    bool switched, stopping;
} preset_session;

/* Initialize once at startup with exclusive access to the directory. Bank,
 * store and session must outlive the final completion. Set stopping before drain.
 * Cached reads retain the last commit. Conflicting live recall returns BUSY. */
void preset_session_open(preset_session *session, preset_bank *bank);
preset_result preset_cached_get(const preset_session *s, unsigned slot, uint8_t *data, size_t size);
preset_result preset_cached_recall(preset_session *session, unsigned slot);
/* OK accepts a snapshot. Only completion reports the durable result. */
preset_result preset_submit(preset_session *session, unsigned slot, const void *data, size_t size,
                            bool overwrite);
/* Dispatch once, execute off-owner, then complete exactly once before reusing job.
 * Completion returns true only when Save became the live reference. */
bool preset_dispatch(preset_session *session, preset_job *job);
void preset_execute(preset_job *job);
bool preset_complete(preset_session *session, const preset_job *job);
#endif
