/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <SDL.h>
#include "amy.h"
#include "display.h"
#include "win_midi.h"

enum {
    MASTER_BUS = 0,
    FULL_VOLUME = 100,
    CONTROL_LEFT = 40,
    LABEL_TOP = 40,
    SLIDER_TOP = 84,
    SLIDER_WIDTH = 320,
    SLIDER_HEIGHT = 16,
    BUTTON_TOP = 124,
};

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
    lv_label_set_text_fmt(volume_label, "Master volume %d%%", (int)percent);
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

    lv_obj_t *screen = lv_screen_active();
    tfb_active = 0;

    volume_label = lv_label_create(screen);
    if (!volume_label) return false;
    lv_obj_set_pos(volume_label, CONTROL_LEFT, LABEL_TOP);
    lv_label_set_text(volume_label, "Master volume 100%");

    lv_obj_t *slider = lv_slider_create(screen);
    if (!slider) return false;
    lv_obj_set_pos(slider, CONTROL_LEFT, SLIDER_TOP);
    lv_obj_set_size(slider, SLIDER_WIDTH, SLIDER_HEIGHT);
    lv_slider_set_range(slider, 0, FULL_VOLUME);
    lv_slider_set_value(slider, FULL_VOLUME, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, volume_changed, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *reset = lv_button_create(screen);
    if (!reset) return false;
    lv_obj_set_pos(reset, CONTROL_LEFT, BUTTON_TOP);
    lv_obj_t *caption = lv_label_create(reset);
    if (!caption) return false;
    lv_label_set_text(caption, "Restore volume");
    lv_obj_add_event_cb(reset, restore_volume, LV_EVENT_CLICKED, slider);
    return true;
}
