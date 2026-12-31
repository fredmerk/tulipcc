/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "amy.h"
#include "amy_voice_control.h"
#include "modula_ui/header.h"
#include "display.h"
#include "keyscan.h"
#include "modula/module.h"
#include "modula_ui/midi_input_view.h"
#include "win_midi.h"
#include "win_noju.h"
#include "modula_ui/noju_view.h"
#include "native_storage.h"

extern bool native_lvgl_init(bool report_volume);
extern uint16_t *voice_to_base_osc;
extern bool modula_amy_instrument_idle(int instrument_number);

static HANDLE owner_wake, owner_stop, render_stop;
static LARGE_INTEGER frequency;
static unsigned flushed_pixels;
static struct {
    unsigned blocks;
    unsigned over_period;
    double sum;
    double max;
} render_cost;

static void count_flush(lv_event_t *event) {
    const lv_area_t *area = lv_event_get_param(event);
    flushed_pixels += lv_area_get_width(area) * lv_area_get_height(area);
}

static LARGE_INTEGER now(void) {
    LARGE_INTEGER ticks;
    assert(QueryPerformanceCounter(&ticks));
    return ticks;
}

static double elapsed_us(LARGE_INTEGER start) {
    return (now().QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
}

static uint64_t process_ticks(void) {
    FILETIME creation, exit, kernel, user;
    assert(GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user));
    return (((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) +
           (((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime);
}

static DWORD WINAPI control_owner(void *unused) {
    (void)unused;
    HANDLE events[] = {owner_stop, owner_wake};
    for (;;) {
        DWORD wait = WaitForMultipleObjects(2, events, FALSE, 100);
        if (wait == WAIT_OBJECT_0) return 0;
        assert(wait == WAIT_OBJECT_0 + 1 || wait == WAIT_TIMEOUT);
        win_midi_service_channel();
        if (!amy_voice_panic_pending()) win_noju_service();
    }
}

static DWORD WINAPI render_worker(void *unused) {
    (void)unused;
    const double period = 1000000.0 * AMY_BLOCK_SIZE / AMY_SAMPLE_RATE;
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    assert(timer);
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(period * 10);
    assert(SetWaitableTimer(timer, &due, (LONG)(period / 1000 + 0.5), NULL, NULL, FALSE));
    HANDLE events[] = {render_stop, timer};
    DWORD wait;
    while ((wait = WaitForMultipleObjects(2, events, FALSE, INFINITE)) == WAIT_OBJECT_0 + 1) {
        LARGE_INTEGER start = now();
        assert(amy_simple_fill_buffer());
        double us = elapsed_us(start);
        if (us > render_cost.max) render_cost.max = us;
        render_cost.sum += us;
        render_cost.over_period += us > period;
        ++render_cost.blocks;
    }
    assert(wait == WAIT_OBJECT_0);
    CloseHandle(timer);
    return 0;
}

static void join(HANDLE stop, HANDLE thread) {
    assert(SetEvent(stop));
    assert(WaitForSingleObject(thread, 2000) == WAIT_OBJECT_0);
    CloseHandle(thread);
}

static void frame(void) {
    lv_tick_inc(16);
    lv_timer_handler();
}

static lv_obj_t *find_widget(lv_obj_t *parent, const lv_obj_class_t *type, int x, int y) {
    if (lv_obj_has_flag(parent, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(parent, type)) {
        lv_area_t a;
        lv_obj_get_coords(parent, &a);
        if (x >= a.x1 && x <= a.x2 && y >= a.y1 && y <= a.y2) return parent;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); ++i) {
        lv_obj_t *found = find_widget(lv_obj_get_child(parent, i), type, x, y);
        if (found) return found;
    }
    return NULL;
}

static lv_obj_t *control_widget(noju_parameter_id id) {
    static const struct { int x, y; bool wave; } locations[] = {
        {520, 174, false}, {520, 132, false}, {520, 216, false}, {520, 258, false},
        {192, 216, false}, {192, 258, false}, {192, 174, false}, {192, 132, true},
        {855, 168, false}, {855, 209, false}, {855, 250, false}, {855, 291, false},
    };
    if (id == NOJU_PARAM_NOISE) return find_widget(lv_screen_active(), &lv_slider_class, 127, 580);
    unsigned pair = (id - 1) / 2, tone = (id - 1) % 2;
    lv_obj_t *widget = find_widget(lv_screen_active(),
        locations[pair].wave ? &lv_dropdown_class : &lv_slider_class,
        locations[pair].x, locations[pair].y + 248 * tone);
    assert(widget);
    return widget;
}

static int visible_value(noju_parameter_id id) {
    lv_obj_t *widget = control_widget(id);
    if (lv_obj_check_type(widget, &lv_dropdown_class)) return lv_dropdown_get_selected(widget);
    return lv_slider_get_value(widget);
}

static void edit(noju_parameter_id id, int desired) {
    lv_obj_t *widget = control_widget(id);
    int before = visible_value(id);
    if (lv_obj_check_type(widget, &lv_dropdown_class)) lv_dropdown_set_selected(widget, desired);
    else lv_slider_set_value(widget, desired, LV_ANIM_OFF);
    lv_obj_send_event(widget, LV_EVENT_VALUE_CHANGED, NULL);
    if (visible_value(id) != before)
        fprintf(stderr, "Unacknowledged widget %d moved from %d to %d for request %d\n",
                (int)id, before, visible_value(id), desired);
    assert(visible_value(id) == before);
}

static noju_control_snapshot snapshot(void) {
    noju_control_snapshot state;
    assert(win_noju_read(0, &state));
    return state;
}

static noju_control_snapshot await_owner(uint32_t old) {
    for (unsigned i = 0; i < 2000; ++i) {
        noju_control_snapshot next;
        if (win_noju_read(old, &next) && !next.saving) return next;
        Sleep(1);
    }
    assert(!"Instrument owner did not acknowledge the batch");
    return (noju_control_snapshot){0};
}

static noju_control_snapshot accept_batch(void) {
    uint32_t old = snapshot().revision;
    frame();
    noju_control_snapshot next = await_owner(old);
    frame();
    return next;
}

static void render(unsigned count) {
    while (count--) assert(amy_simple_fill_buffer());
}

static void chord(bool on) {
    const uint8_t pitches[] = {42, 45, 50, 54, 57, 62};
    for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i) {
        uint8_t msg[] = {on ? 0x90 : 0x80, pitches[i], on ? 100 : 0};
        tulip_win_midi_route(msg, sizeof(msg));
    }
}

static lv_point_t pointer;
static lv_indev_state_t pointer_state;

static void pointer_read(lv_indev_t *device, lv_indev_data_t *data) {
    (void)device;
    data->point = pointer;
    data->state = pointer_state;
}

static void pointer_at(lv_indev_t *device, int x, int y, lv_indev_state_t state) {
    pointer = (lv_point_t){x, y};
    pointer_state = state;
    lv_indev_read(device);
}

static bool has_label(const char *text) {
    lv_obj_t *screen = lv_screen_active();
    for (uint32_t i = 0; i < lv_obj_get_child_count(screen); ++i) {
        lv_obj_t *child = lv_obj_get_child(screen, i);
        if (lv_obj_check_type(child, &lv_label_class) && !strcmp(lv_label_get_text(child), text))
            return true;
    }
    return false;
}

static lv_obj_t *visible_label(lv_obj_t *parent, const char *text) {
    if (lv_obj_has_flag(parent, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(parent, &lv_label_class) && !strcmp(lv_label_get_text(parent), text))
        return parent;
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); ++i) {
        lv_obj_t *found = visible_label(lv_obj_get_child(parent, i), text);
        if (found) return found;
    }
    return NULL;
}

static void capture(const char *name);
static void panic_touch(void);

static void test_midi_input_view(void) {
    HANDLE ready, worker;
    assert(win_midi_begin(-1, -1, true, &ready, &worker));
    assert(WaitForSingleObject(ready, 5000) == WAIT_OBJECT_0);
    modula_midi_inputs actual = {0};
    modula_midi_change_status midi_status;
    for (unsigned i = 0; (!win_midi_read_input_change(&midi_status, &actual) || !actual.revision); ++i) {
        assert(i < 2000);
        Sleep(1);
    }

    modula_midi_inputs fixture = {.revision = UINT32_MAX, .total = 2,
                                  .names = {"Keyboard"}, .active_name = "Opened keyboard"};
    modula_midi_change_status midi = {.active_port = -1, .ready = true};
    lv_obj_t *screen = lv_screen_active();
    lv_indev_t *device = lv_indev_get_next(NULL);
    modula_midi_input_view_sync(&fixture, &midi);
    assert(visible_label(screen, "Unassigned"));
    assert(!visible_label(screen, "0  Keyboard"));
    pointer_at(device, 575, 30, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 575, 30, LV_INDEV_STATE_RELEASED);
    lv_obj_update_layout(screen);
    assert(visible_label(screen, "0  Keyboard") && visible_label(screen, "1  Unavailable"));
    midi.active_state = MODULA_MIDI_ACTIVE;
    midi.active_port = 1;
    midi.active_revision = fixture.revision;
    modula_midi_input_view_sync(&fixture, &midi);
    assert(visible_label(screen, "Active input 1: Opened keyboard"));
    panic_touch();
    strcpy(fixture.active_name, "Long MIDI keyboard and control surface 0123456789");
    --fixture.revision;
    modula_midi_input_view_sync(&fixture, &midi);
    modula_header_midi(MODULA_MIDI_ACTIVE, (modula_midi_counters){0}, lv_tick_get());
    capture("midi");
    assert(lv_obj_get_width(lv_obj_get_child(find_widget(screen, &lv_button_class, 575, 30), 0)) <= 138);
    strcpy(fixture.active_name, "Opened keyboard");
    --fixture.revision;
    strcpy(fixture.names[1], "Different input at the old index");
    modula_midi_input_view_sync(&fixture, &midi);
    lv_obj_t *renumbered = visible_label(screen, "1  Different input at the old index");
    assert(renumbered && !lv_obj_has_state(lv_obj_get_parent(renumbered), LV_STATE_CHECKED));
    assert(visible_label(screen, "Active input: Opened keyboard"));
    pointer_at(device, 941, 82, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 941, 82, LV_INDEV_STATE_RELEASED);
    assert(visible_label(screen, "Refreshing"));
    assert(visible_label(screen, "Active input: Opened keyboard"));
    uint32_t old_revision = actual.revision;
    for (unsigned i = 0; !win_midi_read_input_change(&midi_status, &actual) || actual.revision == old_revision; ++i) {
        assert(i < 2000);
        Sleep(1);
    }
    fixture.revision--;
    fixture.total = 0;
    modula_midi_input_view_sync(&fixture, &midi);
    assert(visible_label(screen, "No MIDI input devices found"));
    assert(visible_label(screen, "Refresh"));
    fixture.total = MODULA_MIDI_INPUT_LIMIT + 1;
    --fixture.revision;
    modula_midi_input_view_sync(&fixture, &midi);
    assert(visible_label(screen, "Catalog exceeds 32 MIDI inputs. Unassignment is available."));
    fixture.total = 0;
    --fixture.revision;
    midi.result = MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED;
    modula_midi_input_view_sync(&fixture, &midi);
    lv_obj_t *unassigned = visible_label(screen, "Unassigned");
    assert(unassigned && lv_obj_has_state(lv_obj_get_parent(unassigned), LV_STATE_DISABLED));
    assert(visible_label(screen, "Selection disabled while port release is unconfirmed."));
    midi.active_state = MODULA_MIDI_UNAVAILABLE;
    midi.ready = false;
    modula_midi_input_view_sync(&fixture, &midi);
    assert(visible_label(screen, "MIDI input 1 unavailable"));
    assert(visible_label(screen, "MIDI discovery unavailable"));
    pointer_at(device, 575, 30, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 575, 30, LV_INDEV_STATE_RELEASED);
    assert(!visible_label(screen, "MIDI discovery unavailable"));
    win_midi_request_stop();
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0 && win_midi_finish_stop());
    puts("PASS: MIDI popup, active and unavailable status, and pointer refresh");
}

static void send_midi(unsigned status, unsigned channel, uint8_t first, uint8_t second) {
    uint8_t bytes[] = {status | (channel - 1), first, second};
    tulip_win_midi_route(bytes, sizeof(bytes));
}

static unsigned channel_option(unsigned channel) {
    return channel ? channel - 1 : MODULA_MIDI_LAST_CHANNEL;
}

static void queue_channel(lv_obj_t *selector, unsigned channel) {
    unsigned previous = lv_dropdown_get_selected(selector);
    lv_dropdown_set_selected(selector, channel_option(channel));
    lv_obj_send_event(selector, LV_EVENT_VALUE_CHANGED, NULL);
    assert(lv_dropdown_get_selected(selector) == previous);
}

static void await_channel(lv_obj_t *selector, unsigned channel) {
    for (unsigned i = 0; i < 100; ++i) {
        frame();
        if (win_midi_channel() == channel && lv_dropdown_get_selected(selector) == channel_option(channel))
            return;
        Sleep(1);
    }
    assert(!"MIDI channel selection did not reach the routing owner and view");
}

static bool instrument_idle(void) {
    tulip_win_amy_control_lock();
    bool idle = modula_amy_instrument_idle(1);
    tulip_win_amy_control_unlock();
    return idle;
}

static bool audible_block(void) {
    const int16_t *samples = amy_simple_fill_buffer();
    assert(samples);
    for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)
        if (samples[i] < -8 || samples[i] > 8) return true;
    return false;
}

