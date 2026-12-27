/* SPDX-License-Identifier: MIT */
#include "noju_view.h"
#include <string.h>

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

typedef struct {
    const char *name;
    noju_parameter_id first_id;
} slider_spec;

typedef struct {
    lv_obj_t *line;
    lv_point_precise_t points[5];
} envelope_preview;

static struct {
    struct {
        lv_obj_t *control;
        lv_obj_t *readout;
    } slots[NOJU_CONTROL_COUNT];
    envelope_preview envelopes[2];
    struct {
        lv_obj_t *slider;
        lv_obj_t *value;
    } master;
    lv_obj_t *preset, *user, *load, *save, *reset;
    char user_name[16];
    lv_obj_t *status;
    lv_obj_t *edited;
    noju_control_snapshot state;
    noju_control_request pending, sent;
    uint8_t retries[NOJU_CONTROL_COUNT];
    bool syncing;
} view;

static const slider_spec oscillator[] = {
    {"Pitch", NOJU_PARAM_TONE_A_PITCH},
    {"Detune", NOJU_PARAM_TONE_A_DETUNE},
    {"Pulse width", NOJU_PARAM_TONE_A_PULSE_WIDTH},
};

static const slider_spec envelope[] = {
    {"Attack", NOJU_PARAM_TONE_A_ATTACK_MS},
    {"Decay", NOJU_PARAM_TONE_A_DECAY_MS},
    {"Sustain", NOJU_PARAM_TONE_A_SUSTAIN},
    {"Release", NOJU_PARAM_TONE_A_RELEASE_MS},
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
                        noju_parameter_id id) {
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
    lv_obj_set_style_bg_color(obj, lv_color_hex(BORDER), LV_PART_INDICATOR | LV_STATE_DISABLED);
    lv_obj_set_style_bg_color(obj, lv_color_hex(BORDER), LV_PART_KNOB | LV_STATE_DISABLED);
    if (id) {
        const noju_range *range = modula_noju_range(id);
        lv_slider_set_range(obj, range->min - range->center, range->max - range->center);
        lv_slider_set_value(obj, (int)modula_noju_initial(id) - range->center, LV_ANIM_OFF);
    } else {
        lv_slider_set_range(obj, 0, 100);
        lv_slider_set_value(obj, 100, LV_ANIM_OFF);
    }
    return obj;
}

static void readout(lv_obj_t *value, noju_parameter_id id, int number) {
    switch (modula_noju_range(id)->unit) {
    case NOJU_PERCENT:   lv_label_set_text_fmt(value, "%d%%", number); break;
    case NOJU_PAN:
        if (number == 50) lv_label_set_text_static(value, "C");
        else lv_label_set_text_fmt(value, "%d%c", number < 50 ? 50 - number : number - 50,
                                   number < 50 ? 'L' : 'R');
        break;
    case NOJU_HZ:
        if (number == 0) lv_label_set_text_static(value, "Bypass");
        else lv_label_set_text_fmt(value, "%d Hz", number);
        break;
    case NOJU_Q100:      lv_label_set_text_fmt(value, "%d.%02d", number / 100, number % 100); break;
    case NOJU_CENTS:     lv_label_set_text_fmt(value, "%+d ct", number); break;
    case NOJU_SEMITONES: lv_label_set_text_fmt(value, "%+d st", number); break;
    case NOJU_WAVE_ID: break; // dropdown
    case NOJU_MS:    lv_label_set_text_fmt(value, "%d ms", number); break;
    }
}

static bool is_wave(unsigned slot) {
    return slot == NOJU_PARAM_TONE_A_WAVEFORM - 1 || slot == NOJU_PARAM_TONE_B_WAVEFORM - 1;
}

static int control_offset(unsigned slot) {
    return modula_noju_range(slot + 1)->center;
}

static void restore_control(unsigned slot) {
    lv_obj_t *obj = view.slots[slot].control;
    if (is_wave(slot)) {
        lv_dropdown_set_selected(obj, view.state.values[slot]);
    } else {
        int value = (int)(view.state.revision ? view.state.values[slot] : modula_noju_initial(slot + 1))
                    - control_offset(slot);
        lv_slider_set_value(obj, value, LV_ANIM_OFF);
    }
}

