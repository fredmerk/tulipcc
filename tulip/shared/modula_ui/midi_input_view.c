/* SPDX-License-Identifier: MIT */
#include "midi_input_view.h"
#include "header.h"
#include <string.h>

enum { INPUT_ROW_HEIGHT = 31, NO_CLOSE = -2 }; // -1 selects Unassigned.

static struct {
    lv_obj_t *header, *popup, *active, *feedback, *scroll, *notice, *refresh_button, *refresh_label;
    lv_obj_t *rows[MODULA_MIDI_INPUT_LIMIT + 1];
    bool selectable[MODULA_MIDI_INPUT_LIMIT + 1];
    lv_obj_t *channel;
    bool (*request_refresh)(void);
    bool (*select_input)(uint32_t, int);
    void (*select_channel)(unsigned);
    uint8_t acknowledged_channel;
    uint32_t revision;
    modula_midi_change_status change;
    bool refreshing, pending;
    int close_port;
} midi_view;

static unsigned channel_option(uint8_t channel) {
    return channel == MODULA_MIDI_OMNI ? MODULA_MIDI_LAST_CHANNEL : channel - 1;
}

static void request_channel(lv_event_t *event) {
    lv_obj_t *dropdown = lv_event_get_target(event);
    unsigned option = lv_dropdown_get_selected(dropdown);
    if (option <= MODULA_MIDI_LAST_CHANNEL)
        midi_view.select_channel(option == MODULA_MIDI_LAST_CHANNEL ? MODULA_MIDI_OMNI : option + 1);
    lv_dropdown_set_selected(dropdown, channel_option(midi_view.acknowledged_channel));
}

void modula_midi_channel_view_sync(uint8_t channel) {
    if (channel == midi_view.acknowledged_channel || channel > MODULA_MIDI_LAST_CHANNEL) return;
    midi_view.acknowledged_channel = channel;
    lv_dropdown_set_selected(midi_view.channel, channel_option(channel));
}

static void close_devices(void) {
    midi_view.close_port = NO_CLOSE;
    header_popup(lv_obj_get_parent(midi_view.header), NULL);
    lv_obj_add_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN);
}

static void toggle_devices(lv_event_t *event) {
    if (lv_obj_has_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN)) {
        header_popup(lv_event_get_target(event), midi_view.popup);
        lv_obj_remove_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN);
    } else {
        close_devices();
    }
}

static bool row_is_active(int port) {
    if (port != midi_view.change.active_port) return false;
    if (port < 0) return midi_view.change.active_state == MODULA_MIDI_UNASSIGNED;
    return midi_view.change.active_state == MODULA_MIDI_ACTIVE &&
           midi_view.revision && midi_view.change.active_revision == midi_view.revision;
}

static void update_actions(void) {
    bool busy = !midi_view.change.ready || midi_view.pending || midi_view.refreshing;
    bool blocked = midi_view.change.result == MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED;
    lv_obj_set_state(midi_view.refresh_button, LV_STATE_DISABLED, busy);
    for (unsigned i = 0; i <= MODULA_MIDI_INPUT_LIMIT && midi_view.rows[i]; ++i) {
        lv_obj_set_state(midi_view.rows[i], LV_STATE_DISABLED, busy || blocked || !midi_view.selectable[i]);
        lv_obj_set_state(midi_view.rows[i], LV_STATE_CHECKED, row_is_active((int)i - 1));
    }
}

static void refresh_devices(lv_event_t *event) {
    (void)event;
    if (midi_view.refreshing || midi_view.pending || !midi_view.request_refresh()) return;
    midi_view.refreshing = true;
    lv_label_set_text_static(midi_view.refresh_label, "Refreshing");
    update_actions();
}

static lv_obj_t *midi_label(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = lv_label_create(parent);
    if (!label) return NULL;
    lv_obj_remove_style_all(label);
    // Dot mode can rewrite row and active-name buffers during layout.
    lv_label_set_text(label, text);
    return label;
}

