/* SPDX-License-Identifier: MIT */
#include "noju_view.h"

enum {
    BACKGROUND = 0x12100e,
    PANEL = 0x402b25, /* One RGB332 red step keeps the requested panel warm. */
    BORDER = 0x796047,
    AMBER = 0xffb65c,
    CREAM = 0xf5d9b1,
    MUTED_CREAM = 0xdbb688,
    PANEL_WIDTH = 322,
    PANEL_HEIGHT = 236,
    SLIDER_X = 130,
    SLIDER_WIDTH = 98,
    SLIDER_HEIGHT = 4,
    VALUE_X = 230,
    VALUE_WIDTH = 84,
    FIRST_ROW_Y = 55,
    ROW_STEP = 42,
    ENVELOPE_HEIGHT = 31,
};

typedef enum { PERCENT, PAN, HERTZ, Q100, CENTS, SEMITONES, MILLIS } value_unit;

typedef struct {
    const char *name;
    value_unit unit;
    int32_t min;
    int32_t max;
    int32_t initial;
} slider_spec;

typedef struct {
    lv_obj_t *sliders[4];
    lv_point_precise_t points[5];
} envelope_preview;

static const slider_spec oscillator[] = {
    {"Pitch", SEMITONES, -12, 12, 0},
    {"Detune", CENTS, -50, 50, 0},
    {"Pulse width", PERCENT, 10, 90, 50},
};

static const slider_spec envelope[] = {
    {"Attack", MILLIS, 1, 5000, 12},
    {"Decay", MILLIS, 1, 5000, 90},
    {"Sustain", PERCENT, 0, 100, 78},
    {"Release", MILLIS, 1, 5000, 110},
};

#define PALETTE_COLOR(rgb) LV_COLOR_MAKE(((rgb) >> 16) & 0xff, ((rgb) >> 8) & 0xff, (rgb) & 0xff)

static const lv_style_const_prop_t track_props[] = {
    LV_STYLE_CONST_BG_COLOR(PALETTE_COLOR(BORDER)),
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER),
    LV_STYLE_CONST_RADIUS(2),
    LV_STYLE_CONST_PROPS_END,
};
/* The pinned LVGL initializer stores read-only style properties as void *. */
static LV_STYLE_CONST_INIT(track_style, (void *)track_props);

static const lv_style_const_prop_t indicator_props[] = {
    LV_STYLE_CONST_BG_COLOR(PALETTE_COLOR(AMBER)),
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER),
    LV_STYLE_CONST_RADIUS(2),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(indicator_style, (void *)indicator_props);

static const lv_style_const_prop_t knob_props[] = {
    LV_STYLE_CONST_BG_COLOR(PALETTE_COLOR(CREAM)),
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER),
    LV_STYLE_CONST_RADIUS(3),
    LV_STYLE_CONST_PAD_TOP(4),
    LV_STYLE_CONST_PAD_BOTTOM(4),
    LV_STYLE_CONST_PAD_LEFT(4),
    LV_STYLE_CONST_PAD_RIGHT(4),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(knob_style, (void *)knob_props);

