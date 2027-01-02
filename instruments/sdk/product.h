/* SPDX-License-Identifier: MIT */
#pragma once
#include "switch.h"
#include "panel.h"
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
       MX_EXPORT, MX_IMPORT, MX_RESET, MX_PANEL, MX_MASTER, MX_RECORD, MX_FORGET, MX_DISARM,
       MX_LEARN_SAVE, MX_PRESET_SAVE_AS };
typedef struct {
    uint8_t status;
    char name[PRESET_NAME_MAX+1];
} mx_preset_slot;
typedef struct {
    uint32_t revision, epoch, completed;
    bool accepted;
    mx_mode mode;
    unsigned bank, slot, count;
    int result;
    mx_item items[32], staged;
    struct { char label[24]; int low, high, value, cc, saved, saved_cc, draft_cc; } params[32];
    unsigned channel, saved_slot, saved_channel;
    char device[MODULA_MIDI_NAME_BYTES];
    char saved_device[MODULA_MIDI_NAME_BYTES];
    bool dirty, saved;
    const mx_panel *panel;
    mx_readout readout;
    unsigned master, recording, candidate, heard_channel, conflict;
    bool learnable;
    unsigned learn_result, changes;
    /* Host-owned, copied with the rest of the control snapshot. */
    mx_preset_slot presets[PRESET_COUNT];
    uint32_t preset_revision, preset_selection;
    unsigned preset_cursor;
    bool preset_named, preset_edited;
} mx_view;

typedef struct {
    bool (*start)(void);
    bool (*stop)(void);
    void (*fence)(void);
    void (*route)(midi_settings *, bool restore);
    void *wake;
    bool (*detach)(void);
    bool (*capture)(bool enabled);
} mx_device;
bool mx_storage_ready(void);

bool mx_boot(const preset_store *store, const mx_device *device);
bool mx_shutdown(void);
void mx_tick(void);
bool mx_playing(void);
unsigned mx_current_bank(void);
bool mx_input(const uint8_t *msg, size_t n, unsigned channel);
void mx_clear_input(void);
bool mx_snapshot(mx_view *view);
bool mx_request(uint32_t epoch, unsigned cmd, unsigned a, unsigned b);
bool mx_request_save_as(uint32_t epoch, uint32_t selection, unsigned slot,
                        const char *name, bool overwrite);
typedef struct _lv_obj_t lv_obj_t;
bool mx_submit_gesture(uint32_t epoch,const mx_gesture *gesture);
bool mx_screen_key(const char *text,int key);
bool mx_screen_detach(void);
void mx_screen_published(void);
void mx_screen_finish(void);
bool mx_screen_ready(void);
bool mx_learning(void);
void mx_learn_input(const uint8_t *msg,size_t n,bool admitted);
void mx_learn_lost(void);
bool mx_screen(lv_obj_t **input, lv_obj_t **channel, void (*panic)(void));
#ifdef _WIN32
#include <wchar.h>
void mx_directory(const wchar_t *directory);
#endif
