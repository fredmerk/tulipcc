/* SPDX-License-Identifier: MIT */
#ifndef MODULA_SWITCH_H
#define MODULA_SWITCH_H
#include <stdint.h>
#include <stdbool.h>

/* Serialized owner. Producers tag queued messages with the admitted epoch.
 * quiesce fences producers, drains storage and confirms silence. release
 * never drops code on failure. start must leave no resources on clean
 * refusal. A retained dependency requires explicit recovery. */
typedef enum { MX_PLAY, MX_DRAIN, MX_MAINTENANCE, MX_STARTING, MX_RETAINED } mx_mode;
typedef enum { MX_STARTED, MX_REFUSED, MX_UNSAFE } mx_start;
enum { MX_LOCAL = 128 };
typedef struct {
    bool (*available)(void *, unsigned bank);
    bool (*quiesce)(void *);
    bool (*release)(void *);
    mx_start (*start)(void *, unsigned bank, unsigned program);
    bool (*recall)(void *, unsigned program);
} mx_ops;

typedef struct {
    const mx_ops *ops;
    void *ctx;
    mx_mode mode;
    unsigned bank, source, channel;
    uint32_t epoch;
    uint8_t msb[16], lsb[16], pending[16];
    bool writing, confirming;
} mx_switch;

bool mx_admit(const mx_switch *s, uint32_t epoch);
void mx_route(mx_switch *s, unsigned source, unsigned channel);
bool mx_select(mx_switch *s, unsigned bank, unsigned program);
bool mx_midi(mx_switch *s, uint32_t epoch, unsigned source, const uint8_t *bytes, unsigned n);
bool mx_gear_release(mx_switch *s, uint32_t held_ms, bool cancelled);
bool mx_confirm(mx_switch *s, bool proceed);
bool mx_exit(mx_switch *s);
#endif
