/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WINDOWS_LOADER_H
#define MODULA_WINDOWS_LOADER_H
#include <stdbool.h>
#include <stddef.h>
#include "module_v1.h"

typedef struct {
    void *library;
    modula_entry_v1 entry;
} modula_windows_image;

bool modula_windows_open(modula_windows_image *out, const wchar_t *absolute_path);
bool modula_windows_close(modula_windows_image *image);
#endif
