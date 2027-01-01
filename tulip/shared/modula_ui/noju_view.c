/* SPDX-License-Identifier: MIT */
#include "noju_view.h"
#include "header.h"
#include <string.h>
#include <ctype.h>

enum {
    PANEL_WIDTH = 322,
    PANEL_HEIGHT = 236,
    SLIDER_X = 130,
    SLIDER_WIDTH = 98,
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
    modula_header bar;
    lv_obj_t *user, *revert, *filter[2];
    lv_obj_t *dialog, *commit, *occupied, *name;
    bool confirm, save_failed;
    char title[24], options[PRESET_COUNT * 19];
    lv_obj_t *search, *query, *next, *go, *cancel, *hint, *ready;
    unsigned index, match;
    uint32_t token;
    lv_obj_t *status;
    lv_obj_t *edited;
    noju_control_snapshot state;
    noju_control_request pending, sent;
    bool syncing, loading;
    void (*gate_touch)(bool);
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

static lv_obj_t *panel(lv_obj_t *screen, const char *title, const char *tone, int32_t x, int32_t y) {
    lv_obj_t *obj = lv_obj_create(screen);
    if (!obj) return NULL;
    header_box_style(obj, PANEL, BORDER);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, PANEL_WIDTH, PANEL_HEIGHT);
    lv_obj_t *tone_label = header_label(obj, tone, VALUE_X, 18, &lv_font_montserrat_12, AMBER);
    if (!tone_label || !header_label(obj, title, 14, 11, &lv_font_montserrat_24, CREAM)) return NULL;
    lv_obj_set_width(tone_label, VALUE_WIDTH);
    lv_obj_set_style_text_letter_space(tone_label, 2, 0);
    lv_obj_set_style_text_align(tone_label, LV_TEXT_ALIGN_RIGHT, 0);
    return obj;
}

