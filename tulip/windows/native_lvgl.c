/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <SDL.h>
#include "display.h"
#include "modula_ui/midi_input_view.h"
#include "modula_ui/noju_view.h"
#include "modula_ui/header.h"
#include "win_midi.h"
#include "win_noju.h"
#ifdef MODULA_PRODUCT
#include "product.h"
#endif

static bool report_changes;
static uint32_t revision;
static unsigned master_volume;
static modula_midi_inputs midi_inputs;

static void exchange_midi_inputs(lv_timer_t *timer) {
    (void)timer;
    modula_midi_change_status status;
    if (win_midi_read_input_change(&status, &midi_inputs)) {
        modula_midi_input_view_sync(&midi_inputs, &status);
#ifdef MODULA_PRODUCT
        modula_midi_channel_view_sync(win_midi_channel());
#else
        win_midi_stats s = win_midi_get_stats();
        modula_header_midi(status.active_state, (modula_midi_counters){
            s.received, s.output_sent, s.input_dropped, s.output_dropped,
            s.rx_errors, s.tx_errors, s.disconnects}, lv_tick_get());
#endif
    }
}

#ifndef MODULA_PRODUCT
static void exchange_controls(lv_timer_t *timer) {
    (void)timer;
    modula_midi_channel_view_sync(win_midi_channel());
    noju_control_snapshot snapshot;
    if (win_noju_read(revision, &snapshot)) {
        modula_noju_view_sync(&snapshot);
        if (report_changes && revision && master_volume != snapshot.master) {
            printf("Native LVGL volume %u%%\n", (unsigned)snapshot.master);
            fflush(stdout);
        }
        master_volume = snapshot.master;
        revision = snapshot.revision;
    }
    noju_control_request request;
    if (modula_noju_view_take_request(&request)) win_noju_submit(&request);
}

#endif
// Called on the SDL thread before the run loop. LVGL owns the widgets and input
// device. The existing display layer owns the draw buffer and framebuffer.
bool native_lvgl_init(bool report_volume) {
    report_changes = report_volume;
    revision = 0;
    midi_inputs = (modula_midi_inputs){0};
    lv_init();
    lv_tick_set_cb(SDL_GetTicks);
    if (!display_create_lvgl() || !unix_display_create_lvgl_pointer()) return false;

    SDL_StartTextInput();
    tfb_active = 0;
    lv_obj_t *midi_button, *midi_channel;
    lv_obj_t *screen = lv_screen_active();
#ifdef MODULA_PRODUCT
    if (!mx_screen(&midi_button,&midi_channel,win_midi_request_panic) ||
#else
    if (!modula_noju_view_create(screen, &midi_button, &midi_channel, win_midi_request_panic, NULL) ||
#endif
        !modula_midi_input_view_create(screen, midi_button, midi_channel,
                                       win_midi_refresh_inputs, win_midi_request_input,
                                       win_midi_request_channel)) return false;
#ifndef MODULA_PRODUCT
    lv_timer_t *timer = lv_timer_create(exchange_controls, 16, NULL);
    if (!timer) return false;
    lv_timer_ready(timer);
#endif
    return lv_timer_create(exchange_midi_inputs, 100, NULL) != NULL;
}
