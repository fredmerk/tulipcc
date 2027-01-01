/* SPDX-License-Identifier: MIT */
#ifndef MODULA_INSTRUMENT_MODULE_V1_H
#define MODULA_INSTRUMENT_MODULE_V1_H

#include <stdint.h>

/* Target-specific native code. Only the host's serialized control owner
 * may dispatch. The host owns the state and the service table. */
enum {
    MODULA_ABI_V1 = 1,
    MODULA_STATE_MAX = 1024,
    MODULA_MODULE_PROBE = 0,
    MODULA_MODULE_START = 1,
    MODULA_MODULE_LEVEL = 2,
    MODULA_MODULE_NOTE = 3,
    MODULA_MODULE_STOP = 4,
    MODULA_MODULE_PARAMETER = 5,
    MODULA_WAVE_SINE = 0
};

typedef struct {
    uint32_t abi, bytes;
    void *context;
    int32_t (*open_voice)(void *context, uint32_t wave, uint32_t level);
    int32_t (*set_level)(void *context, uint32_t level);
    int32_t (*note)(void *context, uint32_t key, uint32_t velocity);
    int32_t (*close)(void *context);
} modula_host_v1;

/* PROBE returns the required state bytes. Other operations return zero on
 * success and negative on failure. NOTE velocity zero means release. On a
 * failed STOP the host retains code and state. No callback owns its arguments. */
typedef int32_t (*modula_entry_v1)(const modula_host_v1 *, void *, uint32_t, uint32_t, uint32_t);
#ifdef _WIN32
#define MODULA_EXPORT __declspec(dllexport)
#else
#define MODULA_EXPORT __attribute__((section(".text.modula_entry"), used))
#endif

MODULA_EXPORT int32_t modula_instrument_v1(const modula_host_v1 *host, void *state,
                                          uint32_t operation, uint32_t value, uint32_t velocity);
#endif
