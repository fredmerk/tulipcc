/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_QUALIFICATION_H
#define MODULA_NATIVE_QUALIFICATION_H

#include <stdbool.h>

void native_qualification_boot(void);
void native_qualification_after_recovery(void);
bool native_qualification_poll(void);
bool native_qualification_full_redraw(void);
bool native_qualification_fail_writeback(void);
bool native_qualification_fail_panel_delete(void);
bool native_qualification_short_write(void);
void native_qualification_render_gate(unsigned core);
void native_qualification_audio_stack(unsigned core, unsigned now_us);
void native_qualification_before_recovery(unsigned last_submit_us, unsigned last_failure_us);
void native_qualification_flush(unsigned start_us, unsigned width, unsigned height);
void native_qualification_report(void);

#endif
