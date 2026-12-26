/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <SDL.h>
#include "display.h"
#include "modula_ui/noju_view.h"
#include "win_noju.h"

static bool report_changes;
static uint32_t revision;
static unsigned master_volume;

static void exchange_controls(lv_timer_t *timer) {
    (void)timer;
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

// Called on the SDL thread before the run loop. LVGL owns the widgets and input
// device. The existing display layer owns the draw buffer and framebuffer.
bool native_lvgl_init(bool report_volume) {
    report_changes = report_volume;
    revision = 0;
    lv_init();
    lv_tick_set_cb(SDL_GetTicks);
    if (!display_create_lvgl() || !unix_display_create_lvgl_pointer()) return false;

    tfb_active = 0;
    if (!modula_noju_view_create(lv_screen_active())) return false;
    lv_timer_t *timer = lv_timer_create(exchange_controls, 16, NULL);
    if (!timer) return false;
    lv_timer_ready(timer);
    return true;
}
