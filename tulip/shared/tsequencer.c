
#include "tsequencer.h"
#include "vm_callbacks.h"
#include <inttypes.h>

MP_REGISTER_ROOT_POINTER(mp_obj_t sequencer_callbacks[SEQUENCER_SLOTS]);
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
        mp_obj_t callback = MP_STATE_PORT(defer_callbacks)[i];
        if(callback != NULL && get_time_ms() > defer_sysclock[i]) {
            //fprintf(stderr, "calling defer with sysclock %" PRId64 " and actual %" PRId64"\n", defer_sysclock[i], get_time_ms() );
            // A full scheduler queue leaves the slot pending: it is offered again on the next sequencer tick
            // (the same test as above), instead of being cleared and lost.
            if(mp_sched_schedule(callback, MP_STATE_PORT(defer_args)[i])) {
                MP_STATE_PORT(defer_callbacks)[i] = NULL; defer_sysclock[i] = 0; MP_STATE_PORT(defer_args)[i] = NULL;
            }
        }
    }

    for(uint8_t i=0;i<SEQUENCER_SLOTS;i++) {
        if(sequencer_period[i]!=0) {
            // The slot can be cleared concurrently (callback first, then period), so test the callback itself
            mp_obj_t callback = MP_STATE_PORT(sequencer_callbacks)[i];
            if(callback == NULL) continue;
            uint32_t offset = tick_count % sequencer_period[i];
            if(offset == sequencer_tick[i]) {
                // A periodic tick that cannot be queued is dropped; the next period delivers again.
                mp_sched_schedule(callback, mp_obj_new_int(tick_count));
            }
        }
    }
}


void tsequencer_init() {
    for(uint8_t i=0;i<SEQUENCER_SLOTS;i++) { MP_STATE_PORT(sequencer_callbacks)[i] = NULL; sequencer_period[i] = 0; sequencer_tick[i] = 0; }
    for(uint8_t i=0;i<DEFER_SLOTS;i++) { MP_STATE_PORT(defer_callbacks)[i] = NULL; MP_STATE_PORT(defer_args)[i] = NULL; defer_sysclock[i] = 0; }
    // These ports install the hook in the initial AMY config, before rendering.
    #if !defined(AMY_IS_EXTERNAL) && !defined(TULIP_WINDOWS_PORT) && !(defined(ESP_PLATFORM) && defined(TULIP))
    amy_global.config.amy_external_sequencer_hook = tulip_amy_sequencer_hook;
    #endif
}
