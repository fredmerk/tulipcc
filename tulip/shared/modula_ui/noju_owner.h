/* SPDX-License-Identifier: MIT */
#pragma once
/* One instance in each platform's serialized owner. The platform supplies
 * mailbox, wake, clock, control lock and MIDI preference operations. */
#include "noju_control.h"
#include "modula/preset_worker.h"
#include "amy.h"
#include <stdio.h>
#include <string.h>

static void *wake;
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

// NOJU-specific CC2 assignment, serialized with patch changes. A zero target
// is a real command. Keep one outstanding target, not a queue of CC events.
static unsigned noise_target;
static bool noise_pending, noise_failed;
static void owner_cancel_noise(void) {
    noise_pending = noise_failed = false;
}
static void owner_noise_cc(unsigned value) {
    noise_target = (value * modula_noju_range(NOJU_PARAM_NOISE)->max + 63) / 127;
    noise_pending = true;
    noise_failed = false;
}

static void changed(void) {
    owner_cancel_noise();
    if (!++generation) ++generation;
}

static void owner_bind_wake(void *handle) {
    wake = handle;
}

static void owner_submit(const noju_control_request *request) {
    if (!request) return;
    /* LVGL sends at most one outstanding batch. No instrument operation
     * runs under this lock or on the submitting thread. */
    mailbox_enter();
    pending = *request;
    mailbox_leave();
    owner_signal(wake);
}

static bool owner_read(uint32_t revision, noju_control_snapshot *state) {
    if (!state) return false;
    mailbox_enter();
    bool available = published.revision != revision;
    if (available) *state = published;
    mailbox_leave();
    return available;
}

/* The caller owns AMY control. Publish all values from one owner operation. */
static void publish(noju_control_snapshot *snapshot) {
    snapshot->noise_pending = noise_pending;
    snapshot->noise_failed = noise_failed;
    snapshot->preset = modula_noju_current_preset();
    snapshot->edited = modula_noju_is_edited();
    snapshot->generation = generation;
    snapshot->acknowledged = acknowledged;
    snapshot->filters = modula_noju_filters();
    snapshot->recovered = modula_noju_recovered();
    memcpy(snapshot->users, users, sizeof(users));
    memcpy(snapshot->name, modula_noju_name(), sizeof(snapshot->name));
    snapshot->master = master_volume;
    snapshot->read_only = !attached;
    snapshot->saving = attached && storage.target != PRESET_NONE;
    snapshot->save_completed = save_completed;
    snapshot->save_result = save_result;
    snapshot->remember_failed = remember_failed;
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        unsigned value;
        if (modula_noju_get_parameter(i + 1, &value)) snapshot->values[i] = (uint16_t)value;
    }
    mailbox_enter();
    snapshot->revision = published.revision + 1;
    published = *snapshot;
    mailbox_leave();
}

static void apply_parameter(noju_control_request *request, noju_control_snapshot *snapshot,
                            noju_parameter_id id) {
    unsigned slot = id - 1;
    uint32_t bit = UINT32_C(1) << slot;
    if (!(request->edits & bit)) return;
    snapshot->results[slot] = modula_noju_set_parameter(id, request->values[slot]);
    request->edits &= ~bit;
}

static void follow_sound(noju_control_snapshot *state) {
    unsigned id = modula_noju_current_preset();
    state->cursor = id && id < PRESET_USER ? id - NOJU_PRESET_INIT : id;
    state->navigation = NAV_OK;
}

static bool owner_started(bool resume) {
    if (worker_active) return false;
    attached = modula_noju_session(&storage);
    if (attached || owner_midi_settings_enabled()) {
        if (!preset_worker_start(wake)) {
            if (attached) modula_noju_session(NULL);
            attached = false;
            return false;
        }
        worker_active = true;
        prefer_preset = false;
    }
    remember_failed = false;
    mailbox_enter();
    if (!resume) {
        acknowledged = save_completed = 0;
        save_result = PRESET_OK;
    }
    bool cancelled = resume && pending.token;
    if (cancelled) acknowledged = pending.token;
    pending = (noju_control_request){0};
    mailbox_leave();
    changed();
    if (!resume) master_volume = 100;
    noju_control_snapshot snapshot = {0};
    control_lock();
    if (resume) {
        amy_event event = amy_default_event();
        event.bus = 0;
        event.volume = (float)master_volume / 100;
        amy_add_event(&event);
    }
    follow_sound(&snapshot);
    snapshot.invalid_request = cancelled;
    snapshot.storage_result = modula_noju_restore_status();
    for (unsigned slot = PRESET_USER; slot < PRESET_COUNT; ++slot)
        modula_noju_entry(slot, &users[slot - PRESET_USER]);
    publish(&snapshot);
    control_unlock();
    return true;
}

