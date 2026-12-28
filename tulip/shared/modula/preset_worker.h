/* SPDX-License-Identifier: MIT */
#ifndef MODULA_PRESET_WORKER_H
#define MODULA_PRESET_WORKER_H
#include <stdbool.h>
#include <stddef.h>

/* Pass a Windows event or the FreeRTOS owner task handle for wakeup.
 * Owner only. A submitted job stays borrowed until take succeeds.
 * Drain accepted work before stop. Retain all resources on timeout. */
bool preset_worker_start(void *owner_event);
bool preset_worker_send(void (*job)(void));
bool preset_worker_take(unsigned timeout_ms);
bool preset_worker_stop(unsigned timeout_ms);
#endif
