/* SPDX-License-Identifier: MIT */
#pragma once
#include "switch.h"
#include "session.h"

typedef struct {
    uint32_t identity;
    char name[16], description[48];
    uint8_t digest[32], icon[8];
    uint16_t version, schema;
    uint32_t accent;
} mx_item;

enum { MX_PICK = 1, MX_MAINTAIN, MX_LEAVE, MX_STAGE, MX_INSTALL, MX_REMOVE,
       MX_PARAMETER, MX_PROGRAM, MX_SAVE, MX_MIDI_SAVE, MX_ASSIGN, MX_CANCEL,
       MX_EXPORT, MX_IMPORT, MX_RESET };
typedef struct {
    uint32_t revision, epoch;
    mx_mode mode;
    unsigned bank, slot, count;
    int result;
    mx_item items[32], staged;
    struct { char label[24]; int low, high, value, cc, saved, saved_cc; } params[32];
    unsigned channel, saved_slot, saved_channel;
    char device[MODULA_MIDI_NAME_BYTES];
    char saved_device[MODULA_MIDI_NAME_BYTES];
    bool dirty, saved;
} mx_view;

typedef struct {
    bool (*start)(void);
    bool (*stop)(void);
    void (*fence)(void);
    void (*route)(midi_settings *, bool restore);
    void *wake;
} mx_device;
bool mx_storage_ready(void);

bool mx_boot(const preset_store *store, const mx_device *device);
bool mx_shutdown(void);
void mx_tick(void);
bool mx_playing(void);
bool mx_input(const uint8_t *msg, size_t n, unsigned channel);
void mx_clear_input(void);
bool mx_snapshot(mx_view *view);
bool mx_request(uint32_t epoch, unsigned cmd, unsigned a, unsigned b);
typedef struct _lv_obj_t lv_obj_t;
bool mx_screen(lv_obj_t **input, lv_obj_t **channel, void (*panic)(void));
#ifdef _WIN32
#include <wchar.h>
void mx_directory(const wchar_t *directory);
#endif
