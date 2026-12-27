/* SPDX-License-Identifier: MIT */
#ifndef MODULA_WIN_NOJU_H
#define MODULA_WIN_NOJU_H

#include <windows.h>
#include "modula_ui/noju_control.h"

/* Main owns the wake handle and joins the audio owner before closing it. */
void win_noju_bind_wake(HANDLE handle);
void win_noju_submit(const noju_control_request *request);
bool win_noju_read(uint32_t revision, noju_control_snapshot *state);

/* Existing audio control thread only. */
void win_noju_started(void);
void win_noju_program(unsigned slot);
void win_noju_service(void);

#endif