static void finish_job(void) {
    if (writing_midi) {
        owner_midi_finish_settings();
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
            if (!storage.switched) {
                remember_failed = false;
                follow_sound(&state);
            }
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
        if (!prefer_preset || !preset_ready) writing_midi = owner_midi_stage_settings();
        if (!writing_midi && (!preset_ready || !preset_dispatch(&storage, &job))) return;
        if (preset_worker_send(writing_midi ? owner_midi_write_settings : write_preset)) return;
        if (!writing_midi) job.result = PRESET_IO;
        finish_job();
    }
}

static bool owner_stop(uint32_t timeout_ms) {
    owner_cancel_noise();
    if (!worker_active) return true;
    if (attached) storage.stopping = true;
    // No AMY or mailbox lock while draining a job and the last selection.
    uint32_t start = owner_ms();
    dispatch();
    while (storage.active || writing_midi) {
        uint32_t elapsed = owner_ms() - start;
        if (!preset_worker_take(elapsed < timeout_ms ? timeout_ms - elapsed : 0)) return false;
        finish_job();
        dispatch();
    }
    uint32_t elapsed = owner_ms() - start;
    if (!preset_worker_stop(elapsed < timeout_ms ? timeout_ms - elapsed : 0)) return false;
    if (save_result != PRESET_OK || remember_failed)
        fprintf(stderr, "Preset persistence failed before shutdown (save=%d selection=%d)\n",
                save_result, remember_failed);
    if (attached && !modula_noju_session(NULL)) return false;
    worker_active = attached = false;
    return true;
}

/* Reject malformed batches before applying even the first edit. Runtime
 * contention still has per-parameter results. */
static bool valid_request(const noju_control_request *r) {
    if ((r->filter_mask & ~3u) || (r->filters & ~r->filter_mask) ||
        (r->operation != NOJU_EDIT && r->filter_mask)) return false;
    const uint32_t parameters = NOJU_MASTER_EDIT - 1;
    if (r->edits & ~(parameters | NOJU_MASTER_EDIT)) return false;
    if ((r->edits & NOJU_MASTER_EDIT) && (r->master < 0 || r->master > 100)) return false;
    if (r->operation == NOJU_SAVE && (!r->recall || r->edits)) return false;
    if (r->operation != NOJU_EDIT) {
        if (r->edits & parameters) return false;
        bool user = (unsigned)r->recall >= PRESET_USER && (unsigned)r->recall < PRESET_COUNT;
        switch (r->operation) {
        case NOJU_LOAD: return r->recall < PRESET_COUNT;
        case NOJU_SAVE:
            return !noise_pending && user && r->generation == generation && r->source_revision == published.revision &&
                   modula_noju_is_edited() &&
                   modula_noju_name_valid(r->name);
        case NOJU_RESET: return r->recall == modula_noju_current_preset();
        default: return false;
        }
    }
    if (r->recall) return false;
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        if (!(r->edits & (UINT32_C(1) << i))) continue;
        const noju_range *range = modula_noju_range(i + 1);
        if (!range || r->values[i] < range->min || r->values[i] > range->max) return false;
    }
    return true;
}