static void click_channel(lv_obj_t *selector, unsigned channel) {
    unsigned previous = lv_dropdown_get_selected(selector);
    lv_indev_t *device = lv_indev_get_next(NULL);
    pointer_at(device, 725, 30, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 725, 30, LV_INDEV_STATE_RELEASED);
    assert(lv_dropdown_is_open(selector));
    lv_obj_t *list = lv_dropdown_get_list(selector);
    lv_obj_update_layout(list);
    lv_obj_t *options = lv_obj_get_child(list, 0);
    int height = lv_font_get_line_height(lv_obj_get_style_text_font(options, LV_PART_MAIN));
    int row_height = height + lv_obj_get_style_text_line_space(options, LV_PART_MAIN);
    int row_offset = (int)channel_option(channel) * row_height;
    lv_obj_scroll_to_y(list, row_offset, LV_ANIM_OFF);
    lv_area_t area;
    lv_obj_get_coords(options, &area);
    int row = area.y1 + row_offset + height / 2;
    pointer_at(device, 725, row, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 725, row, LV_INDEV_STATE_RELEASED);
    assert(!lv_dropdown_is_open(selector) && lv_dropdown_get_selected(selector) == previous);
}

static void test_midi_channels(void) {
    lv_obj_t *selector = find_widget(lv_screen_active(), &lv_dropdown_class, 725, 30);
    assert(selector && win_midi_channel() == 1 && lv_dropdown_get_selected(selector) == 0);
    send_midi(0x90, 2, 60, 100);
    assert(instrument_idle());
    send_midi(0x90, 1, 60, 100);
    render(4);
    assert(!instrument_idle() && audible_block());

    click_channel(selector, 2);
    await_channel(selector, 2);
    assert(instrument_idle());
    render(200);
    assert(!audible_block());
    send_midi(0x90, 2, 60, 100);
    render(4);
    assert(audible_block());
    send_midi(0xb0, 2, 123, 0);
    render(200);
    assert(instrument_idle() && !audible_block());

    for (unsigned channel = 2; channel <= MODULA_MIDI_LAST_CHANNEL; ++channel) {
        queue_channel(selector, channel);
        await_channel(selector, channel);
        send_midi(0x90, channel - 1, 60, 100);
        assert(instrument_idle());
        send_midi(0x90, channel, 60, 100);
        assert(!instrument_idle());
        send_midi(0x80, channel - 1, 60, 64);
        assert(!instrument_idle());
        send_midi(0x90, channel, 60, 0);
        assert(instrument_idle());
        render(1);
    }
    send_midi(0xb0, 16, 64, 127);
    send_midi(0x90, 16, 62, 100);
    render(4);
    send_midi(0x80, 16, 62, 64);
    assert(!instrument_idle());
    click_channel(selector, MODULA_MIDI_OMNI);
    await_channel(selector, MODULA_MIDI_OMNI);
    assert(instrument_idle());

    uint8_t omni[] = {0xcf, 3};
    tulip_win_midi_route(omni, 2);
    assert(snapshot().preset == NOJU_PRESET_PAD);
    omni[1] = 0;
    tulip_win_midi_route(omni, 2);
    assert(snapshot().preset == NOJU_PRESET_INIT);
    frame();
    // The same pitch on two physical channels remains held until both release.
    send_midi(0x90, 2, 65, 100);
    send_midi(0x90, 16, 65, 100);
    send_midi(0x80, 2, 65, 64);
    assert(!instrument_idle());
    send_midi(0x80, 16, 65, 64);
    assert(instrument_idle());
    send_midi(0x90, 2, 65, 100);
    send_midi(0x90, 16, 65, 100);
    send_midi(0xb0, 2, 123, 0);
    assert(!instrument_idle());
    send_midi(0xb0, 16, 123, 0);
    assert(instrument_idle());

    send_midi(0xb0, 2, 64, 127);
    send_midi(0xb0, 16, 64, 127);
    send_midi(0x90, 9, 67, 100);
    send_midi(0x80, 9, 67, 64);
    send_midi(0xb0, 2, 64, 0);
    assert(!instrument_idle());
    send_midi(0xb0, 16, 64, 0);
    assert(instrument_idle());
    render(200);
    assert(!audible_block());

    // Race a burst of UI requests with the paced renderer and held sustain.
    assert(ResetEvent(render_stop));
    memset(&render_cost, 0, sizeof(render_cost));
    HANDLE renderer = CreateThread(NULL, 0, render_worker, NULL, 0, NULL);
    assert(renderer);
    send_midi(0xb0, 8, 64, 127);
    send_midi(0x90, 8, 72, 100);
    for (unsigned i = 0; i < 34; ++i) queue_channel(selector, i % 17);
    queue_channel(selector, 14);
    await_channel(selector, 14);
    assert(instrument_idle());
    send_midi(0x90, 14, 72, 100);
    send_midi(0x80, 8, 72, 64);
    assert(!instrument_idle());
    send_midi(0x80, 14, 72, 64);
    assert(instrument_idle());
    Sleep(100);
    join(render_stop, renderer);
    assert(render_cost.blocks);
    printf("Channel-change workload: %u render blocks, %.2f us max, %u over the block period\n",
           render_cost.blocks, render_cost.max, render_cost.over_period);
    render(200);
    assert(!audible_block());

    // The same recovery path must clear tracking before the owner shuts down.
    send_midi(0xb0, 14, 64, 127);
    send_midi(0x90, 14, 72, 100);
    tulip_win_midi_release_notes();
    assert(instrument_idle());
    send_midi(0xb0, 14, 64, 127);
    send_midi(0x90, 14, 72, 100);
    render(1);
    assert(!instrument_idle()); // Exercise module shutdown with a held key and pedal.
    puts("PASS: MIDI channels 1-16, Omni, acknowledgement, rapid changes, held notes and sustain cleanup");
}

static void check_readback(const noju_control_snapshot *state) {
    tulip_win_amy_control_lock();
    assert(modula_noju_current_preset() == state->preset);
    assert(modula_noju_is_edited() == state->edited);
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        unsigned value;
        assert(modula_noju_get_parameter(i + 1, &value) && value == state->values[i]);
    }
    tulip_win_amy_control_unlock();

    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        int value = state->values[i];
        bool disabled = false;
        switch (i + 1) {
        case NOJU_PARAM_TONE_A_DETUNE:
        case NOJU_PARAM_TONE_B_DETUNE: value -= NOJU_DETUNE_CENTER; break;
        case NOJU_PARAM_TONE_A_PITCH:
        case NOJU_PARAM_TONE_B_PITCH: value -= NOJU_PITCH_CENTER; break;
        }
        assert(visible_value(i + 1) == value);
        assert(lv_obj_has_state(control_widget(i + 1), LV_STATE_DISABLED) == disabled);
    }
    for (unsigned tone = 0; tone < 2; ++tone) {
        lv_obj_t *curve = find_widget(lv_screen_active(), &lv_line_class, 755, 127 + 248 * tone);
        assert(curve);
        const lv_point_precise_t *points = lv_line_get_points(curve);
        assert(points[1].x == 25 + state->values[NOJU_PARAM_TONE_A_ATTACK_MS - 1 + tone] * 50 / 5000);
        assert(points[2].x == points[1].x + 32 + state->values[NOJU_PARAM_TONE_A_DECAY_MS - 1 + tone] * 38 / 5000);
        assert(points[2].y == 29 - state->values[NOJU_PARAM_TONE_A_SUSTAIN - 1 + tone] * 27 / 100);
        assert(points[3].x == 265 - state->values[NOJU_PARAM_TONE_A_RELEASE_MS - 1 + tone] * 65 / 5000);
    }
    assert(has_label("Preset edited") == state->edited);
}

static noju_control_snapshot pick_preset(noju_preset_id id) {
    lv_obj_t *widget = find_widget(lv_screen_active(), &lv_dropdown_class, 345, 30);
    assert(widget);
    uint32_t old = lv_dropdown_get_selected(widget);
    lv_indev_t *device = lv_indev_get_next(NULL);
    pointer_at(device, 345, 30, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 345, 30, LV_INDEV_STATE_RELEASED);
    assert(lv_dropdown_is_open(widget));
    lv_obj_t *list = lv_dropdown_get_list(widget);
    lv_obj_update_layout(list);
    lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF); // The factory rows can now be above the viewport.
    lv_obj_t *options = lv_obj_get_child(list, 0);
    lv_area_t area;
    lv_obj_get_coords(options, &area);
    int font_height = lv_font_get_line_height(lv_obj_get_style_text_font(options, LV_PART_MAIN));
    int spacing = lv_obj_get_style_text_line_space(options, LV_PART_MAIN);
    int y = area.y1 + font_height / 2 + (id - NOJU_PRESET_INIT) * (font_height + spacing);
    pointer_at(device, 345, y, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 345, y, LV_INDEV_STATE_RELEASED);
    assert(!lv_dropdown_is_open(widget));
    assert(snapshot().preset == old + NOJU_PRESET_INIT);
    assert(lv_dropdown_get_selected(widget) == (unsigned)id - NOJU_PRESET_INIT);
    lv_refr_now(NULL);
    flushed_pixels = 0;
    lv_display_t *display = lv_display_get_default();
    lv_display_add_event_cb(display, count_flush, LV_EVENT_FLUSH_START, NULL);
    noju_control_snapshot state = accept_batch();
    lv_refr_now(NULL);
    lv_display_remove_event_cb_with_user_data(display, count_flush, NULL);
    assert(flushed_pixels < H_RES * V_RES);
    if (state.preset != old + NOJU_PRESET_INIT) {
        assert(flushed_pixels);
        printf("Changed preset draws %u pixels through the partial flush callback\n", flushed_pixels);
    }
    assert(lv_dropdown_get_selected(widget) + NOJU_PRESET_INIT == state.preset);
    check_readback(&state);
    return state;
}

