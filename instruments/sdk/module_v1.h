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
    MODULA_MODULE_PROGRAM = 6,
    MODULA_MODULE_READ = 7,
    MODULA_MODULE_SAVE = 8,
    MODULA_MODULE_CAPTURE = 9,
    MODULA_MODULE_RESTORE = 10,
    MODULA_MODULE_DESCRIBE = 11,
    MODULA_MODULE_DETAIL = 12,
    MODULA_MODULE_FETCH = 13,
    MODULA_MODULE_VALIDATE = 14,
    MODULA_MODULE_PUT = 15,
    MODULA_MODULE_BANK = 16,
    MODULA_WAVE_SINE = 0
};

typedef struct {
    uint32_t identity;
    uint16_t schema;
    uint8_t size, program;
    uint8_t bytes[65];
} modula_sound_v1;

#ifdef MODULA_PRODUCT
typedef struct {
    uint32_t identity, schema, count;
    uint32_t low, high, initial, default_cc;
    char label[24];
} modula_detail_v1;
#endif

typedef struct {
    uint32_t abi, bytes;
    void *context;
    int32_t (*open_voice)(void *context, uint32_t wave, uint32_t level);
    int32_t (*set_level)(void *context, uint32_t level);
    int32_t (*note)(void *context, uint32_t key, uint32_t velocity);
    int32_t (*close)(void *context);
    const struct modula_services_v1 *services;
    const void *storage; /* Optional preset_store for this instrument. */
    modula_sound_v1 *sound; /* Owner scratch for capture and restore only. */
#ifdef MODULA_PRODUCT
    modula_detail_v1 *detail;
    const struct mx_panel **panel;
    void **preset; /* borrowed preset_bank during activation */
#endif
} modula_host_v1;

/* PROBE returns state bytes and READ returns a value. Other calls return zero on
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
