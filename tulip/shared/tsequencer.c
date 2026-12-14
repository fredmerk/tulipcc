
#include "tsequencer.h"
#include "vm_callbacks.h"
#include <inttypes.h>

// Concurrency: the VM task adds and removes slots, the AMY sequencer hook (a different thread or core) reads
// them and, for deferred calls, clears them. Every slot is published last-field-last with release/acquire
// accesses, the hook reads each field once, and a callback the VM removes stays rooted in the *_retired
// arrays until the slot is next removed, so a pointer the hook has already read cannot be collected
// before mp_sched_schedule queues it. No lock is taken: the hook may run on the audio path.
MP_REGISTER_ROOT_POINTER(mp_obj_t sequencer_callbacks[SEQUENCER_SLOTS]);
MP_REGISTER_ROOT_POINTER(mp_obj_t sequencer_retired[SEQUENCER_SLOTS]);
uint32_t sequencer_period[SEQUENCER_SLOTS];
uint32_t sequencer_tick[SEQUENCER_SLOTS];

MP_REGISTER_ROOT_POINTER(mp_obj_t defer_callbacks[DEFER_SLOTS]);
MP_REGISTER_ROOT_POINTER(mp_obj_t defer_args[DEFER_SLOTS]);
int64_t defer_sysclock[DEFER_SLOTS];

#ifdef AMY_IS_EXTERNAL
uint32_t sequencer_tick_count = 0;
#endif

void tulip_amy_sequencer_hook(uint32_t tick_count) {
    if (!tulip_vm_callbacks_ready()) return;
    #ifdef AMY_IS_EXTERNAL
        sequencer_tick_count = tick_count;
    #endif
    for(uint8_t i=0;i<DEFER_SLOTS;i++) {
        // The VM publishes the callback after its argument and deadline, so a visible callback is complete.
        mp_obj_t callback = __atomic_load_n(&MP_STATE_PORT(defer_callbacks)[i], __ATOMIC_ACQUIRE);
        if(callback != MP_OBJ_NULL && get_time_ms() > defer_sysclock[i]) {
            //fprintf(stderr, "calling defer with sysclock %" PRId64 " and actual %" PRId64"\n", defer_sysclock[i], get_time_ms() );
            // A full scheduler queue leaves the slot pending: it is offered again on the next sequencer tick
            // (the same test as above), instead of being cleared and lost.
            if(mp_sched_schedule(callback, MP_STATE_PORT(defer_args)[i])) {
                // The slot counts as free to the VM only once the callback is cleared, so clear it last.
                defer_sysclock[i] = 0; MP_STATE_PORT(defer_args)[i] = MP_OBJ_NULL;
                __atomic_store_n(&MP_STATE_PORT(defer_callbacks)[i], MP_OBJ_NULL, __ATOMIC_RELEASE);
            }
        }
    }

    for(uint8_t i=0;i<SEQUENCER_SLOTS;i++) {
        // One snapshot of the period: the VM can zero it between a test and the modulo below.
        uint32_t period = __atomic_load_n(&sequencer_period[i], __ATOMIC_ACQUIRE);
        if(period == 0) continue;
        mp_obj_t callback = __atomic_load_n(&MP_STATE_PORT(sequencer_callbacks)[i], __ATOMIC_ACQUIRE);
        if(callback == MP_OBJ_NULL) continue;
        if(tick_count % period == sequencer_tick[i]) {
            // A periodic tick that cannot be queued is dropped; the next period delivers again.
            mp_sched_schedule(callback, mp_obj_new_int(tick_count));
        }
    }
}

// VM side. Returns false if every deferred slot is in use.
bool tsequencer_defer(mp_obj_t callback, mp_obj_t arg, int64_t due_ms) {
    for(uint8_t i=0;i<DEFER_SLOTS;i++) {
        if(__atomic_load_n(&MP_STATE_PORT(defer_callbacks)[i], __ATOMIC_ACQUIRE) == MP_OBJ_NULL) {
            MP_STATE_PORT(defer_args)[i] = arg;
            defer_sysclock[i] = due_ms;
            __atomic_store_n(&MP_STATE_PORT(defer_callbacks)[i], callback, __ATOMIC_RELEASE);
            return true;
        }
    }
    return false;
}

// VM side. Returns the slot, or -1 if all are in use.
int8_t tsequencer_add(mp_obj_t callback, uint32_t tick, uint32_t period) {
    for(uint8_t i=0;i<SEQUENCER_SLOTS;i++) {
        if(MP_STATE_PORT(sequencer_callbacks)[i] == MP_OBJ_NULL) {
            sequencer_tick[i] = tick;
            __atomic_store_n(&MP_STATE_PORT(sequencer_callbacks)[i], callback, __ATOMIC_RELEASE);
            __atomic_store_n(&sequencer_period[i], period, __ATOMIC_RELEASE); // makes the slot live
            return i;
        }
    }
    return -1;
}

// VM side.
void tsequencer_remove(uint8_t slot) {
    if(slot >= SEQUENCER_SLOTS) return;
    __atomic_store_n(&sequencer_period[slot], 0, __ATOMIC_RELEASE); // stops the hook first
    sequencer_tick[slot] = 0;
    MP_STATE_PORT(sequencer_retired)[slot] = MP_STATE_PORT(sequencer_callbacks)[slot];
    __atomic_store_n(&MP_STATE_PORT(sequencer_callbacks)[slot], MP_OBJ_NULL, __ATOMIC_RELEASE);
}


void tsequencer_init() {
    for(uint8_t i=0;i<SEQUENCER_SLOTS;i++) { MP_STATE_PORT(sequencer_callbacks)[i] = NULL; MP_STATE_PORT(sequencer_retired)[i] = NULL; sequencer_period[i] = 0; sequencer_tick[i] = 0; }
    for(uint8_t i=0;i<DEFER_SLOTS;i++) { MP_STATE_PORT(defer_callbacks)[i] = NULL; MP_STATE_PORT(defer_args)[i] = NULL; defer_sysclock[i] = 0; }
    // These ports install the hook in the initial AMY config, before rendering.
    #if !defined(AMY_IS_EXTERNAL) && !defined(TULIP_WINDOWS_PORT) && !(defined(ESP_PLATFORM) && defined(TULIP))
    amy_global.config.amy_external_sequencer_hook = tulip_amy_sequencer_hook;
    #endif
}
