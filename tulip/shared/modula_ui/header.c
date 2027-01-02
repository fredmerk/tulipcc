/* SPDX-License-Identifier: MIT */
#include "header.h"
#include <string.h>
#ifdef TULIP_WINDOWS_PORT
#include "genhdr/build_identity.h"
#define BUILD_TARGET "Windows x86-64"
#else
#define BUILD_TARGET "TULIP4_R11  /  ESP-IDF " IDF_VER
#endif

#define PRODUCT "MODULA v" MODULA_VERSION
#ifdef MODULA_PRODUCT
const char *header_identity(void) { return PRODUCT "   /   " MODULA_CONFIGURATION "   " MODULA_REVISION; }
#endif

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

lv_obj_t *header_label(lv_obj_t *parent, const char *text, int32_t x, int32_t y,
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

void header_box_style(lv_obj_t *obj, uint32_t background, uint32_t border) {
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(obj, lv_color_hex(background), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_radius(obj, 6, 0);
}

static lv_obj_t *outside, *opener;

static void dismiss(lv_event_t *event) {
    lv_indev_t *input = lv_event_get_indev(event);
    if (input) lv_indev_wait_release(input);
    if (lv_obj_check_type(opener, &lv_dropdown_class)) lv_obj_send_event(opener, LV_EVENT_LEAVE, NULL);
    else lv_obj_send_event(opener, LV_EVENT_CLICKED, NULL);
}

bool header_popup_init(lv_obj_t *screen) {
    outside = lv_obj_create(screen);
    if (!outside) return false;
    opener = NULL;
    lv_obj_remove_style_all(outside);
    lv_obj_set_size(outside, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(outside, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_flag(outside, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(outside, dismiss, LV_EVENT_PRESSED, NULL);
    return true;
}

void header_popup(lv_obj_t *trigger, lv_obj_t *panel) {
    if (panel) {
        opener = trigger;
        lv_obj_move_foreground(outside);
        lv_obj_remove_flag(outside, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(panel);
    } else if (opener == trigger) {
        lv_obj_add_flag(outside, LV_OBJ_FLAG_HIDDEN);
        opener = NULL;
    }
}

#ifdef MODULA_PRODUCT
void header_detach(void) {
    if (opener) {
        if (lv_obj_check_type(opener,&lv_dropdown_class)) lv_dropdown_close(opener);
        else lv_obj_send_event(opener,LV_EVENT_CLICKED,NULL);
    }
    opener=NULL;
    lv_obj_add_flag(outside,LV_OBJ_FLAG_HIDDEN);
}
#endif

static void dropdown_popup(lv_event_t *event) {
    lv_obj_t *obj = lv_event_get_target(event);
    header_popup(obj, lv_event_get_code(event) == LV_EVENT_READY ? lv_dropdown_get_list(obj) : NULL);
}

void header_dropdown_list(lv_obj_t *dropdown) {
    lv_obj_add_event_cb(dropdown, dropdown_popup, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(dropdown, dropdown_popup, LV_EVENT_CANCEL, NULL);
    lv_obj_t *list = lv_dropdown_get_list(dropdown);
    lv_obj_set_style_bg_color(list, lv_color_hex(PANEL), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(BORDER), 0);
    lv_obj_set_style_text_color(list, lv_color_hex(CREAM), 0);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_18, 0);
    lv_obj_set_style_text_line_space(list, 12, 0);
    lv_obj_set_style_bg_color(list, lv_color_hex(AMBER), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_hex(BACKGROUND), LV_PART_SELECTED | LV_STATE_CHECKED);
}

lv_obj_t *header_field(lv_obj_t *screen, const char *text, int32_t x, int32_t width) {
    lv_obj_t *box = lv_button_create(screen);
    if (!box) return NULL;
    header_box_style(box, PANEL, BORDER);
    lv_obj_set_pos(box, x, 14);
    lv_obj_set_size(box, width, 36);
    lv_obj_t *caption = header_label(box, text, 0, 0, &lv_font_montserrat_18, CREAM);
    if (!caption) return NULL;
    lv_obj_center(caption);
    return box;
}

lv_obj_t *header_slider(lv_obj_t *parent, int32_t x, int32_t y, int32_t width) {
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
    return obj;
}

#ifndef MODULA_PRODUCT
static
#endif
bool header_preset_controls(modula_header *bar, lv_obj_t *screen) {
    bar->preset = lv_dropdown_create(screen);
    if (!bar->preset) return false;
    header_box_style(bar->preset, AMBER, BORDER);
    lv_obj_set_pos(bar->preset, 166, 12);
    lv_obj_set_size(bar->preset, 236, 40);
    lv_obj_set_style_pad_ver(bar->preset, 6, 0);
    lv_obj_set_style_text_align(bar->preset, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(bar->preset, lv_color_hex(BACKGROUND), 0);
    lv_obj_set_style_bg_color(bar->preset, lv_color_hex(BORDER), LV_STATE_DISABLED);
    lv_obj_set_style_text_color(bar->preset, lv_color_hex(CREAM), LV_STATE_DISABLED);
    lv_dropdown_set_symbol(bar->preset, NULL);
    lv_dropdown_set_options_static(bar->preset, "001  Init");
    for (unsigned i = 0; i < 2; ++i)
        bar->bold[i] = header_label(bar->preset, "", 0, 0, &lv_font_montserrat_18, BACKGROUND);
    bar->minus = header_field(screen, LV_SYMBOL_MINUS, 122, 40);
    bar->plus = header_field(screen, LV_SYMBOL_PLUS, 406, 40);
    if (!bar->minus || !bar->plus || !bar->bold[0] || !bar->bold[1]) return false;
    // Use the three free pixels beside each button without overlapping the list.
    lv_obj_set_ext_click_area(bar->minus, 3);
    lv_obj_set_ext_click_area(bar->plus, 3);
    lv_dropdown_set_text(bar->preset, "Unavailable");
    header_dropdown_list(bar->preset);
    lv_obj_t *list = lv_dropdown_get_list(bar->preset);
    lv_obj_set_style_max_height(list, 508, 0);
    lv_obj_set_style_min_width(list, 280, 0);
    lv_obj_set_style_text_line_space(list, 19, 0);
    bar->save = header_field(screen, LV_SYMBOL_SAVE, 454, 46);
    if (!bar->save) return false;
    lv_obj_set_style_bg_color(bar->save, lv_color_hex(BORDER), 0);
    lv_obj_set_style_bg_color(bar->save, lv_color_hex(PANEL), LV_STATE_DISABLED);
    lv_obj_set_style_opa(bar->save, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_add_state(bar->save, LV_STATE_DISABLED);
    return true;
}

lv_obj_t *header_keyboard(lv_obj_t *parent, lv_obj_t *field) {
    lv_obj_t *keyboard = lv_keyboard_create(parent);
    lv_keyboard_set_textarea(keyboard, field);
    lv_obj_set_style_text_font(keyboard, &lv_font_montserrat_18, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(PANEL), 0);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(BACKGROUND), LV_PART_ITEMS);
    lv_obj_set_style_text_color(keyboard, lv_color_hex(CREAM), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(BORDER), LV_PART_ITEMS | LV_STATE_PRESSED);
    return keyboard;
}

static struct {
    modula_mark mark;
    lv_obj_t *led, *details, *counts, *ack, *version, *about;
    modula_midi_counters last;
    modula_heap_stats (*read_heap)(void);
    unsigned color;
    uint32_t loss, activity;
    bool red, pulse, unread;
} ui;

#ifdef MODULA_PRODUCT
bool header_bound(void) { return ui.led != NULL; }

void header_unbind(void) {
    header_detach();
    ui.led=NULL;
    ui.details=ui.about=NULL;
}
#endif
bool modula_header_mark(const modula_mark *mark) {
    if (!mark || mark->suffix[2] || mark->accent > 0xffffff) return false;
    for (unsigned i = 0; i < 2; ++i) {
        char c = mark->suffix[i];
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9')) return false;
    }
    ui.mark = *mark;
    lv_area_t area = {10, 11, 113, 52};
    lv_obj_invalidate_area(lv_screen_active(), &area);
    return true;
}

static void draw_mark(lv_event_t *event) {
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area = {10, 11, 113, 52};
    lv_draw_rect_dsc_t back;
    lv_draw_rect_dsc_init(&back);
    back.bg_color = lv_color_hex(0xffdeb8);
    back.radius = 6;
    lv_draw_rect(layer, &back, &area);
    lv_draw_label_dsc_t text;
    lv_draw_label_dsc_init(&text);
    text.font = &lv_font_montserrat_24;
    text.align = LV_TEXT_ALIGN_CENTER;
    text.text = "NO";
    text.color = lv_color_hex(0);
    area = (lv_area_t){12, 18, 56, 49};
    lv_draw_label(layer, &text, &area);
    back.bg_color = lv_color_hex(0x987858);
    area = (lv_area_t){57, 32, 64, 34};
    lv_draw_rect(layer, &back, &area);
    text.text = ui.mark.suffix;
    text.color = lv_color_hex(ui.mark.accent);
    area = (lv_area_t){65, 18, 112, 49};
    lv_draw_label(layer, &text, &area);
}

static void (*panic_handler)(void);

static void cut(lv_event_t *event) {
    (void)event;
    panic_handler();
}

lv_obj_t *header_panic_button(void (*panic)(void)) {
    if (!panic) return NULL;
    lv_obj_t *stop = header_field(lv_layer_top(), "PANIC", PANIC_X, PANIC_WIDTH);
    if (!stop) return NULL;
    panic_handler = panic;
    lv_obj_set_style_text_font(stop, &lv_font_montserrat_18, 0);
    lv_obj_set_y(stop, PANIC_Y);
    lv_obj_set_height(stop, PANIC_HEIGHT);
    lv_obj_set_style_bg_color(stop, lv_color_hex(0xc00000), 0);
    lv_obj_set_style_border_color(stop, lv_color_hex(0xff8060), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(stop, 0), lv_color_white(), 0);
    lv_obj_set_style_bg_color(stop, lv_color_hex(0x800000), LV_STATE_PRESSED);
    lv_obj_remove_flag(stop, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_add_event_cb(stop, cut, LV_EVENT_PRESSED, NULL);
    return stop;
}

static void update_counts(void) {
    modula_midi_counters c = ui.last;
    lv_label_set_text_fmt(ui.counts,
        "RX drops  %u      Errors  %u\nTX drops  %u      Errors  %u\nDisconnects  %u",
        (unsigned)c.rx_dropped, (unsigned)c.rx_errors, (unsigned)c.tx_dropped,
        (unsigned)c.tx_errors, (unsigned)c.disconnects);
    lv_obj_set_state(ui.ack, LV_STATE_DISABLED, !ui.unread);
    lv_label_set_text_static(lv_obj_get_child(ui.ack, 0), ui.unread ? "Acknowledge" : "Reviewed");
}

static void details(lv_event_t *event) {
    if (ui.details) {
        if (lv_event_get_target(event) == ui.ack) {
            ui.unread = false; // Never shorten red or reset transport evidence.
            update_counts();
            return;
        }
        header_popup(ui.led, NULL);
        lv_obj_add_flag(ui.details, LV_OBJ_FLAG_HIDDEN);
        lv_obj_delete_async(ui.details);
        ui.details = NULL;
        return;
    }
    lv_obj_t *panel = ui.details = lv_obj_create(lv_screen_active());
    if (!panel) return;
    header_box_style(panel, BACKGROUND, BORDER);
    header_popup(ui.led, panel);
    lv_obj_set_pos(panel, 458, 62);
    lv_obj_set_size(panel, 550, 220);
    header_label(panel, "MIDI   /   SESSION", 22, 18, &lv_font_montserrat_24, AMBER);
    ui.counts = header_label(panel, "", 22, 70, &lv_font_montserrat_18, CREAM);
    ui.ack = header_field(panel, "", 348, 180);
    lv_obj_set_y(ui.ack, 162);
    lv_obj_t *close = header_field(panel, "Close", 412, 116);
    lv_obj_add_event_cb(close, details, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ui.ack, details, LV_EVENT_CLICKED, NULL);
    update_counts();
}

void modula_header_midi(modula_midi_input_state state, modula_midi_counters c, uint32_t now) {
    if (!ui.led) return;
    modula_midi_counters p = ui.last;
    ui.last = c;
    if (c.rx_dropped != p.rx_dropped || c.tx_dropped != p.tx_dropped ||
        c.rx_errors != p.rx_errors || c.tx_errors != p.tx_errors || c.disconnects != p.disconnects) {
        ui.loss = now;
        ui.red = ui.unread = true;
        if (ui.details) update_counts();
    }
    if (p.received != c.received || p.sent != c.sent) {
        ui.activity = now;
        ui.pulse = true;
    }
    if (now - ui.loss >= 2000) ui.red = false;
    if (now - ui.activity >= 140 || state != MODULA_MIDI_ACTIVE) ui.pulse = false;
    unsigned color = ui.red ? 0xff2020 : state == MODULA_MIDI_UNAVAILABLE ? AMBER :
                     state != MODULA_MIDI_ACTIVE ? BACKGROUND : ui.pulse ? 0x80ff60 : 0x00a040;
    if (ui.color != color) {
        ui.color = color;
        lv_obj_set_style_bg_color(ui.led, lv_color_hex(color), 0);
    }
}

void modula_header_set_heap_reader(modula_heap_stats (*read_heap)(void)) {
    ui.read_heap = read_heap;
}

static unsigned tenths_mib(uint32_t bytes) {
    return (bytes * 10ULL + 524288) / 1048576;
}

static void about(lv_event_t *event) {
    (void)event;
    if (ui.about) {
        header_popup(ui.version, NULL);
        lv_obj_add_flag(ui.about, LV_OBJ_FLAG_HIDDEN);
        lv_obj_delete_async(ui.about);
        ui.about = NULL;
        return;
    }
    modula_heap_stats h = ui.read_heap ? ui.read_heap() : (modula_heap_stats){0};
    modula_midi_counters c = ui.last;
    char ram[48] = "N/A\nN/A", psram[32] = "N/A";
    if (h.internal_total)
        lv_snprintf(ram, sizeof ram, "%u / %u KiB\n%u KiB", (unsigned)(h.internal_free / 1024),
                    (unsigned)(h.internal_total / 1024), (unsigned)(h.internal_min / 1024));
    if (h.psram_total) {
        unsigned avail = tenths_mib(h.psram_free), total = tenths_mib(h.psram_total);
        lv_snprintf(psram, sizeof psram, "%u.%u / %u.%u MiB",
                    avail / 10, avail % 10, total / 10, total % 10);
    }
    lv_obj_t *panel = ui.about = lv_obj_create(lv_screen_active());
    if (!panel) return;
    header_box_style(panel, BACKGROUND, BORDER);
    lv_obj_set_size(panel, 620, 390);
    lv_obj_center(panel);
    header_popup(ui.version, panel);
    header_label(panel, PRODUCT, 22, 20, &lv_font_montserrat_24, AMBER);
    lv_obj_t *keys = header_label(panel, "Target\nBuild\nGit\nDisplay", 22, 80,
                                  &lv_font_montserrat_18, MUTED_CREAM);
    lv_obj_t *values = header_label(panel, BUILD_TARGET "\n" MODULA_CONFIGURATION
                                    "\n" MODULA_REVISION "\n1024 x 600   /   RGB332",
                                    250, 80, &lv_font_montserrat_18, CREAM);
    lv_obj_set_style_text_line_space(keys, 10, 0);
    lv_obj_set_style_text_line_space(values, 10, 0);
    keys = header_label(panel, "Internal RAM free\nMinimum RAM free\nPSRAM free\nAudio overruns\nMIDI drops / errors",
                        22, 216, &lv_font_montserrat_18, MUTED_CREAM);
    values = header_label(panel, "", 250, 216, &lv_font_montserrat_18, CREAM);
    lv_label_set_text_fmt(values, "%s\n%s\nN/A\n%llu / %llu", ram, psram,
                          (unsigned long long)c.rx_dropped + c.tx_dropped,
                          (unsigned long long)c.rx_errors + c.tx_errors);
    lv_obj_set_style_text_line_space(keys, 10, 0);
    lv_obj_set_style_text_line_space(values, 10, 0);
    lv_obj_t *close = header_field(panel, "Close", 482, 116);
    lv_obj_add_event_cb(close, about, LV_EVENT_CLICKED, NULL);
}

#ifdef MODULA_PRODUCT
lv_obj_t *header_mark_button(lv_obj_t *parent) {
    lv_obj_t *hit = lv_obj_create(parent);
    if (!hit) return NULL;
    lv_obj_remove_style_all(hit);
    lv_obj_remove_flag(hit, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(hit, 9, 8);
    lv_obj_set_size(hit, 106, 47);
    return hit;
}
#else
static
#endif
bool header_create_chrome(modula_header *bar, lv_obj_t *screen, const modula_mark *mark) {
    modula_heap_stats (*reader)(void) = ui.read_heap;
    memset(&ui, 0, sizeof(ui));
    ui.read_heap = reader;
    if (!modula_header_mark(mark)) return false;
    ui.version = header_label(screen, PRODUCT, 0, 0, &lv_font_montserrat_18, MUTED_CREAM);
    if (!ui.version) return false;
    lv_obj_align(ui.version, LV_ALIGN_BOTTOM_RIGHT, -16, -8);
    lv_obj_add_flag(ui.version, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(ui.version, 7);
    lv_obj_set_style_text_color(ui.version, lv_color_hex(AMBER), LV_STATE_PRESSED);
    lv_obj_add_event_cb(ui.version, about, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(screen, draw_mark, LV_EVENT_DRAW_MAIN, NULL);
    header_label(screen, "MIDI INPUT", 544, 1, &lv_font_montserrat_12, MUTED_CREAM);
    header_label(screen, "CH", 714, 1, &lv_font_montserrat_12, MUTED_CREAM);
    ui.led = lv_button_create(screen);
    if (!ui.led) return false;
    header_box_style(ui.led, BACKGROUND, BORDER);
    lv_obj_set_style_radius(ui.led, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_pos(ui.led, 662, 24);
    lv_obj_set_size(ui.led, 22, 22);
    lv_obj_set_ext_click_area(ui.led, 9);
    lv_obj_add_event_cb(ui.led, details, LV_EVENT_CLICKED, NULL);

    header_label(screen, "MASTER", 787, 3, &lv_font_montserrat_12, MUTED_CREAM);
    bar->master.slider = header_slider(screen, 775, 35, 62);
    bar->master.value = header_label(screen, "100%", 850, 26, &lv_font_montserrat_18, CREAM);
    bar->restore_volume = header_field(screen, LV_SYMBOL_REFRESH, 901, 36);
    if (!bar->master.slider || !bar->master.value || !bar->restore_volume) return false;
    lv_slider_set_range(bar->master.slider, 0, 100);
    lv_slider_set_value(bar->master.slider, 100, LV_ANIM_OFF);
    lv_obj_set_width(bar->master.value, 48);
    lv_obj_set_style_text_align(bar->master.value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_ext_click_area(bar->restore_volume, 2);
    lv_obj_set_style_bg_color(bar->restore_volume, lv_color_hex(BORDER), LV_STATE_PRESSED);

    lv_obj_t *rule = lv_obj_create(screen);
    if (!rule) return false;
    header_box_style(rule, BORDER, BORDER);
    lv_obj_set_pos(rule, 16, 62);
    lv_obj_set_size(rule, 992, 1);
    return true;
}

#ifndef MODULA_PRODUCT
static
#endif
bool header_midi_controls(lv_obj_t *screen, lv_obj_t **input, lv_obj_t **channel) {
    *input = header_field(screen, "Unassigned", 511, 140);
    *channel = lv_dropdown_create(screen);
    if (!*input || !*channel) return false;
    header_box_style(*channel, PANEL, BORDER);
    lv_obj_set_pos(*channel, 695, 17);
    lv_obj_set_size(*channel, 58, 38);
    lv_obj_set_y(*input, 17);
    lv_obj_set_height(*input, 38);
    lv_obj_set_style_pad_ver(*channel, 6, 0);
    lv_obj_set_style_text_align(*channel, LV_TEXT_ALIGN_CENTER, 0);
    lv_dropdown_set_symbol(*channel, NULL);
    header_dropdown_list(*channel);
    return true;
}

bool modula_header_create(modula_header *bar, lv_obj_t *screen, const modula_mark *mark,
                          lv_obj_t **input, lv_obj_t **channel, void (*panic)(void)) {
    if (!panic) return false;
#ifndef MODULA_PRODUCT
    if (!header_popup_init(screen) || !header_panic_button(panic)) return false;
#endif
    if (!header_create_chrome(bar, screen, mark) || !header_preset_controls(bar, screen)) return false;
    return header_midi_controls(screen, input, channel);
}
