/* SPDX-License-Identifier: MIT */
#pragma once
#include "modula/preset.h"
typedef struct _lv_obj_t lv_obj_t;
typedef struct mx_widgets mx_widgets;
typedef struct { _Alignas(16) unsigned char data[256]; } mx_gesture;
typedef struct { _Alignas(16) unsigned char data[1536]; } mx_readout;
typedef enum { MX_REJECTED, MX_CHANGED, MX_SUBMITTED, MX_NAVIGATED } mx_action;

/* Optional instrument-owned LVGL surface. The UI has no access to the
 * playing state. The two owners communicate by copying bounded records.
 * All widgets and their callbacks must be children of the supplied root.
 * Use screen coordinates below the host header. The host clips rows 0–63
 * and layers its common footer controls above the musical surface. */
typedef struct mx_panel {
    uint32_t bytes;
    /* LVGL owner */
    bool (*create)(const mx_widgets *, lv_obj_t *, void (*panic)(void), void (*gate)(bool));
    bool (*key)(const char *,int);
    void (*sync)(const mx_readout *);
    bool (*take)(mx_gesture *);
    /* Control owner */
    void (*read)(mx_readout *,preset_session *,unsigned);
    mx_action (*apply)(const mx_gesture *,preset_session *,int *);
    void (*saved)(const preset_job *);
    void (*program)(unsigned,bool);
} mx_panel;