static void test_active_sliders(void) {
    edit(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_SINE);
    edit(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_PULSE);
    noju_control_snapshot held = accept_batch();
    assert(held.values[NOJU_PARAM_TONE_B_WAVEFORM - 1] == NOJU_WAVE_PULSE);
    chord(true);
    render(140);
    held = pick_preset(NOJU_PRESET_PLUCK);
    assert(held.preset == NOJU_PRESET_PLUCK && !held.edited && held.recall_result == NOJU_RECALL_OK);

    uint8_t pedal[] = {0xb0, 64, 127};
    tulip_win_midi_route(pedal, sizeof(pedal));
    render(1);
    chord(false);
    render(1);
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    uint32_t onset[NOJU_VOICE_COUNT];
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *osc = synth[voice_to_base_osc[voices[v]]];
        onset[v] = osc->note_on_clock;
        assert(AMY_IS_SET(onset[v]) && osc->status == SYNTH_AUDIBLE);
    }
    held = pick_preset(NOJU_PRESET_BASS);
    assert(held.preset == NOJU_PRESET_BASS && !held.edited && held.recall_result == NOJU_RECALL_OK);
    assert(pick_preset(NOJU_PRESET_PAD).preset == NOJU_PRESET_PAD);
    edit(NOJU_PARAM_TONE_A_ATTACK_MS, 1);
    held = accept_batch();
    assert(held.results[NOJU_PARAM_TONE_A_ATTACK_MS - 1] == NOJU_PARAM_OK);
    assert(visible_value(NOJU_PARAM_TONE_A_ATTACK_MS) == 1);
    edit(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_PULSE);
    edit(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_TRIANGLE);
    held = accept_batch();
    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_A_PULSE_WIDTH), LV_STATE_DISABLED));
    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_B_PULSE_WIDTH), LV_STATE_DISABLED));
    edit(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_PULSE);
    held = accept_batch();
    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_B_PULSE_WIDTH), LV_STATE_DISABLED));
    for (unsigned tone = 0; tone < 2; ++tone) {
        edit(NOJU_PARAM_TONE_A_PITCH + tone, tone ? -2 : 2);
        edit(NOJU_PARAM_TONE_A_DETUNE + tone, tone ? -25 : 25);
        edit(NOJU_PARAM_TONE_A_PULSE_WIDTH + tone, tone ? 35 : 65);
        edit(NOJU_PARAM_TONE_A_ATTACK_MS + tone, 200);
        edit(NOJU_PARAM_TONE_A_DECAY_MS + tone, 220);
        edit(NOJU_PARAM_TONE_A_SUSTAIN + tone, 50);
        edit(NOJU_PARAM_TONE_A_RELEASE_MS + tone, 240);
    }
    held = accept_batch();
    assert(!held.invalid_request && held.edited);
    for (unsigned tone = 0; tone < 2; ++tone) {
        assert(held.values[NOJU_PARAM_TONE_A_PITCH - 1 + tone] == (tone ? 10 : 14));
        assert(held.values[NOJU_PARAM_TONE_A_DETUNE - 1 + tone] == (tone ? 25 : 75));
        assert(held.values[NOJU_PARAM_TONE_A_PULSE_WIDTH - 1 + tone] == (tone ? 35 : 65));
        assert(held.values[NOJU_PARAM_TONE_A_ATTACK_MS - 1 + tone] == 200);
        assert(held.values[NOJU_PARAM_TONE_A_DECAY_MS - 1 + tone] == 220);
        assert(held.values[NOJU_PARAM_TONE_A_SUSTAIN - 1 + tone] == 50);
        assert(held.values[NOJU_PARAM_TONE_A_RELEASE_MS - 1 + tone] == 240);
    }
    check_readback(&held);
    render(24);
    edit(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_SINE);
    held = accept_batch();
    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_A_PULSE_WIDTH), LV_STATE_DISABLED));
    puts("PASS: live pitch, waveform dependencies and ADSR on sustained voices");

    memset(&render_cost, 0, sizeof(render_cost));
    HANDLE midi_ready, midi_worker;
    assert(win_midi_begin(-1, -1, true, &midi_ready, &midi_worker));
    assert(WaitForSingleObject(midi_ready, 5000) == WAIT_OBJECT_0);
    HANDLE thread = CreateThread(NULL, 0, render_worker, NULL, 0, NULL);
    assert(thread);
    lv_indev_t *device = lv_indev_get_next(NULL);
    lv_indev_set_read_cb(device, pointer_read);
    double total = 0, max = 0;
    const uint64_t cpu = process_ticks();
    const LARGE_INTEGER start_run = now();
    const struct {
        noju_parameter_id id;
        int base;
    } simultaneous[] = {
        {NOJU_PARAM_TONE_B_PAN, 32}, {NOJU_PARAM_TONE_A_LEVEL, 22},
        {NOJU_PARAM_TONE_A_CUTOFF_HZ, 1900}, {NOJU_PARAM_TONE_B_CUTOFF_HZ, 2300},
        {NOJU_PARAM_TONE_A_RESONANCE_Q100, 70}, {NOJU_PARAM_TONE_B_RESONANCE_Q100, 75},
        {NOJU_PARAM_TONE_A_DETUNE, 5}, {NOJU_PARAM_TONE_B_PULSE_WIDTH, 55},
    };
    for (unsigned i = 0; i < 64; ++i) {
        if (i % 16 == 0) assert(win_midi_refresh_inputs());
        int before = visible_value(NOJU_PARAM_TONE_A_PAN);
        int x = i % 2 ? 578 : 482;
        LARGE_INTEGER start = now();
        pointer_at(device, 520, 174, LV_INDEV_STATE_PRESSED);
        pointer_at(device, x != 482 ? 482 : 578, 174, LV_INDEV_STATE_PRESSED);
        pointer_at(device, x, 174, LV_INDEV_STATE_RELEASED);
        assert(visible_value(NOJU_PARAM_TONE_A_PAN) == before);
        int level = i % 2 ? 29 : 17;
        edit(NOJU_PARAM_TONE_B_LEVEL, level);
        edit(NOJU_PARAM_TONE_B_LEVEL, level + 1);
        int shift = i % 2 ? 1 : 0;
        for (unsigned j = 0; j < sizeof(simultaneous) / sizeof(simultaneous[0]); ++j)
            edit(simultaneous[j].id, simultaneous[j].base + shift);
        bool converged = false;
        for (unsigned tick = 0; tick < 8; ++tick) {
            // Simulate the next GUI tick, including time before the request
            // is submitted. A render-lock collision can cost another tick.
            Sleep(16);
            frame();
            converged = visible_value(NOJU_PARAM_TONE_B_LEVEL) == level + 1 &&
                        (i % 2 ? visible_value(NOJU_PARAM_TONE_A_PAN) >= 95 :
                                 visible_value(NOJU_PARAM_TONE_A_PAN) <= 5);
            for (unsigned j = 0; j < sizeof(simultaneous) / sizeof(simultaneous[0]); ++j)
                converged &= visible_value(simultaneous[j].id) == simultaneous[j].base + shift;
            if (converged) break;
        }
        if (!converged) {
            held = snapshot();
            fprintf(stderr, "Batch %u revision %u, A pan %d (result %u), B level %d (result %u)\n",
                    i, held.revision, visible_value(NOJU_PARAM_TONE_A_PAN),
                    (unsigned)held.results[NOJU_PARAM_TONE_A_PAN - 1],
                    visible_value(NOJU_PARAM_TONE_B_LEVEL),
                    (unsigned)held.results[NOJU_PARAM_TONE_B_LEVEL - 1]);
            for (unsigned j = 0; j < sizeof(simultaneous) / sizeof(simultaneous[0]); ++j) {
                noju_parameter_id id = simultaneous[j].id;
                fprintf(stderr, "  %d visible %d expected %d result %u\n", id, visible_value(id),
                        simultaneous[j].base + shift, (unsigned)held.results[id - 1]);
            }
        }
        assert(converged);
        double us = elapsed_us(start);
        total += us;
        if (us > max) max = us;
    }
    const double cpu_percent = (process_ticks() - cpu) * 10.0 / elapsed_us(start_run);
    join(render_stop, thread);
    modula_midi_inputs discovered = {0};
    assert(win_midi_read_input_change(&(modula_midi_change_status){0}, &discovered) && discovered.revision > 1);
    win_midi_request_stop();
    assert(WaitForSingleObject(midi_worker, 5000) == WAIT_OBJECT_0 && win_midi_finish_stop());
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *osc = synth[voice_to_base_osc[voices[v]]];
        assert(osc->note_on_clock == onset[v] && !AMY_IS_SET(osc->note_off_clock));
    }
    printf("NOJU live controls: 64 ten-control batches, %.2f ms mean / %.2f ms max to readback, %.1f%% of one CPU\n",
           total / 64000.0, max / 1000.0, cpu_percent);
    assert(render_cost.blocks);
    printf("Host render: %u blocks, %.2f us mean / %.2f us max, %u over the block period\n",
           render_cost.blocks, render_cost.sum / render_cost.blocks, render_cost.max, render_cost.over_period);
    pedal[2] = 0;
    tulip_win_midi_route(pedal, sizeof(pedal));
    render(200);
    assert(pick_preset(NOJU_PRESET_INIT).preset == NOJU_PRESET_INIT);
}

// Native LVGL uses libc (lv_mem_monitor reports zero). Count usable heap
// bytes at its three allocator entry points in the linked probe only.
#include <malloc.h>
static size_t lv_bytes, lv_peak;
void *__real_lv_malloc_core(size_t n);
void *__real_lv_realloc_core(void *p, size_t n);
void __real_lv_free_core(void *p);
static void *record_alloc(void *p, size_t old) {
    if (p) {
        lv_bytes = lv_bytes - old + _msize(p);
        if (lv_bytes > lv_peak) lv_peak = lv_bytes;
    }
    return p;
}
void *__wrap_lv_malloc_core(size_t n) { return record_alloc(__real_lv_malloc_core(n), 0); }
void *__wrap_lv_realloc_core(void *p, size_t n) {
    size_t old = p ? _msize(p) : 0;
    return record_alloc(__real_lv_realloc_core(p, n), old);
}
void __wrap_lv_free_core(void *p) {
    if (p) lv_bytes -= _msize(p);
    __real_lv_free_core(p);
}

static void capture(const char *name) {
    const char *dir = getenv("MODULA_CAPTURE");
    lv_refr_now(NULL);
    printf("LVGL %s used=%u peak=%u\n", name, (unsigned)lv_bytes, (unsigned)lv_peak);
    if (!dir) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s/%s.rgb332", dir, name);
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(bg, 1, H_RES * V_RES, file) == H_RES * V_RES);
    fclose(file);
}

static void tap(int x, int y) {
    lv_obj_update_layout(lv_screen_active());
    lv_obj_update_layout(lv_layer_top());
    lv_indev_t *device = lv_indev_get_next(NULL);
    pointer_at(device, x, y, LV_INDEV_STATE_PRESSED);
    pointer_at(device, x, y, LV_INDEV_STATE_RELEASED);
}

static void panic_touch(void) {
    noju_control_snapshot prior = snapshot();
    chord(true);
    render(10);
    assert(audible_block());
    tap(982, 30);
    assert(!audible_block());
    for (int i = 0; amy_voice_panic_pending(); ++i) {
        assert(i < 2000);
        Sleep(1);
    }
    assert(!audible_block());
    noju_control_snapshot after = snapshot();
    assert(after.revision == prior.revision && after.master == prior.master &&
           after.preset == prior.preset && after.edited == prior.edited);
}

static void check_mark(unsigned accent) {
    lv_refr_now(NULL);
    unsigned prefix = 0, suffix = 0;
    for (unsigned y = 14; y < 49; ++y)
        for (unsigned x = 14; x < 110; ++x) {
            uint8_t pixel = bg[y * H_RES + x];
            if (x < 57 && pixel == 0) { assert(x > 14 && x < 56); ++prefix; }
            if (pixel == accent) { assert(x > 65 && x < 109 && y > 17 && y < 46); ++suffix; }
        }
    assert(prefix > 100 && suffix > 90 && bg[16 * H_RES + 62] == 250);
    // Weighted RGB332 luma difference at simulated half brightness.
    int light = 54 * 255 + 183 * 218 + 19 * 170;
    int ink = 54 * (accent >> 5) * 255 / 7 + 183 * ((accent >> 2) & 7) * 255 / 7 +
              19 * (accent & 3) * 85;
    assert((light - ink) / 512 >= 64);
}

static void led(modula_midi_input_state state, modula_midi_counters c, uint32_t t, unsigned pixel) {
    modula_header_midi(state, c, t);
    lv_refr_now(NULL);
    assert(bg[35 * H_RES + 673] == pixel);
}

static modula_heap_stats heaps;
static modula_heap_stats injected_heap(void) { return heaps; }

