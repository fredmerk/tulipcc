/* SPDX-License-Identifier: MIT */
#include "win_noju.h"
#include "win_midi.h"
#include "amy.h"
#include <string.h>

static SRWLOCK mailbox_lock = SRWLOCK_INIT;
static HANDLE wake;
static noju_control_request pending;
static noju_control_snapshot published;
static uint8_t master_volume;
static noju_entry users[PRESET_COUNT - PRESET_USER];
static uint32_t generation, acknowledged;

static void changed(void) {
    if (!++generation) ++generation;
}

void win_noju_bind_wake(HANDLE handle) {
    wake = handle;
}

void win_noju_submit(const noju_control_request *request) {
    if (!request) return;
    /* LVGL sends at most one outstanding batch. No instrument operation
     * runs under this lock or on the submitting thread. */
    AcquireSRWLockExclusive(&mailbox_lock);
    pending = *request;
    ReleaseSRWLockExclusive(&mailbox_lock);
    SetEvent(wake); // The owner's bounded wait also checks for missed signals.
}

bool win_noju_read(uint32_t revision, noju_control_snapshot *state) {
    if (!state) return false;
    AcquireSRWLockShared(&mailbox_lock);
    bool available = published.revision != revision;
    if (available) *state = published;
    ReleaseSRWLockShared(&mailbox_lock);
    return available;
}

/* The caller owns AMY control. Publish all values from one owner operation. */
static void publish(noju_control_snapshot *snapshot) {
    snapshot->preset = modula_noju_current_preset();
    snapshot->edited = modula_noju_is_edited();
    snapshot->generation = generation;
    snapshot->acknowledged = acknowledged;
    snapshot->filters = modula_noju_filters();
    snapshot->recovered = modula_noju_recovered();
    memcpy(snapshot->users, users, sizeof(users));
    memcpy(snapshot->name, modula_noju_name(), sizeof(snapshot->name));
    snapshot->master = master_volume;
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        unsigned value;
        if (modula_noju_get_parameter(i + 1, &value)) snapshot->values[i] = (uint16_t)value;
    }
    AcquireSRWLockExclusive(&mailbox_lock);
    snapshot->revision = published.revision + 1;
    published = *snapshot;
    ReleaseSRWLockExclusive(&mailbox_lock);
}

static void apply_parameter(noju_control_request *request, noju_control_snapshot *snapshot,
                            noju_parameter_id id) {
    unsigned slot = id - 1;
    uint32_t bit = UINT32_C(1) << slot;
    if (!(request->edits & bit)) return;
    snapshot->results[slot] = modula_noju_set_parameter(id, request->values[slot]);
    request->edits &= ~bit;
}

void win_noju_started(void) {
    AcquireSRWLockExclusive(&mailbox_lock);
    pending = (noju_control_request){0};
    ReleaseSRWLockExclusive(&mailbox_lock);
    acknowledged = 0;
    changed();
    master_volume = 100;
    noju_control_snapshot snapshot = {0};
    tulip_win_amy_control_lock();
    snapshot.storage_result = modula_noju_restore_status();
    for (unsigned slot = PRESET_USER; slot < PRESET_COUNT; ++slot)
        modula_noju_entry(slot, &users[slot - PRESET_USER]);
    publish(&snapshot);
    tulip_win_amy_control_unlock();
}

/* Reject malformed batches before applying even the first edit. Runtime
 * contention still has per-parameter results. */
static bool valid_request(const noju_control_request *r) {
    if ((r->filter_mask & ~3u) || (r->filters & ~r->filter_mask) ||
        (r->recall && r->filter_mask)) return false;
    const uint32_t parameters = NOJU_MASTER_EDIT - 1;
    if (r->edits & ~(parameters | NOJU_MASTER_EDIT)) return false;
    if ((r->edits & NOJU_MASTER_EDIT) && (r->master < 0 || r->master > 100)) return false;
    if (r->operation == NOJU_SAVE && (!r->recall || r->edits)) return false;
    if (r->recall) {
        if (r->edits & parameters) return false;
        bool user = (unsigned)r->recall >= PRESET_USER && (unsigned)r->recall < PRESET_COUNT;
        switch (r->operation) {
        case NOJU_LOAD: return user || modula_noju_preset_name(r->recall);
        case NOJU_SAVE:
            return user && r->generation == generation && r->source_revision == published.revision &&
                   modula_noju_is_edited() &&
                   modula_noju_name_valid(r->name);
        case NOJU_RESET: return r->recall == modula_noju_current_preset();
        default: return false;
        }
    }
    if (r->operation != NOJU_LOAD) return false;
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        if (!(r->edits & (UINT32_C(1) << i))) continue;
        const noju_range *range = modula_noju_range(i + 1);
        if (!range || r->values[i] < range->min || r->values[i] > range->max) return false;
    }
    return true;
}