static void queue_parameter(unsigned slot, int32_t value) {
    const uint32_t bit = UINT32_C(1) << slot;
    if (lv_obj_has_state(view.slots[slot].control, LV_STATE_DISABLED) ||
        view.pending.recall || view.sent.recall) return;
    if (view.pending.edits & bit) {
        if (view.pending.values[slot] == value) return;
    } else if ((view.sent.edits & bit) && view.sent.values[slot] == value) {
        return;
    }
    view.retries[slot] = 0;
    if (!(view.sent.edits & bit) && value == view.state.values[slot]) {
        view.pending.edits &= ~bit;
        return;
    }
    view.pending.values[slot] = value;
    view.pending.edits |= bit;
}

static bool nested_pointer_edit(lv_event_t *event) {
    // The slider updates first on PRESSING/RELEASED, including a return to
    // the acknowledged value. Ignore its nested VALUE_CHANGED notification.
    return lv_event_get_code(event) == LV_EVENT_VALUE_CHANGED &&
           lv_indev_get_type(lv_indev_active()) == LV_INDEV_TYPE_POINTER;
}

static void parameter_input(lv_event_t *event) {
    uintptr_t slot = (uintptr_t)lv_event_get_user_data(event);
    if (slot >= NOJU_CONTROL_COUNT) return;
    lv_obj_t *obj = lv_event_get_target(event);
    if (view.syncing || (!is_wave(slot) && nested_pointer_edit(event))) return;
    int64_t value = is_wave(slot) ? (int64_t)lv_dropdown_get_selected(obj) :
                    (int64_t)lv_slider_get_value(obj) + control_offset(slot);
    if (value >= INT32_MIN && value <= INT32_MAX) queue_parameter(slot, (int32_t)value);
    else lv_label_set_text_static(view.status, "Parameter outside range.");
    restore_control(slot);
}

static bool slider_row(lv_obj_t *parent, const slider_spec *spec, unsigned tone, int32_t center_y) {
    lv_obj_t *caption = label(parent, spec->name, 14, center_y - 11, &lv_font_montserrat_18, CREAM);
    lv_obj_t *value = label(parent, "", VALUE_X, center_y - 11, &lv_font_montserrat_18, CREAM);
    lv_obj_t *obj = slider(parent, SLIDER_X, center_y - SLIDER_HEIGHT / 2, SLIDER_WIDTH, spec->first_id + tone);
    if (!caption || !value || !obj) return false;
    lv_obj_set_width(value, VALUE_WIDTH);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_color(value, lv_color_hex(MUTED_CREAM), LV_STATE_DISABLED);
    unsigned slot = spec->first_id + tone - 1;
    readout(value, slot + 1, (int)modula_noju_initial(slot + 1) - control_offset(slot));
    view.slots[slot].control = obj;
    view.slots[slot].readout = value;
    lv_obj_add_event_cb(obj, parameter_input, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)slot);
    lv_obj_add_event_cb(obj, parameter_input, LV_EVENT_PRESSING, (void *)(uintptr_t)slot);
    lv_obj_add_event_cb(obj, parameter_input, LV_EVENT_RELEASED, (void *)(uintptr_t)slot);
    lv_obj_add_event_cb(obj, parameter_input, LV_EVENT_PRESS_LOST, (void *)(uintptr_t)slot);
    return true;
}

static void style_dropdown_list(lv_obj_t *dropdown) {
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    lv_obj_set_style_bg_color(list, lv_color_hex(PANEL), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(BORDER), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(CREAM), 0);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_line_space(list, 12, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(AMBER), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(BACKGROUND), LV_PART_SELECTED | LV_STATE_CHECKED);
}

static bool oscillator_controls(lv_obj_t *parent, unsigned tone) {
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
    style_dropdown_list(wave);
    unsigned slot = NOJU_PARAM_TONE_A_WAVEFORM + tone - 1;
    view.slots[slot].control = wave;
    lv_obj_add_event_cb(wave, parameter_input, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)slot);
    for (unsigned i = 0; i < sizeof(oscillator) / sizeof(oscillator[0]); ++i)
        if (!slider_row(parent, &oscillator[i], tone, FIRST_ROW_Y + (i + 1) * ROW_STEP)) return false;
    return true;
}

