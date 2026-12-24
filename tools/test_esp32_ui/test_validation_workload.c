/* SPDX-License-Identifier: MIT */
#include "lvgl.h"
#include "native_validation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef MODULA_NATIVE_QUALIFICATION
#include "native_qualification.h"

static bool full_redraw;
bool native_qualification_full_redraw(void) { return full_redraw; }
#endif

enum { WIDTH = 1152, HEIGHT = 700, FRAME_PIXELS = WIDTH * HEIGHT };
static uint8_t band[FRAME_PIXELS / 10];
static unsigned pixels, flushes, changes, backgrounds;
static lv_area_t redraw_bounds;
static bool restrict_flush;

void native_validation_touch(bool background_updated) {
    ++changes;
    backgrounds += background_updated;
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *map) {
    (void)map;
    assert(area->x1 >= 0 && area->y1 >= 0 && area->x2 < WIDTH && area->y2 < HEIGHT);
    if (restrict_flush && !_lv_area_is_in(area, &redraw_bounds, 0)) {
        fprintf(stderr, "Unexpected flush [%d,%d..%d,%d], control bounds [%d,%d..%d,%d]\n",
                (int)area->x1, (int)area->y1, (int)area->x2, (int)area->y2,
                (int)redraw_bounds.x1, (int)redraw_bounds.y1,
                (int)redraw_bounds.x2, (int)redraw_bounds.y2);
        assert(!"Flush exceeded the control and label bounds");
    }
    pixels += (unsigned)(area->x2 - area->x1 + 1) * (unsigned)(area->y2 - area->y1 + 1);
    ++flushes;
    lv_display_flush_ready(display);
}

int main(void) {
    /* Identical settled values for all variants. Stay in a quantization
     * bucket, cross the boundaries, and reverse direction. */
    const uint8_t levels[] = {
        1, 15, 31, 32, 33, 63, 64, 65, 95, 96, 127, 128, 159, 160,
        191, 192, 223, 224, 255, 254, 223, 63, 0
    };
    lv_init();
    lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
    assert(display);
    lv_display_set_physical_resolution(display, 1024, 600);
    lv_display_set_antialiasing(display, false);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB332);
    lv_display_set_flush_cb(display, flush);
    lv_display_set_buffers(display, band, NULL, sizeof(band), LV_DISPLAY_RENDER_MODE_PARTIAL);
    native_validation_create_ui(display);
    lv_refr_now(display);

    lv_obj_t *screen = lv_display_get_screen_active(display);
    lv_obj_t *slider = lv_obj_get_child(screen, 0);
    assert(lv_slider_get_min_value(slider) == 0 && lv_slider_get_max_value(slider) == 255);
    assert(lv_obj_get_width(slider) == (WIDTH * 70) / 100 && lv_obj_get_height(slider) == 40);
    uint8_t displayed_background = lv_color_rgb332(lv_obj_get_style_bg_color(screen, LV_PART_MAIN));
    const char *workload = native_validation_workload();
    bool local = strcmp(workload, "local") == 0;
    bool quantized = strcmp(workload, "quantized") == 0;
    lv_obj_t *label = local ? lv_obj_get_child(screen, 1) : NULL;
    assert(local ? strcmp(lv_label_get_text(label), "LEVEL 000") == 0 : lv_obj_get_child_count(screen) == 1);
    lv_obj_get_coords(slider, &redraw_bounds);
    int32_t extent = _lv_obj_get_ext_draw_size(slider);
    lv_area_increase(&redraw_bounds, extent, extent);
    if (local) {
        lv_area_t value_bounds;
        lv_obj_get_coords(label, &value_bounds);
        extent = _lv_obj_get_ext_draw_size(label);
        lv_area_increase(&value_bounds, extent, extent);
        _lv_area_join(&redraw_bounds, &redraw_bounds, &value_bounds);
    }
    // LVGL transforms the right/bottom edges using x2 + 1 and y2 + 1.
    ++redraw_bounds.x2;
    ++redraw_bounds.y2;

    unsigned total_pixels = 0;
    unsigned total_flushes = 0;
    for (unsigned i = 0; i < sizeof(levels); ++i) {
        unsigned level = levels[i];
        unsigned prior_backgrounds = backgrounds;
        uint8_t expected_background = (uint8_t)(((level & 0xe0) >> 3) | 1);
        bool changed = !local && (!quantized || expected_background != displayed_background);
        restrict_flush = !changed;
        pixels = flushes = 0;
        lv_slider_set_value(slider, (int32_t)level, LV_ANIM_OFF);
        assert(lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL) == LV_RESULT_OK);
        lv_refr_now(display);
        assert(changes == i + 1 && backgrounds - prior_backgrounds == (unsigned)changed);
        assert(flushes > 0 && pixels > 0);
        assert(changed ? pixels == FRAME_PIXELS : pixels < FRAME_PIXELS);
        if (local) {
            char expected[sizeof("LEVEL 000")];
            snprintf(expected, sizeof(expected), "LEVEL %03u", level);
            assert(strcmp(lv_label_get_text(label), expected) == 0);
        }
        if (changed) displayed_background = expected_background;
        assert(lv_color_rgb332(lv_obj_get_style_bg_color(screen, LV_PART_MAIN)) == displayed_background);
        total_pixels += pixels;
        total_flushes += flushes;
        printf("%s level=%u pixels=%u flushes=%u background_updates=%u\n",
               workload, level, pixels, flushes, backgrounds - prior_backgrounds);
    }
    printf("PASS %s changes=%u background_updates=%u pixels=%u flushes=%u\n",
           workload, changes, backgrounds, total_pixels, total_flushes);
#ifdef MODULA_NATIVE_QUALIFICATION
    assert(local && !backgrounds);
    full_redraw = true;
    restrict_flush = false;
    pixels = 0;
    lv_slider_set_value(slider, 64, LV_ANIM_OFF);
    assert(lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL) == LV_RESULT_OK);
    lv_refr_now(display);
    assert(pixels == FRAME_PIXELS && backgrounds == 1);
    full_redraw = false;
    restrict_flush = true;
    pixels = 0;
    lv_slider_set_value(slider, 65, LV_ANIM_OFF);
    assert(lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL) == LV_RESULT_OK);
    lv_refr_now(display);
    assert(pixels > 0 && pixels < FRAME_PIXELS && backgrounds == 1);
    assert(!strcmp(lv_label_get_text(label), "LEVEL 065"));
    puts("PASS qualification full-to-local redraw switch");
#endif
    lv_deinit();
    return 0;
}