static void test_outside_press(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_update_layout(screen);
    lv_obj_t *version = find_widget(screen, &lv_label_class, 965, 580);
    assert(version && !strncmp(lv_label_get_text(version), "MODULA v", 8));
    lv_area_t area;
    lv_obj_get_click_area(version, &area);
    assert(area.x1 > 808 && area.x2 < 1024 && area.y1 >= 560 && area.y2 < 600);
    tap(965, 580);
    assert(visible_label(screen, "Close"));
    capture("about");
    lv_obj_t *info = find_widget(screen, &lv_label_class, 465, 196);
    assert(info && strstr(lv_label_get_text(info), "Windows x86-64\n"));
    assert(visible_label(screen, "Target\nBuild\nGit\nDisplay"));
    assert(visible_label(screen, "Internal RAM free\nMinimum RAM free\nPSRAM free\nAudio overruns\nMIDI drops / errors"));
    assert(visible_label(screen, "N/A\nN/A\nN/A\nN/A\n0 / 0"));
    tap(300, 272);
    assert(visible_label(screen, "Close"));
    tap(426, 30);
    assert(!visible_label(screen, "Close") && !modula_noju_view_loading());
    modula_header_set_heap_reader(injected_heap);
    heaps = (modula_heap_stats){0, 320 * 1024, 0, 0, 0};
    tap(965, 580);
    assert(visible_label(screen, "0 / 320 KiB\n0 KiB\nN/A\nN/A\n0 / 0"));
    heaps = (modula_heap_stats){123 * 1024 + 511, 320 * 1024, 81 * 1024, 5963776, 8 * 1048576};
    modula_midi_counters c = {.rx_dropped = UINT32_MAX, .tx_dropped = 7,
                              .rx_errors = 10, .tx_errors = UINT32_MAX, .disconnects = 27};
    led(MODULA_MIDI_ACTIVE, c, 100, 228);
    assert(visible_label(screen, "0 / 320 KiB\n0 KiB\nN/A\nN/A\n0 / 0"));
    tap(740, 138);
    assert(!visible_label(screen, "Close"));
    tap(965, 580);
    capture("about-simulated");
    lv_obj_t *stats = visible_label(screen, "123 / 320 KiB\n81 KiB\n5.7 / 8.0 MiB\nN/A\n4294967302 / 4294967305");
    assert(stats && lv_obj_get_width(stats) < 348 && lv_obj_get_height(stats) < 174);
    tap(426, 30);
    assert(!visible_label(screen, "Close") && bg[35 * H_RES + 673] == 228);
    modula_header_set_heap_reader(NULL);
    tap(673, 35);
    assert(visible_label(screen, "Acknowledge"));
    assert(visible_label(screen, "RX drops  4294967295      Errors  10\nTX drops  7      Errors  4294967295\nDisconnects  27"));
    assert(visible_label(screen, "MIDI   /   SESSION"));
    tap(200, 580);
    assert(!visible_label(screen, "MIDI   /   SESSION"));
    tap(575, 30);
    assert(visible_label(screen, "Refresh"));
    tap(426, 30);
    assert(!visible_label(screen, "Refresh") && !modula_noju_view_loading());

    const int pos[][2] = {{725, 30}, {192, 132}, {192, 380}, {300, 30}};
    for (unsigned i = 0; i < sizeof(pos) / sizeof(pos[0]); ++i) {
        int x = pos[i][0], y = pos[i][1];
        lv_obj_t *list = find_widget(screen, &lv_dropdown_class, x, y);
        assert(list && !lv_dropdown_is_open(list));
        unsigned selected = lv_dropdown_get_selected(list);
        tap(x, y);
        assert(lv_dropdown_is_open(list));
        if (y == 30 && x == 300) assert(modula_noju_view_key("012", 0));
        tap(426, 30);
        assert(!lv_dropdown_is_open(list) && !modula_noju_view_loading());
        assert(!modula_noju_view_key(NULL, LV_KEY_ESC));
        assert(lv_dropdown_get_selected(list) == selected);
    }
    noju_control_request request;
    assert(!modula_noju_view_take_request(&request));
    puts("PASS: build details and outside taps dismiss menus without changing controls");
}

static void test_header(void) {
    const modula_mark *ju = &modula_module_at(0)->mark;
    assert(!strcmp(ju->suffix, "JU"));
    check_mark(168);
    assert(!modula_header_mark(&(modula_mark){"A", 0}));
    assert(!modula_header_mark(&(modula_mark){{'A','A','A'}, 0}));
    assert(!modula_header_mark(&(modula_mark){"5a", 0}));
    assert(modula_header_mark(&(modula_mark){"55", 0x004080}));
    check_mark(10);
    assert(modula_header_mark(ju));
    lv_obj_t *stop = find_widget(lv_layer_top(), &lv_button_class, 982, 30);
    assert(stop && lv_obj_get_width(stop) >= 68 && lv_obj_get_height(stop) >= 40);
    assert(visible_label(stop, "PANIC"));
    assert(!visible_label(lv_screen_active(), "Reset"));
    chord(true);
    render(8);
    tap(943, 30);
    assert(audible_block());
    tap(982, 30);
    assert(!audible_block());

    modula_midi_counters c = {0};
    uint32_t t = UINT32_MAX - 1000;
    led(MODULA_MIDI_UNASSIGNED, c, t, 0);
    led(MODULA_MIDI_ACTIVE, c, t, 21);
    lv_display_t *display = lv_display_get_default();
    lv_display_add_event_cb(display, count_flush, LV_EVENT_FLUSH_START, NULL);
    flushed_pixels = 0;
    c.received += 300;
    led(MODULA_MIDI_ACTIVE, c, t, 157);
    unsigned pulse_pixels = flushed_pixels;
    assert(pulse_pixels && pulse_pixels < 2048);
    c.received += 300;
    led(MODULA_MIDI_ACTIVE, c, t, 157);
    assert(flushed_pixels == pulse_pixels);
    lv_display_remove_event_cb_with_user_data(display, count_flush, NULL);
    printf("LED burst redraw %u pixels, repeated activity 0\n", pulse_pixels);
    led(MODULA_MIDI_ACTIVE, c, t+140, 21);
    c.rx_dropped += 7;
    led(MODULA_MIDI_ACTIVE, c, t+200, 228);
    c.sent += 100;
    led(MODULA_MIDI_ACTIVE, c, t+300, 228);
    c.tx_dropped += 9;
    led(MODULA_MIDI_ACTIVE, c, t+2010, 228);
    tap(673, 35);
    assert(visible_label(lv_screen_active(), "Acknowledge"));
    capture("loss");
    tap(901, 241);
    assert(visible_label(lv_screen_active(), "Reviewed"));
    led(MODULA_MIDI_UNASSIGNED, c, t+4009, 228);
    led(MODULA_MIDI_UNAVAILABLE, c, t+4010, 245);
    c.disconnects++;
    led(MODULA_MIDI_UNASSIGNED, c, t+4100, 228);
    assert(visible_label(lv_screen_active(), "Acknowledge"));
    assert(visible_label(lv_screen_active(),
        "RX drops  7      Errors  0\nTX drops  9      Errors  0\nDisconnects  1"));
    led(MODULA_MIDI_ACTIVE, c, t+6100, 21);
    panic_touch();
    tap(923, 92);
    assert(!visible_label(lv_screen_active(), "Acknowledge"));
    modula_header_midi(MODULA_MIDI_UNASSIGNED, (modula_midi_counters){0}, 0);
    led(MODULA_MIDI_UNASSIGNED, (modula_midi_counters){0}, 2000, 0);
    puts("PASS: NO-JU and NO-55 RGB332, PANIC touch, MIDI pulses, losses and review");
}

static HANDLE writing, resume_write;

static void click_at(int x, int y) {
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *button = find_widget(lv_screen_active(), &lv_button_class, x, y);
    assert(button && !lv_obj_has_state(button, LV_STATE_DISABLED));
    lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
}

static void program(unsigned slot) {
    uint8_t bytes[] = {0xc0, slot};
    tulip_win_midi_route(bytes, sizeof(bytes));
    frame();
}

static const preset_store *disk;
static LONG fail_catalog;
static bool settings_barrier;
static unsigned settings_count, first_channel;
static DWORD storage_thread;
static volatile LONG allocation_thread;
static volatile LONG allocations;
void *__real_malloc(size_t n);
void *__wrap_malloc(size_t n) {
    if ((DWORD)InterlockedCompareExchange(&allocation_thread, 0, 0) == GetCurrentThreadId())
        InterlockedIncrement(&allocations);
    return __real_malloc(n);
}

static void check_storage_thread(void) {
    if (storage_thread) assert(GetCurrentThreadId() == storage_thread);
}
static double read_us, write_us;
static unsigned reads, writes;

static preset_result timed_read(const char *key, uint8_t *p, size_t cap, size_t *size) {
    check_storage_thread();
    if (strstr(key, "-003") || strstr(key, "-005")) return PRESET_CORRUPT;
    LARGE_INTEGER start = now();
    preset_result result = disk->read(key, p, cap, size);
    read_us += elapsed_us(start);
    ++reads;
    return result;
}

static bool timed_write(const char *key, const uint8_t *p, size_t n) {
    check_storage_thread();
    if (settings_barrier && !strcmp(key, MIDI_SETTINGS_FILE)) {
        if (!settings_count++) {
            storage_thread = GetCurrentThreadId();
            assert(SetEvent(writing));
            assert(WaitForSingleObject(resume_write, 5000) == WAIT_OBJECT_0);
            first_channel = p[3];
            return false; // Stale failure must leave the latest choice queued.
        }
    } else if (!settings_barrier && strstr(key, "-128") && writing) {
        storage_thread = GetCurrentThreadId();
        assert(SetEvent(writing));
        assert(WaitForSingleObject(resume_write, 5000) == WAIT_OBJECT_0);
    }
    if (InterlockedCompareExchange(&fail_catalog, 0, 0) && strstr(key, "-128")) return false;
    LARGE_INTEGER start = now();
    bool result = disk->replace(key, p, n);
    write_us += elapsed_us(start);
    ++writes;
    return result;
}

static void query(lv_obj_t *selector, const char *text) {
    lv_dropdown_open(selector);
    assert(modula_noju_view_key(text, 0));
    assert(lv_dropdown_is_open(selector) && lv_dropdown_get_option_count(selector) == 128);
}

static void test_navigation(lv_obj_t *selector) {
    assert(lv_dropdown_get_option_count(selector) == 128);
    const char *options = lv_dropdown_get_options(selector);
    for (unsigned i = 0; i < 128; ++i) {
        char number[8];
        snprintf(number, sizeof(number), "%03u  ", i + 1);
        assert(!strncmp(options, number, 5));
        if (i < PRESET_USER) {
            const char *name = i < NOJU_FACTORY_COUNT ? modula_noju_preset_name(i + 1) : "EMPTY";
            assert(!strncmp(options + 5, name, strlen(name)) && options[5 + strlen(name)] == '\n');
        }
        if (i < 127) {
            options = strchr(options, '\n');
            assert(options);
            ++options;
        }
    }
    assert(strstr(lv_dropdown_get_options(selector), "066  INVALID\n067  INVALID"));
    assert(strstr(lv_dropdown_get_options(selector), "017  EMPTY\n018  EMPTY"));
    send_midi(0x90, 1, 60, 99);
    render(16);
    send_midi(0xb0, 1, 64, 127);
    send_midi(0x80, 1, 60, 64);
    render(2);
    assert(audible_block());
    tap(426, 30);
    assert(accept_batch().preset == NOJU_PRESET_INIT);
    tap(143, 30);
    assert(accept_batch().preset == 127);
    edit(NOJU_PARAM_TONE_A_LEVEL, 26);
    noju_control_snapshot prior = accept_batch();
    assert(prior.edited);
    unsigned before = snapshot().save_completed;
    query(selector, "bLoOm");
    assert(lv_dropdown_get_selected(selector) == 15);
    assert(modula_noju_view_key(NULL, LV_KEY_ESC));
    const char *miss[] = {"000", "129", "1280", "no-such", "17", "017", "064"};
    for (unsigned i = 0; i < sizeof(miss) / sizeof(*miss); ++i) {
        query(selector, miss[i]);
        if (i == 4 || i == 5) assert(lv_dropdown_get_selected(selector) == 16);
        assert(modula_noju_view_key(NULL, LV_KEY_ENTER));
        if (i < 4) {
            assert(lv_dropdown_is_open(selector));
            assert(modula_noju_view_key(NULL, LV_KEY_ESC));
        }
        assert(!lv_dropdown_is_open(selector));
        if (i < 4) assert(snapshot().revision == prior.revision && prior.preset == 127);
        else {
            noju_control_snapshot gap = accept_batch();
            assert(gap.preset == NOJU_PRESET_INIT && !gap.edited && gap.navigation == NAV_EMPTY);
        }
        assert(audible_block());
    }
    tap(143, 30);
    assert(accept_batch().navigation == NAV_EMPTY && visible_label(selector, "063  EMPTY"));
    tap(426, 30);
    assert(accept_batch().navigation == NAV_EMPTY && visible_label(selector, "064  EMPTY") && snapshot().save_completed == before);
    tap(426, 30);
    assert(accept_batch().preset == 64);
    edit(NOJU_PARAM_TONE_A_LEVEL, 27);
    prior = accept_batch();
    before = snapshot().save_completed;
    tap(426, 30);
    assert(accept_batch().navigation == NAV_INVALID && visible_label(selector, "066  INVALID"));
    tap(426, 30);
    assert(accept_batch().navigation == NAV_INVALID && visible_label(selector, "067  INVALID"));
    frame();
    assert(snapshot().preset == NOJU_PRESET_INIT && !snapshot().edited && snapshot().save_completed == before && prior.edited && audible_block());
    prior = snapshot();
    query(selector, "aRm k");
    assert(lv_dropdown_get_selected(selector) == 64);
    capture("dropdown");

    click_at(820, 134);
    assert(lv_dropdown_get_selected(selector) == 67);
    assert(modula_noju_view_key(NULL, LV_KEY_ESC));
    frame();
    assert(snapshot().revision == prior.revision && snapshot().save_completed == before);
    lv_dropdown_open(selector);
    lv_obj_update_layout(lv_screen_active());
    lv_indev_t *device = lv_indev_get_next(NULL);
    pointer_at(device, 576, 272, LV_INDEV_STATE_PRESSED); // On-screen W
    pointer_at(device, 576, 272, LV_INDEV_STATE_RELEASED);
    assert(lv_dropdown_is_open(selector) && lv_dropdown_get_selected(selector) == 4); // Low Tide
    assert(modula_noju_view_key("ArM", 0));
    click_at(820, 134);
    assert(modula_noju_view_key(NULL, LV_KEY_ENTER));
    assert(accept_batch().preset == 67);
    query(selector, "aRm");
    lv_obj_update_layout(lv_screen_active());
    pointer_at(device, 300, 84, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 300, 84, LV_INDEV_STATE_RELEASED);
    assert(!lv_dropdown_is_open(selector) && accept_batch().preset == 64);
    for (unsigned slot = 0; slot < NOJU_FACTORY_COUNT; ++slot) {
        char number[4];
        snprintf(number, sizeof(number), "%03u", slot + 1);
        query(selector, number);
        assert(lv_dropdown_get_selected(selector) == slot);
        assert(modula_noju_view_key(NULL, LV_KEY_ENTER));
        assert(accept_batch().preset == slot + 1);
    }
    unsigned targets[] = {0, 64, 127};
    for (unsigned i = 0; i < 3; ++i) {
        query(selector, i == 0 ? "1" : i == 1 ? "065" : "128");
        assert(lv_dropdown_get_selected(selector) == targets[i]);
        assert(modula_noju_view_key(NULL, LV_KEY_ENTER));
        assert(accept_batch().preset == (i ? targets[i] : NOJU_PRESET_INIT));
    }
    for (unsigned i = 0; i < 4; ++i) tap(425, 30);
    assert(has_label("Loading...") && accept_batch().preset == NOJU_PRESET_INIT);
    assert(!has_label("Loading..."));
    for (unsigned i = 1; i <= 3; ++i) {
        tap(425, 30);
        assert(accept_batch().cursor == i);
    }
    assert(audible_block() && !instrument_idle());
    send_midi(0xb0, 1, 64, 0);
    render(230);
    assert(instrument_idle() && !audible_block());
    tap(320, 30);
    assert(lv_dropdown_is_open(selector));
    panic_touch();
    assert(lv_dropdown_is_open(selector));
    assert(modula_noju_view_key(NULL, LV_KEY_ESC));
    lv_obj_t *channel = find_widget(lv_screen_active(), &lv_dropdown_class, 725, 30);
    tap(725, 30);
    assert(lv_dropdown_is_open(channel));
    panic_touch();
    assert(lv_dropdown_is_open(channel));
    lv_dropdown_close(channel);
    puts("PASS: circular 128 slots, numeric and duplicate name lookup");
}

