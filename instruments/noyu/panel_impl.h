/* SPDX-License-Identifier: MIT */
#include "widgets.h"

enum { GRID = 7 };
static const char *const choices = "LIGHT\nWARMTH\nGRAIN\nDRIFT\nAIR\nYANCHA\nBLOOM\nFADE";
typedef struct {
    uint8_t mask, values[CONTROL_COUNT], operation, slot;
    char name[PRESET_NAME+1];
    bool overwrite;
} noyu_gesture;
static lv_obj_t *axis[2], *slider[CONTROL_COUNT], *meter[CONTROL_COUNT];
static lv_obj_t *cells[GRID * GRID], *status_label;
static noyu_gesture pending;
static unsigned marker;
static uint8_t preview[CONTROL_COUNT];
static bool updating;
static preset_result last_result;
static unsigned cursor = PRESET_NONE;
static bool empty_selection, save_ack;
static preset_session *preset_cache;

#include "preset_ui.h"

typedef struct {
    noyu_state sound;
    unsigned cursor;
    bool saving, edited, empty, saved;
    preset_result result;
    noyu_entry users[PRESET_COUNT-PRESET_USER];
} noyu_readout;
_Static_assert(sizeof(noyu_gesture) <= sizeof(mx_gesture), "gesture capacity");
_Static_assert(sizeof(noyu_readout) <= sizeof(mx_readout), "readout capacity");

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
static bool create_panel(const mx_widgets *api, lv_obj_t *root,
                         void (*panic)(void), void (*gate)(bool)) {
    (void)panic;
    (void)gate;
    if (!api || api->bytes != sizeof(*api)) return false;
    widgets = api;
    panel_root = root;
    pending = (noyu_gesture){0};
    marker = GRID * GRID;
    memset(&presets,0,sizeof(presets));
    lv_obj_remove_style_all(root);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_hex(0x161720), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    header_label(root, "NO-YU", 16, 15, &lv_font_montserrat_24, 0xc4d5fa);
    header_label(root, "Ambient Synthesizer", 29, 515, &lv_font_montserrat_18, 0xc4d5fa);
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
    preset_button(root,LV_SYMBOL_MINUS,122,12,40,preset_entry_action,0);
    presets.selector = preset_button(root,"001  Dream",166,12,236,preset_entry_action,2);
    preset_button(root,LV_SYMBOL_PLUS,406,12,40,preset_entry_action,1);
    presets.save = preset_button(root,LV_SYMBOL_SAVE,454,12,46,preset_entry_action,3);
    status_label = header_label(root,"",29,566,&lv_font_montserrat_12,0xc4d5fa);
    return true;
}
static void sync_panel(const mx_readout *record) {
    noyu_readout view;
    memcpy(&view,record->data,sizeof(view));
    sync_presets(view.users,view.cursor,view.sound.name,view.saving,view.edited,view.empty);
    for (unsigned i = 0; i < CONTROL_COUNT; i++)
        if (!(pending.mask & (1u << i))) preview[i] = view.sound.values[i];
    display_values();
    lv_label_set_text(status_label, view.saving ? "Saving..." :
        view.result == PRESET_EMPTY ? "Empty slot. Dream applied." :
        view.result != PRESET_OK ? "Preset operation failed." :
        view.saved ? "Preset saved." : "Select a cell to move both axes");
}
static bool take_panel(mx_gesture *record) {
    if (!pending.mask && !pending.operation) return false;
    memcpy(record->data, &pending, sizeof(pending));
    pending = (noyu_gesture){0};
    return true;
}
static void read_panel(mx_readout *record, preset_session *cache, unsigned master) {
    (void)master;
    preset_cache = cache;
    noyu_readout view = {
        .sound = *active, .cursor = cursor != PRESET_NONE ? cursor : bank.selected,
        .saving = cache->target != PRESET_NONE, .empty = empty_selection,
        .saved = save_ack, .result = last_result
    };
    uint8_t bytes[RECORD_SIZE];
    for (unsigned slot = PRESET_USER; slot < PRESET_COUNT; slot++) {
        noyu_entry *entry = &view.users[slot-PRESET_USER];
        entry->status = preset_cached_get(cache,slot,bytes,sizeof(bytes));
        if (entry->status == PRESET_OK) read_name(entry->name,bytes);
    }
    if (preset_cached_get(cache,bank.selected,bytes,sizeof(bytes)) == PRESET_OK)
        view.edited = memcmp(active->values,bytes,CONTROL_COUNT)!=0;
    memcpy(record->data,&view,sizeof(view));
}
static mx_action apply_panel(const mx_gesture *record, preset_session *cache, int *master) {
    (void)master;
    noyu_gesture gesture;
    memcpy(&gesture, record->data, sizeof(gesture));
    save_ack = false;
    last_result = PRESET_OK;
    if (gesture.mask && !gesture.operation) {
        noyu_state next = *active;
        for (unsigned i = 0; i < CONTROL_COUNT; i++)
            if (gesture.mask & (1u << i)) {
                if (gesture.values[i] > 100) return MX_REJECTED;
                next.values[i] = gesture.values[i];
            }
        return apply_values(next.values) == PRESET_OK ? MX_CHANGED : MX_REJECTED;
    }
    if (gesture.operation == NOYU_RECALL || gesture.operation == NOYU_REVERT) {
        bool revert = gesture.operation == NOYU_REVERT;
        unsigned index = revert ? bank.selected : gesture.slot;
        last_result = preset_cached_recall(cache,index);
        if (last_result == PRESET_OK) {
            cursor = index;
            empty_selection = false;
        } else if (!revert && last_result == PRESET_EMPTY &&
                   preset_cached_recall(cache,0) == PRESET_OK) {
            cursor = index;
            empty_selection = true;
        } else return MX_REJECTED;
        cache->remember = PRESET_NONE;
        return MX_NAVIGATED;
    }
    if (gesture.operation == NOYU_SAVE) {
        if (!named(gesture.name)) return MX_REJECTED;
        uint8_t bytes[RECORD_SIZE];
        capture_sound(bytes,gesture.name);
        last_result = preset_submit(cache,gesture.slot,bytes,sizeof(bytes),gesture.overwrite);
        return last_result == PRESET_OK ? MX_SUBMITTED : MX_REJECTED;
    }
    return MX_REJECTED;
}
static void saved_panel(const preset_job *job) {
    last_result = job->result;
    save_ack = job->result == PRESET_OK;
    if (!save_ack || !preset_cache || preset_cache->switched) return;
    read_name(active->name,job->data);
    cursor = job->slot;
    empty_selection = false;
}
static void program_panel(unsigned slot, bool ok) {
    cursor = slot;
    empty_selection = !ok;
    last_result = ok ? PRESET_OK : PRESET_EMPTY;
    save_ack = false;
}
static const mx_panel noyu_panel = {
    sizeof(mx_panel), create_panel, key_panel, sync_panel, take_panel,
    read_panel, apply_panel, saved_panel, program_panel
};
