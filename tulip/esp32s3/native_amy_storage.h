/* SPDX-License-Identifier: MIT */
#ifndef MODULA_ESP32_NATIVE_AMY_STORAGE_H
#define MODULA_ESP32_NATIVE_AMY_STORAGE_H

#include "amy.h"

/* Prepare the five file hooks in a native config before publishing it to AMY.
 * The calling, long-lived control task becomes their exclusive owner. It must
 * also own the native storage mounts and must never execute audio rendering.
 * Registration does not mount storage or start AMY. */
int modula_amy_storage_register(amy_config_t *config);

/* Most recent file-hook error on the owner task (zero on success, including
 * EOF). AMY's unsigned and void hook signatures cannot carry these errors.
 * A non-owner or interrupt caller receives -EPERM without accessing storage. */
int modula_amy_storage_last_error(void);

#endif
