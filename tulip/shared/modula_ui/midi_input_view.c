/* SPDX-License-Identifier: MIT */
#include "midi_input_view.h"
#include <stdio.h>

enum { PANEL = 0x402b25, BORDER = 0x796047, CREAM = 0xf5d9b1, AMBER = 0xffb65c };

static struct {
    lv_obj_t *header, *popup, *active, *devices, *refresh_button, *refresh_label;
    lv_obj_t *channel;
    bool (*request_refresh)(void);
    void (*select_channel)(uint8_t);
    uint8_t acknowledged_channel;
    uint32_t revision;
    modula_midi_input_state state;
    int port;
    bool ready, refreshing;
    char list[MODULA_MIDI_INPUT_LIMIT * (MODULA_MIDI_NAME_BYTES + 14) + 64];
} midi_view;

static unsigned channel_option(uint8_t channel) {
    return channel == MODULA_MIDI_OMNI ? MODULA_MIDI_LAST_CHANNEL : channel - 1;
}

static void request_channel(lv_event_t *event) {
    lv_obj_t *dropdown = lv_event_get_target(event);
    unsigned option = lv_dropdown_get_selected(dropdown);
    midi_view.select_channel(option == MODULA_MIDI_LAST_CHANNEL ? MODULA_MIDI_OMNI : option + 1);
    lv_dropdown_set_selected(dropdown, channel_option(midi_view.acknowledged_channel));
}

void modula_midi_channel_view_sync(uint8_t channel) {
    if (channel == midi_view.acknowledged_channel || channel > MODULA_MIDI_LAST_CHANNEL) return;
    midi_view.acknowledged_channel = channel;
    lv_dropdown_set_selected(midi_view.channel, channel_option(channel));
}

static void toggle_devices(lv_event_t *event) {
    (void)event;
    bool open = lv_obj_has_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN);
    if (open) {
        lv_obj_move_foreground(midi_view.popup);
        lv_obj_remove_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(midi_view.popup, LV_OBJ_FLAG_HIDDEN);
    }
}

static void refresh_devices(lv_event_t *event) {
    (void)event;
    if (midi_view.refreshing || !midi_view.request_refresh()) return;
    midi_view.refreshing = true;
    lv_obj_add_state(midi_view.refresh_button, LV_STATE_DISABLED);
    lv_label_set_text_static(midi_view.refresh_label, "Refreshing");
}

static lv_obj_t *midi_label(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = lv_label_create(parent);
    if (!label) return NULL;
    lv_obj_remove_style_all(label);
    lv_label_set_text_static(label, text);
    return label;
}

bool modula_midi_input_view_create(lv_obj_t *screen, lv_obj_t *button, lv_obj_t *channel,
                                   bool (*refresh)(void), void (*select_channel)(uint8_t)) {
    midi_view.revision = 0;
    midi_view.state = MODULA_MIDI_UNASSIGNED;
    midi_view.port = -1;
    midi_view.ready = midi_view.refreshing = false;
    midi_view.request_refresh = refresh;
    midi_view.select_channel = select_channel;
    midi_view.channel = channel;
    midi_view.acknowledged_channel = MODULA_MIDI_DEFAULT_CHANNEL;
    lv_dropdown_set_options_static(channel, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\nOmni");
    lv_obj_add_event_cb(channel, request_channel, LV_EVENT_VALUE_CHANGED, NULL);
    midi_view.header = lv_obj_get_child(button, 0);
    /* LVGL's dot mode writes into the label's text buffer. */
    lv_label_set_text(midi_view.header, "Unassigned");
    lv_obj_set_width(midi_view.header, 113);
    lv_obj_set_height(midi_view.header, 22);
    lv_label_set_long_mode(midi_view.header, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(midi_view.header, LV_TEXT_ALIGN_CENTER, 0);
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
    midi_view.refresh_button = lv_button_create(popup);
    lv_obj_t *scroll = lv_obj_create(popup);
    if (!midi_view.active || !midi_view.refresh_button || !scroll) return false;
    lv_obj_set_pos(midi_view.active, 12, 9);
    lv_obj_set_width(midi_view.active, 402);
    lv_obj_set_style_text_color(midi_view.active, lv_color_hex(AMBER), 0);
    lv_obj_remove_style_all(midi_view.refresh_button);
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
    midi_view.devices = midi_label(scroll, "Loading MIDI inputs...");
    if (!midi_view.devices) return false;
    lv_obj_set_width(midi_view.devices, 508);
    lv_obj_set_style_text_color(midi_view.devices, lv_color_hex(CREAM), 0);
    lv_obj_add_event_cb(button, toggle_devices, LV_EVENT_CLICKED, NULL);
    return true;
}

static void show_devices(const modula_midi_inputs *inputs) {
    unsigned shown = inputs->total < MODULA_MIDI_INPUT_LIMIT ? inputs->total : MODULA_MIDI_INPUT_LIMIT;
    if (!shown) {
        lv_label_set_text_static(midi_view.devices, "No MIDI input devices found");
        return;
    }
    size_t offset = 0;
    for (unsigned i = 0; i < shown; ++i) {
        const char *name = inputs->names[i][0] ? inputs->names[i] : "Unavailable";
        offset += snprintf(midi_view.list + offset, sizeof(midi_view.list) - offset,
                           "%s%u  %s", i ? "\n" : "", i, name);
    }
    if (shown < inputs->total)
        snprintf(midi_view.list + offset, sizeof(midi_view.list) - offset, "\nShowing %u of %u inputs", shown, inputs->total);
    lv_label_set_text_static(midi_view.devices, midi_view.list);
    lv_obj_scroll_to_y(lv_obj_get_parent(midi_view.devices), 0, LV_ANIM_OFF);
}

void modula_midi_input_view_sync(const modula_midi_inputs *inputs, modula_midi_input_state state,
                                 int port, bool discovery_ready) {
    bool updated = midi_view.revision != inputs->revision;
    if (state != midi_view.state || port != midi_view.port || (updated && state == MODULA_MIDI_ACTIVE)) {
        switch (state) {
        case MODULA_MIDI_ACTIVE:
            if (inputs->active_name[0]) {
                lv_label_set_text(midi_view.header, inputs->active_name);
                lv_label_set_text_fmt(midi_view.active, "Active input %d: %s", port, inputs->active_name);
            } else {
                lv_label_set_text_fmt(midi_view.header, "Input %d", port);
                lv_label_set_text_fmt(midi_view.active, "Active input %d", port);
            }
            break;
        case MODULA_MIDI_UNAVAILABLE:
            lv_label_set_text(midi_view.header, "Unavailable");
            lv_label_set_text_fmt(midi_view.active, "MIDI input %d unavailable", port);
            break;
        case MODULA_MIDI_UNASSIGNED:
            lv_label_set_text(midi_view.header, "Unassigned");
            lv_label_set_text_static(midi_view.active, "MIDI input unassigned");
            break;
        }
    }
    if (updated || midi_view.ready != discovery_ready) {
        if (!discovery_ready) lv_label_set_text_static(midi_view.devices, "MIDI discovery unavailable");
        else if (inputs->revision) show_devices(inputs);
        else lv_label_set_text_static(midi_view.devices, "Loading MIDI inputs...");
        midi_view.refreshing = false;
        lv_label_set_text_static(midi_view.refresh_label, "Refresh");
        lv_obj_set_state(midi_view.refresh_button, LV_STATE_DISABLED, !discovery_ready);
    }
    midi_view.revision = inputs->revision;
    midi_view.ready = discovery_ready;
    midi_view.state = state;
    midi_view.port = port;
}
