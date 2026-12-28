/* SPDX-License-Identifier: MIT */
#ifndef MODULA_NATIVE_VALIDATION_H
#define MODULA_NATIVE_VALIDATION_H

#include <stdbool.h>

struct _lv_display_t;
void native_validation_create_ui(struct _lv_display_t *display);
const char *native_validation_workload(void);
void native_validation_heap(const char *stage);
void native_validation_report(void);
void native_validation_note(void);
void native_validation_touch(bool background_updated);
void native_validation_display_initialized(void);
void native_validation_display_handler_done(unsigned start_us);
void native_validation_display_flush(unsigned start_us, unsigned pixels, bool last);
void native_validation_scanout_event(bool frame_buffer_event);
void native_validation_writeback(unsigned elapsed_us, bool success);
#ifdef MODULA_NATIVE_QUALIFICATION
void native_validation_play(char command);
void native_validation_before_recovery(void);
#endif

#endif
