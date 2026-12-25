/* SPDX-License-Identifier: MIT */
#ifndef TEST_MIDI_FREERTOS_H
#define TEST_MIDI_FREERTOS_H

#include <stdint.h>
#include <windows.h>

typedef uint32_t TickType_t;
typedef SRWLOCK portMUX_TYPE;
#define pdTRUE 1
#define portMAX_DELAY UINT32_MAX
#define portMUX_INITIALIZER_UNLOCKED SRWLOCK_INIT
#define portENTER_CRITICAL AcquireSRWLockExclusive
#define portEXIT_CRITICAL ReleaseSRWLockExclusive
BOOL portTRY_ENTER_CRITICAL(portMUX_TYPE *lock, int timeout);

#endif