static lv_obj_t *slider(lv_obj_t *parent, int32_t x, int32_t y, int32_t width,
                        noju_parameter_id id) {
    lv_obj_t *obj = header_slider(parent, x, y, width);
    if (!obj) return NULL;
    const noju_range *range = modula_noju_range(id);
    lv_slider_set_range(obj, range->min - range->center, range->max - range->center);
    lv_slider_set_value(obj, (int)modula_noju_initial(id) - range->center, LV_ANIM_OFF);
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

static bool can_save(void) {
    return !view.state.noise_pending && view.state.preset && view.state.edited && !view.state.read_only && !view.state.saving &&
           !view.loading && !view.sent.token && !view.pending.operation &&
           !view.pending.edits && !view.pending.filter_mask;
}

static void update_save(void) {
    lv_obj_set_state(view.bar.save, LV_STATE_DISABLED, !can_save());
}

static void queue_parameter(unsigned slot, int32_t value) {
    const uint32_t bit = UINT32_C(1) << slot;
    if (lv_obj_has_state(view.slots[slot].control, LV_STATE_DISABLED) ||
        view.pending.operation || view.sent.operation) return;
    if (view.pending.edits & bit) {
        if (view.pending.values[slot] == value) return;
    } else if ((view.sent.edits & bit) && view.sent.values[slot] == value) {
        return;
    }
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
    lv_obj_t *caption = header_label(parent, spec->name, 14, center_y - 11, &lv_font_montserrat_18, CREAM);
    bool noise = spec->first_id == NOJU_PARAM_NOISE;
    lv_obj_t *value = header_label(parent, "", noise ? 180 : VALUE_X, center_y - 11, &lv_font_montserrat_18, CREAM);
    lv_obj_t *obj = slider(parent, noise ? 82 : SLIDER_X, center_y - SLIDER_HEIGHT / 2,
                           noise ? 90 : SLIDER_WIDTH, spec->first_id + tone);
    if (!caption || !value || !obj) return false;
    lv_obj_set_width(value, noise ? 36 : VALUE_WIDTH);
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

static bool oscillator_controls(lv_obj_t *parent, unsigned tone) {
    if (!header_label(parent, "Waveform", 14, FIRST_ROW_Y - 11, &lv_font_montserrat_18, CREAM))
        return false;
    lv_obj_t *wave = lv_dropdown_create(parent);
    if (!wave) return false;
    header_box_style(wave, BACKGROUND, BORDER);
    lv_obj_set_pos(wave, SLIDER_X, FIRST_ROW_Y - 17);
    lv_obj_set_size(wave, VALUE_X + VALUE_WIDTH - SLIDER_X, 34);
    lv_obj_set_ext_click_area(wave, 3);
    lv_obj_set_style_pad_hor(wave, 10, 0);
    lv_obj_set_style_pad_ver(wave, 6, 0);
    lv_obj_set_style_text_font(wave, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(wave, lv_color_hex(CREAM), 0);
    lv_obj_set_style_text_color(wave, lv_color_hex(AMBER), LV_PART_INDICATOR);
    lv_dropdown_set_options_static(wave, "Sine\nTriangle\nPulse");
    header_dropdown_list(wave);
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

static void filter_input(lv_event_t *event);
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
    lv_obj_t *toggle = view.filter[tone_b] = lv_button_create(mix);
    header_box_style(toggle, BACKGROUND, BORDER);
    lv_obj_set_pos(toggle, 162, 5);
    lv_obj_set_size(toggle, 74, 34);
    lv_obj_center(header_label(toggle, "Bypass", 0, 0, &lv_font_montserrat_18, AMBER));
    lv_obj_add_event_cb(toggle, filter_input, LV_EVENT_CLICKED, NULL);
    for (unsigned i = 0; i < sizeof(mixer) / sizeof(mixer[0]); ++i)
        if (!slider_row(mix, &mixer[i], tone_b, FIRST_ROW_Y + i * ROW_STEP)) return false;
    return true;
}

static void caption(lv_obj_t *button, const char *text) {
    lv_label_set_text(lv_obj_get_child(button, 0), text);
}

static void filter_input(lv_event_t *event) {
    if (!view.state.preset || view.pending.operation || view.sent.operation) return;
    unsigned bit = lv_event_get_target(event) == view.filter[0] ? 1 : 2;
    view.pending.filter_mask |= bit;
    view.pending.filters = (view.pending.filters & ~bit) | (~view.state.filters & bit);
}

// Only UI numbers are one-based. MIDI and stored slots share the same index.
static unsigned display_number(unsigned slot) {
    return slot + 1;
}

static const char *slot_name(unsigned slot) {
    if (slot < PRESET_USER) return modula_noju_preset_name(slot + NOJU_PRESET_INIT);
    const noju_entry *entry = &view.state.users[slot - PRESET_USER];
    return entry->status == PRESET_OK ? entry->name : NULL;
}

static const char *unavailable(unsigned slot) {
    return slot < PRESET_USER || view.state.users[slot - PRESET_USER].status == PRESET_EMPTY ?
           "EMPTY" : "INVALID";
}

static void show_selection(void) {
    const char *label = NULL;
    switch (view.state.navigation) {
    case NAV_EMPTY: label = "EMPTY"; break;
    case NAV_INVALID: label = "INVALID"; break;
    case NAV_ERROR: case NAV_FAILED: label = "ERROR"; break;
    case NAV_OK: break;
    }
    lv_snprintf(view.title, sizeof(view.title), "%03u  %s%s", display_number(view.index),
                label ? label : view.state.name, view.state.edited ? "*" : "");
    for (int i = 0; i < 2; ++i) {
        lv_obj_set_style_text_font(view.bar.bold[i],
            lv_text_get_width(view.title, strlen(view.title), &lv_font_montserrat_18, 0) > 230 ?
                &lv_font_montserrat_12 : &lv_font_montserrat_18, 0);
        lv_label_set_text(view.bar.bold[i], view.title);
        lv_obj_align(view.bar.bold[i], LV_ALIGN_CENTER, i, 0);
    }
}

// The existing transparent top layer catches every press except its
// PANIC child. A contact begun here cannot migrate to Hold STOP on ACK.
static void ignore_press(lv_event_t *event) {
    lv_indev_t *input = lv_event_get_indev(event);
    if (input) lv_indev_wait_release(input);
}

static void shield_touch(bool busy) {
    if (busy) lv_obj_add_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_remove_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
}

static void navigation_busy(bool busy) {
    if (busy) view.gate_touch(true);
    view.loading = busy;
    lv_label_set_text_static(view.ready, busy ? "LOADING" : "READY");
    lv_obj_set_state(view.bar.minus, LV_STATE_DISABLED, busy);
    lv_obj_set_state(view.bar.plus, LV_STATE_DISABLED, busy);
    lv_obj_set_state(view.bar.preset, LV_STATE_DISABLED, busy || !view.state.preset);
    if (!busy) view.gate_touch(false);
}

static void select_index(unsigned index) {
    if (index >= PRESET_COUNT || !view.state.preset || view.dialog ||
        view.loading || view.pending.operation) return;
    view.index = index;
    view.pending = (noju_control_request){.operation = NOJU_LOAD, .recall = index,
        .edits = view.pending.edits & NOJU_MASTER_EDIT, .master = view.pending.master};
    lv_dropdown_set_selected(view.bar.preset, index);
    navigation_busy(true);
    for (int i = 0; i < 2; ++i)
        lv_label_set_text_fmt(view.bar.bold[i], "%03u  Loading...", display_number(index));
    lv_label_set_text_static(view.status, "Loading...");
}

static void preset_input(lv_event_t *event) {
    if (view.syncing) return;
    lv_obj_t *button = lv_event_get_target(event);
    if (button == view.bar.preset) select_index(lv_dropdown_get_selected(button));
    else select_index((view.index + (button == view.bar.minus ? PRESET_COUNT - 1 : 1)) % PRESET_COUNT);
}

static void update_selector(bool directory_changed) {
    if (directory_changed) {
        size_t used = 0;
        for (unsigned i = 0; i < PRESET_COUNT; ++i) {
            const char *name = slot_name(i);
            used += lv_snprintf(view.options + used, sizeof(view.options) - used,
                                "%s%03u  %s", i ? "\n" : "", display_number(i), name ? name : unavailable(i));
        }
        lv_dropdown_set_options_static(view.bar.preset, view.options);
    }
    if (!view.search) lv_dropdown_set_selected(view.bar.preset, view.index);
    lv_dropdown_set_text(view.bar.preset, "");
    if (!view.loading) show_selection();
}

static void close_dialog(void) {
    if (lv_dropdown_is_open(view.user)) lv_dropdown_close(view.user);
    lv_obj_t *shield = lv_obj_get_parent(view.dialog);
    lv_obj_add_flag(shield, LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(shield);
    view.dialog = NULL;
}

static void destination(lv_event_t *event) {
    (void)event;
    unsigned i = lv_dropdown_get_selected(view.user);
    if (i >= PRESET_USER) return;
    const noju_entry *entry = &view.state.users[i];
    view.confirm = false;
    caption(view.commit, "Save");
    lv_label_set_text_fmt(view.occupied, "%03u   %s", display_number(PRESET_USER + i),
        entry->status == PRESET_OK ? entry->name : unavailable(PRESET_USER + i));
}

static void dialog_action(lv_event_t *event) {
    lv_obj_t *target = lv_event_get_target(event);
    if (!view.dialog) return;
    if (target != view.commit && lv_event_get_code(event) != LV_EVENT_READY) {
        close_dialog();
        return;
    }
    unsigned i = lv_dropdown_get_selected(view.user);
    const char *name = lv_textarea_get_text(view.name);
    if (!modula_noju_name_valid(name) || i >= PRESET_USER) {
        lv_label_set_text_static(view.occupied, "Check name (1-12 characters)");
        return;
    }
    if (!view.confirm && view.state.users[i].status != PRESET_EMPTY) {
        view.confirm = true;
        caption(view.commit, "Overwrite?");
        return;
    }
    view.pending = (noju_control_request){.operation = NOJU_SAVE, .recall = PRESET_USER + i,
        .generation = view.state.generation, .source_revision = view.state.revision, .overwrite = view.confirm};
    strcpy(view.pending.name, name);
    close_dialog();
    lv_label_set_text_static(view.status, "Saving...");
}

static lv_obj_t *keyboard(lv_obj_t *parent, lv_obj_t *field) {
    lv_obj_t *kb = lv_keyboard_create(parent);
    lv_keyboard_set_textarea(kb, field);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_18, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(PANEL), 0);
    lv_obj_set_style_bg_color(kb, lv_color_hex(BACKGROUND), LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(CREAM), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(BORDER), LV_PART_ITEMS | LV_STATE_PRESSED);
    return kb;
}

static bool contains_name(const char *name, const char *query) {
    for (; *name; ++name) {
        unsigned i = 0;
        while (query[i] && name[i] &&
               tolower((unsigned char)name[i]) == tolower((unsigned char)query[i])) ++i;
        if (!query[i]) return true;
    }
    return false;
}

static void lookup(lv_event_t *event) {
    const char *query = lv_textarea_get_text(view.query);
    bool next = event && lv_event_get_target(event) == view.next;
    unsigned first = next ? (view.match + 1) % PRESET_COUNT : 0;
    view.match = PRESET_NONE;
    unsigned count = 0;
    if (!*query) {
        lv_label_set_text_static(view.hint, "Type a number or part of a name");
        lv_dropdown_set_selected(view.bar.preset, view.index);
    } else if (strspn(query, "0123456789") == strlen(query)) {
        unsigned n = 0;
        for (; *query && n <= PRESET_COUNT; ++query) n = 10 * n + (*query - '0');
        if (n >= 1 && n <= PRESET_COUNT) {
            view.match = n - 1;
            count = 1;
        } else lv_label_set_text_static(view.hint, "Number outside 001-128");
    } else {
        for (unsigned i = 0; i < PRESET_COUNT; ++i) {
            unsigned slot = (first + i) % PRESET_COUNT;
            const char *name = slot_name(slot);
            if (name && contains_name(name, query)) {
                if (!count++) view.match = slot;
            }
        }
        if (!count) lv_label_set_text_static(view.hint, "No match");
    }
    if (count) {
        const char *name = slot_name(view.match);
        lv_dropdown_set_selected(view.bar.preset, view.match);
        lv_label_set_text_fmt(view.hint, "%03u  %s", display_number(view.match), name ? name : unavailable(view.match));
    }
    lv_obj_set_state(view.next, LV_STATE_DISABLED, count < 2);
    lv_obj_set_state(view.go, LV_STATE_DISABLED, !count);
}

static void finish_search(lv_event_t *event) {
    if (!view.search) return;
    bool cancel = lv_event_get_code(event) == LV_EVENT_CANCEL || lv_event_get_target(event) == view.cancel;
    unsigned slot = view.match;
    if (!cancel && slot >= PRESET_COUNT) return;
    lv_dropdown_close(view.bar.preset);
    if (!cancel) select_index(slot);
    else lv_dropdown_set_selected(view.bar.preset, view.index);
}

static void user_action(lv_event_t *event);

static void search_panel(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_LEAVE) {
        // An outside press cancels the preview, unlike a list selection.
        lv_dropdown_set_selected(view.bar.preset, view.index);
        return;
    }
    if (lv_event_get_code(event) == LV_EVENT_CANCEL) {
        if (view.search) {
            lv_obj_add_flag(view.search, LV_OBJ_FLAG_HIDDEN);
            lv_obj_delete_async(view.search);
            view.search = NULL;
        }
        return;
    }
    if (view.search) return;
    lv_dropdown_set_selected(view.bar.preset, view.index);
    lv_obj_t *panel = view.search = lv_obj_create(lv_screen_active());
    header_box_style(panel, BACKGROUND, BORDER);
    lv_obj_set_pos(panel, 458, 54);
    lv_obj_set_size(panel, 552, 508);
    header_label(panel, "FIND PRESET", 20, 16, &lv_font_montserrat_24, AMBER);
    view.query = lv_textarea_create(panel);
    lv_textarea_set_one_line(view.query, true);
    lv_textarea_set_max_length(view.query, NOJU_NAME);
    lv_textarea_set_placeholder_text(view.query, "001-128 or name");
    lv_obj_set_pos(view.query, 18, 60);
    lv_obj_set_size(view.query, 286, 52);
    lv_obj_add_state(view.query, LV_STATE_FOCUSED);
    view.hint = header_label(panel, "", 20, 134, &lv_font_montserrat_18, CREAM);
    view.revert = header_field(panel, "Revert to saved", 224, 184);
    lv_obj_add_event_cb(view.revert, user_action, LV_EVENT_CLICKED, NULL);
    view.next = header_field(panel, "Next", 314, 96);
    view.go = header_field(panel, "Select", 420, 112);
    view.cancel = header_field(panel, "Cancel", 420, 112);
    lv_obj_set_y(view.next, 64);
    lv_obj_set_y(view.go, 64);
    lv_obj_set_height(view.next, 44);
    lv_obj_set_height(view.go, 44);
    lv_obj_t *kb = keyboard(panel, view.query);
    lv_obj_set_size(kb, 546, 328);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -2);
    // Touch entry must not defocus (and thus close) the dropdown.
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    for (unsigned i = 0; i < lv_obj_get_child_count(panel); ++i)
        lv_obj_remove_flag(lv_obj_get_child(panel, i), LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_event_cb(view.query, lookup, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(view.next, lookup, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(view.cancel, finish_search, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(view.go, finish_search, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(kb, finish_search, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, finish_search, LV_EVENT_CANCEL, NULL);
    lv_obj_add_event_cb(view.query, finish_search, LV_EVENT_READY, NULL);
    lookup(NULL);
}

bool modula_noju_view_key(const char *text, int key) {
    if (view.search) {
        if (text) lv_textarea_add_text(view.query, text);
        else if (key == LV_KEY_BACKSPACE) lv_textarea_delete_char(view.query);
        else if (key == LV_KEY_ESC) lv_obj_send_event(view.cancel, LV_EVENT_CLICKED, NULL);
        else if (key == LV_KEY_ENTER) lv_obj_send_event(view.go, LV_EVENT_CLICKED, NULL);
        return true;
    }
    if (!view.dialog) return false;
    if (text) lv_textarea_add_text(view.name, text);
    else if (key == LV_KEY_BACKSPACE) lv_textarea_delete_char(view.name);
    else if (key == LV_KEY_ESC) close_dialog();
    else if (key == LV_KEY_ENTER) lv_obj_send_event(view.commit, LV_EVENT_CLICKED, NULL);
    return true;
}

static void user_action(lv_event_t *event) {
    if (!view.state.preset || view.sent.operation || view.pending.operation || view.dialog) return;
    if (lv_event_get_target(event) == view.revert) {
        lv_dropdown_close(view.bar.preset);
        view.pending = (noju_control_request){.operation = NOJU_RESET, .recall = view.state.preset,
                                             .generation = view.state.generation};
        lv_label_set_text_static(view.status, "Reverting...");
        return;
    }
    if (!can_save()) return;
    // Keep the bar visible but intercept underlying gestures. PANIC lives
    // independently on the top layer and does not disturb text focus.
    lv_obj_t *shield = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(shield);
    lv_obj_remove_flag(shield, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(shield, 1024, 600);
    lv_obj_add_event_cb(shield, dialog_action, LV_EVENT_CLICKED, NULL);
    view.dialog = lv_obj_create(shield);
    header_box_style(view.dialog, BACKGROUND, BORDER);
    lv_obj_set_pos(view.dialog, 0, 64);
    lv_obj_set_size(view.dialog, 1024, 536);
    header_label(view.dialog, "SAVE PRESET", 52, 36, &lv_font_montserrat_36, AMBER);
    header_label(view.dialog, "Destination", 54, 116, &lv_font_montserrat_18, MUTED_CREAM);
    header_label(view.dialog, "Name   /   12 characters", 386, 116, &lv_font_montserrat_18, MUTED_CREAM);
    view.user = lv_dropdown_create(view.dialog);
    char slots[PRESET_USER * 4 + 1];
    for (unsigned i = 0; i < PRESET_USER; ++i)
        lv_snprintf(slots + 4*i, 5, "%03u\n", display_number(PRESET_USER + i));
    slots[sizeof(slots)-2] = 0;
    lv_dropdown_set_options(view.user, slots);
    lv_dropdown_set_selected(view.user, (unsigned)view.state.preset >= PRESET_USER ? view.state.preset - PRESET_USER : 0);
    lv_obj_set_pos(view.user, 52, 150);
    lv_obj_set_size(view.user, 154, 54);
    header_dropdown_list(view.user);
    lv_obj_add_event_cb(view.user, destination, LV_EVENT_VALUE_CHANGED, NULL);
    view.occupied = header_label(view.dialog, "", 54, 222, &lv_font_montserrat_18, AMBER);
    view.name = lv_textarea_create(view.dialog);
    lv_textarea_set_one_line(view.name, true);
    lv_textarea_set_max_length(view.name, NOJU_NAME);
    lv_textarea_set_accepted_chars(view.name, " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!\"#$%&'()+,-./:;<=>?@[\\]^_" "\x60" "{|}~");
    lv_textarea_set_placeholder_text(view.name, "Enter name");
    lv_obj_set_pos(view.name, 384, 150);
    lv_obj_set_size(view.name, 316, 54);
    lv_obj_add_state(view.name, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(view.name, destination, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *kb = keyboard(view.dialog, view.name);
    lv_obj_set_size(kb, 986, 252);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_obj_add_event_cb(kb, dialog_action, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, dialog_action, LV_EVENT_CANCEL, NULL);
    lv_obj_t *cancel = header_field(view.dialog, "Cancel", 578, 120);
    view.commit = header_field(view.dialog, "Save", 718, 154);
    lv_obj_set_pos(cancel, 734, 32);
    lv_obj_set_pos(view.commit, 864, 32);
    lv_obj_set_size(cancel, 106, 48);
    lv_obj_set_size(view.commit, 142, 48);
    lv_obj_set_style_bg_color(view.commit, lv_color_hex(BORDER), 0);
    lv_obj_add_event_cb(view.commit, dialog_action, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(cancel, dialog_action, LV_EVENT_CLICKED, NULL);
    destination(NULL);
}

static void queue_master(int32_t value) {
    if (!view.state.preset || view.loading) return;
    if ((view.sent.edits & NOJU_MASTER_EDIT) ? value == view.sent.master : value == view.state.master) {
        view.pending.edits &= ~NOJU_MASTER_EDIT;
    } else {
        view.pending.master = value;
        view.pending.edits |= NOJU_MASTER_EDIT;
    }
}

static void master_input(lv_event_t *event) {
    if (view.syncing || nested_pointer_edit(event)) return;
    queue_master(lv_slider_get_value(view.bar.master.slider));
    lv_slider_set_value(view.bar.master.slider, view.state.master, LV_ANIM_OFF);
}

static void master_reset(lv_event_t *event) {
    (void)event;
    queue_master(100);
}

bool modula_noju_view_create(lv_obj_t *screen, lv_obj_t **midi_input, lv_obj_t **midi_channel,
                             void (*panic)(void), void (*gate_touch)(bool loading)) {
    memset(&view, 0, sizeof(view));
    view.state.master = 100;
    lv_obj_remove_style_all(screen);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(screen, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(CREAM), 0);
#ifdef MX_PANEL_CLIENT
    static const modula_module_descriptor descriptor = {.mark=NOJU_MARK};
    const modula_module_descriptor *instrument = &descriptor;
#else
    const modula_module_descriptor *instrument = modula_module_at(0);
#endif
    if (!instrument || !modula_header_create(&view.bar, screen, &instrument->mark,
                                              midi_input, midi_channel, panic)) return false;
    view.gate_touch = gate_touch ? gate_touch : shield_touch;
    if (!gate_touch) lv_obj_add_event_cb(lv_layer_top(), ignore_press, LV_EVENT_PRESSED, NULL);
    lv_obj_set_style_opa(view.bar.minus, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_set_style_opa(view.bar.plus, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_add_event_cb(view.bar.save, user_action, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(view.bar.minus, preset_input, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(view.bar.plus, preset_input, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(view.bar.preset, search_panel, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(view.bar.preset, search_panel, LV_EVENT_CANCEL, NULL);
    lv_obj_add_event_cb(view.bar.preset, search_panel, LV_EVENT_LEAVE, NULL);
    lv_obj_add_event_cb(view.bar.preset, preset_input, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(view.bar.master.slider, master_input, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(view.bar.master.slider, master_input, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(view.bar.master.slider, master_input, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(view.bar.master.slider, master_input, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(view.bar.restore_volume, master_reset, LV_EVENT_CLICKED, NULL);
    if (!tone_row(screen, false, 76) || !tone_row(screen, true, 324)) return false;
    view.ready = header_label(screen, "READY", 550, 570, &lv_font_montserrat_18, AMBER);
    if (!view.ready) return false;
    lv_obj_set_width(view.ready, 94);
    lv_obj_set_style_text_align(view.ready, LV_TEXT_ALIGN_CENTER, 0);
    const slider_spec noise = {"Noise", NOJU_PARAM_NOISE};
    if (!slider_row(screen, &noise, 0, 580)) return false;
    view.status = header_label(screen, "Waiting for instrument", 226, 574, &lv_font_montserrat_12, MUTED_CREAM);
    view.edited = header_label(screen, "", 460, 574, &lv_font_montserrat_12, MUTED_CREAM);
    if (!view.status || !view.edited) return false;
    lv_obj_set_width(view.status, 230);
    lv_label_set_long_mode(view.status, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_width(view.edited, 88);
    lv_obj_set_style_text_align(view.edited, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_add_state(view.bar.preset, LV_STATE_DISABLED);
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
    return mode == NOJU_LIVE;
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
        if (i != NOJU_PARAM_NOISE - 1 && prior->values[i] != state->values[i])
            lv_obj_invalidate(lv_obj_get_parent(view.slots[i].control));
}

static const char *parameter_status(noju_parameter_result result) {
    switch (result) {
    case NOJU_PARAM_BUSY: return "Control busy. Try again.";
    case NOJU_PARAM_QUEUE_FULL: return "Audio queue busy. Try again.";
    case NOJU_PARAM_BYPASSED: return "Filter bypassed in this preset.";
    case NOJU_PARAM_INAPPLICABLE: return "Pulse width needs the pulse waveform.";
    case NOJU_PARAM_INACTIVE: return "Instrument unavailable.";
    case NOJU_PARAM_OK: return NULL;
    default: return "Parameter edit rejected.";
    }
}

bool modula_noju_view_loading(void) {
    return view.loading;
}

void modula_noju_view_sync(const noju_control_snapshot *state) {
    if (!state) {
        view.pending = view.sent = (noju_control_request){0};
        if (view.loading) {
            view.loading = false;
            view.index = view.state.cursor;
            update_selector(false);
            lv_label_set_text_static(view.status, "ERROR. Owner stopped.");
            navigation_busy(false);
        }
        lv_obj_add_state(view.bar.save, LV_STATE_DISABLED);
        return;
    }
    noju_control_snapshot prior = view.state;
    bool ack = view.sent.token && state->acknowledged == view.sent.token;
    bool changed = prior.generation != state->generation;
    bool completed = state->save_completed && state->save_completed != prior.save_completed;
    if (ack && view.sent.operation == NOJU_SAVE && state->save_completed != view.sent.token)
        completed = false;
    bool loaded = ack && view.sent.operation == NOJU_LOAD;
    if (ack) view.save_failed = false;
    if (completed) view.save_failed = state->save_result != PRESET_OK;
    if (changed) {
        if (view.dialog) close_dialog();
        if (view.pending.operation != NOJU_LOAD)
            view.pending = (noju_control_request){.edits = view.pending.edits & NOJU_MASTER_EDIT,
                                                  .master = view.pending.master};
    }
    view.state = *state;
    view.syncing = true;
    bool finish = loaded || (!state->preset && view.loading);
    if (finish) view.loading = false;
    const char *status = !prior.revision && state->storage_result != PRESET_OK ?
                         "Preset restore failed. Using Init." : "";
    if (state->recovered)
        status = "One preset value reset. File unchanged.";
    if (prior.preset && state->preset && changed)
        invalidate_recall_panels(&prior, state);
    if (prior.edited != state->edited || prior.recovered != state->recovered)
        lv_label_set_text_static(view.edited, state->recovered ? "Recovered *" :
                                 state->edited ? "Preset edited" : "");
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        bool available = parameter_available(i, state);
        if (available == parameter_available(i, &prior)) continue;
        lv_obj_set_state(view.slots[i].control, LV_STATE_DISABLED, !available);
        if (view.slots[i].readout) lv_obj_set_state(view.slots[i].readout, LV_STATE_DISABLED, !available);
    }
    if (!state->preset) {
        status = "Instrument unavailable.";
        view.pending = (noju_control_request){0};
        for (int i = 0; i < 2; ++i) lv_label_set_text_static(view.bar.bold[i], "");
        lv_dropdown_set_text(view.bar.preset, "Unavailable");
        lv_obj_add_state(view.bar.preset, LV_STATE_DISABLED);
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            if (view.slots[i].readout) lv_label_set_text_static(view.slots[i].readout, "-");
        }
    } else {
        bool refresh_envelope[2] = {false, false};
        if (!prior.preset) {
            lv_dropdown_set_text(view.bar.preset, NULL);
            lv_obj_remove_state(view.bar.preset, LV_STATE_DISABLED);
        }
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            if (prior.preset && prior.values[i] == state->values[i]) continue;
            restore_control(i);
            if (view.slots[i].readout) {
                readout(view.slots[i].readout, i + 1,
                        (int)state->values[i] - control_offset(i));
            }
            if (i >= NOJU_PARAM_TONE_A_ATTACK_MS - 1 && i < NOJU_PARAM_TONE_B_RELEASE_MS) refresh_envelope[i % 2] = true;
        }
        for (unsigned tone = 0; tone < 2; ++tone)
            if (refresh_envelope[tone]) update_envelope(tone);
        if (!view.loading) view.index = state->cursor;
        if (loaded || changed || completed || prior.navigation != state->navigation ||
            prior.cursor != state->cursor || prior.saving != state->saving || prior.edited != state->edited)
            update_selector(!prior.preset || memcmp(prior.users, state->users, sizeof(state->users)));
        for (unsigned i = 0; i < 2; ++i)
            if (!prior.preset || ((prior.filters ^ state->filters) & (1u << i)))
                caption(view.filter[i], state->filters & (1u << i) ? "LPF" : "Bypass");
        if (completed) {
            status = state->save_result == PRESET_OK ? "Preset saved." : "Save failed. Check storage.";
            if (state->remember_failed && state->save_result == PRESET_OK)
                status = "Saved. MIDI selection not remembered.";
        } else if (ack && view.sent.operation == NOJU_SAVE) {
            status = state->saving ? "Saving..." : "Save failed. Check storage.";
            view.save_failed = !state->saving;
        } else if ((state->midi || (ack && view.sent.operation)) && state->navigation == NAV_OK) {
            switch (state->recall_result) {
            case NOJU_RECALL_OK: break;
            case NOJU_RECALL_BUSY: status = "Audio busy. Try again."; break;
            case NOJU_RECALL_STORAGE: status = "Unreadable or incompatible preset."; break;
            case NOJU_RECALL_NOT_REMEMBERED: status = "Loaded. Startup selection could not be saved."; break;
            default: status = "Preset recall failed."; break;
            }
        }
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            uint32_t bit = UINT32_C(1) << i;
            if (!ack || changed || state->midi || !(view.sent.edits & bit) || state->results[i] == NOJU_PARAM_OK) continue;
            bool live = edit_mode(i, state) == NOJU_LIVE;
            bool transient = state->results[i] == NOJU_PARAM_BUSY || state->results[i] == NOJU_PARAM_QUEUE_FULL;
            if ((view.pending.edits & bit) || view.pending.operation) continue;
            // Retry short render/queue contention on the GUI cadence.
            if (transient && live) {
                view.pending.edits |= bit;
                view.pending.values[i] = view.sent.values[i];
            } else {
                status = parameter_status(state->results[i]);
            }
        }
    }
    // A MIDI-only refresh must not erase an unaddressed storage failure.
    if (!*status && state->saving) status = "Saving...";
    if (!*status && view.save_failed) status = "Save failed. Check storage.";
    if (!*status && state->remember_failed) status = "Loaded. Startup selection could not be saved.";
    if (state->filter_failed) status = "Filter busy. Try again.";
    if (state->invalid_request) status = "Invalid control request. No changes applied.";
    if ((loaded || state->midi) && state->preset && state->navigation == NAV_ERROR) status = "ERROR. Init applied.";
    if ((loaded || state->midi) && state->navigation == NAV_FAILED)
        status = !state->preset ? "ERROR. Instrument unavailable." :
                 state->recall_result == NOJU_RECALL_BUSY ? "ERROR. Init busy. Try again." : "ERROR. Init failed.";
    if (view.loading) status = "Loading...";
    if (prior.master != state->master) {
        lv_slider_set_value(view.bar.master.slider, state->master, LV_ANIM_OFF);
        lv_label_set_text_fmt(view.bar.master.value, "%u%%", (unsigned)state->master);
    }
    if (state->noise_failed) status = "Noise control failed.";
    if (lv_label_get_text(view.status) != status) lv_label_set_text_static(view.status, status);
    if (ack) view.sent = (noju_control_request){0};
    view.syncing = false;
    update_save();
    if (finish) navigation_busy(false);
}

bool modula_noju_view_take_request(noju_control_request *request) {
    if (view.sent.token || (!view.pending.edits && !view.pending.filter_mask && !view.pending.operation)) return false;
    if (!++view.token) ++view.token;
    // Disabling an LVGL widget resets pointer processing. Do it outside
    // the slider callback so the current drag can deliver its final value.
    update_save();
    view.pending.token = view.token;
    if (!view.pending.generation) view.pending.generation = view.state.generation;
    // Flush the indication before waking the owner, even if its next
    // publication arrives before LVGL's regular refresh timer.
    if (view.loading && lv_display_get_buf_active(NULL))
        lv_refr_now(NULL);
    *request = view.sent = view.pending;
    view.pending = (noju_control_request){0};
    return true;
}