static void show_change(modula_midi_change_result result, int port, bool oversized_catalog) {
    switch (result) {
        case MODULA_MIDI_CHANGE_PENDING:
            if (port < 0) lv_label_set_text_static(midi_view.feedback, "Unassigning MIDI input...");
            else lv_label_set_text_fmt(midi_view.feedback, "Switching to MIDI input %d...", port);
            break;
        case MODULA_MIDI_CHANGE_STALE:
            lv_label_set_text_static(midi_view.feedback, "Input changed or lacks a unique ID. Refresh if devices changed.");
            break;
        case MODULA_MIDI_CHANGE_DRIVER_FAILED:
            lv_label_set_text_static(midi_view.feedback, "Could not switch MIDI input. Check that the device is available.");
            break;
        case MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED:
            lv_label_set_text_static(midi_view.feedback, "Selection disabled while port release is unconfirmed.");
            break;
        case MODULA_MIDI_CHANGE_CANCELLED:
            lv_label_set_text_static(midi_view.feedback, "MIDI input change cancelled.");
            break;
        case MODULA_MIDI_CHANGE_DISCONNECTED:
            lv_label_set_text_static(midi_view.feedback, "MIDI input disconnected. Refresh after reconnecting.");
            break;
        default:
            lv_label_set_text_static(midi_view.feedback, oversized_catalog ?
                                     "Catalog exceeds 32 MIDI inputs. Unassignment is available." : "");
            break;
    }
}

static void request_input(lv_event_t *event) {
    unsigned row = (uintptr_t)lv_event_get_user_data(event);
    if (midi_view.pending || lv_obj_has_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN) ||
        lv_obj_has_state(lv_event_get_target(event), LV_STATE_DISABLED)) return;
    int port = (int)row - 1;
    if (row_is_active(port) && (port >= 0 || !midi_view.change.preferred[0])) {
        close_devices();
        return;
    }
    if (!midi_view.select_input(midi_view.revision, port)) {
        lv_label_set_text_static(midi_view.feedback, "MIDI selection is busy or unavailable. Try again.");
        return;
    }
    midi_view.pending = true;
    midi_view.close_port = port;
    update_actions();
}

static lv_obj_t *input_row(unsigned index) {
    if (midi_view.rows[index]) return midi_view.rows[index];
    lv_obj_t *row = lv_button_create(midi_view.scroll);
    if (!row) return NULL;
    lv_obj_t *label = midi_label(row, "");
    if (!label) {
        lv_obj_delete(row);
        return NULL;
    }
    midi_view.rows[index] = row;
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row, 0, index * INPUT_ROW_HEIGHT);
    lv_obj_set_size(row, 512, INPUT_ROW_HEIGHT - 2);
    lv_obj_set_style_radius(row, 4, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(BORDER), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_60, LV_STATE_CHECKED);
    lv_obj_set_style_text_color(row, lv_color_hex(CREAM), 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_set_width(label, 496);
    lv_obj_set_height(label, 22);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_add_event_cb(row, request_input, LV_EVENT_CLICKED, (void *)(uintptr_t)index);
    return row;
}

