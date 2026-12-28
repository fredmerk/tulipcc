/* SPDX-License-Identifier: MIT */
#ifndef NATIVE_AUDIO_H
#define NATIVE_AUDIO_H

#include <stdint.h>
#include "amy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Native AMY audio and single-instrument owner.
 * One serialized owner task calls every function, never an ISR or an AMY
 * audio task. Native startup calls this only when audio is enabled. */

#define NATIVE_AUDIO_ERR_MODULE (-30)    /* instrument load or activation failed */
#define NATIVE_AUDIO_ERR_TERMINAL (-31)  /* recovery budget exhausted, no AMY calls */

enum {
    NATIVE_AUDIO_MAX_RESTARTS = 2,          /* per native_audio_start() */
    NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS = 3,  /* per failure episode */
};

typedef enum {
    NATIVE_AUDIO_STOPPED,   /* no backend, no instrument, core released */
    NATIVE_AUDIO_RUNNING,   /* first block submitted, instrument active */
    NATIVE_AUDIO_RETAINED,  /* quiescence unconfirmed; resources kept */
    NATIVE_AUDIO_FAULTED,   /* admission closed, owner release pending */
} native_audio_state;

/* Starts the backend and activates the registered NOJU instrument. An audio
 * task failure later sets fault_bits in the owner's notification value
 * (eSetBits); the owner then calls native_audio_recover(). */
amy_err_t native_audio_start(TaskHandle_t owner, uint32_t fault_bits);

/* Releases after a fault and restarts within the bounded budget. Call on each
 * fault notification, and after a delay while RETAINED. Returns AMY_OK when
 * running again, the release error while retained, or a terminal result. */
amy_err_t native_audio_recover(void);

/* Owner shutdown: deactivate, stop and unload, retaining on failure. */
amy_err_t native_audio_stop(void);
/* Outstanding release attempts in this fault episode. */
unsigned native_audio_release_attempts(void);

native_audio_state native_audio_get_state(void);

/* First runtime failure since native_audio_start(), preserved across stop
 * timeouts, recovery and restarts. AMY_OK if none. */
amy_err_t native_audio_first_fault(void);

#endif
