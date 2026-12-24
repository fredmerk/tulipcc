/* SPDX-License-Identifier: MIT */
#include "native_validation.h"
#include "lvgl.h"
#ifdef MODULA_NATIVE_QUALIFICATION
#include "native_qualification.h"
#endif

#if defined(MODULA_VALIDATION_UI_LOCAL)
#include <string.h>

static char level_text[] = "LEVEL 000";
#elif defined(MODULA_VALIDATION_UI_QUANTIZED)
static uint8_t background_rgb332;
#endif

const char *native_validation_workload(void) {
#if defined(MODULA_VALIDATION_UI_LOCAL)
    return "local";
#elif defined(MODULA_VALIDATION_UI_QUANTIZED)
    return "quantized";
#else
    return "reference";
#endif
}

static void validation_slider_changed(lv_event_t *event) {
    lv_obj_t *slider = lv_event_get_target(event);
    uint8_t level = (uint8_t)lv_slider_get_value(slider);
#if defined(MODULA_VALIDATION_UI_LOCAL)
    lv_obj_t *label = lv_event_get_user_data(event);
    char *digits = level_text + sizeof("LEVEL ") - 1;
    digits[0] = (char)('0' + level / 100);
    digits[1] = (char)('0' + level / 10 % 10);
    digits[2] = (char)('0' + level % 10);
    // Refresh the fixed-size label using its existing text storage.
    lv_label_set_text_static(label, NULL);
#ifdef MODULA_NATIVE_QUALIFICATION
    if (native_qualification_full_redraw()) {
        lv_obj_set_style_bg_color(lv_obj_get_parent(slider), lv_color_make(24, level, 104), LV_PART_MAIN);
        native_validation_touch(true);
        return;
    }
#endif
    native_validation_touch(false);
#else
    lv_color_t color = lv_color_make(24, level, 104);
#if defined(MODULA_VALIDATION_UI_QUANTIZED)
    uint8_t rgb332 = lv_color_rgb332(color);
    if (rgb332 == background_rgb332) {
        native_validation_touch(false);
        return;
    }
    background_rgb332 = rgb332;
#endif
    lv_obj_set_style_bg_color(lv_obj_get_parent(slider), color, LV_PART_MAIN);
    native_validation_touch(true);
#endif
}

void native_validation_create_ui(lv_display_t *display) {
    lv_obj_t *screen = lv_display_get_screen_active(display);
    lv_obj_t *slider = lv_slider_create(screen);
    lv_obj_set_size(slider, lv_pct(70), 40);
    lv_obj_center(slider);
    lv_slider_set_range(slider, 0, 255);

    lv_obj_t *value = NULL;
#if defined(MODULA_VALIDATION_UI_LOCAL)
    lv_obj_set_style_bg_color(screen, lv_color_make(16, 24, 32), LV_PART_MAIN);
    value = lv_label_create(screen);
    lv_obj_set_size(value, 112, 24);
    lv_obj_align(value, LV_ALIGN_CENTER, 0, -40);
    lv_obj_set_style_text_color(value, lv_color_make(224, 224, 128), LV_PART_MAIN);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(value, LV_LABEL_LONG_CLIP);
    memcpy(level_text, "LEVEL 000", sizeof(level_text));
    lv_label_set_text_static(value, level_text);
#elif defined(MODULA_VALIDATION_UI_QUANTIZED)
    background_rgb332 = lv_color_rgb332(lv_obj_get_style_bg_color(screen, LV_PART_MAIN));
#endif
    lv_obj_add_event_cb(slider, validation_slider_changed, LV_EVENT_VALUE_CHANGED, value);
}
