/* SPDX-License-Identifier: MIT */
#ifndef MODULA_MODULE_REGISTRY_H
#define MODULA_MODULE_REGISTRY_H

#include "module.h"

typedef struct {
    const modula_module_descriptor *const *entries;
    size_t count;
} modula_module_registry;

extern const modula_module_registry modula_instruments;

#endif
