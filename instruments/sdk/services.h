/* SPDX-License-Identifier: MIT */
#ifndef MODULA_SERVICES_H
#define MODULA_SERVICES_H
#include "amy_voice_control.h"
#include "modula/preset.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

typedef struct modula_services_v1 {
    uint32_t bytes;
    __typeof__(&amy_voice_open) fn_amy_voice_open;
    __typeof__(&amy_voice_apply) fn_amy_voice_apply;
    __typeof__(&amy_voice_filter) fn_amy_voice_filter;
    __typeof__(&amy_voice_recall) fn_amy_voice_recall;
    __typeof__(&amy_voice_close) fn_amy_voice_close;
    __typeof__(&preset_cached_get) fn_preset_cached_get;
    __typeof__(&preset_cached_recall) fn_preset_cached_recall;
    __typeof__(&preset_complete) fn_preset_complete;
    __typeof__(&preset_get) fn_preset_get;
    __typeof__(&preset_recall) fn_preset_recall;
    __typeof__(&preset_reset) fn_preset_reset;
    __typeof__(&preset_restore) fn_preset_restore;
    __typeof__(&preset_save) fn_preset_save;
    __typeof__(&preset_session_open) fn_preset_session_open;
    __typeof__(&preset_submit) fn_preset_submit;
    __typeof__(&snprintf) fn_snprintf;
    __typeof__(&memcpy) fn_memcpy;
    __typeof__(&memset) fn_memset;
    __typeof__(&memcmp) fn_memcmp;
    __typeof__(&strcpy) fn_strcpy;
    __typeof__(&strlen) fn_strlen;
} modula_services_v1;

#ifdef MODULA_SERVICE_CLIENT
static const modula_services_v1 *services;
#define amy_voice_open services->fn_amy_voice_open
#define amy_voice_apply services->fn_amy_voice_apply
#define amy_voice_filter services->fn_amy_voice_filter
#define amy_voice_recall services->fn_amy_voice_recall
#define amy_voice_close services->fn_amy_voice_close
#define preset_cached_get services->fn_preset_cached_get
#define preset_cached_recall services->fn_preset_cached_recall
#define preset_complete services->fn_preset_complete
#define preset_get services->fn_preset_get
#define preset_recall services->fn_preset_recall
#define preset_reset services->fn_preset_reset
#define preset_restore services->fn_preset_restore
#define preset_save services->fn_preset_save
#define preset_session_open services->fn_preset_session_open
#define preset_submit services->fn_preset_submit
#define snprintf services->fn_snprintf
#ifdef __XTENSA__
/* GCC emits these calls for structure assignment and initialization. */
void *memcpy(void *dst, const void *src, size_t n) {
    return services->fn_memcpy(dst, src, n);
}
void *memset(void *dst, int c, size_t n) {
    return services->fn_memset(dst, c, n);
}
#endif
#define memcmp services->fn_memcmp
#define strcpy services->fn_strcpy
#define strlen services->fn_strlen
#else
static const modula_services_v1 modula_services = {
    sizeof(modula_services_v1),
    .fn_amy_voice_open = amy_voice_open,
    .fn_amy_voice_apply = amy_voice_apply,
    .fn_amy_voice_filter = amy_voice_filter,
    .fn_amy_voice_recall = amy_voice_recall,
    .fn_amy_voice_close = amy_voice_close,
    .fn_preset_cached_get = preset_cached_get,
    .fn_preset_cached_recall = preset_cached_recall,
    .fn_preset_complete = preset_complete,
    .fn_preset_get = preset_get,
    .fn_preset_recall = preset_recall,
    .fn_preset_reset = preset_reset,
    .fn_preset_restore = preset_restore,
    .fn_preset_save = preset_save,
    .fn_preset_session_open = preset_session_open,
    .fn_preset_submit = preset_submit,
    .fn_snprintf = snprintf,
    .fn_memcpy = memcpy,
    .fn_memset = memset,
    .fn_memcmp = memcmp,
    .fn_strcpy = strcpy,
    .fn_strlen = strlen,
};
#endif
#endif