static void update_envelope(unsigned tone) {
    envelope_preview *preview = &view.envelopes[tone];
    const int32_t attack = view.state.values[NOJU_PARAM_TONE_A_ATTACK_MS + tone - 1];
    const int32_t decay = view.state.values[NOJU_PARAM_TONE_A_DECAY_MS + tone - 1];
    const int32_t sustain = view.state.values[NOJU_PARAM_TONE_A_SUSTAIN + tone - 1];
    const int32_t release = view.state.values[NOJU_PARAM_TONE_A_RELEASE_MS + tone - 1];
    const int32_t hold_y = ENVELOPE_HEIGHT - 2 - sustain * (ENVELOPE_HEIGHT - 4) / 100;
    const int32_t attack_x = 25 + attack * 50 / 5000;
    const int32_t decay_x = attack_x + 32 + decay * 38 / 5000;
    const int32_t release_x = 265 - release * 65 / 5000;
    if (preview->points[1].x == attack_x && preview->points[2].x == decay_x &&
        preview->points[2].y == hold_y && preview->points[3].x == release_x) return;
    preview->points[0] = (lv_point_precise_t){2, ENVELOPE_HEIGHT - 2};
    preview->points[1] = (lv_point_precise_t){attack_x, 2};
    preview->points[2] = (lv_point_precise_t){decay_x, hold_y};
    preview->points[3] = (lv_point_precise_t){release_x, hold_y};
    preview->points[4] = (lv_point_precise_t){287, ENVELOPE_HEIGHT - 2};
    lv_line_set_points(preview->line, preview->points, 5);
}

static bool envelope_controls(lv_obj_t *parent, unsigned tone) {
    lv_obj_t *line = lv_line_create(parent);
    if (!line) return false;
    view.envelopes[tone].line = line;
    lv_obj_set_pos(line, 15, 44);
    lv_obj_set_size(line, 291, ENVELOPE_HEIGHT);
    lv_obj_set_style_line_color(line, lv_color_hex(AMBER), 0);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_rounded(line, true, 0);

    for (unsigned i = 0; i < sizeof(envelope) / sizeof(envelope[0]); ++i) {
        if (!slider_row(parent, &envelope[i], tone, 91 + i * 41)) return false;
    }
    return true;
}

static bool tone_row(lv_obj_t *screen, bool tone_b, int32_t y) {
    static const slider_spec mixer[] = {
        {"Level", NOJU_PARAM_TONE_A_LEVEL},
        {"Pan", NOJU_PARAM_TONE_A_PAN},
        {"Cutoff", NOJU_PARAM_TONE_A_CUTOFF_HZ},
        {"Resonance", NOJU_PARAM_TONE_A_RESONANCE_Q100},
    };
    const char *tone = tone_b ? "TONE B" : "TONE A";
    lv_obj_t *osc = panel(screen, "Oscillator", tone, 16, y);
    lv_obj_t *mix = panel(screen, "Mix / Filter", tone, 351, y);
    lv_obj_t *env = panel(screen, "Envelope", tone, 686, y);
    if (!osc || !mix || !env || !oscillator_controls(osc, tone_b) || !envelope_controls(env, tone_b)) return false;
    for (unsigned i = 0; i < sizeof(mixer) / sizeof(mixer[0]); ++i)
        if (!slider_row(mix, &mixer[i], tone_b, FIRST_ROW_Y + i * ROW_STEP)) return false;
    return true;
}

static lv_obj_t *header_field(lv_obj_t *screen, const char *text, int32_t x, int32_t width, bool button) {
    lv_obj_t *box = button ? lv_button_create(screen) : lv_obj_create(screen);
    if (!box) return NULL;
    box_style(box, PANEL, BORDER);
    lv_obj_set_pos(box, x, 14);
    lv_obj_set_size(box, width, 36);
    if (!button) lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *caption = label(box, text, 0, 0, &lv_font_montserrat_18, CREAM);
    if (!caption) return NULL;
    lv_obj_center(caption);
    return box;
}

