/* SPDX-License-Identifier: MIT */
#include "win_noju.h"
#include "win_midi.h"
#include "amy.h"

static SRWLOCK mailbox_lock = SRWLOCK_INIT;
static HANDLE wake;
static noju_control_request pending;
static noju_control_snapshot published;
static uint8_t master_volume;

void win_noju_bind_wake(HANDLE handle) {
    wake = handle;
}

void win_noju_submit(const noju_control_request *request) {
    /* LVGL sends at most one outstanding batch. No instrument operation
     * runs under this lock or on the submitting thread. */
    AcquireSRWLockExclusive(&mailbox_lock);
    pending = *request;
    ReleaseSRWLockExclusive(&mailbox_lock);
    SetEvent(wake); // The owner's bounded wait also checks for missed signals.
}

bool win_noju_read(uint32_t revision, noju_control_snapshot *state) {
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
    master_volume = 100;
    noju_control_snapshot snapshot = {0};
    tulip_win_amy_control_lock();
    snapshot.storage_result = modula_noju_restore_status();
    publish(&snapshot);
    tulip_win_amy_control_unlock();
}

void win_noju_service(void) {
    AcquireSRWLockExclusive(&mailbox_lock);
    noju_control_request request = pending;
    pending.edits = 0;
    pending.recall = NOJU_PRESET_NONE;
    ReleaseSRWLockExclusive(&mailbox_lock);
    if (!request.edits && request.recall == NOJU_PRESET_NONE) return;

    noju_control_snapshot snapshot = {0};
    tulip_win_amy_control_lock();
    if (request.recall != NOJU_PRESET_NONE) {
        if (request.operation == NOJU_SAVE)
            snapshot.storage_result = modula_noju_save(request.recall);
        else if (request.operation == NOJU_RESET)
            snapshot.recall_result = modula_noju_reset();
        else
            snapshot.recall_result = modula_noju_recall(request.recall);
    } else {
        // Apply waveform dependencies first. Pan enqueues AMY deltas and
        // must follow the edits that require an empty event queue.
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
