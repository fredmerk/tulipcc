/* SPDX-License-Identifier: MIT */
#include "module_registry.h"

extern const modula_module_descriptor modula_noju_module;

static const modula_module_descriptor *const instruments[] = { &modula_noju_module };
const modula_module_registry modula_instruments = {
    .entries = instruments,
    .count = sizeof(instruments) / sizeof(instruments[0]),
};