static void test_user_presets(void) {
    lv_obj_t *save = find_widget(lv_screen_active(), &lv_button_class, 477, 32);
    assert(save && lv_obj_has_state(save, LV_STATE_DISABLED));
    assert(modula_noju_name_valid("123456789012") && !modula_noju_name_valid("1234567890123"));
    assert(!modula_noju_name_valid("") && !modula_noju_name_valid(" ") && !modula_noju_name_valid("a\nb"));
    capture("clean");
    test_header();
    test_outside_press();
    edit(NOJU_PARAM_NOISE, 3);
    edit(NOJU_PARAM_TONE_A_SUSTAIN, 100);
    assert(accept_batch().edited && !lv_obj_has_state(save, LV_STATE_DISABLED));
    capture("edited");
    tap(477, 32);
    tap(105, 244);
    lv_obj_t *destination = find_widget(lv_screen_active(), &lv_dropdown_class, 105, 244);
    assert(destination && lv_dropdown_is_open(destination));
    tap(925, 116); // First tap only closes the destination list.
    assert(!lv_dropdown_is_open(destination) && visible_label(lv_screen_active(), "SAVE PRESET"));
    tap(426, 30);
    assert(!visible_label(lv_screen_active(), "SAVE PRESET") && !modula_noju_view_loading());
    assert(!snapshot().saving && snapshot().edited);
    click_at(477, 32);
    panic_touch();
    assert(modula_noju_view_key("Cancel", 0));
    click_at(780, 116);
    assert(snapshot().edited);
    for (unsigned i = 0; i < 2; ++i) {
        click_at(477, 32);
        lv_obj_update_layout(lv_screen_active());
        lv_obj_t *user = find_widget(lv_screen_active(), &lv_dropdown_class, 105, 244);
        assert(user && lv_dropdown_get_option_count(user) == 64);
        assert(!strncmp(lv_dropdown_get_options(user), "065\n", 4));
        assert(strstr(lv_dropdown_get_options(user), "\n128"));
        lv_dropdown_set_selected(user, i ? 63 : 0);
        assert(modula_noju_view_key(i ? "Nightfall" : "Warm Keys", 0));
        if (i) capture("save");
        if (i) {
            writing = CreateEvent(NULL, TRUE, FALSE, NULL);
            resume_write = CreateEvent(NULL, TRUE, FALSE, NULL);
            assert(writing && resume_write);
            chord(true);
            render(10);
            assert(audible_block());
        }
        click_at(925, 116);
        uint32_t previous = snapshot().revision;
        frame();
        if (i) {
            assert(WaitForSingleObject(writing, 5000) == WAIT_OBJECT_0);
            frame();
            assert(snapshot().saving && has_label("Saving...") && lv_obj_has_state(save, LV_STATE_DISABLED));
            LARGE_INTEGER start = now();
            tap(982, 30);
            const int16_t *pcm = amy_simple_fill_buffer();
            assert(pcm);
            for (unsigned k = 0; k < AMY_BLOCK_SIZE * AMY_NCHANS; ++k) assert(!pcm[k]);
            printf("PANIC stalled storage, first silent block %d samples in %.2f us\n",
                   AMY_BLOCK_SIZE, elapsed_us(start));
            Sleep(100);
            assert(!audible_block() && !amy_voice_panic_pending());
            SetEvent(resume_write);
        }
        noju_control_snapshot state = await_owner(previous);
        frame();
        if (i) {
            storage_thread = 0;
            CloseHandle(writing);
            CloseHandle(resume_write);
            writing = NULL;
            assert(!audible_block());
            puts("PASS: PANIC during blocked Save");
        }
        assert(state.storage_result == PRESET_OK && state.preset == (i ? 127 : 64) && !state.edited);
        assert(!strcmp(state.name, i ? "Nightfall" : "Warm Keys"));
        assert(has_label("Preset saved.") && lv_obj_has_state(save, LV_STATE_DISABLED));
        edit(NOJU_PARAM_TONE_A_SUSTAIN, i ? 30 : 80);
        assert(accept_batch().edited);
    }
    click_at(477, 32);
    assert(modula_noju_view_key("Replace", 0));
    click_at(925, 116);
    panic_touch();
    assert(visible_label(lv_screen_active(), "Overwrite?"));
    assert(visible_label(lv_screen_active(), "128   Nightfall"));
    click_at(780, 116);
    click_at(477, 32);
    assert(modula_noju_view_key("Failed", 0));
    click_at(925, 116);
    InterlockedExchange(&fail_catalog, 1);
    click_at(925, 116);
    noju_control_snapshot failed = accept_batch();
    assert(failed.storage_result == PRESET_IO && failed.edited && failed.values[20] == 30);
    assert(!strcmp(failed.name, "Nightfall"));
    InterlockedExchange(&fail_catalog, 0);
    lv_dropdown_open(find_widget(lv_screen_active(), &lv_dropdown_class, 345, 30));
    tap(778, 85);
    noju_control_snapshot state = accept_batch();
    assert(state.values[NOJU_PARAM_NOISE - 1] == 3 && visible_value(NOJU_PARAM_NOISE) == 3);
    assert(state.preset == 127 && !state.edited && state.values[20] == 80 && !strcmp(state.name, "Nightfall"));
    click_at(545, 97);
    assert(accept_batch().filters == 1);
    click_at(477, 32);
    assert(modula_noju_view_key("Midnight", 0));
    click_at(925, 116);
    click_at(925, 116);
    state = accept_batch();
    assert(state.preset == 127 && !state.edited && !strcmp(state.name, "Midnight"));
    lv_obj_t *selector = find_widget(lv_screen_active(), &lv_dropdown_class, 345, 30);
    test_navigation(selector);
    for (unsigned slot = 0; slot < PRESET_COUNT; ++slot) {
        program(slot);
        noju_control_snapshot ack = snapshot();
        bool saved = slot == 64 || slot == 67 || slot == 127;
        unsigned expected = slot < NOJU_FACTORY_COUNT ? slot + 1 : saved ? slot : NOJU_PRESET_INIT;
        assert(ack.midi && ack.cursor == slot && (unsigned)ack.preset == expected);
        const char *name = "EMPTY";
        if (slot < NOJU_FACTORY_COUNT) name = modula_noju_preset_name(expected);
        else if (slot == 65 || slot == 66) name = "INVALID";
        else if (saved) name = slot == 127 ? "Midnight" : "Warm Keys";
        char title[48];
        snprintf(title, sizeof(title), "%03u  %s", slot + 1, name);
        assert(lv_dropdown_get_selected(selector) == slot && visible_label(selector, title));
    }
    puts("PASS: Windows programs 0-127 and titles 001-128");
    const unsigned programs[] = {63, 64, 127, 0};
    const unsigned sounds[] = {NOJU_PRESET_INIT, 64, 127, NOJU_PRESET_INIT};
    const char *labels[] = {"064  EMPTY", "065  Warm Keys", "128  Midnight", "001  Init"};
    for (unsigned i = 0; i < 4; ++i) {
        program(programs[i]);
        noju_control_snapshot ack = snapshot();
        assert(ack.midi && ack.cursor == programs[i] && (unsigned)ack.preset == sounds[i]);
        assert(lv_dropdown_get_selected(selector) == programs[i] && visible_label(selector, labels[i]));
    }
    assert(snapshot().preset == NOJU_PRESET_INIT);
    edit(NOJU_PARAM_TONE_A_LEVEL, 22);
    assert(accept_batch().edited);
    click_at(477, 32);
    assert(modula_noju_view_key("Stale", 0));
    noju_control_request stale = {.operation = NOJU_SAVE, .recall = 64, .overwrite = true,
        .name = "Stale", .generation = snapshot().generation, .source_revision = snapshot().revision};
    program(3);
    uint32_t revision = snapshot().revision;
    win_noju_submit(&stale);
    assert(await_owner(revision).invalid_request);
    frame();
    assert(!modula_noju_view_key("x", 0));
    assert(snapshot().preset == NOJU_PRESET_PAD);
    // Runtime programs use committed memory even during a catalog failure.
    InterlockedExchange(&fail_catalog, 1);
    program(64);
    assert(snapshot().preset == 64);
    for (unsigned i = 0; i < 2000 && !snapshot().remember_failed; ++i) Sleep(1);
    assert(snapshot().remember_failed);
    InterlockedExchange(&fail_catalog, 0);
    program(3);
    for (unsigned i = 0; i < 2000 && snapshot().remember_failed; ++i) Sleep(1);
    assert(!snapshot().remember_failed);
    frame();
    unsigned invalid[] = {16,17,62,63,65};
    for (unsigned i = 0; i < 5; ++i) {
        program(invalid[i]);
        assert(snapshot().preset == NOJU_PRESET_INIT && snapshot().cursor == invalid[i] && snapshot().recall_result != NOJU_RECALL_OK);
    }
    program(3);
    uint8_t wrong[] = {0xc1,0}, bank[] = {0xb0,32,1};
    tulip_win_midi_route(wrong, 2);
    tulip_win_midi_route(bank, 3);
    program(0);
    assert(snapshot().preset == NOJU_PRESET_PAD);
    bank[2] = 0;
    tulip_win_midi_route(bank, 3);
    program(127);
    assert(snapshot().preset == 127 && !strcmp(snapshot().name, "Midnight") && snapshot().filters == 1);
    program(64);
    assert(snapshot().preset == 64 && !strcmp(snapshot().name, "Warm Keys"));
    program(0);
    assert(snapshot().preset == NOJU_PRESET_INIT);
    uint8_t malformed[] = {0xc0,3,0};
    tulip_win_midi_route(malformed, 3);
    assert(snapshot().preset == NOJU_PRESET_INIT);
    const unsigned slots[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 64, 127};
    chord(true);
    render(8);
    for (unsigned k = 0; k < sizeof(slots)/sizeof(slots[0]); ++k) {
        program(slots[k]);
        noju_control_snapshot before = snapshot();
        assert(before.preset == (slots[k] < PRESET_USER ? slots[k]+1 : slots[k]));
        check_readback(&before);
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
            const noju_range *range = modula_noju_range(i + 1);
            int desired = before.values[i] == range->min ? range->max : range->min;
            edit(i + 1, desired - range->center);
        }
        if (k == 0) {
            // Every slot has a new target. Four consecutive failed owner
            // turns must leave the widgets at their confirmed values.
            amy_grab_render_lock();
            uint32_t revision = before.revision;
            for (unsigned attempt = 0; attempt < 4; ++attempt) {
                frame();
                noju_control_snapshot refused = await_owner(revision);
                revision = refused.revision;
                for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
                    assert(refused.results[i] == NOJU_PARAM_BUSY && refused.values[i] == before.values[i]);
            }
            amy_release_render_lock();
        }
        noju_control_snapshot after = accept_batch();
        for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
            assert(after.results[i] == NOJU_PARAM_OK && after.values[i] != before.values[i]);
        check_readback(&after);
        render(2);
        program(slots[k]);
        assert(!snapshot().edited);
    }
    program(0);
    click_at(545, 97);
    assert(accept_batch().filters == 1);
    render(2);
    click_at(545, 97);
    assert(!accept_batch().filters && !snapshot().edited);
    render(2);
    double maximum[2] = {0}, total[2] = {0};
    for (unsigned kind = 0; kind < 2; ++kind) {
        program(64);

        for (unsigned i = 0; i < 20; ++i) {
            uint8_t bytes[] = {0xc0, kind && !(i & 1) ? 127 : 64};
            LARGE_INTEGER start = now();
            tulip_win_midi_route(bytes, 2);
            double cost = elapsed_us(start);
            total[kind] += cost;
            if (cost > maximum[kind]) maximum[kind] = cost;
            assert(snapshot().preset == bytes[1] && snapshot().recall_result == NOJU_RECALL_OK);
            render(1);
        }
    }
    printf("Live user recall us mean/max: same %.2f/%.2f alternating %.2f/%.2f\n",
           total[0]/20, maximum[0], total[1]/20, maximum[1]);
    chord(false);
    render(230);
    assert(!audible_block());
    program(0);
    puts("PASS: unified selector, named Save and MIDI programs");
    puts("PASS: user preset save, reset, selection and Windows storage");
}

