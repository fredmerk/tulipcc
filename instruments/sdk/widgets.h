/* SPDX-License-Identifier: MIT */
#pragma once
#include "modula_ui/header.h"
#include "panel.h"
#include <ctype.h>
#include <string.h>
/* Pinned LVGL ABI. Only the UI owner may call these functions. */
struct mx_widgets {
    uint32_t bytes;
    __typeof__(&header_box_style) fn_header_box_style;
    __typeof__(&header_dropdown_list) fn_header_dropdown_list;
    __typeof__(&header_field) fn_header_field;
    __typeof__(&header_label) fn_header_label;
    __typeof__(&header_slider) fn_header_slider;
    __typeof__(&lv_button_create) fn_lv_button_create;
    __typeof__(&lv_color_hex) fn_lv_color_hex;
    __typeof__(&lv_display_get_buf_active) fn_lv_display_get_buf_active;
    __typeof__(&lv_dropdown_close) fn_lv_dropdown_close;
    __typeof__(&lv_dropdown_create) fn_lv_dropdown_create;
    __typeof__(&lv_dropdown_get_selected) fn_lv_dropdown_get_selected;
    __typeof__(&lv_dropdown_is_open) fn_lv_dropdown_is_open;
    __typeof__(&lv_dropdown_set_options) fn_lv_dropdown_set_options;
    __typeof__(&lv_dropdown_set_options_static) fn_lv_dropdown_set_options_static;
    __typeof__(&lv_dropdown_set_selected) fn_lv_dropdown_set_selected;
    __typeof__(&lv_dropdown_set_text) fn_lv_dropdown_set_text;
    __typeof__(&lv_event_get_code) fn_lv_event_get_code;
    __typeof__(&lv_event_get_indev) fn_lv_event_get_indev;
    __typeof__(&lv_event_get_target) fn_lv_event_get_target;
    __typeof__(&lv_event_get_user_data) fn_lv_event_get_user_data;
    __typeof__(&lv_indev_active) fn_lv_indev_active;
    __typeof__(&lv_indev_get_type) fn_lv_indev_get_type;
    __typeof__(&lv_indev_wait_release) fn_lv_indev_wait_release;
    __typeof__(&lv_keyboard_create) fn_lv_keyboard_create;
    __typeof__(&lv_keyboard_set_textarea) fn_lv_keyboard_set_textarea;
    __typeof__(&lv_label_get_text) fn_lv_label_get_text;
    __typeof__(&lv_label_set_long_mode) fn_lv_label_set_long_mode;
    __typeof__(&lv_label_set_text) fn_lv_label_set_text;
    __typeof__(&lv_label_set_text_fmt) fn_lv_label_set_text_fmt;
    __typeof__(&lv_label_set_text_static) fn_lv_label_set_text_static;
    __typeof__(&lv_layer_top) fn_lv_layer_top;
    __typeof__(&lv_line_create) fn_lv_line_create;
    __typeof__(&lv_line_set_points) fn_lv_line_set_points;
    __typeof__(&lv_obj_add_event_cb) fn_lv_obj_add_event_cb;
    __typeof__(&lv_obj_add_flag) fn_lv_obj_add_flag;
    __typeof__(&lv_obj_add_state) fn_lv_obj_add_state;
    __typeof__(&lv_obj_align) fn_lv_obj_align;
    __typeof__(&lv_obj_center) fn_lv_obj_center;
    __typeof__(&lv_obj_create) fn_lv_obj_create;
    __typeof__(&lv_obj_delete_async) fn_lv_obj_delete_async;
    __typeof__(&lv_obj_get_child) fn_lv_obj_get_child;
    __typeof__(&lv_obj_get_child_count) fn_lv_obj_get_child_count;
    __typeof__(&lv_obj_get_parent) fn_lv_obj_get_parent;
    __typeof__(&lv_obj_has_state) fn_lv_obj_has_state;
    __typeof__(&lv_obj_invalidate) fn_lv_obj_invalidate;
    __typeof__(&lv_obj_remove_flag) fn_lv_obj_remove_flag;
    __typeof__(&lv_obj_remove_state) fn_lv_obj_remove_state;
    __typeof__(&lv_obj_remove_style_all) fn_lv_obj_remove_style_all;
    __typeof__(&lv_obj_send_event) fn_lv_obj_send_event;
    __typeof__(&lv_obj_set_ext_click_area) fn_lv_obj_set_ext_click_area;
    __typeof__(&lv_obj_set_height) fn_lv_obj_set_height;
    __typeof__(&lv_obj_set_pos) fn_lv_obj_set_pos;
    __typeof__(&lv_obj_set_size) fn_lv_obj_set_size;
    __typeof__(&lv_obj_set_state) fn_lv_obj_set_state;
    __typeof__(&lv_obj_set_style_bg_color) fn_lv_obj_set_style_bg_color;
    __typeof__(&lv_obj_set_style_bg_opa) fn_lv_obj_set_style_bg_opa;
    __typeof__(&lv_obj_set_style_line_color) fn_lv_obj_set_style_line_color;
    __typeof__(&lv_obj_set_style_line_rounded) fn_lv_obj_set_style_line_rounded;
    __typeof__(&lv_obj_set_style_line_width) fn_lv_obj_set_style_line_width;
    __typeof__(&lv_obj_set_style_opa) fn_lv_obj_set_style_opa;
    __typeof__(&lv_obj_set_style_pad_hor) fn_lv_obj_set_style_pad_hor;
    __typeof__(&lv_obj_set_style_pad_ver) fn_lv_obj_set_style_pad_ver;
    __typeof__(&lv_obj_set_style_text_align) fn_lv_obj_set_style_text_align;
    __typeof__(&lv_obj_set_style_text_color) fn_lv_obj_set_style_text_color;
    __typeof__(&lv_obj_set_style_text_font) fn_lv_obj_set_style_text_font;
    __typeof__(&lv_obj_set_style_text_letter_space) fn_lv_obj_set_style_text_letter_space;
    __typeof__(&lv_obj_set_width) fn_lv_obj_set_width;
    __typeof__(&lv_obj_set_y) fn_lv_obj_set_y;
    __typeof__(&lv_refr_now) fn_lv_refr_now;
    __typeof__(&lv_slider_get_value) fn_lv_slider_get_value;
    __typeof__(&lv_slider_set_range) fn_lv_slider_set_range;
    __typeof__(&lv_slider_set_value) fn_lv_slider_set_value;
    __typeof__(&lv_snprintf) fn_lv_snprintf;
    __typeof__(&lv_text_get_width) fn_lv_text_get_width;
    __typeof__(&lv_textarea_add_text) fn_lv_textarea_add_text;
    __typeof__(&lv_textarea_create) fn_lv_textarea_create;
    __typeof__(&lv_textarea_delete_char) fn_lv_textarea_delete_char;
    __typeof__(&lv_textarea_get_text) fn_lv_textarea_get_text;
    __typeof__(&lv_textarea_set_accepted_chars) fn_lv_textarea_set_accepted_chars;
    __typeof__(&lv_textarea_set_max_length) fn_lv_textarea_set_max_length;
    __typeof__(&lv_textarea_set_one_line) fn_lv_textarea_set_one_line;
    __typeof__(&lv_textarea_set_placeholder_text) fn_lv_textarea_set_placeholder_text;
    __typeof__(&modula_header_create) fn_modula_header_create;
    __typeof__(&lv_font_montserrat_12) fn_lv_font_montserrat_12;
    __typeof__(&lv_font_montserrat_18) fn_lv_font_montserrat_18;
    __typeof__(&lv_font_montserrat_24) fn_lv_font_montserrat_24;
    __typeof__(&lv_font_montserrat_36) fn_lv_font_montserrat_36;
    __typeof__(&strspn) fn_strspn;
    __typeof__(&tolower) fn_tolower;
};
#ifdef MX_PANEL_CLIENT
static const mx_widgets *widgets;
static lv_obj_t *panel_root;
#define lv_screen_active() panel_root
#undef header_box_style
#define header_box_style (*widgets->fn_header_box_style)
#undef header_dropdown_list
#define header_dropdown_list (*widgets->fn_header_dropdown_list)
#undef header_field
#define header_field (*widgets->fn_header_field)
#undef header_label
#define header_label (*widgets->fn_header_label)
#undef header_slider
#define header_slider (*widgets->fn_header_slider)
#undef lv_button_create
#define lv_button_create (*widgets->fn_lv_button_create)
#undef lv_color_hex
#define lv_color_hex (*widgets->fn_lv_color_hex)
#undef lv_display_get_buf_active
#define lv_display_get_buf_active (*widgets->fn_lv_display_get_buf_active)
#undef lv_dropdown_close
#define lv_dropdown_close (*widgets->fn_lv_dropdown_close)
#undef lv_dropdown_create
#define lv_dropdown_create (*widgets->fn_lv_dropdown_create)
#undef lv_dropdown_get_selected
#define lv_dropdown_get_selected (*widgets->fn_lv_dropdown_get_selected)
#undef lv_dropdown_is_open
#define lv_dropdown_is_open (*widgets->fn_lv_dropdown_is_open)
#undef lv_dropdown_set_options
#define lv_dropdown_set_options (*widgets->fn_lv_dropdown_set_options)
#undef lv_dropdown_set_options_static
#define lv_dropdown_set_options_static (*widgets->fn_lv_dropdown_set_options_static)
#undef lv_dropdown_set_selected
#define lv_dropdown_set_selected (*widgets->fn_lv_dropdown_set_selected)
#undef lv_dropdown_set_text
#define lv_dropdown_set_text (*widgets->fn_lv_dropdown_set_text)
#undef lv_event_get_code
#define lv_event_get_code (*widgets->fn_lv_event_get_code)
#undef lv_event_get_indev
#define lv_event_get_indev (*widgets->fn_lv_event_get_indev)
#undef lv_event_get_target
#define lv_event_get_target (*widgets->fn_lv_event_get_target)
#undef lv_event_get_user_data
#define lv_event_get_user_data (*widgets->fn_lv_event_get_user_data)
#undef lv_indev_active
#define lv_indev_active (*widgets->fn_lv_indev_active)
#undef lv_indev_get_type
#define lv_indev_get_type (*widgets->fn_lv_indev_get_type)
#undef lv_indev_wait_release
#define lv_indev_wait_release (*widgets->fn_lv_indev_wait_release)
#undef lv_keyboard_create
#define lv_keyboard_create (*widgets->fn_lv_keyboard_create)
#undef lv_keyboard_set_textarea
#define lv_keyboard_set_textarea (*widgets->fn_lv_keyboard_set_textarea)
#undef lv_label_get_text
#define lv_label_get_text (*widgets->fn_lv_label_get_text)
#undef lv_label_set_long_mode
#define lv_label_set_long_mode (*widgets->fn_lv_label_set_long_mode)
#undef lv_label_set_text
#define lv_label_set_text (*widgets->fn_lv_label_set_text)
#undef lv_label_set_text_fmt
#define lv_label_set_text_fmt (*widgets->fn_lv_label_set_text_fmt)
#undef lv_label_set_text_static
#define lv_label_set_text_static (*widgets->fn_lv_label_set_text_static)
#undef lv_layer_top
#define lv_layer_top (*widgets->fn_lv_layer_top)
#undef lv_line_create
#define lv_line_create (*widgets->fn_lv_line_create)
#undef lv_line_set_points
#define lv_line_set_points (*widgets->fn_lv_line_set_points)
#undef lv_obj_add_event_cb
#define lv_obj_add_event_cb (*widgets->fn_lv_obj_add_event_cb)
#undef lv_obj_add_flag
#define lv_obj_add_flag (*widgets->fn_lv_obj_add_flag)
#undef lv_obj_add_state
#define lv_obj_add_state (*widgets->fn_lv_obj_add_state)
#undef lv_obj_align
#define lv_obj_align (*widgets->fn_lv_obj_align)
#undef lv_obj_center
#define lv_obj_center (*widgets->fn_lv_obj_center)
#undef lv_obj_create
#define lv_obj_create (*widgets->fn_lv_obj_create)
#undef lv_obj_delete_async
#define lv_obj_delete_async (*widgets->fn_lv_obj_delete_async)
#undef lv_obj_get_child
#define lv_obj_get_child (*widgets->fn_lv_obj_get_child)
#undef lv_obj_get_child_count
#define lv_obj_get_child_count (*widgets->fn_lv_obj_get_child_count)
#undef lv_obj_get_parent
#define lv_obj_get_parent (*widgets->fn_lv_obj_get_parent)
#undef lv_obj_has_state
#define lv_obj_has_state (*widgets->fn_lv_obj_has_state)
#undef lv_obj_invalidate
#define lv_obj_invalidate (*widgets->fn_lv_obj_invalidate)
#undef lv_obj_remove_flag
#define lv_obj_remove_flag (*widgets->fn_lv_obj_remove_flag)
#undef lv_obj_remove_state
#define lv_obj_remove_state (*widgets->fn_lv_obj_remove_state)
#undef lv_obj_remove_style_all
#define lv_obj_remove_style_all (*widgets->fn_lv_obj_remove_style_all)
#undef lv_obj_send_event
#define lv_obj_send_event (*widgets->fn_lv_obj_send_event)
#undef lv_obj_set_ext_click_area
#define lv_obj_set_ext_click_area (*widgets->fn_lv_obj_set_ext_click_area)
#undef lv_obj_set_height
#define lv_obj_set_height (*widgets->fn_lv_obj_set_height)
#undef lv_obj_set_pos
#define lv_obj_set_pos (*widgets->fn_lv_obj_set_pos)
#undef lv_obj_set_size
#define lv_obj_set_size (*widgets->fn_lv_obj_set_size)
#undef lv_obj_set_state
#define lv_obj_set_state (*widgets->fn_lv_obj_set_state)
#undef lv_obj_set_style_bg_color
#define lv_obj_set_style_bg_color (*widgets->fn_lv_obj_set_style_bg_color)
#undef lv_obj_set_style_bg_opa
#define lv_obj_set_style_bg_opa (*widgets->fn_lv_obj_set_style_bg_opa)
#undef lv_obj_set_style_line_color
#define lv_obj_set_style_line_color (*widgets->fn_lv_obj_set_style_line_color)
#undef lv_obj_set_style_line_rounded
#define lv_obj_set_style_line_rounded (*widgets->fn_lv_obj_set_style_line_rounded)
#undef lv_obj_set_style_line_width
#define lv_obj_set_style_line_width (*widgets->fn_lv_obj_set_style_line_width)
#undef lv_obj_set_style_opa
#define lv_obj_set_style_opa (*widgets->fn_lv_obj_set_style_opa)
#undef lv_obj_set_style_pad_hor
#define lv_obj_set_style_pad_hor (*widgets->fn_lv_obj_set_style_pad_hor)
#undef lv_obj_set_style_pad_ver
#define lv_obj_set_style_pad_ver (*widgets->fn_lv_obj_set_style_pad_ver)
#undef lv_obj_set_style_text_align
#define lv_obj_set_style_text_align (*widgets->fn_lv_obj_set_style_text_align)
#undef lv_obj_set_style_text_color
#define lv_obj_set_style_text_color (*widgets->fn_lv_obj_set_style_text_color)
#undef lv_obj_set_style_text_font
#define lv_obj_set_style_text_font (*widgets->fn_lv_obj_set_style_text_font)
#undef lv_obj_set_style_text_letter_space
#define lv_obj_set_style_text_letter_space (*widgets->fn_lv_obj_set_style_text_letter_space)
#undef lv_obj_set_width
#define lv_obj_set_width (*widgets->fn_lv_obj_set_width)
#undef lv_obj_set_y
#define lv_obj_set_y (*widgets->fn_lv_obj_set_y)
#undef lv_refr_now
#define lv_refr_now (*widgets->fn_lv_refr_now)
#undef lv_slider_get_value
#define lv_slider_get_value (*widgets->fn_lv_slider_get_value)
#undef lv_slider_set_range
#define lv_slider_set_range (*widgets->fn_lv_slider_set_range)
#undef lv_slider_set_value
#define lv_slider_set_value (*widgets->fn_lv_slider_set_value)
#undef lv_snprintf
#define lv_snprintf (*widgets->fn_lv_snprintf)
#undef lv_text_get_width
#define lv_text_get_width (*widgets->fn_lv_text_get_width)
#undef lv_textarea_add_text
#define lv_textarea_add_text (*widgets->fn_lv_textarea_add_text)
#undef lv_textarea_create
#define lv_textarea_create (*widgets->fn_lv_textarea_create)
#undef lv_textarea_delete_char
#define lv_textarea_delete_char (*widgets->fn_lv_textarea_delete_char)
#undef lv_textarea_get_text
#define lv_textarea_get_text (*widgets->fn_lv_textarea_get_text)
#undef lv_textarea_set_accepted_chars
#define lv_textarea_set_accepted_chars (*widgets->fn_lv_textarea_set_accepted_chars)
#undef lv_textarea_set_max_length
#define lv_textarea_set_max_length (*widgets->fn_lv_textarea_set_max_length)
#undef lv_textarea_set_one_line
#define lv_textarea_set_one_line (*widgets->fn_lv_textarea_set_one_line)
#undef lv_textarea_set_placeholder_text
#define lv_textarea_set_placeholder_text (*widgets->fn_lv_textarea_set_placeholder_text)
#undef modula_header_create
#define modula_header_create (*widgets->fn_modula_header_create)
#undef lv_font_montserrat_12
#define lv_font_montserrat_12 (*widgets->fn_lv_font_montserrat_12)
#undef lv_font_montserrat_18
#define lv_font_montserrat_18 (*widgets->fn_lv_font_montserrat_18)
#undef lv_font_montserrat_24
#define lv_font_montserrat_24 (*widgets->fn_lv_font_montserrat_24)
#undef lv_font_montserrat_36
#define lv_font_montserrat_36 (*widgets->fn_lv_font_montserrat_36)
#undef strspn
#define strspn (*widgets->fn_strspn)
#undef tolower
#define tolower (*widgets->fn_tolower)
#else
static const mx_widgets widget_api={sizeof(mx_widgets),
    &header_box_style,
    &header_dropdown_list,
    &header_field,
    &header_label,
    &header_slider,
    &lv_button_create,
    &lv_color_hex,
    &lv_display_get_buf_active,
    &lv_dropdown_close,
    &lv_dropdown_create,
    &lv_dropdown_get_selected,
    &lv_dropdown_is_open,
    &lv_dropdown_set_options,
    &lv_dropdown_set_options_static,
    &lv_dropdown_set_selected,
    &lv_dropdown_set_text,
    &lv_event_get_code,
    &lv_event_get_indev,
    &lv_event_get_target,
    &lv_event_get_user_data,
    &lv_indev_active,
    &lv_indev_get_type,
    &lv_indev_wait_release,
    &lv_keyboard_create,
    &lv_keyboard_set_textarea,
    &lv_label_get_text,
    &lv_label_set_long_mode,
    &lv_label_set_text,
    &lv_label_set_text_fmt,
    &lv_label_set_text_static,
    &lv_layer_top,
    &lv_line_create,
    &lv_line_set_points,
    &lv_obj_add_event_cb,
    &lv_obj_add_flag,
    &lv_obj_add_state,
    &lv_obj_align,
    &lv_obj_center,
    &lv_obj_create,
    &lv_obj_delete_async,
    &lv_obj_get_child,
    &lv_obj_get_child_count,
    &lv_obj_get_parent,
    &lv_obj_has_state,
    &lv_obj_invalidate,
    &lv_obj_remove_flag,
    &lv_obj_remove_state,
    &lv_obj_remove_style_all,
    &lv_obj_send_event,
    &lv_obj_set_ext_click_area,
    &lv_obj_set_height,
    &lv_obj_set_pos,
    &lv_obj_set_size,
    &lv_obj_set_state,
    &lv_obj_set_style_bg_color,
    &lv_obj_set_style_bg_opa,
    &lv_obj_set_style_line_color,
    &lv_obj_set_style_line_rounded,
    &lv_obj_set_style_line_width,
    &lv_obj_set_style_opa,
    &lv_obj_set_style_pad_hor,
    &lv_obj_set_style_pad_ver,
    &lv_obj_set_style_text_align,
    &lv_obj_set_style_text_color,
    &lv_obj_set_style_text_font,
    &lv_obj_set_style_text_letter_space,
    &lv_obj_set_width,
    &lv_obj_set_y,
    &lv_refr_now,
    &lv_slider_get_value,
    &lv_slider_set_range,
    &lv_slider_set_value,
    &lv_snprintf,
    &lv_text_get_width,
    &lv_textarea_add_text,
    &lv_textarea_create,
    &lv_textarea_delete_char,
    &lv_textarea_get_text,
    &lv_textarea_set_accepted_chars,
    &lv_textarea_set_max_length,
    &lv_textarea_set_one_line,
    &lv_textarea_set_placeholder_text,
    &modula_header_create,
    &lv_font_montserrat_12,
    &lv_font_montserrat_18,
    &lv_font_montserrat_24,
    &lv_font_montserrat_36,
    &strspn,
    &tolower,
};
#endif
