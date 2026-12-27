/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_STORAGE_H
#define MODULA_NATIVE_STORAGE_H

#include <stdbool.h>
#include <windows.h>
#include "modula/preset.h"
const preset_store *native_preset_store(const wchar_t *directory);

/* Create or reuse the data directory beside the native executable. */
bool native_storage_init(wchar_t directory[MAX_PATH]);
bool native_storage_test(const wchar_t *directory);

#endif
