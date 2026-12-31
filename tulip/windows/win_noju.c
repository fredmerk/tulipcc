/* SPDX-License-Identifier: MIT */
#include "win_noju.h"
#include "win_midi.h"

static SRWLOCK mailbox_lock = SRWLOCK_INIT;
static void mailbox_enter(void) { AcquireSRWLockExclusive(&mailbox_lock); }
static void mailbox_leave(void) { ReleaseSRWLockExclusive(&mailbox_lock); }
static void owner_signal(void *handle) { SetEvent(handle); }
static uint32_t owner_ms(void) { return GetTickCount(); }
#define control_lock tulip_win_amy_control_lock
#define control_unlock tulip_win_amy_control_unlock
#define owner_midi_settings_enabled win_midi_settings_enabled
#define owner_midi_stage_settings win_midi_stage_settings
#define owner_midi_write_settings win_midi_write_settings
#define owner_midi_finish_settings win_midi_finish_settings
#include "modula_ui/noju_owner.h"

void win_noju_bind_wake(HANDLE handle) { owner_bind_wake(handle); }
void win_noju_submit(const noju_control_request *r) { owner_submit(r); }
bool win_noju_read(uint32_t rev, noju_control_snapshot *s) { return owner_read(rev, s); }
bool win_noju_started(void) { return owner_started(false); }
bool win_noju_stop(DWORD ms) { return owner_stop(ms); }
void win_noju_program(unsigned slot) { owner_program(slot); }
void win_noju_service(void) { owner_service(); }
void win_noju_noise_cc(unsigned value) { owner_noise_cc(value); }
void win_noju_cancel_noise(void) { owner_cancel_noise(); }
bool win_noju_retry_pending(void) {
    control_lock();
    bool retry = noise_pending;
    control_unlock();
    return retry;
}