static const lv_style_const_prop_t pressed_knob_props[] = {
    LV_STYLE_CONST_BG_COLOR(PALETTE_COLOR(AMBER)),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(pressed_knob_style, (void *)pressed_knob_props);

static lv_obj_t *label(lv_obj_t *parent, const char *text, int32_t x, int32_t y,
                       const lv_font_t *font, uint32_t color) {
    lv_obj_t *obj = lv_label_create(parent);
    if (!obj) return NULL;
    lv_obj_remove_style_all(obj);
    if (font != &lv_font_montserrat_18) lv_obj_set_style_text_font(obj, font, 0);
    if (color != CREAM) lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text_static(obj, text);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

static void box_style(lv_obj_t *obj, uint32_t background, uint32_t border) {
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(obj, lv_color_hex(background), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_radius(obj, 6, 0);
}

static lv_obj_t *panel(lv_obj_t *screen, const char *title, const char *tone, int32_t x, int32_t y) {
    lv_obj_t *obj = lv_obj_create(screen);
    if (!obj) return NULL;
    box_style(obj, PANEL, BORDER);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, PANEL_WIDTH, PANEL_HEIGHT);
    lv_obj_t *tone_label = label(obj, tone, VALUE_X, 18, &lv_font_montserrat_12, AMBER);
    if (!tone_label || !label(obj, title, 14, 11, &lv_font_montserrat_24, CREAM)) return NULL;
    lv_obj_set_width(tone_label, VALUE_WIDTH);
    lv_obj_set_style_text_letter_space(tone_label, 2, 0);
    lv_obj_set_style_text_align(tone_label, LV_TEXT_ALIGN_RIGHT, 0);
    return obj;
}

static lv_obj_t *slider(lv_obj_t *parent, int32_t x, int32_t y, int32_t width,
                        const slider_spec *spec) {
    lv_obj_t *obj = lv_slider_create(parent);
    if (!obj) return NULL;
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, SLIDER_HEIGHT);
    lv_obj_set_ext_click_area(obj, 18);
    lv_obj_add_style(obj, &track_style, LV_PART_MAIN);
    lv_obj_add_style(obj, &indicator_style, LV_PART_INDICATOR);
    lv_obj_add_style(obj, &knob_style, LV_PART_KNOB);
    lv_obj_add_style(obj, &pressed_knob_style, LV_PART_KNOB | LV_STATE_PRESSED);
    lv_slider_set_range(obj, spec->min, spec->max);
    lv_slider_set_value(obj, spec->initial, LV_ANIM_OFF);
    lv_obj_set_user_data(obj, (void *)spec);
    return obj;
}

static void readout(lv_obj_t *value, const slider_spec *spec, int number) {
    switch (spec->unit) {
    case PERCENT:   lv_label_set_text_fmt(value, "%d%%", number); break;
    case PAN:
        if (number == 50) lv_label_set_text_static(value, "C");
        else lv_label_set_text_fmt(value, "%d%c", number < 50 ? 50 - number : number - 50,
                                   number < 50 ? 'L' : 'R');
        break;
    case HERTZ:
        if (number == 0) lv_label_set_text_static(value, "Bypass");
        else lv_label_set_text_fmt(value, "%d Hz", number);
        break;
    case Q100:      lv_label_set_text_fmt(value, "%d.%02d", number / 100, number % 100); break;
    case CENTS:     lv_label_set_text_fmt(value, "%+d ct", number); break;
    case SEMITONES: lv_label_set_text_fmt(value, "%+d st", number); break;
    case MILLIS:    lv_label_set_text_fmt(value, "%d ms", number); break;
    }
}

static void slider_changed(lv_event_t *event) {
    lv_obj_t *obj = lv_event_get_target(event);
    readout(lv_event_get_user_data(event), lv_obj_get_user_data(obj), lv_slider_get_value(obj));
}

static lv_obj_t *slider_row(lv_obj_t *parent, const slider_spec *spec, int32_t center_y) {
    lv_obj_t *caption = label(parent, spec->name, 14, center_y - 11, &lv_font_montserrat_18, CREAM);
    lv_obj_t *value = label(parent, "", VALUE_X, center_y - 11, &lv_font_montserrat_18, CREAM);
    lv_obj_t *obj = slider(parent, SLIDER_X, center_y - SLIDER_HEIGHT / 2, SLIDER_WIDTH, spec);
    if (!caption || !value || !obj) return NULL;
    lv_obj_set_width(value, VALUE_WIDTH);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    readout(value, spec, spec->initial);
    lv_obj_add_event_cb(obj, slider_changed, LV_EVENT_VALUE_CHANGED, value);
    return obj;
}

static bool oscillator_controls(lv_obj_t *parent) {
    if (!label(parent, "Waveform", 14, FIRST_ROW_Y - 11, &lv_font_montserrat_18, CREAM))
        return false;
    lv_obj_t *wave = lv_dropdown_create(parent);
    if (!wave) return false;
    box_style(wave, BACKGROUND, BORDER);
    lv_obj_set_pos(wave, SLIDER_X, FIRST_ROW_Y - 17);
    lv_obj_set_size(wave, VALUE_X + VALUE_WIDTH - SLIDER_X, 34);
    lv_obj_set_ext_click_area(wave, 3);
    lv_obj_set_style_pad_hor(wave, 10, 0);
    lv_obj_set_style_pad_ver(wave, 6, 0);
    lv_obj_set_style_text_font(wave, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(wave, lv_color_hex(CREAM), 0);
    lv_obj_set_style_text_color(wave, lv_color_hex(AMBER), LV_PART_INDICATOR);
    lv_dropdown_set_options_static(wave, "Sine\nTriangle\nPulse");
    lv_obj_t *list = lv_dropdown_get_list(wave);
    lv_obj_set_style_bg_color(list, lv_color_hex(PANEL), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(BORDER), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(CREAM), 0);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_line_space(list, 12, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(AMBER), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(BACKGROUND), LV_PART_SELECTED | LV_STATE_CHECKED);
    for (unsigned i = 0; i < sizeof(oscillator) / sizeof(oscillator[0]); ++i)
        if (!slider_row(parent, &oscillator[i], FIRST_ROW_Y + (i + 1) * ROW_STEP)) return false;
    return true;
}

static void update_envelope(lv_obj_t *line, envelope_preview *preview) {
    const int32_t attack = lv_slider_get_value(preview->sliders[0]);
    const int32_t decay = lv_slider_get_value(preview->sliders[1]);
    const int32_t sustain = lv_slider_get_value(preview->sliders[2]);
    const int32_t release = lv_slider_get_value(preview->sliders[3]);
    const int32_t hold_y = ENVELOPE_HEIGHT - 2 - sustain * (ENVELOPE_HEIGHT - 4) / 100;
    const int32_t attack_x = 25 + attack * 50 / 5000;
    const int32_t decay_x = attack_x + 32 + decay * 38 / 5000;
    const int32_t release_x = 265 - release * 65 / 5000;
    preview->points[0] = (lv_point_precise_t){2, ENVELOPE_HEIGHT - 2};
    preview->points[1] = (lv_point_precise_t){attack_x, 2};
    preview->points[2] = (lv_point_precise_t){decay_x, hold_y};
    preview->points[3] = (lv_point_precise_t){release_x, hold_y};
    preview->points[4] = (lv_point_precise_t){287, ENVELOPE_HEIGHT - 2};
    lv_line_set_points(line, preview->points, 5);
}

static void envelope_changed(lv_event_t *event) {
    lv_obj_t *line = lv_event_get_user_data(event);
    update_envelope(line, lv_obj_get_user_data(line));
}

static void envelope_deleted(lv_event_t *event) {
    lv_free(lv_obj_get_user_data(lv_event_get_target(event)));
}

static bool envelope_controls(lv_obj_t *parent) {
    lv_obj_t *line = lv_line_create(parent);
    if (!line) return false;
    envelope_preview *preview = lv_malloc(sizeof(*preview));
    if (!preview) return false;
    lv_obj_set_user_data(line, preview);
    lv_obj_add_event_cb(line, envelope_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_set_pos(line, 15, 44);
    lv_obj_set_size(line, 291, ENVELOPE_HEIGHT);
    lv_obj_set_style_line_color(line, lv_color_hex(AMBER), 0);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_rounded(line, true, 0);

    for (unsigned i = 0; i < sizeof(envelope) / sizeof(envelope[0]); ++i) {
        preview->sliders[i] = slider_row(parent, &envelope[i], 91 + i * 41);
        if (!preview->sliders[i]) return false;
        lv_obj_add_event_cb(preview->sliders[i], envelope_changed, LV_EVENT_VALUE_CHANGED, line);
    }
    update_envelope(line, preview);
    return true;
}

static bool tone_row(lv_obj_t *screen, bool tone_b, int32_t y) {
    static const slider_spec mixer[2][4] = {
        {{"Level", PERCENT, 0, 40, 30}, {"Pan", PAN, 0, 100, 50},
         {"Cutoff", HERTZ, 100, 8000, 0}, {"Resonance", Q100, 50, 120, 70}},
        {{"Level", PERCENT, 0, 40, 0}, {"Pan", PAN, 0, 100, 50},
         {"Cutoff", HERTZ, 100, 8000, 0}, {"Resonance", Q100, 50, 120, 70}},
    };
    const char *tone = tone_b ? "TONE B" : "TONE A";
    lv_obj_t *osc = panel(screen, "Oscillator", tone, 16, y);
    lv_obj_t *mix = panel(screen, "Mix / Filter", tone, 351, y);
    lv_obj_t *env = panel(screen, "Envelope", tone, 686, y);
    if (!osc || !mix || !env || !oscillator_controls(osc) || !envelope_controls(env)) return false;
    for (unsigned i = 0; i < sizeof(mixer[0]) / sizeof(mixer[0][0]); ++i)
        if (!slider_row(mix, &mixer[tone_b][i], FIRST_ROW_Y + i * ROW_STEP)) return false;
    return true;
}

static lv_obj_t *header_field(lv_obj_t *screen, const char *text, int32_t x, int32_t width,
                              bool accent, bool button) {
    lv_obj_t *box = button ? lv_button_create(screen) : lv_obj_create(screen);
    if (!box) return NULL;
    box_style(box, accent ? AMBER : PANEL, BORDER);
    lv_obj_set_pos(box, x, 14);
    lv_obj_set_size(box, width, 36);
    if (!button) lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *caption = label(box, text, 0, 0, &lv_font_montserrat_18, accent ? BACKGROUND : CREAM);
    if (!caption) return NULL;
    lv_obj_center(caption);
    return box;
}

static bool header(lv_obj_t *screen, modula_noju_master_controls *master) {
    static const slider_spec volume = {"Master", PERCENT, 0, 100, 100};
    if (!label(screen, "NOJU", 16, 11, &lv_font_montserrat_36, CREAM) ||
        !label(screen, "MODULA", 132, 23, &lv_font_montserrat_18, MUTED_CREAM) ||
        !label(screen, "Preset", 231, 23, &lv_font_montserrat_18, CREAM) ||
        !header_field(screen, "01  INIT", 296, 126, true, false) ||
        !label(screen, "MIDI In", 456, 23, &lv_font_montserrat_18, CREAM) ||
        !header_field(screen, "Unassigned", 530, 121, false, false) ||
        !label(screen, "Ch", 666, 23, &lv_font_montserrat_18, CREAM) ||
        !header_field(screen, "1", 695, 37, false, false) ||
        !label(screen, "Master", 763, 23, &lv_font_montserrat_18, CREAM)) return false;

    master->slider = slider(screen, 841, 30, 76, &volume);
    master->value = label(screen, "100%", 924, 23, &lv_font_montserrat_18, CREAM);
    master->reset = header_field(screen, LV_SYMBOL_REFRESH, 973, 35, false, true);
    if (!master->slider || !master->value || !master->reset) return false;
    lv_obj_set_width(master->value, 47);
    lv_obj_set_style_text_align(master->value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_ext_click_area(master->reset, 3);
    lv_obj_set_style_bg_color(master->reset, lv_color_hex(BORDER), LV_STATE_PRESSED);
    lv_obj_t *rule = lv_obj_create(screen);
    if (!rule) return false;
    box_style(rule, BORDER, BORDER);
    lv_obj_set_pos(rule, 16, 62);
    lv_obj_set_size(rule, 992, 1);
    return true;
}

bool modula_noju_view_create(lv_obj_t *screen, modula_noju_master_controls *master) {
    lv_obj_remove_style_all(screen);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(screen, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(CREAM), 0);
    return header(screen, master) && tone_row(screen, false, 76) && tone_row(screen, true, 324) &&
           label(screen, "Layout preview  /  Tone controls affect the display only",
                 16, 572, &lv_font_montserrat_18, MUTED_CREAM);
}