// MIDI and touch use the same zero-based bank. A fallback changes the
// playing patch (also during Save), never the last requested startup slot.
static void navigate(noju_control_snapshot *state, unsigned slot) {
    owner_cancel_noise();
    state->cursor = slot;
    state->navigation = NAV_OK;
    state->recall_result = modula_noju_program(slot);
    if (state->recall_result != NOJU_RECALL_OK && state->recall_result != NOJU_RECALL_NOT_REMEMBERED) {
        preset_result entry = slot < PRESET_USER ? PRESET_EMPTY : users[slot - PRESET_USER].status;
        if (state->recall_result == NOJU_RECALL_EMPTY ||
            (slot >= NOJU_FACTORY_COUNT && slot < PRESET_USER)) state->navigation = NAV_EMPTY;
        else if (entry == PRESET_CORRUPT || entry == PRESET_INCOMPATIBLE || entry == PRESET_INVALID)
            state->navigation = NAV_INVALID;
        else state->navigation = NAV_ERROR;
        unsigned remember = storage.remember;
        noju_recall_result fallback = modula_noju_recall(NOJU_PRESET_INIT);
        storage.remember = remember;
        if (fallback != NOJU_RECALL_OK) {
            state->navigation = NAV_FAILED;
            state->recall_result = fallback;
            return;
        }
    }
    changed();
}

// RX order within a bounded batch. A later program supersedes the
// displayed selection but never acknowledges a pending UI token.
static void owner_program(unsigned slot) {
    if (slot >= PRESET_COUNT) return;
    noju_control_snapshot snapshot = {.midi = true, .storage_result = published.storage_result};
    navigate(&snapshot, slot);
    publish(&snapshot);
    dispatch();
}

static void owner_service(void) {
    mailbox_enter();
    noju_control_request request = pending;
    pending = (noju_control_request){0};
    mailbox_leave();
    control_lock();
    bool complete = worker_active && (storage.active || writing_midi) && preset_worker_take(0);
    bool empty = !request.edits && !request.filter_mask && !request.filters &&
                 !request.recall && request.operation == NOJU_EDIT;
    noju_control_snapshot snapshot = {0};
    if (complete) finish_job();
    dispatch();
    // Service at most one CC target per owner turn, even during unrelated
    // touch edits. A patch change or a fresh Noise edit takes precedence.
    bool noise_applied = false;
    if (noise_pending && request.operation == NOJU_EDIT &&
        !(request.edits & (UINT32_C(1) << (NOJU_PARAM_NOISE - 1)))) {
        noju_parameter_result result = modula_noju_set_parameter(NOJU_PARAM_NOISE, noise_target);
        noise_pending = result == NOJU_PARAM_BUSY;
        noise_failed = !noise_pending && result != NOJU_PARAM_OK;
        noise_applied = result == NOJU_PARAM_OK;
    }
    if (empty) {
        if (noise_applied || published.noise_pending != noise_pending || published.noise_failed != noise_failed) {
            snapshot = published;
            publish(&snapshot);
        }
        control_unlock();
        return;
    }
    snapshot.cursor = published.cursor;
    snapshot.navigation = published.navigation;
    acknowledged = request.token;
    if (request.operation == NOJU_SAVE && attached && (storage.stopping || storage.target != PRESET_NONE)) {
        snapshot.storage_result = PRESET_BUSY;
        publish(&snapshot);
        control_unlock();
        return;
    }
    if (!valid_request(&request) ||
        (request.generation && request.generation != generation &&
         request.operation != NOJU_LOAD)) {
        snapshot.invalid_request = true;
        snapshot.recall_result = NOJU_RECALL_INVALID;
        snapshot.storage_result = PRESET_INVALID;
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
            if (request.edits & (UINT32_C(1) << i)) snapshot.results[i] = NOJU_PARAM_INVALID;
        publish(&snapshot);
        control_unlock();
        return;
    }
    if (request.operation == NOJU_RESET || (request.edits & (UINT32_C(1) << (NOJU_PARAM_NOISE - 1))))
        owner_cancel_noise();
    if (request.operation != NOJU_EDIT) {
        if (request.operation == NOJU_SAVE) {
            snapshot.storage_result = attached ?
                modula_noju_submit(request.recall, request.name, request.overwrite) : PRESET_IO;
            if (snapshot.storage_result == PRESET_OK) {
                save_token = request.token;
                snapshot.storage_result = PRESET_BUSY;
            }
        } else if (request.operation == NOJU_RESET) {
            snapshot.recall_result = modula_noju_reset();
            if (snapshot.recall_result == NOJU_RECALL_OK) {
                follow_sound(&snapshot);
                changed();
            }
        } else navigate(&snapshot, request.recall);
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
    control_unlock();
}
