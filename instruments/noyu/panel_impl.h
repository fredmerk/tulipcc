/* SPDX-License-Identifier: MIT */
#include "widgets.h"

enum { GRID = 7, SELECT_SLOT = 256, NEXT_SLOT, RECALL_SLOT, SAVE_SLOT };
static const char *const choices = "LIGHT\nWARMTH\nGRAIN\nDRIFT\nAIR\nYANCHA\nBLOOM\nFADE";
typedef struct {
    uint8_t mask, values[CONTROL_COUNT], operation, slot;
} noyu_gesture;
typedef struct {
    noyu_state sound;
    unsigned slot, saving;
    int save_result;
} noyu_readout;
_Static_assert(sizeof(noyu_gesture) <= sizeof(mx_gesture), "gesture capacity");
_Static_assert(sizeof(noyu_readout) <= sizeof(mx_readout), "readout capacity");

static lv_obj_t *axis[2], *slider[CONTROL_COUNT], *meter[CONTROL_COUNT];
static lv_obj_t *cells[GRID * GRID], *slot_label, *status_label;
static noyu_gesture pending;
static unsigned slot_cursor, last_slot, marker;
static uint8_t preview[CONTROL_COUNT];
static bool updating;
static int save_result;

static void set_preview(unsigned id, unsigned value) {
    preview[id] = value;
    pending.values[id] = value;
    pending.mask |= 1u << id;
}
static void display_values(void) {
    updating = true;
    for (unsigned i = 0; i < CONTROL_COUNT; i++) {
        lv_slider_set_value(slider[i], preview[i], LV_ANIM_OFF);
        lv_label_set_text_fmt(meter[i], "%u", (unsigned)preview[i]);
    }
    unsigned x = lv_dropdown_get_selected(axis[0]);
    unsigned y = lv_dropdown_get_selected(axis[1]);
    unsigned next = ((100 - preview[y]) * (GRID-1) + 50) / 100 * GRID +
                    (preview[x] * (GRID-1) + 50) / 100;
    if (marker != next) {
        if (marker < GRID*GRID)
            lv_obj_set_style_bg_color(cells[marker], lv_color_hex(0x292b34), 0);
        lv_obj_set_style_bg_color(cells[next], lv_color_hex(0xa1bae8), 0);
        marker = next;
    }
    updating = false;
}
static void xy(lv_event_t *event) {
    unsigned index = (uintptr_t)lv_event_get_user_data(event);
    unsigned x = lv_dropdown_get_selected(axis[0]), y = lv_dropdown_get_selected(axis[1]);
    set_preview(x, (index % GRID) * 100 / (GRID-1));
    set_preview(y, (GRID-1 - index / GRID) * 100 / (GRID-1));
    display_values();
}
static void axis_changed(lv_event_t *event) {
    unsigned which = (uintptr_t)lv_event_get_user_data(event);
    unsigned chosen = lv_dropdown_get_selected(axis[which]);
    if (chosen == lv_dropdown_get_selected(axis[1-which]))
        lv_dropdown_set_selected(axis[1-which], (chosen+1) % CONTROL_COUNT);
    display_values();
}
static void slide(lv_event_t *event) {
    if (updating) return;
    unsigned i = (uintptr_t)lv_event_get_user_data(event);
    set_preview(i, lv_slider_get_value(slider[i]));
    display_values();
}
static void show_slot(void) {
    const char *name = slot_cursor < sizeof(factory_names)/sizeof(factory_names[0]) ?
        factory_names[slot_cursor] : slot_cursor >= PRESET_USER ? "User" : "Empty";
    lv_label_set_text_fmt(slot_label, "%03u  %s", slot_cursor+1, name);
}
static void preset_button(lv_event_t *event) {
    unsigned command = (uintptr_t)lv_event_get_user_data(event);
    if (command < RECALL_SLOT) {
        if (command < SELECT_SLOT) slot_cursor = command;
        else if (command == SELECT_SLOT) slot_cursor = (slot_cursor+127)%128;
        else slot_cursor = (slot_cursor+1)%128;
        show_slot();
        return;
    }
    pending.operation = command == RECALL_SLOT ? 1 : 2;
    pending.slot = slot_cursor;
}
static void launch_preset(lv_event_t *event) {
    preset_button(event);
    pending.operation = 1;
    pending.slot = slot_cursor;
}
static lv_obj_t *control(lv_obj_t *root, const char *text, int x, int y,
                         int width, unsigned code, lv_event_cb_t callback) {
    lv_obj_t *button = header_field(root, text, x, width);
    lv_obj_set_y(button, y);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, (void *)(uintptr_t)code);
    return button;
}
static bool create_panel(const mx_widgets *api, lv_obj_t *root,
                         void (*panic)(void), void (*gate)(bool)) {
    (void)panic;
    (void)gate;
    if (!api || api->bytes != sizeof(*api)) return false;
    widgets = api;
    panel_root = root;
    pending = (noyu_gesture){0};
    marker = GRID * GRID;
    last_slot = PRESET_NONE;
    slot_cursor = 0;
    lv_obj_remove_style_all(root);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x161720), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    header_label(root, "NO-YU", 16, 15, &lv_font_montserrat_24, 0xc4d5fa);
    header_label(root, "Ambient Synthesizer", 142, 21, &lv_font_montserrat_18, 0xc4d5fa);
    for (unsigned i = 0; i < CONTROL_COUNT; i++) {
        int x = i < 4 ? 28 : 762, y = 113 + 99*(i%4);
        header_label(root, names[i], x, y, &lv_font_montserrat_18, 0xc4d5fa);
        meter[i] = header_label(root, "0", x+182, y, &lv_font_montserrat_18, 0xc4d5fa);
        slider[i] = header_slider(root, x, y+39, 213);
        lv_slider_set_range(slider[i], 0, 100);
        lv_obj_set_ext_click_area(slider[i], 14);
        lv_obj_add_event_cb(slider[i], slide, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)i);
    }
    header_label(root, "X", 284, 68, &lv_font_montserrat_18, 0xc4d5fa);
    header_label(root, "Y", 520, 68, &lv_font_montserrat_18, 0xc4d5fa);
    for (unsigned i = 0; i < 2; i++) {
        axis[i] = lv_dropdown_create(panel_root);
        header_box_style(axis[i], 0x292b34, 0x687898);
        lv_obj_set_pos(axis[i], 307+236*i, 58);
        lv_obj_set_size(axis[i], 181, 37);
        lv_obj_set_style_pad_hor(axis[i], 8, 0);
        lv_obj_set_style_pad_ver(axis[i], 6, 0);
        lv_dropdown_set_options_static(axis[i], choices);
        lv_dropdown_set_selected(axis[i], i ? AIR : DRIFT);
        header_dropdown_list(axis[i]);
        lv_obj_add_event_cb(axis[i], axis_changed, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)i);
    }
    for (unsigned i = 0; i < GRID*GRID; i++) {
        lv_obj_t *cell = lv_obj_create(root);
        cells[i] = cell;
        header_box_style(cell, 0x292b34, 0x353d52);
        lv_obj_set_pos(cell, 282+66*(i%GRID), 110+56*(i/GRID));
        lv_obj_set_size(cell, 64, 54);
        lv_obj_add_event_cb(cell, xy, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    for (unsigned i = 0; i < 3; i++)
        control(root, factory_names[i], 26+130*i, 514, 122, i, launch_preset);
    status_label = header_label(root, "", 29, 566, &lv_font_montserrat_12, 0xc4d5fa);
    control(root, "-", 428, 514, 42, SELECT_SLOT, preset_button);
    slot_label = header_label(root, "", 482, 525, &lv_font_montserrat_18, 0xc4d5fa);
    control(root, "+", 642, 514, 42, NEXT_SLOT, preset_button);
    control(root, "Recall", 700, 514, 116, RECALL_SLOT, preset_button);
    control(root, "Save user", 834, 514, 146, SAVE_SLOT, preset_button);
    return true;
}
static bool key_panel(const char *text, int key) { (void)text; (void)key; return false; }
static void sync_panel(const mx_readout *record) {
    noyu_readout view;
    memcpy(&view, record->data, sizeof(view));
    if (view.slot < PRESET_COUNT && view.slot != last_slot) {
        slot_cursor = last_slot = view.slot;
        show_slot();
    }
    for (unsigned i = 0; i < CONTROL_COUNT; i++)
        if (!(pending.mask & (1u << i))) preview[i] = view.sound.values[i];
    display_values();
    lv_label_set_text(status_label, view.saving ? "Saving..." :
        view.save_result < 0 ? "Unavailable / choose an empty user slot (065-128)" :
        view.save_result > 0 ? "Sound saved" : "Select a cell to move both axes");
}
static bool take_panel(mx_gesture *record) {
    if (!pending.mask && !pending.operation) return false;
    memcpy(record->data, &pending, sizeof(pending));
    pending = (noyu_gesture){0};
    return true;
}
static void read_panel(mx_readout *record, preset_session *cache, unsigned master) {
    (void)master;
    noyu_readout view = {*active, bank.selected, cache->target != PRESET_NONE, save_result};
    memcpy(record->data, &view, sizeof(view));
}
static mx_action apply_panel(const mx_gesture *record, preset_session *cache, int *master) {
    (void)master;
    noyu_gesture gesture;
    memcpy(&gesture, record->data, sizeof(gesture));
    save_result = 0;
    if (gesture.mask) {
        noyu_state next = *active;
        for (unsigned i = 0; i < CONTROL_COUNT; i++)
            if (gesture.mask & (1u << i)) next.values[i] = gesture.values[i];
        if (apply(next.values) != PRESET_OK) return MX_REJECTED;
    }
    if (gesture.operation == 1) {
        if (preset_cached_recall(cache, gesture.slot) != PRESET_OK) {
            save_result = -1;
            return MX_REJECTED;
        }
        cache->remember = PRESET_NONE;
        return MX_NAVIGATED;
    }
    if (gesture.operation == 2) {
        if (preset_submit(cache, gesture.slot, active->values, bank.size, false) == PRESET_OK)
            return MX_SUBMITTED;
        save_result = -1;
        return MX_REJECTED;
    }
    return gesture.mask ? MX_CHANGED : MX_REJECTED;
}
static void saved_panel(const preset_job *job) { save_result = job->result == PRESET_OK ? 1 : -1; }
static void program_panel(unsigned slot, bool ok) { (void)slot; save_result = ok ? 0 : -1; }
static const mx_panel noyu_panel = {
    sizeof(mx_panel), create_panel, key_panel, sync_panel, take_panel,
    read_panel, apply_panel, saved_panel, program_panel
};