// After joining the worker this thread is the sole control owner. Drive
// each publication explicitly. No LVGL timer runs between Save and MIDI.
static noju_control_snapshot service_view(void) {
    noju_control_request request;
    assert(modula_noju_view_take_request(&request) && request.token);
    win_noju_submit(&request);
    win_noju_service();
    for (unsigned i = 0; i < 2000 && snapshot().saving; ++i) {
        Sleep(1);
        win_noju_service();
    }
    noju_control_snapshot state = snapshot();
    assert(!state.saving);
    assert(state.acknowledged == request.token && !state.invalid_request);
    return state;
}

static void test_save_master(void) {
    lv_obj_t *save = find_widget(lv_screen_active(), &lv_button_class, 477, 32);
    assert(save && !lv_obj_has_state(save, LV_STATE_DISABLED));
    // An outstanding MASTER edit used to leave a bright but inert Save.
    lv_indev_t *device = lv_indev_get_next(NULL);
    pointer_at(device, 770, 36, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 770, 36, LV_INDEV_STATE_RELEASED);
    lv_obj_send_event(save, LV_EVENT_CLICKED, NULL);
    assert(!modula_noju_view_key("Pending", 0));
    noju_control_snapshot ack = service_view();
    assert(!ack.master && lv_obj_has_state(save, LV_STATE_DISABLED));
    lv_obj_send_event(save, LV_EVENT_CLICKED, NULL);
    assert(!modula_noju_view_key("Blocked", 0));
    modula_noju_view_sync(&ack);
    assert(!lv_obj_has_state(save, LV_STATE_DISABLED));
    pointer_at(device, 919, 32, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 919, 32, LV_INDEV_STATE_RELEASED);
    ack = service_view();
    modula_noju_view_sync(&ack);
    assert(ack.master == 100 && !lv_obj_has_state(save, LV_STATE_DISABLED));
    render(2);
    puts("PASS: Save waits for MASTER acknowledgement");
}

static HANDLE held_lock, unlock_render;
static DWORD WINAPI hold_render(void *unused) {
    (void)unused;
    amy_grab_render_lock();
    SetEvent(held_lock);
    assert(WaitForSingleObject(unlock_render, 5000) == WAIT_OBJECT_0);
    amy_release_render_lock();
    return 0;
}

// Owner thread joined. Drive the real CC route and service after RX is quiet.
static void test_noise_cc(void) {
    assert(win_midi_channel() == 14);
    held_lock = CreateEvent(NULL, FALSE, FALSE, NULL);
    unlock_render = CreateEvent(NULL, FALSE, FALSE, NULL);
    uint8_t cc[] = {0xbd, 2, 127};
    for (unsigned i = 0; i < 2; ++i) {
        HANDLE holder = CreateThread(NULL, 0, hold_render, NULL, 0, NULL);
        assert(holder && WaitForSingleObject(held_lock, 2000) == WAIT_OBJECT_0);
        cc[2] = 76;
        tulip_win_midi_route(cc, 3);
        cc[2] = i ? 0 : 127;
        tulip_win_midi_route(cc, 3);
        for (unsigned j = 0; j < 4; ++j) {
            win_noju_service();
            assert(win_noju_retry_pending());
        }
        join(unlock_render, holder);
        win_noju_service();
        assert(!win_noju_retry_pending());
        assert(snapshot().values[NOJU_PARAM_NOISE-1] == (i ? 0 : 5));
    }
    cc[2] = 127;
    tulip_win_midi_route(cc, 3);
    uint8_t program[] = {0xcd, 0};
    tulip_win_midi_route(program, 2);
    win_noju_service();
    assert(!win_noju_retry_pending() && !snapshot().values[NOJU_PARAM_NOISE-1]);
    CloseHandle(held_lock);
    CloseHandle(unlock_render);
    puts("PASS: Noise CC2 latest target, four render refusals, zero and recall fence");
}

static void test_save_then_midi(void) {
    uint8_t select[] = {0xcd, 127};
    assert(win_midi_channel() == 14);
    for (int fail = 1; fail >= 0; --fail) {
        select[1] = 127;
        tulip_win_midi_route(select, 2);
        noju_control_snapshot state = snapshot();
        modula_noju_view_sync(&state);
        assert(state.preset == 127 && !strcmp(state.name, "Midnight"));
        // Drain the preceding Program Change before targeting Save publication.
        assert(win_noju_stop(2000));
        assert(win_noju_started());
        state = snapshot();
        modula_noju_view_sync(&state);
        edit(NOJU_PARAM_TONE_A_SUSTAIN, 70);
        state = service_view();
        modula_noju_view_sync(&state);
        assert(state.edited && state.values[20] == 70);
        if (fail) test_save_master();
        click_at(477, 32);
        assert(modula_noju_view_key("New name", 0));
        click_at(925, 116);
        click_at(925, 116);
        InterlockedExchange(&fail_catalog, fail);
        noju_control_snapshot saved = service_view();
        InterlockedExchange(&fail_catalog, 0);
        assert(saved.storage_result == (fail ? PRESET_IO : PRESET_OK));
        assert(saved.edited == !!fail);
        select[1] = 0;
        tulip_win_midi_route(select, 2);
        state = snapshot();
        assert(state.midi && state.preset == NOJU_PRESET_INIT && state.acknowledged == saved.acknowledged);
        modula_noju_view_sync(&state);
        const char *message = fail ? "Save failed. Check storage." : "Preset saved.";
        fprintf(stderr, "Save/MIDI fail=%d token=%u storage=%d latest=%d visible=%d\n",
                fail, saved.acknowledged, saved.storage_result, state.storage_result, has_label(message));
        assert(state.storage_result == saved.storage_result && has_label(message));
        check_readback(&state);
        // Another MIDI state retains the token, without consuming Save twice.
        select[1] = 1;
        tulip_win_midi_route(select, 2);
        state = snapshot();
        assert(state.acknowledged == saved.acknowledged && state.preset == NOJU_PRESET_BASS);
        modula_noju_view_sync(&state);
        assert(has_label(message) == !!fail);
        noju_entry disk_entry;
        modula_noju_entry(127, &disk_entry);
        assert(disk_entry.status == PRESET_OK && !strcmp(disk_entry.name, fail ? "Midnight" : "New name"));
        edit(NOJU_PARAM_TONE_A_LEVEL, 23);
        state = service_view();
        modula_noju_view_sync(&state);
        assert(state.acknowledged != saved.acknowledged && state.edited && state.values[2] == 23);
        assert(!has_label(message));
        select[1] = 127;
        tulip_win_midi_route(select, 2);
        state = snapshot();
        modula_noju_view_sync(&state);
        assert(!has_label(message) && !strcmp(state.name, disk_entry.name));
        assert(state.values[20] == (fail ? 80 : 70));
    }
    puts("PASS: Save completion survives MIDI before LVGL read");
}

static void replay_pedal(bool paced) {
    double max_render = 0, max_route = 0;
    unsigned blocks = 0, messages = 0;
    LARGE_INTEGER start, held = now();
    uint8_t sequence[][3] = {{0x9d,60,100}, {0xbd,64,127}, {0x8d,60,0}, {0xbd,64,0}};
    unsigned render_allocations = 0, high_water = 0;
    for (unsigned cycle = 0; cycle < 10; ++cycle) {
        for (unsigned i = 0; i < 4; ++i) {
            start = now();
            tulip_win_midi_route(sequence[i], 3);
            double route = elapsed_us(start);
            if (route > max_route) max_route = route;
            ++messages;
            if (amy_global.delta_qsize > high_water) high_water = amy_global.delta_qsize;
            assert(instrument_idle() == (i == 3));
            for (unsigned j = 0; j < 5; ++j) {
                start = now();
                LONG before = allocations;
                render(1);
                render_allocations += allocations - before;
                double cost = elapsed_us(start);
                if (cost > max_render) max_render = cost;
                ++blocks;
                if (paced) Sleep(5);
            }
            if (i == 2) assert(audible_block());
        }
    }
    render(400);
    assert(!audible_block());
    printf("Async paced=%d %.1f ms MIDI %u peak %.2f us blocks %u peak %.2f us queue %u malloc %ld render %u\n",
           paced, elapsed_us(held)/1000, messages, max_route, blocks, max_render, high_water,
           allocations, render_allocations);
}

// The control owner thread has joined. Drive the real control and MIDI entry points
// in a single deterministic order while only the storage thread is blocked.
static void test_async_save(void) {
    win_midi_request_panic();
    win_midi_service_channel();
    uint8_t init[] = {0xcd, 0};
    tulip_win_midi_route(init, 2);
    render(32);
    assert(snapshot().preset == NOJU_PRESET_INIT && instrument_idle() && !audible_block());
    assert(win_noju_stop(2000));
    DWORD handles_before, handles_active, handles_after;
    assert(GetProcessHandleCount(GetCurrentProcess(), &handles_before));
    assert(win_noju_started());
    assert(GetProcessHandleCount(GetCurrentProcess(), &handles_active));
    printf("Async bytes session=%u job=%u snapshot=%u\n", (unsigned)sizeof(preset_session),
           (unsigned)sizeof(preset_job), (unsigned)sizeof(noju_control_snapshot));
    InterlockedExchange(&allocation_thread, (LONG)GetCurrentThreadId());
    InterlockedExchange(&allocations, 0);
    replay_pedal(false);
    InterlockedExchange(&allocation_thread, 0);
    for (unsigned race = 0; race < 2; ++race) {
        noju_control_request change = {.token = 400, .edits = 4, .values = {[2] = 31 + race}};
        win_noju_submit(&change);
        win_noju_service();
        noju_control_snapshot prior = snapshot();
        assert(prior.edited);
        writing = CreateEvent(NULL, TRUE, FALSE, NULL);
        resume_write = CreateEvent(NULL, TRUE, FALSE, NULL);
        assert(writing && resume_write);
        noju_control_request save = {.operation = NOJU_SAVE, .token = 500 + race, .recall = 64,
            .name = "Captured", .generation = prior.generation, .source_revision = prior.revision,
            .overwrite = true};
        InterlockedExchange(&allocation_thread, (LONG)GetCurrentThreadId());
        InterlockedExchange(&allocations, 0);
        LARGE_INTEGER start = now();
        win_noju_submit(&save);
        win_noju_service();
        double submit = elapsed_us(start);
        assert(WaitForSingleObject(writing, 2000) == WAIT_OBJECT_0);
        assert(storage_thread && storage_thread != GetCurrentThreadId());
        assert(snapshot().saving && snapshot().edited && snapshot().preset == prior.preset);
        assert(!strcmp(snapshot().users[0].name, prior.users[0].name));
        save.token = 600;
        win_noju_submit(&save);
        win_noju_service();
        assert(snapshot().storage_result == PRESET_BUSY && snapshot().acknowledged == 600);
        if (!race) {
            assert(!allocations);
            replay_pedal(true);
            change.values[2] = 35;
            win_noju_submit(&change);
            win_noju_service();
            assert(snapshot().values[2] == 35 && snapshot().saving);
            printf("Async Save submit %.2f us\n", submit);
        } else {
            uint8_t program[] = {0xcd, 3};
            tulip_win_midi_route(program, 2);
            assert(snapshot().preset == NOJU_PRESET_PAD && snapshot().saving);
            assert(!win_noju_stop(10));
            assert(modula_module_deactivate() == MODULA_MODULE_DEACTIVATE_FAILED);
        }
        printf("Async control/render malloc calls %ld\n", allocations);
        InterlockedExchange(&allocation_thread, 0);
        SetEvent(resume_write);
        if (race) assert(win_noju_stop(2000));
        else for (unsigned i = 0; i < 2000 && snapshot().saving; ++i) {
            Sleep(1);
            win_noju_service();
        }
        noju_control_snapshot state = snapshot();
        assert(!state.saving && state.save_completed == 500 + race && state.save_result == PRESET_OK);
        assert(!strcmp(state.users[0].name, "Captured"));
        if (race) assert(state.preset == NOJU_PRESET_PAD && !state.edited);
        else {
            assert(state.preset == 64 && state.edited && state.values[2] == 35);
            change.values[2] = 31;
            win_noju_submit(&change);
            win_noju_service();
            assert(!snapshot().edited);
        }
        CloseHandle(writing);
        CloseHandle(resume_write);
        writing = resume_write = NULL;
        storage_thread = 0;
    }
    assert(GetProcessHandleCount(GetCurrentProcess(), &handles_after));
    printf("Async handles before/active/after %lu/%lu/%lu\n", handles_before, handles_active, handles_after);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_noju_current_preset() == NOJU_PRESET_PAD);
    assert(modula_noju_program(64) == NOJU_RECALL_OK);
    unsigned value;
    assert(modula_noju_get_parameter(NOJU_PARAM_TONE_A_LEVEL, &value) && value == 32);
    puts("PASS: asynchronous Save, edited reference, MIDI switch, retained stop and restart");
}

