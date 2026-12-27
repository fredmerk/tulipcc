/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MODULE_H
#define MODULA_MODULE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    char suffix[3];
    uint32_t accent;
} modula_mark;

enum {
    MODULA_MODULE_STATE_CAPACITY = 1024,
    MODULA_MODULE_STATE_ALIGNMENT = 16,
};

typedef struct {
    const char *identifier;
    const char *name;
    const char *version;
    size_t state_size;
    size_t state_alignment;
    bool (*init)(unsigned char *state);
    void (*deinit)(unsigned char *state);
    bool (*activate)(unsigned char *state);
    /* False keeps the module active, for example when a bounded engine lock
     * cannot be acquired. The owner may retry or retain it. */
    bool (*deactivate)(unsigned char *state);
    modula_mark mark;
} modula_module_descriptor;

typedef enum {
    MODULA_MODULE_OK,
    MODULA_MODULE_INVALID_DESCRIPTOR,
    MODULA_MODULE_BAD_STATE,
    MODULA_MODULE_INIT_FAILED,
    MODULA_MODULE_CORRUPT,
    MODULA_MODULE_ACTIVATE_FAILED,
    MODULA_MODULE_DEACTIVATE_FAILED,
} modula_module_result;

size_t modula_module_count(void);
const modula_module_descriptor *modula_module_at(size_t index);
bool modula_module_descriptor_valid(const modula_module_descriptor *module);

/* One serialized control context owns these calls and all callbacks. */
modula_module_result modula_module_load(size_t index);
modula_module_result modula_module_activate(void);
modula_module_result modula_module_deactivate(void);
modula_module_result modula_module_unload(void);

#endif
