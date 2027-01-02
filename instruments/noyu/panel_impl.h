/* SPDX-License-Identifier: MIT */
#include "widgets.h"
#include "indev/lv_indev_private.h"
#include "../resources/fonts/segment_font.h"
#include "../resources/fonts/modula_segment7_18.h"
#include "../resources/fonts/modula_segment14_15.h"

enum {
    PAD_X = 254, PAD_Y = 82, PAD_W = 516, PAD_H = 436, PAD_MARGIN = 12,
    KEY_W = 222, KEY_H = 100, FILL_INSET = 3, DRAG_THRESHOLD = 9, RETURN_STEPS = 10,
    COARSE_STEP = 4, FINE_STEP = 10, TOUCH_HYSTERESIS = 2,
    INK = 0xeedfcf, MIST = 0xb9c0d8, PEACH = 0xf6b57d, BLUE = 0x90c8eb,
    PANEL_BG = 0x222246, CARD = 0x353570, EDGE = 0x656179, GRID_COLOR = 0x484862
};
typedef struct {
    uint32_t sequence;
    uint8_t mask, values[CONTROL_COUNT], operation, slot;
    char name[PRESET_NAME+1];
    bool overwrite;
} noyu_gesture;
static noyu_gesture pending;
static uint32_t sent_sequence;
static uint8_t sent_mask;
static uint8_t preview[CONTROL_COUNT], displayed[CONTROL_COUNT], axes[2];
static lv_obj_t *keys[CONTROL_COUNT], *fills[CONTROL_COUNT], *meters[CONTROL_COUNT];
static lv_obj_t *badges[CONTROL_COUNT], *axis_labels[2], *crosshair[2], *cursor_dot;
static lv_obj_t *modes[2], *status_label, *assignment;
static const char *shown_status;
static bool return_mode, pad_down;
static uint8_t return_start[2], return_from[2], return_step;
enum { DRAG_NONE, DRAG_HORIZONTAL, DRAG_VERTICAL };
static struct {
    lv_point_t start;
    uint32_t time, last_tap;
    unsigned id, previous_tap;
    int value, drag;
    bool down, held, tapped;
} touch;
static preset_result last_result;
static uint32_t acknowledged;
static unsigned cursor = PRESET_NONE;
static bool empty_selection, save_ack;
static preset_session *preset_cache;

#include "preset_ui.h"

typedef struct {
    noyu_state sound;
    uint32_t edit_ack;
    unsigned cursor;
    bool saving, edited, empty, saved;
    preset_result result;
    noyu_entry users[PRESET_COUNT-PRESET_USER];
} noyu_readout;
_Static_assert(sizeof(noyu_gesture) <= sizeof(mx_gesture), "gesture capacity");
_Static_assert(sizeof(noyu_readout) <= sizeof(mx_readout), "readout capacity");

static int bound(int value, int maximum) {
    if (value < 0) return 0;
    return value > maximum ? maximum : value;
}

static void set_preview(unsigned id, unsigned value) {
    if (preview[id] == value) return;
    preview[id] = value;
    pending.values[id] = value;
    pending.mask |= 1u << id;
}

static unsigned drag_value(unsigned id, int dx, int dy) {
    int step = touch.drag == DRAG_HORIZONTAL ? COARSE_STEP : FINE_STEP;
    int distance = touch.drag == DRAG_HORIZONTAL ? dx : -dy;
    int target = touch.value * step + distance, current = preview[id];
    /* Cross the next step in either direction before changing the value.
     * Small reversals around a boundary leave the current value steady. */
    if (target >= (current+1)*step + TOUCH_HYSTERESIS)
        return bound((target-TOUCH_HYSTERESIS)/step, 100);
    if (target <= (current-1)*step - TOUCH_HYSTERESIS)
        return bound((target+TOUCH_HYSTERESIS+step-1)/step, 100);
    return current;
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int width, int height,
                     unsigned background, unsigned border) {
    lv_obj_t *obj = lv_obj_create(parent);
    header_box_style(obj, background, border);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    return obj;
}

static lv_obj_t *stroke(lv_obj_t *parent, int x, int y, int width, int height, unsigned color) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