static void preset_input(lv_event_t *event) {
    (void)event;
    if (view.syncing || view.state.preset == NOJU_PRESET_NONE) return;
    unsigned selected = lv_dropdown_get_selected(view.preset);
    lv_dropdown_set_selected(view.preset, (unsigned)view.state.preset < PRESET_USER ?
                             view.state.preset - NOJU_PRESET_INIT : 0);
    if (view.sent.recall || view.pending.recall) return;
    if (selected >= NOJU_PRESET_PAD) return;
    view.pending.operation = NOJU_LOAD;
    view.pending.recall = selected + NOJU_PRESET_INIT;
    // A recall replaces the sound. Edits staged against the old sound
    // must not be replayed over it.
    view.pending.edits &= NOJU_MASTER_EDIT;
}

static void user_action(lv_event_t *event) {
    if (!view.state.preset || view.sent.recall || view.pending.recall) return;
    lv_obj_t *button = lv_event_get_target(event);
    if (button == view.save && (view.sent.edits || view.pending.edits)) {
        lv_label_set_text_static(view.status, "Wait for edits, then save again.");
        return;
    }
    unsigned option = lv_dropdown_get_selected(view.user);
    if (option >= PRESET_COUNT - PRESET_USER) return;
    view.pending.edits &= NOJU_MASTER_EDIT;
    view.pending.operation = button == view.save ? NOJU_SAVE : button == view.reset ? NOJU_RESET : NOJU_LOAD;
    view.pending.recall = button == view.reset ? view.state.preset :
                          PRESET_USER + option;
}

static bool user_controls(lv_obj_t *screen) {
    view.user = lv_dropdown_create(screen);
    view.load = header_field(screen, "Load", 594, 74, true);
    view.save = header_field(screen, "Save", 674, 74, true);
    view.reset = header_field(screen, "Reset", 754, 82, true);
    if (!view.user || !view.load || !view.save || !view.reset) return false;
    lv_obj_t *buttons[] = {view.load, view.save, view.reset};
    for (unsigned i = 0; i < 3; ++i) {
        lv_obj_set_y(buttons[i], 562);
        lv_obj_add_event_cb(buttons[i], user_action, LV_EVENT_CLICKED, NULL);
    }
    box_style(view.user, PANEL, BORDER);
    lv_obj_set_pos(view.user, 466, 562);
    lv_obj_set_size(view.user, 122, 36);
    lv_obj_set_style_pad_ver(view.user, 6, 0);
    lv_dropdown_set_dir(view.user, LV_DIR_TOP);
    lv_dropdown_set_options_static(view.user,
        "User 064\nUser 065\nUser 066\nUser 067\nUser 068\nUser 069\nUser 070\nUser 071\n"
        "User 072\nUser 073\nUser 074\nUser 075\nUser 076\nUser 077\nUser 078\nUser 079\n"
        "User 080\nUser 081\nUser 082\nUser 083\nUser 084\nUser 085\nUser 086\nUser 087\n"
        "User 088\nUser 089\nUser 090\nUser 091\nUser 092\nUser 093\nUser 094\nUser 095\n"
        "User 096\nUser 097\nUser 098\nUser 099\nUser 100\nUser 101\nUser 102\nUser 103\n"
        "User 104\nUser 105\nUser 106\nUser 107\nUser 108\nUser 109\nUser 110\nUser 111\n"
        "User 112\nUser 113\nUser 114\nUser 115\nUser 116\nUser 117\nUser 118\nUser 119\n"
        "User 120\nUser 121\nUser 122\nUser 123\nUser 124\nUser 125\nUser 126\nUser 127");
    style_dropdown_list(view.user);
    return true;
}

