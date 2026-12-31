/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WIN_NOJU_H
#define MODULA_WIN_NOJU_H

#include <windows.h>
#include "modula_ui/noju_control.h"

/* Main owns the wake handle and joins the audio owner before closing it. */
void win_noju_bind_wake(HANDLE handle);
void win_noju_submit(const noju_control_request *request);
bool win_noju_read(uint32_t revision, noju_control_snapshot *state);

/* Serialized control owner. A failed stop retains the session for retry after join. */
bool win_noju_started(void);
bool win_noju_stop(DWORD timeout_ms);
void win_noju_program(unsigned slot);
void win_noju_service(void);
void win_noju_noise_cc(unsigned value);
void win_noju_cancel_noise(void);
bool win_noju_retry_pending(void);

#endif