static void display_values(void) {
    for (unsigned i = 0; i < CONTROL_COUNT; i++) {
        if (displayed[i] == preview[i]) continue;
        displayed[i] = preview[i];
        lv_obj_set_width(fills[i], (KEY_W-2*FILL_INSET-2) * preview[i] / 100);
        lv_label_set_text_fmt(meters[i], "%u", (unsigned)preview[i]);
    }
    int x = PAD_MARGIN + (PAD_W-2*PAD_MARGIN) * preview[axes[0]] / 100;
    int y = PAD_MARGIN + (PAD_H-2*PAD_MARGIN) * (100-preview[axes[1]]) / 100;
    lv_obj_set_pos(crosshair[0], x, 2);
    lv_obj_set_pos(crosshair[1], 2, y);
    lv_obj_set_pos(cursor_dot, x-8, y-8);
}

static void highlight_value(unsigned id, bool pressed) {
    lv_obj_set_style_text_color(meters[id], lv_color_hex(pressed ? 0xffffff : INK), 0);
}

static void display_axes(void) {
    for (unsigned i = 0; i < CONTROL_COUNT; i++) {
        bool x = i == axes[0], y = i == axes[1];
        unsigned accent = x ? PEACH : y ? BLUE : MIST;
        lv_obj_set_style_bg_color(keys[i], lv_color_hex(x ? 0x543d48 : y ? 0x354b62 : CARD), 0);
        lv_obj_set_style_bg_color(fills[i], lv_color_hex(x ? 0x86545b : y ? 0x456696 : 0x535076), 0);
        lv_label_set_text_static(badges[i], x ? "X" : y ? "Y" : "");
        lv_obj_set_style_text_color(badges[i], lv_color_hex(accent), 0);
    }
    lv_label_set_text_fmt(axis_labels[0], "X  %s", names[axes[0]]);
    lv_label_set_text_fmt(axis_labels[1], "Y  %s", names[axes[1]]);
    display_values();
}

static void close_assignment(void) {
    lv_obj_add_flag(assignment, LV_OBJ_FLAG_HIDDEN);
    lv_obj_delete_async(assignment);
    assignment = NULL;
}

static void assign_axis(lv_event_t *event) {
    unsigned axis = (uintptr_t)lv_event_get_user_data(event);
    if (axis < 2) {
        if (axes[1-axis] == touch.id) axes[1-axis] = axes[axis];
        axes[axis] = touch.id;
        display_axes();
    }
    close_assignment();
}

static void open_assignment(void) {
    return_step = 0;
    assignment = lv_obj_create(panel_root);
    lv_obj_remove_style_all(assignment);
    lv_obj_remove_flag(assignment, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(assignment, 1024, 600);
    lv_obj_add_event_cb(assignment, assign_axis, LV_EVENT_CLICKED, (void *)(uintptr_t)2);
    lv_obj_t *menu = box(assignment, 310, 204, 404, 172, PANEL_BG, EDGE);
    lv_obj_set_style_pad_hor(menu, 0, 0);
    lv_obj_set_style_pad_ver(menu, 0, 0);
    header_label(menu, names[touch.id], 22, 20, &lv_font_montserrat_18, INK);
    preset_button(menu, "Assign X", 22, 65, 170, assign_axis, 0);
    preset_button(menu, "Assign Y", 211, 65, 170, assign_axis, 1);
    preset_button(menu, "Cancel", 140, 120, 120, assign_axis, 2);
}

/* Both product builds use the same pinned LVGL input layout. Read the pointer
 * sample from the event's device so v1's widget table stays byte-compatible. */
static const lv_indev_t *pointer(lv_event_t *event) {
    lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING &&
        code != LV_EVENT_PRESS_LOST && code != LV_EVENT_LONG_PRESSED &&
        code != LV_EVENT_RELEASED) return NULL;
    const lv_indev_t *input = lv_event_get_indev(event);
    return input && lv_indev_get_type(input) == LV_INDEV_TYPE_POINTER ? input : NULL;
}

