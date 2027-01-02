/* SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"

/* Both fonts are LVGL fmt_txt tables. Use the decoder already provided by
 * the host font so independent packages need no additional LVGL symbols. */
static inline void modula_segment_font_bind(lv_font_t *font, const lv_font_t *fallback) {
    font->get_glyph_dsc = fallback->get_glyph_dsc;
    font->get_glyph_bitmap = fallback->get_glyph_bitmap;
    font->fallback = fallback;
}
