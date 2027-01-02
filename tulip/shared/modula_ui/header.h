/* SPDX-License-Identifier: MIT */
#ifndef MODULA_HEADER_H
#define MODULA_HEADER_H
#include "lvgl.h"
#include "modula/module.h"
#include "midi_inputs.h"

enum {
    BACKGROUND = 0x12100e, PANEL = 0x402b25, BORDER = 0x796047,
    AMBER = 0xffb65c, CREAM = 0xf5d9b1, MUTED_CREAM = 0xdbb688,
    SLIDER_HEIGHT = 4,
    PANIC_X = 947, PANIC_Y = 10, PANIC_WIDTH = 70, PANIC_HEIGHT = 44,
};

typedef struct {
    lv_obj_t *preset, *minus, *plus, *save, *bold[2], *restore_volume;
    struct { lv_obj_t *slider, *value; } master;
} modula_header;

typedef struct {
    uint32_t received, sent, rx_dropped, tx_dropped, rx_errors, tx_errors, disconnects;
} modula_midi_counters;

/* Bytes. A zero total means that heap is unavailable. Register after create. */
typedef struct {
    uint32_t internal_free, internal_total, internal_min, psram_free, psram_total;
} modula_heap_stats;
void modula_header_set_heap_reader(modula_heap_stats (*read_heap)(void));

bool modula_header_create(modula_header *bar, lv_obj_t *screen, const modula_mark *mark,
                          lv_obj_t **input, lv_obj_t **channel, void (*panic)(void));
bool modula_header_mark(const modula_mark *mark);
void modula_header_midi(modula_midi_input_state state, modula_midi_counters counts, uint32_t now);

/* Shared LVGL primitives for the bar and instrument surface. */
#ifdef MODULA_PRODUCT
const char *header_identity(void);
void header_unbind(void);
bool header_bound(void);
bool header_create_chrome(modula_header *bar, lv_obj_t *screen, const modula_mark *mark);
bool header_preset_controls(modula_header *bar, lv_obj_t *screen);
bool header_midi_controls(lv_obj_t *screen, lv_obj_t **input, lv_obj_t **channel);
lv_obj_t *header_mark_button(lv_obj_t *parent);
#endif
lv_obj_t *header_panic_button(void (*panic)(void));
lv_obj_t *header_label(lv_obj_t *parent, const char *text, int32_t x, int32_t y,
                       const lv_font_t *font, uint32_t color);
lv_obj_t *header_field(lv_obj_t *screen, const char *text, int32_t x, int32_t width);
lv_obj_t *header_slider(lv_obj_t *parent, int32_t x, int32_t y, int32_t width);
void header_box_style(lv_obj_t *obj, uint32_t background, uint32_t border);
void header_dropdown_list(lv_obj_t *dropdown);
lv_obj_t *header_keyboard(lv_obj_t *parent, lv_obj_t *field);
/* An outside tap dismisses the panel without operating the control below. */
bool header_popup_init(lv_obj_t *screen);
void header_popup(lv_obj_t *trigger, lv_obj_t *panel);

#endif