static void selected(noju_control_snapshot *snapshot) {
    if (snapshot->recall_result == NOJU_RECALL_OK ||
        snapshot->recall_result == NOJU_RECALL_NOT_REMEMBERED) changed();
}

// Called in RX order under the same serialized owner lock as Note On/Off.
void win_noju_program(unsigned slot) {
    // MIDI advances playing state without completing a UI request. Keep
    // the outstanding token and its storage result together until replaced.
    noju_control_snapshot snapshot = {.midi = true, .storage_result = published.storage_result};
    snapshot.recall_result = modula_noju_program(slot);
    selected(&snapshot);
    publish(&snapshot);
}

void win_noju_service(void) {
    AcquireSRWLockExclusive(&mailbox_lock);
    noju_control_request request = pending;
    pending = (noju_control_request){0};
    ReleaseSRWLockExclusive(&mailbox_lock);
    if (!request.edits && !request.filter_mask && !request.filters && !request.recall && request.operation == NOJU_LOAD) return;

    noju_control_snapshot snapshot = {0};
    tulip_win_amy_control_lock();
    acknowledged = request.token;
    if (!valid_request(&request) ||
        (request.generation && request.generation != generation &&
         !(request.recall && request.operation == NOJU_LOAD))) {
        snapshot.invalid_request = true;
        snapshot.recall_result = NOJU_RECALL_INVALID;
        snapshot.storage_result = PRESET_INVALID;
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
            if (request.edits & (UINT32_C(1) << i)) snapshot.results[i] = NOJU_PARAM_INVALID;
        publish(&snapshot);
        tulip_win_amy_control_unlock();
        return;
    }
    if (request.recall != NOJU_PRESET_NONE) {
        if (request.operation == NOJU_SAVE) {
            noju_entry entry;
            modula_noju_entry(request.recall, &entry);
            if (entry.status == PRESET_IO || (entry.status != PRESET_EMPTY && !request.overwrite))
                snapshot.storage_result = PRESET_IO;
            else snapshot.storage_result = modula_noju_save_named(request.recall, request.name);
            if (snapshot.storage_result == PRESET_OK) {
                users[request.recall - PRESET_USER] = (noju_entry){.status = PRESET_OK};
                strcpy(users[request.recall - PRESET_USER].name, request.name);
                changed();
            }
        } else {
            snapshot.recall_result = request.operation == NOJU_RESET ?
                modula_noju_reset() : modula_noju_recall(request.recall);
            selected(&snapshot);
        }
    } else {
        for (unsigned i = 0; i < 2; ++i)
            if ((request.filter_mask & (1u << i)) && !modula_noju_filter(i, (request.filters >> i) & 1))
                snapshot.filter_failed = true;
        // Apply the waveform before duty and enqueue pan last.
        apply_parameter(&request, &snapshot, NOJU_PARAM_TONE_A_WAVEFORM);
        apply_parameter(&request, &snapshot, NOJU_PARAM_TONE_B_WAVEFORM);
        for (unsigned id = NOJU_PARAM_TONE_A_LEVEL; id <= NOJU_CONTROL_COUNT; ++id)
            apply_parameter(&request, &snapshot, id);
        apply_parameter(&request, &snapshot, NOJU_PARAM_TONE_A_PAN);
        apply_parameter(&request, &snapshot, NOJU_PARAM_TONE_B_PAN);
    }
    if (request.edits & NOJU_MASTER_EDIT) {
        amy_event event = amy_default_event();
        event.bus = 0;
        event.volume = (float)request.master / 100;
        amy_add_event(&event);
        master_volume = request.master;
    }
    publish(&snapshot);
    tulip_win_amy_control_unlock();
}