static void key_event(lv_event_t *event) {
    const lv_indev_t *input = pointer(event);
    if (!input) return;
    lv_event_code_t code = lv_event_get_code(event);
    unsigned id = (uintptr_t)lv_event_get_user_data(event);
    lv_point_t point = input->pointer.act_point;
    if (code == LV_EVENT_PRESSED) {
        return_step = 0;
        touch.start = point;
        touch.time = input->pr_timestamp;
        touch.value = preview[id];
        touch.id = id;
        touch.down = true;
        touch.drag = DRAG_NONE;
        touch.held = false;
        highlight_value(id, true);
        return;
    }
    if (!touch.down || touch.id != id) return;
    if (code == LV_EVENT_PRESS_LOST) {
        touch.down = touch.tapped = false;
        highlight_value(id, false);
        return;
    }
    if (code == LV_EVENT_PRESSING && !touch.held) {
        int dx = point.x - touch.start.x, dy = point.y - touch.start.y;
        int width = dx < 0 ? -dx : dx, height = dy < 0 ? -dy : dy;
        if (touch.drag == DRAG_NONE && (width >= DRAG_THRESHOLD || height >= DRAG_THRESHOLD))
            touch.drag = width >= height ? DRAG_HORIZONTAL : DRAG_VERTICAL;
        if (touch.drag != DRAG_NONE) {
            set_preview(id, drag_value(id, dx, dy));
            display_values();
        }
    } else if (code == LV_EVENT_LONG_PRESSED && touch.drag == DRAG_NONE) {
        touch.held = true;
    } else if (code == LV_EVENT_RELEASED) {
        touch.down = false;
        highlight_value(id, false);
        if (touch.held) {
            touch.tapped = false;
            open_assignment();
        } else if (touch.drag == DRAG_NONE) {
            if (touch.tapped && touch.previous_tap == id && touch.time - touch.last_tap <= 350) {
                set_preview(id, factory_sounds[0][id]);
                display_values();
                touch.tapped = false;
            } else {
                touch.previous_tap = id;
                touch.last_tap = touch.time;
                touch.tapped = true;
            }
        } else {
            touch.tapped = false;
        }
    }
}

static void xy(lv_event_t *event) {
    const lv_indev_t *input = pointer(event);
    if (!input) return;
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED) {
        touch.tapped = false;
        return_step = 0;
        pad_down = true;
        for (unsigned i = 0; i < 2; i++) return_start[i] = preview[axes[i]];
    }
    if (!pad_down) return;
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED) {
        lv_point_t point = input->pointer.act_point;
        int x = bound(point.x - PAD_X - PAD_MARGIN, PAD_W-2*PAD_MARGIN);
        int y = bound(point.y - PAD_Y - PAD_MARGIN, PAD_H-2*PAD_MARGIN);
        set_preview(axes[0], (100*x + (PAD_W-2*PAD_MARGIN)/2) / (PAD_W-2*PAD_MARGIN));
        set_preview(axes[1], 100 - (100*y + (PAD_H-2*PAD_MARGIN)/2) / (PAD_H-2*PAD_MARGIN));
        display_values();
    }
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        pad_down = false;
        if (return_mode) {
            for (unsigned i = 0; i < 2; i++) return_from[i] = preview[axes[i]];
            return_step = 1;
        }
    }
}

static void select_mode(lv_event_t *event) {
    return_mode = (uintptr_t)lv_event_get_user_data(event);
    if (!return_mode) return_step = 0;
    for (unsigned i = 0; i < 2; i++) {
        bool active = i == (unsigned)return_mode;
        lv_obj_set_style_bg_color(modes[i], lv_color_hex(active ? PEACH : CARD), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(modes[i],0), lv_color_hex(active ? PANEL_BG : INK), 0);
    }
}