static bool preset_control(lv_obj_t *screen) {
    view.preset = lv_dropdown_create(screen);
    if (!view.preset) return false;
    box_style(view.preset, AMBER, BORDER);
    lv_obj_set_pos(view.preset, 296, 14);
    lv_obj_set_size(view.preset, 126, 36);
    lv_obj_set_style_pad_ver(view.preset, 6, 0);
    lv_obj_set_style_text_align(view.preset, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(view.preset, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_color(view.preset, lv_color_hex(BORDER), LV_STATE_DISABLED);
    lv_obj_set_style_text_color(view.preset, lv_color_hex(CREAM), LV_STATE_DISABLED);
    lv_dropdown_set_symbol(view.preset, NULL);
    lv_dropdown_set_options_static(view.preset, "01  INIT\n02  BASS\n03  PLUCK\n04  PAD");
    lv_dropdown_set_text(view.preset, "Unavailable");
    style_dropdown_list(view.preset);
    lv_obj_add_event_cb(view.preset, preset_input, LV_EVENT_VALUE_CHANGED, NULL);
    return true;
}

static void queue_master(int32_t value) {
    if (view.state.preset == NOJU_PRESET_NONE) return;
    if ((view.sent.edits & NOJU_MASTER_EDIT) ? value == view.sent.master : value == view.state.master) {
        view.pending.edits &= ~NOJU_MASTER_EDIT;
    } else {
        view.pending.master = value;
        view.pending.edits |= NOJU_MASTER_EDIT;
    }
}

static void master_input(lv_event_t *event) {
    if (view.syncing || nested_pointer_edit(event)) return;
    queue_master(lv_slider_get_value(view.master.slider));
    lv_slider_set_value(view.master.slider, view.state.master, LV_ANIM_OFF);
}

static void master_reset(lv_event_t *event) {
    (void)event;
    queue_master(100);
}

static bool header(lv_obj_t *screen, lv_obj_t **midi_input, lv_obj_t **midi_channel) {
    if (!label(screen, "NOJU", 16, 11, &lv_font_montserrat_36, CREAM) ||
        !label(screen, "MODULA", 132, 23, &lv_font_montserrat_18, MUTED_CREAM) ||
        !label(screen, "Preset", 231, 23, &lv_font_montserrat_18, CREAM) ||
        !preset_control(screen) ||
        !label(screen, "MIDI In", 456, 23, &lv_font_montserrat_18, CREAM) ||
        !(*midi_input = header_field(screen, "Unassigned", 530, 121, true)) ||
        !label(screen, "Ch", 666, 23, &lv_font_montserrat_18, CREAM) ||
        !label(screen, "Master", 763, 23, &lv_font_montserrat_18, CREAM)) return false;

    lv_obj_t *channel = *midi_channel = lv_dropdown_create(screen);
    if (!channel) return false;
    box_style(channel, PANEL, BORDER);
    lv_obj_set_pos(channel, 695, 14);
    lv_obj_set_size(channel, 58, 36);
    lv_obj_set_style_pad_ver(channel, 6, 0);
    lv_obj_set_style_text_align(channel, LV_TEXT_ALIGN_CENTER, 0);
    lv_dropdown_set_symbol(channel, NULL);
    style_dropdown_list(channel);

    view.master.slider = slider(screen, 841, 30, 76, 0);
    view.master.value = label(screen, "100%", 924, 23, &lv_font_montserrat_18, CREAM);
    lv_obj_t *reset = header_field(screen, LV_SYMBOL_REFRESH, 973, 35, true);
    if (!view.master.slider || !view.master.value || !reset) return false;
    lv_obj_add_event_cb(view.master.slider, master_input, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(view.master.slider, master_input, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(view.master.slider, master_input, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(view.master.slider, master_input, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(reset, master_reset, LV_EVENT_CLICKED, NULL);
    lv_obj_set_width(view.master.value, 47);
    lv_obj_set_style_text_align(view.master.value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_ext_click_area(reset, 3);
    lv_obj_set_style_bg_color(reset, lv_color_hex(BORDER), LV_STATE_PRESSED);
    lv_obj_t *rule = lv_obj_create(screen);
    if (!rule) return false;
    box_style(rule, BORDER, BORDER);
    lv_obj_set_pos(rule, 16, 62);
    lv_obj_set_size(rule, 992, 1);
    return true;
}

bool modula_noju_view_create(lv_obj_t *screen, lv_obj_t **midi_input, lv_obj_t **midi_channel) {
    memset(&view, 0, sizeof(view));
    view.state.master = 100;
    lv_obj_remove_style_all(screen);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(screen, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(CREAM), 0);
    if (!header(screen, midi_input, midi_channel) ||
        !tone_row(screen, false, 76) || !tone_row(screen, true, 324)) return false;
    view.status = label(screen, "Waiting for instrument", 16, 572, &lv_font_montserrat_18, MUTED_CREAM);
    view.edited = label(screen, "", 848, 572, &lv_font_montserrat_18, MUTED_CREAM);
    if (!view.status || !view.edited || !user_controls(screen)) return false;
    lv_obj_set_width(view.status, 448);
    lv_label_set_long_mode(view.status, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(view.edited, 160);
    lv_obj_set_style_text_align(view.edited, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_add_state(view.preset, LV_STATE_DISABLED);
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        lv_obj_add_state(view.slots[i].control, LV_STATE_DISABLED);
        if (view.slots[i].readout) lv_obj_add_state(view.slots[i].readout, LV_STATE_DISABLED);
    }
    return true;
}

static noju_edit_mode edit_mode(unsigned slot, const noju_control_snapshot *state) {
    unsigned tone = slot % 2;
    return modula_noju_mode(slot + 1, state->values[NOJU_PARAM_TONE_A_WAVEFORM - 1 + tone],
                            state->values[NOJU_PARAM_TONE_A_CUTOFF_HZ - 1 + tone]);
}

static bool parameter_available(unsigned slot, const noju_control_snapshot *state) {
    if (state->preset == NOJU_PRESET_NONE) return false;
    noju_edit_mode mode = edit_mode(slot, state);
    return mode == NOJU_LIVE || mode == NOJU_IDLE_ONLY;
}

static void invalidate_recall_panels(const noju_control_snapshot *prior,
                                     const noju_control_snapshot *state) {
    unsigned changed = 0;
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
        changed += prior->values[i] != state->values[i];
    if (changed < 8) return;

    // Reserve one invalid area per affected panel before the widget setters.
    // Otherwise simultaneous slider, label and curve updates can fill LVGL's
    // invalidation buffer and trigger a full-screen refresh.
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
        if (prior->values[i] != state->values[i])
            lv_obj_invalidate(lv_obj_get_parent(view.slots[i].control));
}

static const char *parameter_status(noju_parameter_result result, bool live) {
    switch (result) {
    case NOJU_PARAM_BUSY: return live ? "Control busy. Try again." : "Release notes and sustain, then try again.";
    case NOJU_PARAM_QUEUE_FULL: return "Audio queue busy. Try again.";
    case NOJU_PARAM_BYPASSED: return "Filter bypassed in this preset.";
    case NOJU_PARAM_INAPPLICABLE: return "Pulse width needs the pulse waveform.";
    case NOJU_PARAM_INACTIVE: return "Instrument unavailable.";
    case NOJU_PARAM_OK: return NULL;
    default: return "Parameter edit rejected.";
    }
}

void modula_noju_view_sync(const noju_control_snapshot *state) {
    noju_control_snapshot prior = view.state;
    view.state = *state;
    view.syncing = true;
    const char *status = !prior.revision && state->storage_result != PRESET_OK ?
                         "Preset restore failed. Using Init." : "";
    if (!prior.revision && state->storage_result == PRESET_RECOVERED)
        status = "One preset value reset. File unchanged.";
    if (prior.preset && state->preset && view.sent.recall &&
        (state->recall_result == NOJU_RECALL_OK || state->recall_result == NOJU_RECALL_NOT_REMEMBERED))
        invalidate_recall_panels(&prior, state);
    if (prior.edited != state->edited)
        lv_label_set_text_static(view.edited, state->edited ? "Preset edited" : "");
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        bool available = parameter_available(i, state);
        if (available == parameter_available(i, &prior)) continue;
        lv_obj_set_state(view.slots[i].control, LV_STATE_DISABLED, !available);
        if (view.slots[i].readout) lv_obj_set_state(view.slots[i].readout, LV_STATE_DISABLED, !available);
    }
    if (!state->preset) {
        status = "Instrument unavailable.";
        view.pending = (noju_control_request){0};
        lv_dropdown_set_text(view.preset, "Unavailable");
        lv_obj_add_state(view.preset, LV_STATE_DISABLED);
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            if (view.slots[i].readout) lv_label_set_text_static(view.slots[i].readout, "-");
        }
    } else {
        bool refresh_envelope[2] = {false, false};
        if (!prior.preset) {
            lv_dropdown_set_text(view.preset, NULL);
            lv_obj_remove_state(view.preset, LV_STATE_DISABLED);
        }
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            if (prior.preset && prior.values[i] == state->values[i]) continue;
            restore_control(i);
            if (view.slots[i].readout) {
                lv_obj_t *obj = view.slots[i].control;
                readout(view.slots[i].readout, i + 1,
                        (int)state->values[i] - control_offset(i));
            }
            if (i >= NOJU_PARAM_TONE_A_ATTACK_MS - 1) refresh_envelope[i % 2] = true;
        }
        for (unsigned tone = 0; tone < 2; ++tone)
            if (refresh_envelope[tone]) update_envelope(tone);
        if (prior.preset != state->preset) {
            if ((unsigned)state->preset >= PRESET_USER) {
                lv_snprintf(view.user_name, sizeof(view.user_name), "User %03u", (unsigned)state->preset);
                lv_dropdown_set_selected(view.preset, 0);
                lv_dropdown_set_text(view.preset, view.user_name);
                lv_dropdown_set_selected(view.user, state->preset - PRESET_USER);
            } else {
                lv_dropdown_set_text(view.preset, NULL);
                lv_dropdown_set_selected(view.preset, state->preset - NOJU_PRESET_INIT);
            }
        }
        if (view.sent.recall && view.sent.operation == NOJU_SAVE) {
            status = state->storage_result == PRESET_OK ? "Preset saved." : "Save failed. Check storage.";
        } else if (view.sent.recall) {
            switch (state->recall_result) {
            case NOJU_RECALL_OK: break;
            case NOJU_RECALL_BUSY: status = "Release notes and sustain before recalling a preset."; break;
            case NOJU_RECALL_EMPTY: status = "Empty user slot."; break;
            case NOJU_RECALL_STORAGE: status = "Unreadable or incompatible preset."; break;
            case NOJU_RECALL_NOT_REMEMBERED: status = "Loaded. Startup selection could not be saved."; break;
            default: status = "Preset recall failed."; break;
            }
        }
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            uint32_t bit = UINT32_C(1) << i;
            if (!(view.sent.edits & bit) || state->results[i] == NOJU_PARAM_OK) continue;
            bool live = edit_mode(i, state) == NOJU_LIVE;
            bool transient = state->results[i] == NOJU_PARAM_BUSY || state->results[i] == NOJU_PARAM_QUEUE_FULL;
            if ((view.pending.edits & bit) || view.pending.recall) continue;
            // Retry short render/queue contention on the GUI cadence. An
            // idle-only edit never waits in the background for note release.
            if (transient && live && view.retries[i] < 2) {
                ++view.retries[i];
                view.pending.edits |= bit;
                view.pending.values[i] = view.sent.values[i];
            } else {
                status = parameter_status(state->results[i], live);
            }
        }
    }
    if (state->invalid_request) status = "Invalid control request. No changes applied.";
    if (prior.master != state->master) {
        lv_slider_set_value(view.master.slider, state->master, LV_ANIM_OFF);
        lv_label_set_text_fmt(view.master.value, "%u%%", (unsigned)state->master);
    }
    if (lv_label_get_text(view.status) != status) lv_label_set_text_static(view.status, status);
    view.sent = (noju_control_request){0};
    view.syncing = false;
}

bool modula_noju_view_take_request(noju_control_request *request) {
    if (view.sent.edits || view.sent.recall || (!view.pending.edits && !view.pending.recall)) return false;
    *request = view.sent = view.pending;
    view.pending = (noju_control_request){0};
    return true;
}
