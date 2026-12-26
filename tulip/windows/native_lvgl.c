/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <SDL.h>
#include "amy.h"
#include "display.h"
#include "modula_ui/noju_view.h"
#include "win_midi.h"

enum { MASTER_BUS = 0, FULL_VOLUME = 100 };

static lv_obj_t *volume_label;
static bool report_changes;

static void set_volume(int32_t percent) {
    // Serialize with MIDI control. AMY applies the event on its render thread.
    amy_event event = amy_default_event();
    event.bus = MASTER_BUS;
    event.volume = (float)percent / FULL_VOLUME;
    tulip_win_amy_control_lock();
    amy_add_event(&event);
    tulip_win_amy_control_unlock();
    lv_label_set_text_fmt(volume_label, "%d%%", (int)percent);
    if (report_changes) {
        printf("Native LVGL volume %d%%\n", (int)percent);
        fflush(stdout);
    }
}

static void volume_changed(lv_event_t *event) {
    set_volume(lv_slider_get_value(lv_event_get_target(event)));
}

static void restore_volume(lv_event_t *event) {
    lv_slider_set_value(lv_event_get_user_data(event), FULL_VOLUME, LV_ANIM_OFF);
    set_volume(FULL_VOLUME);
}

// Called on the SDL thread before the run loop. LVGL owns the widgets and input
// device. The existing display layer owns the draw buffer and framebuffer.
bool native_lvgl_init(bool report_volume) {
    report_changes = report_volume;
    lv_init();
    lv_tick_set_cb(SDL_GetTicks);
    if (!display_create_lvgl() || !unix_display_create_lvgl_pointer()) return false;

    tfb_active = 0;
    modula_noju_master_controls master;
    if (!modula_noju_view_create(lv_screen_active(), &master)) return false;
    volume_label = master.value;
    lv_obj_add_event_cb(master.slider, volume_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(master.reset, restore_volume, LV_EVENT_CLICKED, master.slider);
    return true;
}