static void matrix_background(lv_obj_t *pad) {
    for (unsigned i = 1; i < 12; i++) {
        stroke(pad, i*(PAD_W-2)/12, 2, 1, PAD_H-4, GRID_COLOR);
        stroke(pad, 2, i*(PAD_H-2)/12, PAD_W-4, 1, GRID_COLOR);
    }
    /* Fixed geometry for the two veils. LVGL clips this background to the
     * dirty area when the cursor moves, including on the partial R11 buffer. */
    static const int16_t height[2][13] = {
        {280, 250, 236, 244, 271, 294, 291, 256, 208, 169, 148, 150, 165},
        {156, 137, 139, 166, 202, 222, 211, 186, 151, 118, 89, 67, 54}
    };
    static lv_point_precise_t lines[2][5][25];
    for (unsigned veil = 0; veil < 2; veil++) {
        for (unsigned strand = 0; strand < 5; strand++) {
            lv_point_precise_t *points = lines[veil][strand];
            for (unsigned i = 0; i < 13; i++) {
                points[2*i].x = i * (PAD_W-3) / 12;
                points[2*i].y = height[veil][i] + strand*(6 + (i < 6 ? i : 12-i));
            }
            for (unsigned i = 1; i < 24; i+=2) {
                int left = points[i-1].y, right = points[i+1].y;
                int before = points[i>1 ? i-3 : 0].y;
                int after = points[i<23 ? i+3 : 24].y;
                points[i].x = (points[i-1].x + points[i+1].x) / 2;
                points[i].y = (9*(left+right) - before - after) / 16;
            }
            lv_obj_t *line = lv_line_create(pad);
            lv_obj_remove_style_all(line);
            lv_obj_remove_flag(line, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_line_set_points(line, points, 25);
            unsigned color = veil ? (strand == 2 ? 0x58708a : 0x3d536f) :
                                    (strand == 2 ? 0x886357 : 0x654b57);
            lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
            lv_obj_set_style_line_width(line, strand == 2 ? 2 : 1, 0);
        }
    }
}

static bool create_panel(const mx_widgets *api, lv_obj_t *root,
                         void (*panic)(void), void (*gate)(bool)) {
    (void)panic;
    (void)gate;
    if (!api || api->bytes != sizeof(*api)) return false;
    widgets = api;
    modula_segment_font_bind(&modula_segment7_18, &lv_font_montserrat_18);
    modula_segment_font_bind(&modula_segment14_15, &lv_font_montserrat_18);
    panel_root = root;
    pending = (noyu_gesture){0};
    sent_sequence = 0;
    sent_mask = 0;
    memset(&touch, 0, sizeof(touch));
    memset(&presets, 0, sizeof(presets));
    memset(displayed, 255, sizeof(displayed));
    memcpy(preview, factory_sounds[0], sizeof(preview));
    axes[0] = GRAIN;
    axes[1] = YANCHA;
    pad_down = return_mode = false;
    return_step = 0;
    assignment = NULL;
    shown_status = NULL;
    lv_obj_remove_style_all(root);
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    stroke(root, 0, 64, 1024, 484, PANEL_BG);
    for (unsigned i = 0; i < CONTROL_COUNT; i++) {
        int x = i < 4 ? 16 : 786, y = PAD_Y + 112*(i%4);
        lv_obj_t *key = keys[i] = box(root, x, y, KEY_W, KEY_H, CARD, EDGE);
        lv_obj_add_flag(key, LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(key, key_event, LV_EVENT_ALL, (void *)(uintptr_t)i);
        /* The fill and labels carry the readout. The parent receives the gesture
         * across the whole key, including its unfilled area. */
        fills[i] = stroke(key, FILL_INSET, FILL_INSET, 1, KEY_H-2*FILL_INSET-2, CARD);
        lv_obj_t *name = header_label(key, names[i], 15, 38, &lv_font_montserrat_18, INK);
        lv_obj_set_style_text_letter_space(name, 2, 0);
        meters[i] = header_label(key, "", 159, 39, &modula_segment7_18, INK);
        lv_obj_set_width(meters[i], 46);
        lv_obj_set_style_text_align(meters[i], LV_TEXT_ALIGN_RIGHT, 0);
        badges[i] = header_label(key, "", 133, 41, &lv_font_montserrat_12, MIST);
    }
    lv_obj_t *pad = box(root, PAD_X, PAD_Y, PAD_W, PAD_H, 0x303044, EDGE);
    lv_obj_add_flag(pad, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(pad, xy, LV_EVENT_ALL, NULL);
    matrix_background(pad);
    crosshair[0] = stroke(pad, 0, 2, 1, PAD_H-4, 0xb3a8a8);
    crosshair[1] = stroke(pad, 2, 0, PAD_W-4, 1, 0xb3a8a8);
    cursor_dot = box(pad, 0, 0, 17, 17, INK, PEACH);
    lv_obj_remove_flag(cursor_dot, LV_OBJ_FLAG_CLICKABLE);
    axis_labels[0] = header_label(pad, "", PAD_W-166, PAD_H-38, &lv_font_montserrat_18, PEACH);
    axis_labels[1] = header_label(pad, "", 18, 15, &lv_font_montserrat_18, BLUE);
    lv_obj_set_width(axis_labels[0], 146);
    lv_obj_set_style_text_align(axis_labels[0], LV_TEXT_ALIGN_RIGHT, 0);
    display_axes();

    preset_button(root,LV_SYMBOL_MINUS,122,12,40,preset_entry_action,0);
    presets.selector = preset_button(root,"001  Dream",166,12,236,preset_entry_action,2);
    lv_obj_set_style_bg_color(presets.selector, lv_color_hex(AMBER), 0);
    lv_obj_t *preset_name = lv_obj_get_child(presets.selector,0);
    lv_obj_set_style_text_font(preset_name, &modula_segment14_15, 0);
    lv_obj_set_style_text_color(preset_name, lv_color_hex(BACKGROUND), 0);
    preset_button(root,LV_SYMBOL_PLUS,406,12,40,preset_entry_action,1);
    presets.save = preset_button(root,LV_SYMBOL_SAVE,454,12,46,preset_entry_action,3);
    modes[0] = preset_button(root, "HOLD", 392, 555, 115, select_mode, 0);
    modes[1] = preset_button(root, "RETURN", 516, 555, 115, select_mode, 1);
    lv_obj_send_event(modes[0], LV_EVENT_CLICKED, NULL);
    status_label = header_label(root,"",18,570,&lv_font_montserrat_12,MIST);
    return true;
}

static void sync_panel(const mx_readout *record) {
    /* Keep a local preview for controls still under touch or awaiting an ack.
     * Other values follow the owner, including MIDI and recalled presets. */
    noyu_readout view;
    memcpy(&view,record->data,sizeof(view));
    sync_presets(view.users,view.cursor,view.sound.name,view.saving,view.edited,view.empty);
    if (view.edit_ack == sent_sequence) sent_mask = 0;
    if (!sent_mask) sent_sequence = view.edit_ack;
    unsigned local = pending.mask | sent_mask;
    if (touch.down && touch.drag != DRAG_NONE) local |= 1u << touch.id;
    if (pad_down) local |= (1u << axes[0]) | (1u << axes[1]);
    for (unsigned i = 0; i < CONTROL_COUNT; i++)
        if (!(local & (1u << i))) preview[i] = view.sound.values[i];
    display_values();
    const char *status = view.saving ? "Saving..." :
        view.result == PRESET_EMPTY ? "Empty slot. Dream applied." :
        view.result != PRESET_OK ? "Preset operation failed." :
        view.saved ? "Preset saved." : "Drag anywhere on a key   /   Hold to assign";
    if (shown_status != status) {
        shown_status = status;
        lv_label_set_text_static(status_label, status);
    }
}

static bool take_panel(mx_gesture *record) {
    if (pending.operation) {
        return_step = 0;
        pending.mask = 0;
    } else if (return_step && !pending.mask) {
        for (unsigned i = 0; i < 2; i++) {
            unsigned value = (return_from[i]*(RETURN_STEPS-return_step) +
                return_start[i]*return_step + RETURN_STEPS/2) / RETURN_STEPS;
            set_preview(axes[i], value);
        }
        if (++return_step > RETURN_STEPS) return_step = 0;
        display_values();
    }
    if (!pending.mask && !pending.operation) return false;
    if (pending.mask) {
        pending.sequence = ++sent_sequence;
        sent_mask = pending.mask;
    }
    memcpy(record->data, &pending, sizeof(pending));
    pending = (noyu_gesture){0};
    return true;
}

static void read_panel(mx_readout *record, preset_session *cache, unsigned master) {
    /* The control owner copies cached preset metadata and the acknowledged
     * sound by value. LVGL never receives pointers to playing state. */
    (void)master;
    preset_cache = cache;
    noyu_readout view = {
        .sound = *active, .cursor = cursor != PRESET_NONE ? cursor : bank.selected,
        .edit_ack = acknowledged,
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
        acknowledged = gesture.sequence;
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
