/* SPDX-License-Identifier: MIT */
#ifndef MODULA_R11_LOADER_H
#define MODULA_R11_LOADER_H
#include <stdbool.h>
#include <stddef.h>
#include "module_v1.h"

typedef struct {
    void *allocation, *data;
    modula_entry_v1 entry;
} modula_r11_image;

/* For a trusted, previously verified development image only. The same
 * serialized task copies, synchronizes and dispatches the probe entry. */
bool modula_r11_open(modula_r11_image *out, const unsigned char *code, size_t size, size_t offset);
bool modula_r11_close(modula_r11_image *image);
#endif
