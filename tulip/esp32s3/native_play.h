/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

void play_init(void);
bool play_create_ui(void);
bool play_start(void);
bool play_service(void);
bool play_stopping(void);
void play_stop_failed(void);
bool play_quiesce(bool terminal);
bool play_drain(void);
bool play_usb_stop(void);

typedef struct {
    uint32_t token;
    bool hold, stop;
} play_command;

/* One USB client task. No engine calls or LVGL access on that task. */
bool usb_midi_start(void);
play_command play_usb_command(void);
void play_usb_present(bool present, bool failed);
void play_usb_armed(uint32_t token);
void play_usb_loss(uint32_t token, bool overflow);
void play_usb_wake(void);