static void show_devices(const modula_midi_inputs *inputs, bool ready) {
    unsigned shown = ready ? LV_MIN(inputs->total, MODULA_MIDI_INPUT_LIMIT) : 0;
    for (unsigned i = 1; i <= shown; ++i) {
        lv_obj_t *row = input_row(i);
        if (!row) {
            shown = i - 1;
            break;
        }
        const char *name = inputs->names[i - 1];
        lv_label_set_text_fmt(lv_obj_get_child(row, 0), "%u  %s", i - 1, name[0] ? name : "Unavailable");
        midi_view.selectable[i] = name[0] && inputs->total <= MODULA_MIDI_INPUT_LIMIT &&
                                  !(inputs->blocked & (UINT32_C(1) << (i - 1)));
        lv_obj_set_style_text_color(row, lv_color_hex(midi_view.selectable[i] ? CREAM : BORDER), 0);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
    for (unsigned i = shown + 1; i <= MODULA_MIDI_INPUT_LIMIT && midi_view.rows[i]; ++i)
        lv_obj_add_flag(midi_view.rows[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_y(midi_view.notice, (shown + 1) * INPUT_ROW_HEIGHT + 3);
    if (!ready) lv_label_set_text_static(midi_view.notice, "MIDI discovery unavailable");
    else if (!inputs->revision) lv_label_set_text_static(midi_view.notice, "Loading MIDI inputs...");
    else if (!inputs->total) lv_label_set_text_static(midi_view.notice, "No MIDI input devices found");
    else if (inputs->total > MODULA_MIDI_INPUT_LIMIT)
        lv_label_set_text_fmt(midi_view.notice, "Showing %u of %u inputs", shown, inputs->total);
    else if (shown < inputs->total) lv_label_set_text_static(midi_view.notice, "Some MIDI inputs could not be displayed");
    else lv_label_set_text_static(midi_view.notice, "");
    if (midi_view.refreshing || ready != midi_view.change.ready)
        lv_obj_scroll_to_y(midi_view.scroll, 0, LV_ANIM_OFF);
}

bool modula_midi_input_view_create(lv_obj_t *screen, lv_obj_t *button, lv_obj_t *channel,
                                   bool (*refresh)(void), bool (*select_input)(uint32_t, int),
                                   void (*select_channel)(unsigned)) {
    memset(&midi_view, 0, sizeof(midi_view));
    midi_view.close_port = NO_CLOSE;
    midi_view.change.active_port = -1;
    midi_view.request_refresh = refresh;
    midi_view.select_input = select_input;
    midi_view.select_channel = select_channel;
    midi_view.channel = channel;
    midi_view.acknowledged_channel = MODULA_MIDI_DEFAULT_CHANNEL;
    lv_dropdown_set_options_static(channel, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\nOmni");
    lv_obj_add_event_cb(channel, request_channel, LV_EVENT_VALUE_CHANGED, NULL);
    midi_view.header = lv_obj_get_child(button, 0);
    /* LVGL's dot mode writes into the label's text buffer. */
    lv_label_set_text(midi_view.header, "Unassigned");
    lv_obj_set_width(midi_view.header, 132);
    lv_obj_set_height(midi_view.header, 22);
    lv_label_set_long_mode(midi_view.header, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(midi_view.header, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(midi_view.header, lv_color_hex(BORDER), LV_STATE_DISABLED);
    lv_obj_set_style_border_color(button, lv_color_hex(AMBER), LV_STATE_PRESSED);

    lv_obj_t *popup = midi_view.popup = lv_obj_create(screen);
    if (!popup) return false;
    lv_obj_remove_style_all(popup);
    lv_obj_set_pos(popup, 456, 56);
    lv_obj_set_size(popup, 552, 240);
    lv_obj_set_style_bg_color(popup, lv_color_hex(PANEL), 0);
    lv_obj_set_style_bg_opa(popup, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(popup, lv_color_hex(BORDER), 0);
    lv_obj_set_style_border_width(popup, 1, 0);
    lv_obj_set_style_radius(popup, 6, 0);
    lv_obj_remove_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(popup, LV_OBJ_FLAG_HIDDEN);

    midi_view.active = midi_label(popup, "MIDI input unassigned");
    midi_view.feedback = midi_label(popup, "");
    midi_view.refresh_button = lv_button_create(popup);
    lv_obj_t *scroll = midi_view.scroll = lv_obj_create(popup);
    if (!midi_view.active || !midi_view.feedback || !midi_view.refresh_button || !scroll) return false;
    lv_obj_set_pos(midi_view.active, 12, 9);
    lv_obj_set_width(midi_view.active, 402);
    lv_obj_set_height(midi_view.active, 22);
    lv_label_set_long_mode(midi_view.active, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(midi_view.active, lv_color_hex(AMBER), 0);
    lv_obj_set_style_text_color(midi_view.active, lv_color_hex(BORDER), LV_STATE_DISABLED);
    lv_obj_set_pos(midi_view.feedback, 12, 46);
    lv_obj_set_width(midi_view.feedback, 524);
    lv_obj_set_style_text_color(midi_view.feedback, lv_color_hex(AMBER), 0);
    lv_obj_remove_style_all(midi_view.refresh_button);
    lv_obj_remove_flag(midi_view.refresh_button, LV_OBJ_FLAG_SCROLL_ON_FOCUS);
    lv_obj_set_pos(midi_view.refresh_button, 430, 9);
    lv_obj_set_size(midi_view.refresh_button, 106, 32);
    lv_obj_set_style_bg_color(midi_view.refresh_button, lv_color_hex(BORDER), 0);
    lv_obj_set_style_bg_opa(midi_view.refresh_button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(midi_view.refresh_button, 6, 0);
    midi_view.refresh_label = midi_label(midi_view.refresh_button, "Refresh");
    if (!midi_view.refresh_label) return false;
    lv_obj_center(midi_view.refresh_label);
    lv_obj_add_state(midi_view.refresh_button, LV_STATE_DISABLED);
    lv_obj_add_event_cb(midi_view.refresh_button, refresh_devices, LV_EVENT_CLICKED, NULL);

    lv_obj_remove_style_all(scroll);
    lv_obj_set_pos(scroll, 12, 74);
    lv_obj_set_size(scroll, 524, 155);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(scroll, lv_color_hex(BORDER), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(scroll, 4, LV_PART_SCROLLBAR);
    lv_obj_t *unassigned = input_row(0);
    midi_view.notice = midi_label(scroll, "MIDI discovery unavailable");
    if (!unassigned || !midi_view.notice) return false;
    midi_view.selectable[0] = true;
    lv_label_set_text(lv_obj_get_child(unassigned, 0), "Unassigned");
    lv_obj_set_pos(midi_view.notice, 8, INPUT_ROW_HEIGHT + 3);
    lv_obj_set_width(midi_view.notice, 500);
    lv_obj_set_style_text_color(midi_view.notice, lv_color_hex(CREAM), 0);
    update_actions();
    lv_obj_add_event_cb(button, toggle_devices, LV_EVENT_CLICKED, NULL);
    return true;
}

void modula_midi_input_view_sync(const modula_midi_inputs *inputs,
                                 const modula_midi_change_status *status) {
    bool updated = midi_view.revision != inputs->revision;
    bool preference_changed = strcmp(status->preferred, midi_view.change.preferred) ||
                              status->preferred_available != midi_view.change.preferred_available;
    bool active_changed = status->settings_failed != midi_view.change.settings_failed ||
                          preference_changed || status->active_state != midi_view.change.active_state ||
                          status->active_port != midi_view.change.active_port;
    bool pending = status->result == MODULA_MIDI_CHANGE_PENDING;
    bool feedback_changed = status->settings_failed != midi_view.change.settings_failed ||
                            pending != midi_view.pending || status->result != midi_view.change.result ||
                            status->requested_port != midi_view.change.requested_port;
    int port = status->active_port;
    if (!pending && midi_view.close_port != NO_CLOSE) {
        if (status->result == MODULA_MIDI_CHANGE_APPLIED && !status->settings_failed &&
            status->requested_port == port && midi_view.close_port == port &&
            status->active_state == (port < 0 ? MODULA_MIDI_UNASSIGNED : MODULA_MIDI_ACTIVE))
            close_devices();
        midi_view.close_port = NO_CLOSE;
    }
    if (active_changed || (updated && status->active_state == MODULA_MIDI_ACTIVE)) {
        switch (status->active_state) {
        case MODULA_MIDI_ACTIVE:
            if (inputs->active_name[0]) {
                lv_label_set_text(midi_view.header, inputs->active_name);
                if (status->active_revision && status->active_revision == inputs->revision)
                    lv_label_set_text_fmt(midi_view.active, "Active input %d: %s", port, inputs->active_name);
                else
                    lv_label_set_text_fmt(midi_view.active, "Active input: %s", inputs->active_name);
            } else {
                lv_label_set_text_fmt(midi_view.header, "Input %d", port);
                lv_label_set_text_fmt(midi_view.active, "Active input %d", port);
            }
            break;
        case MODULA_MIDI_UNAVAILABLE:
            if (port < 0 && status->preferred[0]) {
                lv_label_set_text(midi_view.header, status->preferred);
                lv_label_set_text_fmt(midi_view.active, "Unavailable: %s", status->preferred);
                break;
            }
            lv_label_set_text(midi_view.header, "Unavailable");
            lv_label_set_text_fmt(midi_view.active, "MIDI input %d unavailable", port);
            break;
        case MODULA_MIDI_UNASSIGNED:
            if (status->preferred[0]) {
                lv_label_set_text(midi_view.header, status->preferred_available ? "Unassigned" : "Unavailable");
                lv_label_set_text_fmt(midi_view.active, status->preferred_available ?
                    "Unassigned. Preferred: %s" : "Unavailable: %s", status->preferred);
            } else {
                lv_label_set_text(midi_view.header, "Unassigned");
                lv_label_set_text(midi_view.active, "MIDI input unassigned");
            }
            break;
        }
    }
    if (active_changed || updated) {
        bool waiting = status->active_state == MODULA_MIDI_UNAVAILABLE && port < 0 && status->preferred[0];
        lv_obj_set_state(midi_view.header, LV_STATE_DISABLED, waiting && !status->settings_failed);
        lv_obj_set_state(midi_view.active, LV_STATE_DISABLED, waiting ||
                         (status->active_state == MODULA_MIDI_UNASSIGNED &&
                          status->preferred[0] && !status->preferred_available));
        if (status->settings_failed) lv_label_set_text(midi_view.header, "MIDI unsaved");
    }
    bool catalog_changed = updated || midi_view.change.ready != status->ready;
    if (catalog_changed) {
        show_devices(inputs, status->ready);
        midi_view.refreshing = false;
        lv_label_set_text_static(midi_view.refresh_label, "Refresh");
    }
    if (feedback_changed || catalog_changed) {
        if (status->settings_failed && !pending)
            lv_label_set_text_static(midi_view.feedback, "MIDI settings unavailable on disk. Changes may be lost.");
        else show_change(status->result, status->requested_port,
                         status->ready && inputs->total > MODULA_MIDI_INPUT_LIMIT);
    }
    midi_view.revision = inputs->revision;
    midi_view.change = *status;
    midi_view.pending = pending;
    if (catalog_changed || active_changed || feedback_changed) update_actions();
}