static void test_midi_storage(const preset_store *store) {
    assert(modula_noju_program(0) == NOJU_RECALL_OK);
    render(40);
    assert(!audible_block() && instrument_idle());
    midi_settings persisted = {.channel = 14};
    assert(midi_settings_write(disk, &persisted));
    LARGE_INTEGER start = now();
    assert(win_midi_load_settings(store, owner_wake) == win_midi_channel());
    printf("MIDI settings startup %.2f us, value %u bytes\n", elapsed_us(start), (unsigned)sizeof(persisted));
    DWORD before, active, after;
    assert(GetProcessHandleCount(GetCurrentProcess(), &before));
    assert(win_noju_started());
    assert(GetProcessHandleCount(GetCurrentProcess(), &active));
    writing = CreateEvent(NULL, TRUE, FALSE, NULL);
    resume_write = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(writing && resume_write);
    settings_barrier = true;
    InterlockedExchange(&allocation_thread, (LONG)GetCurrentThreadId());
    InterlockedExchange(&allocations, 0);
    start = now();
    win_midi_request_channel(0);
    win_midi_service_channel();
    win_noju_service();
    double submit = elapsed_us(start);
    assert(!allocations && win_midi_channel() == 0);
    assert(WaitForSingleObject(writing, 2000) == WAIT_OBJECT_0 && storage_thread != GetCurrentThreadId());
    puts("MIDI settings stalled, paced replay");
    replay_pedal(true);
    InterlockedExchange(&allocation_thread, 0);
    win_midi_request_panic();
    win_midi_service_channel();
    assert(!audible_block());
    noju_control_request edit = {.edits = 4, .values = {[2] = 34}, .token = 800};
    win_noju_submit(&edit);
    win_noju_service();
    noju_control_snapshot state = snapshot();
    assert(state.edited);
    noju_control_request save = {.operation = NOJU_SAVE, .token = 801, .recall = 64,
        .generation = state.generation, .source_revision = state.revision,
        .name = "Independent", .overwrite = true};
    win_noju_submit(&save);
    win_noju_service();
    assert(snapshot().saving);
    uint8_t program[] = {0xcd, 3};
    tulip_win_midi_route(program, 2);
    assert(snapshot().preset == NOJU_PRESET_PAD && snapshot().saving);
    noju_control_request revert = {.operation = NOJU_RESET, .recall = NOJU_PRESET_PAD, .token = 802};
    win_noju_submit(&revert);
    win_noju_service();
    assert(snapshot().recall_result == NOJU_RECALL_OK && !win_midi_channel());
    for (unsigned c = 1; c <= 16; ++c) {
        win_midi_request_channel(c);
        win_midi_service_channel();
        win_noju_service();
        assert(win_midi_channel() == c);
    }
    assert(snapshot().saving && !win_noju_stop(10));
    SetEvent(resume_write);
    assert(win_noju_stop(2000));
    assert(settings_count == 2 && first_channel == 0 && win_midi_channel() == 16);
    state = snapshot();
    assert(state.save_completed == 801 && state.save_result == PRESET_OK && state.preset == NOJU_PRESET_PAD);
    CloseHandle(writing);
    CloseHandle(resume_write);
    writing = resume_write = NULL;
    storage_thread = 0;
    settings_barrier = false;
    assert(GetProcessHandleCount(GetCurrentProcess(), &after));
    assert(midi_settings_load(disk, &persisted) == PRESET_OK && persisted.channel == 16 && !persisted.id[0]);
    assert(modula_noju_program(64) == NOJU_RECALL_OK && !strcmp(modula_noju_name(), "Independent"));
    printf("MIDI settings submit %.2f us, handles %lu/%lu/%lu, writes %u\n", submit, before, active, after, settings_count);
    puts("PASS: MIDI settings coalesce across stalled storage, Save, Program Change, Revert and PANIC");
}

static void test_invalid_requests(void) {
    const noju_control_request bad[] = {
        {.edits = 1 | NOJU_MASTER_EDIT, .master = 256, .values = {23}},
        {.edits = NOJU_MASTER_EDIT, .master = -1},
        {.edits = UINT32_C(1) << 31},
        {.operation = 99, .recall = NOJU_PRESET_PAD},
        {.operation = NOJU_RESET, .recall = NOJU_PRESET_PAD},
        {.operation = NOJU_SAVE, .recall = NOJU_PRESET_INIT},
        {.recall = 128, .edits = NOJU_MASTER_EDIT, .master = 1},
        {.recall = NOJU_PRESET_PAD, .edits = 1, .values = {37}},
        {.edits = 5, .values = {37, 0, 65536 + 20}},
        {.edits = 5, .values = {INT32_MIN, 0, 32}},
        {.edits = (1u << 14) | (1u << 10), .values = {[14] = NOJU_WAVE_SINE, [10] = 91}}
    };
    win_noju_submit(NULL);
    assert(!win_noju_read(0, NULL));
    for (unsigned i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i) {
        noju_control_snapshot prior = snapshot();
        unsigned queued = amy_global.delta_qsize;
        win_noju_submit(&bad[i]);
        win_noju_service();
        noju_control_snapshot s = snapshot();
        assert(s.revision != prior.revision && s.invalid_request);
        assert(s.recall_result == NOJU_RECALL_INVALID && s.storage_result == PRESET_INVALID);
        assert(!memcmp(prior.values, s.values, sizeof(s.values)));
        assert(prior.master == s.master && prior.preset == s.preset && prior.edited == s.edited);
        assert(amy_global.delta_qsize == queued);
        noju_control_request good = {.edits = NOJU_MASTER_EDIT, .master = prior.master};
        win_noju_submit(&good);
        win_noju_service();
        noju_control_snapshot next = snapshot();
        assert(next.revision != s.revision && !next.invalid_request && next.master == prior.master);
        render(2); // Consume the valid master event before idle-only recall.
        assert(amy_global.delta_qsize == queued);
    }
}

static void test_input_and_pixels(void) {
    assert(!check_dim_xywh(2, 2, UINT16_MAX, 1));
    assert(!check_dim_xywh(2, 2, 1, UINT16_MAX));
    assert(!check_dim_xywh(1, 1, 0, 1) && !check_dim_xywh(1, 1, 1, 0));
    assert(check_dim_xywh(0, 0, H_RES, V_RES));
    const unsigned x = H_RES - 2, y = V_RES - 1;
    uint8_t pair[] = {19, ALPHA}, out[] = {1, 2};
    display_set_bg_pixel_pal(x + 1, y, 23);
    display_set_bg_bitmap_raw(x, y, 2, 1, pair);
    display_get_bg_bitmap_raw(x, y, 2, 1, out);
    assert(out[0] == 19 && out[1] == 23);
    display_set_bg_bitmap_raw(x + 1, y, 2, 1, pair);
    display_get_bg_bitmap_raw(x, y + 1, 2, 1, out);
    assert(out[0] == 19 && out[1] == 23 && display_get_bg_pixel_pal(x + 1, y) == 23);
    display_invert_bg(x, y, 2, 1);
    assert(display_get_bg_pixel_pal(x, y) == 236 && display_get_bg_pixel_pal(x + 1, y) == 232);
    display_set_bg_pixel_pal(x, y, ALPHA);
    display_bg_bitmap_blit(x, y, 2, 1, 0, 0);
    assert(display_get_bg_pixel_pal(0, 0) == ALPHA);
    display_bg_bitmap_blit(x, y, 2, 1, UINT16_MAX, 0);
    display_bg_bitmap_blit(x, y, 2, 1, H_RES - 1, 0);
    assert(display_get_bg_pixel_pal(H_RES - 1, 0) == ALPHA);
    assert(display_get_bg_pixel_pal(0, 0) == ALPHA);
    display_set_bg_pixel(0, 0, 255, 0, 0);
    display_bg_bitmap_blit_alpha(x, y, 2, 1, 0, 0);
    assert(display_get_bg_pixel_pal(0, 0) == 224 && display_get_bg_pixel_pal(1, 0) == 232);
    uint8_t rgba[] = {0,0,0,0, 0,255,0,255}, r, g, b;
    display_set_bg_bitmap_rgba(0, 0, 2, 1, rgba);
    display_get_bg_pixel(1, 0, &r, &g, &b);
    assert(!r && g == 255 && !b && display_get_bg_pixel_pal(0, 0) == 224);
    display_get_bg_pixel(H_RES, 0, &r, &g, &b);
    assert(!r && !g && !b && !display_get_bg_pixel_pal(0, V_RES));
    display_reset_bg();

    // Exercise the last sprite pair and the touch marker at the same ID.
    extern uint8_t spriteno_activated;
    uint8_t row[H_RES];
    display_load_sprite_rgba(SPRITE_RAM_BYTES - 2, 2, rgba);
    assert(sprite_ram[SPRITE_RAM_BYTES - 2] == ALPHA && sprite_ram[SPRITE_RAM_BYTES - 1] == 28);
    display_load_sprite_raw(SPRITE_RAM_BYTES - 1, 2, pair);
    assert(sprite_ram[SPRITE_RAM_BYTES - 1] == 28);
    display_load_sprite_raw(0, 2, pair);
    spriteno_activated = SPRITES;
    for (unsigned s = SPRITES - 2; s < SPRITES; ++s) {
        sprite_vis[s] = SPRITE_IS_SPRITE;
        sprite_w_px[s] = sprite_h_px[s] = 1;
    }
    display_bounce_empty(row, 0, H_RES, NULL);
    assert(row[0] == 19 && collide_mask_get(30, 31) && collide_mask_get(31, 30));
    assert(!collide_mask_get(29, 31) && collide_mask_get(31, 31));
    sprite_vis[30] = 0;
    last_touch_x[0] = last_touch_y[0] = 0;
    touch_held = 1;
    display_bounce_empty(row, 0, H_RES, NULL);
    assert(collision_bitfield[62] == 1);
    touch_held = 0;
    display_reset_sprites();
    assert(!collide_mask_get(30, 31) && !collision_bitfield[62]);

    for (unsigned i = 0; i < 26; ++i) {
        assert(scan_ascii(KEY_A + i, 0) == 'a' + i);
        assert(scan_ascii(KEY_A + i, KMOD_LSHIFT) == 'A' + i);
        assert(scan_ascii(KEY_A + i, KMOD_RCTRL) == 1 + i);
    }
    for (unsigned i = 0; i < 10; ++i) {
        assert(scan_ascii(KEY_1 + i, 0) == "1234567890"[i]);
        assert(scan_ascii(KEY_1 + i, KMOD_RSHIFT) == "!@#$%^&*()"[i]);
    }
    const uint8_t keys[] = {KEY_ENTER, KEY_ESC, KEY_BACKSPACE, KEY_TAB, KEY_UP, KEY_DOWN,
                            KEY_LEFT, KEY_RIGHT, KEY_PAGEUP, KEY_PAGEDOWN, KEY_SPACE};
    const uint32_t expected[] = {LV_KEY_ENTER, LV_KEY_ESC, LV_KEY_BACKSPACE, LV_KEY_NEXT,
        LV_KEY_UP, LV_KEY_DOWN, LV_KEY_LEFT, LV_KEY_RIGHT, LV_KEY_PREV, LV_KEY_NEXT, 0};
    for (unsigned i = 0; i < sizeof(keys); ++i)
        assert(keycode_to_ctrl_key(scan_ascii(keys[i], 0)) == expected[i]);
    key_remaps[MAX_KEY_REMAPS - 1] = (key_remap){KEY_A, KMOD_LCTRL, '!'};
    assert(scan_ascii(KEY_A, KMOD_LCTRL) == '!' && last_held_modifier == KMOD_LCTRL);
    key_remaps[MAX_KEY_REMAPS - 1] = (key_remap){0};
    assert(scan_ascii(KEY_A, KMOD_LCTRL) == 1 && !scan_ascii(255, 0));
    puts("PASS: RGB332 bounds, transparency and keyboard navigation");
}

