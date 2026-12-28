/* SPDX-License-Identifier: MIT */
#include "win_noju.h"
#include "win_midi.h"
#include "amy.h"
#include "modula/preset_worker.h"
#include <string.h>
#include <stdio.h>

static SRWLOCK mailbox_lock = SRWLOCK_INIT;
static HANDLE wake;
static noju_control_request pending;
static noju_control_snapshot published;
static uint8_t master_volume;
static noju_entry users[PRESET_COUNT - PRESET_USER];
static uint32_t generation, acknowledged;
static preset_session storage;
static preset_job job;
static bool attached, remember_failed;
static bool worker_active, writing_midi, prefer_preset;
static uint32_t save_token, save_completed;
static preset_result save_result;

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
    snapshot->saving = attached && storage.target != PRESET_NONE;
    snapshot->save_completed = save_completed;
    snapshot->save_result = save_result;
    snapshot->remember_failed = remember_failed;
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

bool win_noju_started(void) {
    if (worker_active) return false;
    attached = modula_noju_session(&storage);
    if (attached || win_midi_settings_enabled()) {
        if (!preset_worker_start(wake)) {
            if (attached) modula_noju_session(NULL);
            attached = false;
            return false;
        }
        worker_active = true;
        prefer_preset = false;
    }
    remember_failed = false;
    save_completed = 0;
    save_result = PRESET_OK;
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
    return true;
}

static void finish_job(void) {
    if (writing_midi) {
        win_midi_finish_settings();
        writing_midi = false;
        prefer_preset = true;
        return;
    }
    prefer_preset = false;
    noju_control_snapshot state = published;
    if (job.save) {
        modula_noju_saved(&job);
        save_completed = save_token;
        save_result = job.result;
        state.storage_result = save_result;
        if (job.result == PRESET_OK) {
            modula_noju_entry(job.slot, &users[job.slot - PRESET_USER]);
            if (!storage.switched) remember_failed = false;
        }
    } else {
        preset_complete(&storage, &job);
        bool failed = job.result != PRESET_OK;
        if (storage.remember != PRESET_NONE || failed == remember_failed) return;
        remember_failed = failed;
    }
    publish(&state);
}

static void write_preset(void) {
    preset_execute(&job);
}

// Alternate ready sources. Only one job can borrow the shared worker.
static void dispatch(void) {
    while (worker_active && !storage.active && !writing_midi) {
        bool preset_ready = attached && (storage.target != PRESET_NONE || storage.remember != PRESET_NONE);
        if (!prefer_preset || !preset_ready) writing_midi = win_midi_stage_settings();
        if (!writing_midi && (!preset_ready || !preset_dispatch(&storage, &job))) return;
        if (preset_worker_send(writing_midi ? win_midi_write_settings : write_preset)) return;
        if (!writing_midi) job.result = PRESET_IO;
        finish_job();
    }
}

bool win_noju_stop(DWORD timeout_ms) {
    if (!worker_active) return true;
    if (attached) storage.stopping = true;
    // No AMY or mailbox lock while draining a job and the last selection.
    DWORD start = GetTickCount();
    dispatch();
    while (storage.active || writing_midi) {
        DWORD elapsed = GetTickCount() - start;
        if (!preset_worker_take(elapsed < timeout_ms ? timeout_ms - elapsed : 0)) return false;
        finish_job();
        dispatch();
    }
    DWORD elapsed = GetTickCount() - start;
    if (!preset_worker_stop(elapsed < timeout_ms ? timeout_ms - elapsed : 0)) return false;
    if (save_result != PRESET_OK || remember_failed)
        fprintf(stderr, "Preset persistence failed before shutdown (save=%d selection=%d)\n",
                save_result, remember_failed);
    if (attached) modula_noju_session(NULL);
    worker_active = attached = false;
    return true;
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
    dispatch();
}

void win_noju_service(void) {
    AcquireSRWLockExclusive(&mailbox_lock);
    noju_control_request request = pending;
    pending = (noju_control_request){0};
    ReleaseSRWLockExclusive(&mailbox_lock);
    tulip_win_amy_control_lock();
    bool complete = worker_active && (storage.active || writing_midi) && preset_worker_take(0);
    bool empty = !request.edits && !request.filter_mask && !request.filters &&
                 !request.recall && request.operation == NOJU_LOAD;
    noju_control_snapshot snapshot = {0};
    if (complete) finish_job();
    dispatch();
    if (empty) {
        tulip_win_amy_control_unlock();
        return;
    }
    acknowledged = request.token;
    if (request.operation == NOJU_SAVE && attached && (storage.stopping || storage.target != PRESET_NONE)) {
        snapshot.storage_result = PRESET_BUSY;
        publish(&snapshot);
        tulip_win_amy_control_unlock();
        return;
    }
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
            snapshot.storage_result = attached ?
                modula_noju_submit(request.recall, request.name, request.overwrite) : PRESET_IO;
            if (snapshot.storage_result == PRESET_OK) {
                save_token = request.token;
                snapshot.storage_result = PRESET_BUSY;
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
    dispatch();
    tulip_win_amy_control_unlock();
}
