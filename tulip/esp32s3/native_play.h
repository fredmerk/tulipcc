/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "native_midi_ingress.h"

/* Same musical subset on both transports. Caller validates framing. */
static inline unsigned play_voice_length(const uint8_t *data) {
    unsigned kind = data[0] >> 4;
    if (kind == 12) return 2;
    if (kind == 8 || kind == 9) return 3;
#ifdef MODULA_PRODUCT
    if (kind == 11 && data[1] < 120) return 3;
#endif
    if (kind == 11 && (data[1] == 2 || data[1] == 0 || data[1] == 32 || data[1] == 64 || data[1] == 123)) return 3;
    return 0;
}

/* UART is serviced by the existing control owner. */
bool trs_midi_start(void);
bool trs_midi_flush(void);
modula_midi_rx_result trs_midi_read(uint32_t token, bool *more);
bool trs_midi_stop(void);
void trs_midi_report(void);

void play_init(void);
void play_panic(void);
bool play_create_ui(void);
bool play_start(void);
#ifdef MODULA_PRODUCT
bool play_capture(bool enabled);
void play_capture_poll(void);
#endif
#ifdef MODULA_PLAY_WRITES
bool play_services_ready(void);
#endif
bool play_service(void);
bool play_control_pending(void);
#ifdef NOJU_SOUND_TRIAL
bool play_trial_active(void);
unsigned play_trial_steps(void);
#ifdef MODULA_LIVE_TRIAL
unsigned play_trial_wait_ms(void);
void play_trial_report(void);
#endif
#endif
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