int main(void) {
    assert(QueryPerformanceFrequency(&frequency));
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS) == 0);
    assert(display_init());
    test_input_and_pixels();
    assert(native_lvgl_init(false));
    lv_tick_set_cb(NULL);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *preset = find_widget(lv_screen_active(), &lv_dropdown_class, 345, 30);
    assert(preset && lv_obj_has_state(preset, LV_STATE_DISABLED));
    const char *waiting = lv_dropdown_get_text(preset);
    assert(waiting && !strcmp(waiting, "Unavailable"));

    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = 0;
    config.platform.multithread = 0;
    config.features.default_synths = 0;
    config.features.startup_bleep = 0;
    assert(amy_core_init(config) == AMY_OK);
    wchar_t temp[MAX_PATH], directory[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, temp);
    assert(n && n < MAX_PATH - 40);
    swprintf(directory, MAX_PATH, L"%lsmodula-presets-%lu-%llu", temp, GetCurrentProcessId(), GetTickCount64());
    assert(CreateDirectoryW(directory, NULL));
    disk = native_preset_store(directory);
    static const preset_store timed = {timed_read, timed_write};
    modula_noju_storage(&timed);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    owner_wake = CreateEvent(NULL, FALSE, FALSE, NULL);
    owner_stop = CreateEvent(NULL, TRUE, FALSE, NULL);
    render_stop = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(owner_wake && owner_stop && render_stop);
    win_noju_bind_wake(owner_wake);
    win_midi_bind_control(owner_wake);
    assert(modula_noju_save_named(65, "Bad A") == PRESET_OK);
    assert(modula_noju_save_named(66, "Bad B") == PRESET_OK);
    unsigned original[NOJU_CONTROL_COUNT];
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i)
        assert(modula_noju_get_parameter(i + 1, &original[i]));
    assert(modula_noju_save_named(67, "Warm Keys") == PRESET_OK);
    assert(modula_noju_recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    assert(win_noju_started());
    test_invalid_requests();
    HANDLE owner = CreateThread(NULL, 0, control_owner, NULL, 0, NULL);
    assert(owner);
    frame();
    lv_obj_update_layout(lv_screen_active());
    for (unsigned i = 0; i < 32 && lv_obj_has_state(control_widget(NOJU_PARAM_TONE_A_LEVEL),
                                                        LV_STATE_DISABLED); ++i) frame();
    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_A_LEVEL), LV_STATE_DISABLED));
    assert(!lv_obj_has_state(preset, LV_STATE_DISABLED) && !strcmp(lv_dropdown_get_text(preset), ""));
    assert(visible_value(NOJU_PARAM_TONE_A_LEVEL) == 30);
    lv_indev_t *device = lv_indev_get_next(NULL);
    lv_indev_set_read_cb(device, pointer_read);
    const unsigned attacks[] = {12, 7, 3, 480};
    test_user_presets();
    for (noju_preset_id id = NOJU_PRESET_INIT; id <= NOJU_PRESET_PAD; ++id) {
        noju_control_snapshot factory = pick_preset(id);
        assert(factory.preset == id && factory.recall_result == NOJU_RECALL_OK && !factory.edited);
        assert(factory.values[NOJU_PARAM_TONE_A_ATTACK_MS - 1] == attacks[id - NOJU_PRESET_INIT]);
    }
    assert(pick_preset(NOJU_PRESET_INIT).preset == NOJU_PRESET_INIT);
    uint32_t revision = snapshot().revision;
    amy_grab_render_lock();
    edit(NOJU_PARAM_TONE_A_LEVEL, 33);
    edit(NOJU_PARAM_NOISE, 3);
    frame();
    noju_control_snapshot state = await_owner(revision);
    assert(state.results[NOJU_PARAM_TONE_A_LEVEL - 1] == NOJU_PARAM_BUSY);
    assert(visible_value(NOJU_PARAM_TONE_A_LEVEL) == 30);
    for (int retry = 0; retry < 3; ++retry) {
        frame();
        state = await_owner(state.revision);
        assert(state.results[NOJU_PARAM_TONE_A_LEVEL - 1] == NOJU_PARAM_BUSY);
    }
    amy_release_render_lock();
    frame();
    state = await_owner(state.revision);
    frame();
    assert(state.values[NOJU_PARAM_TONE_A_LEVEL - 1] == 33);
    assert(visible_value(NOJU_PARAM_TONE_A_LEVEL) == 33);
    assert(visible_value(NOJU_PARAM_NOISE) == 3);
    amy_grab_render_lock();
    edit(NOJU_PARAM_NOISE, 5);
    lv_obj_t *noise = control_widget(NOJU_PARAM_NOISE);
    lv_slider_set_value(noise, 0, LV_ANIM_OFF);
    lv_obj_send_event(noise, LV_EVENT_RELEASED, NULL);
    for (int n = 0; n < 4; ++n) {
        frame();
        state = await_owner(state.revision);
        assert(state.results[NOJU_PARAM_NOISE - 1] == NOJU_PARAM_BUSY);
        assert(visible_value(NOJU_PARAM_NOISE) == 3);
    }
    amy_release_render_lock();
    frame();
    state = await_owner(state.revision);
    frame();
    assert(!visible_value(NOJU_PARAM_NOISE));
    puts("PASS: Noise slider release to zero after four render refusals");
    assert(state.edited && has_label("Preset edited"));
    edit(NOJU_PARAM_TONE_A_LEVEL, 30);
    assert(!accept_batch().edited && !has_label("Preset edited"));
    lv_refr_now(NULL);
    flushed_pixels = 0;
    lv_display_t *display = lv_display_get_default();
    lv_display_add_event_cb(display, count_flush, LV_EVENT_FLUSH_START, NULL);
    edit(NOJU_PARAM_TONE_A_DETUNE, 20);
    assert(accept_batch().values[NOJU_PARAM_TONE_A_DETUNE - 1] == 70);
    lv_refr_now(NULL);
    assert(flushed_pixels && flushed_pixels < H_RES * V_RES / 10);
    printf("Single accepted slider edit: %u pixels through the partial flush callback\n", flushed_pixels);
    lv_display_remove_event_cb_with_user_data(display, count_flush, NULL);

    pointer_at(device, 770, 36, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 770, 36, LV_INDEV_STATE_RELEASED);
    assert(accept_batch().master == 0);
    pointer_at(device, 919, 32, LV_INDEV_STATE_PRESSED);
    pointer_at(device, 919, 32, LV_INDEV_STATE_RELEASED);
    assert(accept_batch().master == 100);
    render(1);

    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_A_CUTOFF_HZ), LV_STATE_DISABLED));
    assert(!lv_obj_has_state(control_widget(NOJU_PARAM_TONE_A_PULSE_WIDTH), LV_STATE_DISABLED));
    edit(NOJU_PARAM_TONE_A_CUTOFF_HZ, 2000);
    edit(NOJU_PARAM_TONE_A_PULSE_WIDTH, 32);
    edit(NOJU_PARAM_TONE_A_LEVEL, 31);
    state = accept_batch();
    assert(state.results[NOJU_PARAM_TONE_A_CUTOFF_HZ - 1] == NOJU_PARAM_OK);
    assert(state.results[NOJU_PARAM_TONE_A_PULSE_WIDTH - 1] == NOJU_PARAM_OK);
    assert(state.values[NOJU_PARAM_TONE_A_CUTOFF_HZ - 1] == 2000);
    assert(state.values[NOJU_PARAM_TONE_A_PULSE_WIDTH - 1] == 32);
    assert(state.edited && has_label("Preset edited"));
    state = pick_preset(NOJU_PRESET_INIT); // Re-selecting the current preset clears edits.
    assert(state.preset == NOJU_PRESET_INIT && state.recall_result == NOJU_RECALL_OK && !state.edited);
    assert(!has_label("Preset edited"));
    assert(pick_preset(NOJU_PRESET_PAD).preset == NOJU_PRESET_PAD);
    assert(visible_value(NOJU_PARAM_TONE_B_CUTOFF_HZ) == 2300);
    lv_obj_t *curve = find_widget(lv_screen_active(), &lv_line_class, 755, 127);
    assert(curve);
    int32_t sustain_y = lv_line_get_points(curve)[2].y;
    edit(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_PULSE);
    edit(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_PULSE);
    state = accept_batch();
    assert(state.values[NOJU_PARAM_TONE_A_WAVEFORM - 1] == NOJU_WAVE_PULSE);
    assert(state.values[NOJU_PARAM_TONE_B_WAVEFORM - 1] == NOJU_WAVE_PULSE);

    const int requested[] = {
        30, 70, 32, 26, 3600, 4200, 95, 90, -8, 8, 32, 68,
        -2, 2, NOJU_WAVE_PULSE, NOJU_WAVE_PULSE, 30, 42, 131, 132, 46, 65, 310, 360, 3,
    };
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) edit(i + 1, requested[i]);
    assert(lv_line_get_points(curve)[2].y == sustain_y);
    state = accept_batch();
    assert(lv_line_get_points(curve)[2].y > sustain_y);
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        if (state.results[i] != NOJU_PARAM_OK)
            fprintf(stderr, "Idle batch parameter %u returned %u\n", i + 1, (unsigned)state.results[i]);
        assert(state.results[i] == NOJU_PARAM_OK);
        assert(visible_value(i + 1) == requested[i]);
    }
    render(40);
    assert(pick_preset(NOJU_PRESET_PAD).preset == NOJU_PRESET_PAD);
    test_active_sliders();
    test_midi_input_view();
    test_midi_channels();
    join(owner_stop, owner);
    test_noise_cc();
    test_save_then_midi();
    test_async_save();
    test_midi_storage(&timed);
    assert(win_noju_stop(2000));
    // Slot 068 predates the session and shares its name with another sound.
    assert(modula_noju_program(67) == NOJU_RECALL_OK && modula_noju_current_preset() == 67);
    assert(!strcmp(modula_noju_name(), "Warm Keys"));
    for (unsigned i = 0; i < NOJU_CONTROL_COUNT; ++i) {
        unsigned value;
        assert(modula_noju_get_parameter(i + 1, &value) && value == original[i]);
    }
    puts("PASS: previous slot, name and parameters preserved across Save and restart");
    printf("Storage total %u reads %.2f us, %u writes %.2f us\n", reads, read_us, writes, write_us);
    win_midi_bind_control(NULL);
    CloseHandle(owner_stop);
    CloseHandle(owner_wake);
    CloseHandle(render_stop);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    for (unsigned key = 0; key <= 128; key = key == 0 ? 1 : key < 7 ? key + 2 : key == 7 ? 126 : key + 1) {
        wchar_t path[MAX_PATH];
        swprintf(path, MAX_PATH, L"%ls\\p4e4f4a55-%03u", directory, key);
        assert(DeleteFileW(path));
    }
    wchar_t settings_path[MAX_PATH];
    swprintf(settings_path, MAX_PATH, L"%ls\\%hs", directory, MIDI_SETTINGS_FILE);
    assert(DeleteFileW(settings_path));
    assert(RemoveDirectoryW(directory));
    lv_deinit();
    display_teardown();
    SDL_Quit();
    puts("PASS: 25 widgets, preset readback/recall, six held voices, rejected edits and final convergence");
    return 0;
}
