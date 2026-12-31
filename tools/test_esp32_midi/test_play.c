/* SPDX-License-Identifier: MIT */
/* Link the actual R11 adapter, owner, ingress and shared views to the
 * Windows renderer. Drive host event boundaries without wall-clock USB. */
#include <assert.h>
#include <stdio.h>
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "modula/module.h"

static HANDLE wake_event, blocked, resume;
#define xTaskGetCurrentTaskHandle() wake_event
#define portTICK_PERIOD_MS 1
#define pdMS_TO_TICKS(t) (t)
#define pdPASS 1
#define xTaskNotify(t, n, a) SetEvent(t)
#ifdef NOJU_SOUND_TRIAL
static unsigned fake_ms, generated;
#define xTaskGetTickCount() fake_ms
#else
#define xTaskGetTickCount() GetTickCount()
#endif
#define vTaskDelay(t) Sleep(t)
#define native_preset_store memory_store
#define xSemaphoreCreateMutexStatic(s) ((s)->pending = TRUE, (s))
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *s) { return s; }
int xSemaphoreGive(SemaphoreHandle_t s) { return s->pending = TRUE; }
int xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks) {
    if (ticks && ticks != pdMS_TO_TICKS(1500)) assert(s->pending);
    int result = s->pending;
    s->pending = FALSE;
    return result;
}

#include "modula_ui/noju_view.h"
#include "esp_heap_caps.h"
#define MALLOC_CAP_INTERNAL 4u
#define MALLOC_CAP_8BIT 8u
static unsigned heap_reads;
static size_t heap_caps_get_total_size(uint32_t caps) {
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) ||
           caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ++heap_reads;
    return caps & MALLOC_CAP_INTERNAL ? 320 * 1024 : 8 * 1048576;
}
static size_t heap_caps_get_free_size(uint32_t caps) {
    return heap_caps_get_total_size(caps) / 2;
}
static size_t heap_caps_get_minimum_free_size(uint32_t caps) {
    assert(caps == (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    ++heap_reads;
    return 0;
}
static void sync_at_barrier(const noju_control_snapshot *state);
#define modula_noju_view_sync sync_at_barrier
#include "native_play.c"
#undef modula_noju_view_sync
#include "native_usb_midi.c"
#define MAKERFABS
#define TULIP4_R11
#include "native_trs_midi.c"

static bool allow_hold = true;
bool native_ui_hold_inside(int x1, int y1, int x2, int y2) {
    return allow_hold && x1 <= x2 && y1 <= y2;
}
static esp_err_t ui_fault;
esp_err_t native_ui_fault(void) { return ui_fault; }

esp_err_t modula_platform_report_startup(modula_startup_check check, esp_err_t result) {
    assert(check && (result == ESP_OK || (check == MODULA_STARTUP_DISPLAY && result == ui_fault)));
    return result;
}

static struct { char key[24]; uint8_t bytes[128]; size_t size; } records[6];
static bool fail_write;
static unsigned midi_writes;

static preset_result read_file(const char *key, uint8_t *bytes, size_t cap, size_t *n) {
    for (unsigned i = 0; i < 6; ++i) {
        if (strcmp(records[i].key, key)) continue;
        assert(records[i].size <= cap);
        memcpy(bytes, records[i].bytes, *n = records[i].size);
        return PRESET_OK;
    }
    return PRESET_EMPTY;
}

static bool write_file(const char *key, const uint8_t *bytes, size_t size) {
    if (!strcmp(key, MIDI_SETTINGS_FILE)) ++midi_writes;
    if (key[0] == 'p' && blocked) {
        SetEvent(blocked);
        assert(WaitForSingleObject(resume, 8000) == WAIT_OBJECT_0);
    }
    if (fail_write) return false;
    for (unsigned i = 0; i < 6; ++i) {
        if (records[i].key[0] && strcmp(records[i].key, key)) continue;
        assert(size <= sizeof(records[i].bytes) && strlen(key) < sizeof(records[i].key));
        strcpy(records[i].key, key);
        memcpy(records[i].bytes, bytes, records[i].size = size);
        return true;
    }
    abort();
}
const preset_store memory_store = {read_file, write_file};

static void cycle(void) {
    for (int i = 0; play_service(); ++i) assert(i < 16);
    assert(service(play_usb_command()));
}
static void packet(int status_byte, int a, int b) {
    assert(in_flight);
    uint8_t bytes[] = {status_byte >> 4, status_byte, a, b};
    memcpy(buffer.data_buffer, bytes, 4);
    buffer.actual_num_bytes = 4;
    buffer.callback(&buffer);
    assert(service(play_usb_command()));
}
static bool audible(void) {
    const int16_t *pcm = amy_simple_fill_buffer();
    assert(pcm);
    for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)
        if (pcm[i] < -8 || pcm[i] > 8) return true;
    return false;
}
static void connect_usb(void) {
    event(&(usb_host_client_event_msg_t){.event = USB_HOST_CLIENT_EVENT_NEW_DEV, .new_dev.address = 3}, NULL);
    assert(service(play_usb_command()));
}
static void assign(void) {
    connect_usb();
    cycle();
    assert(present && status.requested_port != USB_PORT && !submitted);
    assert(!select_input(scan - 1, 0) && select_input(scan, 0));
    cycle();
    assert(flushing);
    packet(0x90, 64, 120);
    assert(!audible() && submitted && status.active_state == MODULA_MIDI_ACTIVE);
}
#ifdef NOJU_SOUND_TRIAL
void sound_probe_report(void) {} // No FreeRTOS runtime counters on the host.
void sound_probe_midi(const uint8_t *msg) {
    assert(msg[0] == (generated < 6 ? 0x90 : 0x80));
    assert(msg[2] == (generated < 6 ? 97 : 0));
    ++generated;
}

static void check_gesture(void) {
    assert(play_start());
    cycle();
    assign();
    packet(0x90, 55, 110);
    cycle();
    packet(0x80, 55, 0);
    cycle();
    assert(play_trial_active() && published.preset == NOJU_PRESET_COPPER);
    for (fake_ms = 5; fake_ms <= 10500; fake_ms += 5) {
        cycle();
        bool sound = audible();
        if (fake_ms == 1000) assert(sound && generated == 6);
        if (fake_ms == 3000) assert(published.values[NOJU_PARAM_TONE_A_CUTOFF_HZ - 1] == 5100);
    }
    assert(!play_trial_active() && play_trial_steps() == 200 && generated == 12);
    assert(counts.received == 2 && !counts.rx_dropped && !counts.rx_errors);
    for (int i = 0; i < 100; ++i) audible();
    assert(!audible());
    puts("PASS: USB trigger, six voices, timed sweeps and release");
}
#endif

static void edit_level(unsigned value) {
    owner_submit(&(noju_control_request){.token = 13, .edits = 4, .values = {[2] = value}});
    cycle();
    assert(published.edited);
}
static void save(unsigned token) {
    owner_submit(&(noju_control_request){.token = token, .operation = NOJU_SAVE, .recall = 64,
        .name = "R11", .overwrite = true, .generation = generation, .source_revision = published.revision});
    cycle();
}

/* Drive the real main owner from the notification boundary. Hardware
 * releases are counted in order; the USB task runs synchronously. */
#include "native_audio.h"
#include "../../tulip/esp32s3/native_storage.h"
static const char *scenario;
static unsigned releases, reads;
static bool test_case(const char *name) { return !strcmp(scenario, name); }
static void touch(lv_indev_t *input, lv_indev_data_t *data) {
    (void)input;
    data->state = LV_INDEV_STATE_RELEASED;
    ++reads;
}

static void disconnect_input(void) {
    event(&(usb_host_client_event_msg_t){.event = USB_HOST_CLIENT_EVENT_DEV_GONE,
          .dev_gone.dev_hdl = device}, NULL);
}

static void enqueue(const uint8_t *data, unsigned n) {
    assert(rx_len + n <= sizeof(rx) && queued < 16);
    memcpy(rx + rx_len, data, n);
    rx_len += n;
    notices[queued++].type = UART_DATA;
    schedule_relay();
}
#define MIDI(...) enqueue((uint8_t[]){__VA_ARGS__}, sizeof((uint8_t[]){__VA_ARGS__}))

static HANDLE held_lock, unlock_render;
static DWORD WINAPI hold_render(void *unused) {
    (void)unused;
    amy_grab_render_lock();
    SetEvent(held_lock);
    assert(WaitForSingleObject(unlock_render, 5000) == WAIT_OBJECT_0);
    amy_release_render_lock();
    return 0;
}

static void test_noise_input(bool trs) {
    held_lock = CreateEvent(NULL, FALSE, FALSE, NULL);
    unlock_render = CreateEvent(NULL, FALSE, FALSE, NULL);
    uint8_t cc[] = {0xb0, 2, 127};
    for (unsigned i = 0; i < 2; ++i) {
        HANDLE holder = CreateThread(NULL, 0, hold_render, NULL, 0, NULL);
        assert(holder && WaitForSingleObject(held_lock, 2000) == WAIT_OBJECT_0);
        cc[2] = 76;
        if (trs) { MIDI(0xb0, 2, cc[2]); } else packet(0xb0, 2, cc[2]);
        cc[2] = i ? 0 : 127;
        if (trs) { MIDI(0xb0, 2, cc[2]); } else packet(0xb0, 2, cc[2]);
        for (unsigned j = 0; j < 4; ++j) {
            cycle();
            assert(play_control_pending());
        }
        SetEvent(unlock_render);
        assert(WaitForSingleObject(holder, 2000) == WAIT_OBJECT_0);
        CloseHandle(holder);
        cycle();
        assert(!play_control_pending());
        assert(published.values[NOJU_PARAM_NOISE-1] == (i ? 0 : 5));
    }
    CloseHandle(held_lock);
    CloseHandle(unlock_render);
    printf("PASS: R11 %s Noise CC2, four render refusals then zero\n", trs ? "TRS" : "USB");
}

static void chord(void) {
    MIDI(0x90, 55, 100, 57, 100, 59, 100, 60, 100, 62, 100, 64, 100, 0xb0, 64, 127,
         0x90, 55, 0, 57, 0, 59, 0, 60, 0, 62, 0, 64, 0);
    cycle();
    for (unsigned i = 0; i < 6; ++i) audible();
    assert(audible());
}

void start_touch(lv_indev_t *input);
void pump_touch(lv_indev_t *input);
void assert_touch_empty(void);

static void publish_touch(int x, int y, bool pressed) {
    assert(native_ui_publish_touch(x, y, pressed) == ESP_OK);
    if (modula_noju_view_loading()) assert_touch_empty();
}

// Deterministic producer interleaving just before LVGL consumes the ACK.
// On 3757693d this is after the drain snapshot, while still LOADING.
static enum arrival { NONE, TAP, HOLD, CUT, STOP_HOLD } inject_touch;
static void sync_at_barrier(const noju_control_snapshot *state) {
    if (inject_touch) {
        assert(modula_noju_view_loading() && state && state->acknowledged);
        int x = inject_touch == CUT ? 980 : inject_touch == STOP_HOLD ? 735 : 426;
        int y = inject_touch == STOP_HOLD ? 580 : 30;
        publish_touch(x, y, true);
        if (inject_touch == TAP || inject_touch == CUT)
            publish_touch(x, y, false);
        inject_touch = NONE;
    }
    modula_noju_view_sync(state);
}

static void point(lv_indev_t *input, int x, int y, bool pressed) {
    lv_obj_update_layout(lv_screen_active());
    lv_obj_update_layout(lv_layer_top());
    publish_touch(x, y, pressed);
    pump_touch(input);
}

static void tap(lv_indev_t *input, int x) {
    point(input, x, 30, true);
    lv_tick_inc(15);
    point(input, x, 30, false);
}

static void check_ack(lv_indev_t *input, enum arrival arrival) {
    uint32_t ack = published.acknowledged;
    inject_touch = arrival;
    exchange(NULL);
    assert(!inject_touch && !modula_noju_view_loading());
    pump_touch(input); // next display pass, after READY
    if (arrival == HOLD || arrival == STOP_HOLD) {
        int x = arrival == HOLD ? 426 : 735, y = arrival == HOLD ? 30 : 580;
        lv_tick_inc(650);
        point(input, x, y, true);
        assert_touch_empty(); // still held after ACK
        point(input, x, y, false);
    }
    exchange(NULL);
    if (pending.token || play_stopping())
        fprintf(stderr, "Unexpected action after ACK %u: arrival=%d load=%u stop=%d\n",
                (unsigned)ack, arrival, pending.recall, play_stopping());
    assert(!pending.token && !play_stopping() && !modula_noju_view_loading());
    assert(published.acknowledged == ack);
    if (arrival == CUT) assert(play_usb_command().hold);
}

static unsigned flushes;
static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    assert(area && pixels);
    ++flushes;
    lv_display_flush_ready(display);
}

static void check_dense(lv_indev_t *input) {
    // 18 bytes per 256 frames at 44.1 kHz = 3100.78 bytes/s on the
    // simulated wire. Wall times measure host work, without pacing sleeps.
    static uint32_t buffer_pixels[1024 * 32];
    lv_display_t *display = lv_display_get_default();
    lv_display_set_buffers(display, buffer_pixels, NULL, sizeof(buffer_pixels), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    lv_refr_now(NULL);
    MIDI(0x90, 55, 100, 57, 100, 59, 100, 60, 100, 62, 100, 64, 100, 0xb0, 64, 127);
    cycle();
    for (int i = 0; i < 8; ++i) audible();
    assert(audible());
    LARGE_INTEGER freq, start, loading, drawn, ack, ready, render, end;
    QueryPerformanceFrequency(&freq);
    double total[5] = {0}, maximum[5] = {0};
    unsigned late = 0, received = counts.received;
    for (unsigned i = 0; i < 512; ++i) {
        bool load = i % 8 == 0;
        unsigned target = (published.cursor + 1) % PRESET_COUNT;
        if (load) {
            unsigned before = flushes;
            QueryPerformanceCounter(&start);
            tap(input, 426);
            QueryPerformanceCounter(&loading);
            assert(modula_noju_view_loading());
            exchange(NULL);
            QueryPerformanceCounter(&drawn);
            assert(flushes > before && pending.token);
        }
        if (i == 255) {
            MIDI(0x80,55,0, 0x80,57,0, 0x80,59,0, 0x80,60,0, 0x80,62,0, 0x80,64,0);
        } else {
            MIDI(0xb0,32,0, 0xb0,0,0, 0xb0,32,0, 0xb0,0,0, 0xb0,32,0, 0xb0,0,0);
        }
        uint32_t token = pending.token;
        assert(!play_service());
        QueryPerformanceCounter(&ack);
        if (load) {
            assert(published.acknowledged == token && published.cursor == target);
            assert(published.preset == (target < NOJU_FACTORY_COUNT ? target + 1 : NOJU_PRESET_INIT));
            exchange(NULL);
            assert(!modula_noju_view_loading());
            lv_refr_now(NULL);
            QueryPerformanceCounter(&ready);
        }
        QueryPerformanceCounter(&render);
        assert(audible());
        QueryPerformanceCounter(&end);
        if (i == 255) assert(!key_sources[55] && !key_sources[64]);
        for (unsigned k = load ? 0 : 4; k < 5; ++k) {
            LONGLONG ticks = k == 4 ? end.QuadPart - render.QuadPart :
                (k == 0 ? loading : k == 1 ? drawn : k == 2 ? ack : ready).QuadPart - start.QuadPart;
            double us = 1e6 * ticks / freq.QuadPart;
            total[k] += us;
            if (us > maximum[k]) maximum[k] = us;
            if (k == 4 && us > 1e6 * AMY_BLOCK_SIZE / AMY_SAMPLE_RATE) ++late;
        }
    }
    assert(counts.received - received == 3072 && !counts.rx_errors && !counts.rx_dropped);
    MIDI(0xb0, 64, 0);
    cycle();
    for (unsigned i = 0; i < 500; ++i) audible();
    assert(!audible());
    printf("Dense TRS 3072 RX, loss=0, late=%u/512, host us mean/max loading/flush/ack/ready/render", late);
    for (unsigned i = 0; i < 5; ++i) printf(" %.2f/%.2f", total[i] / (i == 4 ? 512 : 64), maximum[i]);
    puts("");
}

static void check_pointer(void) {
    lv_init();
    assert(lv_display_create(1024, 600) && play_create_ui() && play_start());
    cycle();
    exchange(NULL);
    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    start_touch(input);
    lv_point_t location = {270, 30};
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *selector = lv_indev_search_obj(lv_screen_active(), &location);
    assert(selector && lv_obj_check_type(selector, &lv_dropdown_class));
    lv_point_t corner = {960, 580};
    lv_obj_t *version = lv_indev_search_obj(lv_screen_active(), &corner);
    assert(version && lv_obj_check_type(version, &lv_label_class));
    assert(!strncmp(lv_label_get_text(version), "MODULA v", 8));
    lv_area_t stop_area, version_area;
    lv_obj_get_click_area(stop_label, &stop_area);
    lv_obj_get_click_area(version, &version_area);
    assert(stop_area.x2 < version_area.x1);
    assert(!heap_reads);
    point(input, 960, 580, true);
    point(input, 960, 580, false);
    lv_obj_update_layout(lv_screen_active());
    point(input, 426, 30, true); // Dismiss only, even if held on +.
    lv_tick_inc(600);
    point(input, 426, 30, true);
    point(input, 426, 30, false);
    assert(!modula_noju_view_loading() && !play_stopping());
    assert(heap_reads == 5);
    chord();
    point(input, 426, 30, true);
    lv_indev_reset(input, NULL);
    point(input, 426, 30, false);
    assert(lv_dropdown_get_selected(selector) == 0);
    // A second contact is already queued behind the selecting release.
    // Close and discard it before the owner even sees the load.
    publish_touch(426, 30, true);
    publish_touch(426, 30, false);
    publish_touch(735, 580, true);
    pump_touch(input);
    assert(modula_noju_view_loading() && !pending.token);
    assert_touch_empty();
    publish_touch(980, 30, true); // drag into PANIC is not a fresh press
    publish_touch(980, 30, false);
    assert(!play_usb_command().hold);
    for (int i = 0; i < 64; ++i) {
        publish_touch(426, 30, true);
        publish_touch(426, 30, false);
    }
    assert(!native_ui_get_status().touch_overflows);
    exchange(NULL);
    assert(modula_noju_view_loading() && lv_obj_has_state(selector, LV_STATE_DISABLED));
    uint32_t token = pending.token;
    assert(token);
    for (int i = 0; i < 16; ++i) {
        tap(input, 426);
        tap(input, 142);
        tap(input, 270);
        tap(input, 800);
        exchange(NULL);
        assert(pending.token == token && !lv_dropdown_is_open(selector));
    }
    owner_program(3);
    exchange(NULL);
    assert(modula_noju_view_loading() && published.acknowledged != token);
    cycle();
    assert(published.cursor == 1 && published.acknowledged == token);
    MIDI(0xc0, 4);
    cycle();
    check_ack(input, TAP);
    printf("Rapid taps + MIDI: cursor=%u sound=%u\n", (unsigned)lv_dropdown_get_selected(selector),
           (unsigned)published.preset - 1);
    fflush(stdout);
    assert(lv_dropdown_get_selected(selector) == 4 && published.preset == 5);
    assert(!inject_touch && !pending.token && !modula_noju_view_loading() && published.master == 100);
    unsigned slot = 4;
    for (int direction = 1; direction >= -1; direction -= 2) {
        for (int i = 0; i < 128; ++i) {
            tap(input, direction > 0 ? 426 : 142);
            slot = (slot + direction + 128) % 128;
            assert(lv_dropdown_get_selected(selector) == slot);
            exchange(NULL);
            assert(pending.token && pending.recall == slot);
            uint32_t request = pending.token;
            cycle();
            assert(published.acknowledged == request);
            check_ack(input, i % 2 ? TAP : HOLD);
            assert(lv_dropdown_get_selected(selector) == slot);
            assert((unsigned)published.preset == (slot < 16 ? slot + 1 : NOJU_PRESET_INIT));
            if (slot >= 16) {
                char expected[16];
                snprintf(expected, sizeof(expected), "%03u  EMPTY", slot + 1);
                assert(strstr(lv_label_get_text(lv_obj_get_child(selector, 0)), expected));
            }
            audible();
        }
    }
    tap(input, 404); tap(input, 448); tap(input, 120);
    assert(lv_dropdown_get_selected(selector) == 5);
    exchange(NULL);
    cycle();
    exchange(NULL);
    assert(published.preset == 6 && lv_dropdown_get_selected(selector) == 5);
    MIDI(0xc0, 7);
    cycle();
    exchange(NULL);
    assert(lv_dropdown_get_selected(selector) == 7);
    publish_touch(426, 30, true);
    publish_touch(426, 30, false);
    publish_touch(980, 30, true);
    publish_touch(980, 30, false);
    pump_touch(input);
    assert_touch_empty();
    assert(play_usb_command().hold); // preserve a queued PANIC when closing
    cycle();
    exchange(NULL);
    tap(input, 980);
    assert(play_usb_command().hold && modula_noju_view_loading());
    point(input, 735, 580, true);
    lv_tick_inc(650);
    cycle();
    exchange(NULL);
    point(input, 735, 580, true);
    lv_tick_inc(650);
    point(input, 735, 580, true);
    point(input, 735, 580, false);
    assert(!play_stopping() && !modula_noju_view_loading());
    tap(input, 426);
    exchange(NULL);
    pending.recall = PRESET_COUNT; // force a terminal rejection
    cycle();
    check_ack(input, STOP_HOLD);
    assert(published.invalid_request && !modula_noju_view_loading() && lv_dropdown_get_selected(selector) == 8);
    tap(input, 426);
    exchange(NULL);
    assert(play_quiesce(false) && play_drain());
    exchange(NULL);
    assert(!modula_noju_view_loading());
    assert(play_start());
    cycle();
    exchange(NULL);
    assert(published.invalid_request && published.cursor == 8 && !pending.token);
    play_panic();
    cycle();
    assert(!audible());
    assert(select_input(scan, TRS_PORT));
    cycle();
    // Exercise the wire values independently of the circular touch walk.
    unsigned received = counts.received;
    // End on the original sound to preserve the dense test's envelope sequence.
    unsigned initial = published.cursor;
    for (unsigned i = 1; i <= PRESET_COUNT; ++i) {
        unsigned program = (initial + i) % PRESET_COUNT;
        MIDI(0xc0, program);
        cycle();
        exchange(NULL);
        assert(published.midi && published.cursor == program && !modula_noju_view_loading());
        assert(lv_dropdown_get_selected(selector) == program);
        assert(published.preset == (program < NOJU_FACTORY_COUNT ? program + 1 : NOJU_PRESET_INIT));
        char title[48];
        snprintf(title, sizeof(title), "%03u  %s", program + 1,
                 program < NOJU_FACTORY_COUNT ? modula_noju_preset_name(program + 1) : "EMPTY");
        assert(!strcmp(lv_label_get_text(lv_obj_get_child(selector, 0)), title));
    }
    assert(counts.received - received == PRESET_COUNT && !counts.rx_errors && !counts.rx_dropped);
    puts("PASS: TRS programs 0-127 and titles 001-128");
    check_dense(input);
    // A full TRS fragment still services the UI before the next batch.
    uint8_t burst[64];
    memset(burst, 0xf8, sizeof(burst));
    tap(input, 426);
    exchange(NULL);
    token = pending.token;
    enqueue(burst, sizeof(burst));
    assert(play_service() && rx_len == 32 && token && published.acknowledged == token);
    cycle();
    exchange(NULL);
    assert(!pending.token && !modula_noju_view_loading() && !counts.rx_dropped);
#ifdef MODULA_PLAY_WRITES
    owner_program(63);
    edit_level(32);
    exchange(NULL);
    blocked = CreateEvent(NULL, TRUE, FALSE, NULL);
    resume = CreateEvent(NULL, TRUE, FALSE, NULL);
    save(900);
    assert(WaitForSingleObject(blocked, 2000) == WAIT_OBJECT_0);
    exchange(NULL);
    assert(published.saving && !modula_noju_view_loading());
    tap(input, 426); // the Save target is busy
    exchange(NULL);
    assert(modula_noju_view_loading() && pending.recall == 64);
    cycle();
    exchange(NULL);
    assert(published.saving && published.navigation == NAV_ERROR && published.cursor == 64 &&
           published.preset == NOJU_PRESET_INIT && !modula_noju_view_loading());
    tap(input, 426);
    exchange(NULL);
    token = pending.token;
    // Complete Save before the load, without acknowledging that load.
    SetEvent(resume);
    assert(preset_worker_take(2000));
    finish_job();
    exchange(NULL);
    assert(modula_noju_view_loading() && published.save_completed == 900 && published.acknowledged != token);
    storage.stopping = true; // both target and fallback refuse
    cycle();
    storage.stopping = false;
    check_ack(input, HOLD);
    assert(!modula_noju_view_loading() && published.navigation == NAV_FAILED &&
           published.recall_result == NOJU_RECALL_BUSY && published.acknowledged == token);
    tap(input, 142);
    exchange(NULL);
    cycle();
    exchange(NULL);
    assert(published.preset == 64 && !strcmp(published.name, "R11") && published.navigation == NAV_OK);
    storage.status[1] = users[1].status = PRESET_CORRUPT;
    tap(input, 426);
    exchange(NULL);
    cycle();
    check_ack(input, TAP);
    assert(published.cursor == 65 && published.navigation == NAV_INVALID && published.preset == NOJU_PRESET_INIT);
    CloseHandle(blocked);
    CloseHandle(resume);
    blocked = resume = NULL;
#else
    assert(published.read_only && !records[0].size);
#endif
    tap(input, 426);
    exchange(NULL);
    cycle();
    check_ack(input, CUT);
    cycle();
    assert(!audible());
    puts("PASS: native touch ACK boundary");
    point(input, 735, 580, true);
    lv_tick_inc(20);
    point(input, 735, 580, false);
    assert(!play_stopping());
    allow_hold = false;
    point(input, 735, 580, true);
    lv_tick_inc(600);
    point(input, 735, 580, true);
    point(input, 735, 580, false);
    assert(!play_stopping());
    allow_hold = true;
    point(input, 735, 580, true);
    lv_tick_inc(600);
    point(input, 735, 580, true);
    assert(play_stopping());
    puts("PASS: pointer navigation");
}

static void request_stop(void) {
    assert(trs_token && !present);
    if (test_case("ui_fault")) {
        chord();
        ui_fault = ESP_FAIL;
        return;
    }
    if (test_case("trs") || fail_delete || test_case("uninstall")) chord();
    assert(!play_stopping());
    if (test_case("transfer") || test_case("before") || test_case("during") || test_case("release") || test_case("task_wait")) {
        assign();
        packet(0x90, 64, 100);
        cycle();
        audible();
        assert(in_flight && audible());
        if (test_case("before")) disconnect_input();
    }
    exchange(NULL);
    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(input, touch);
    lv_indev_read(input);
    assert(reads == 1);
    lv_obj_send_event(stop_label, LV_EVENT_LONG_PRESSED, NULL);
    assert(play_stopping() && play_usb_command().hold && !play_usb_command().token);
    assert(!strcmp(lv_label_get_text(stop_label), "Stopping..."));
    lv_indev_read(input);
    assert(reads == 2 && !select_input(scan, -1));
    lv_obj_update_layout(lv_layer_top());
    assert(lv_indev_search_obj(lv_layer_top(), &(lv_point_t){970, 20}) == stop_label);
    assert(lv_indev_search_obj(lv_layer_top(), &(lv_point_t){50, 20}) == stop_label);
    assert(lv_indev_search_obj(lv_layer_top(), &(lv_point_t){510, 350}) == stop_label);
    select_channel(channel == 1 ? 2 : 1);
    assert(desired == channel && service(play_usb_command()) && !freed);
}

amy_err_t native_audio_stop(void) {
    assert(!releases++ && !audible() && play_usb_command().stop && !deleted);
    if (in_flight) {
        assert(service(play_usb_command()) && !freed && in_flight);
        assert(gone || flushing);
        if (test_case("during")) disconnect_input();
        if (test_case("task_wait")) return AMY_OK; // No completion before the owner deadline.
        buffer.callback(&buffer);
        assert(!in_flight && !audible());
        fail_release = test_case("release");
    }
    run(NULL);
    return AMY_OK;
}
bool native_ui_shutdown(void) { assert(releases++ == 1 && released); return true; }
int modula_storage_unmount(modula_storage_volume v) {
    assert(releases++ == (v == MODULA_STORAGE_USER ? 2u : 3u));
    return 0;
}
esp_err_t modula_platform_shutdown(void) { assert(releases++ == 4); return ESP_OK; }

#define MODULA_NATIVE_AUDIO
#define MODULA_PLAYABLE
#define AMY_ESP_ERR_DRIVER_STATE (-90)
#define native_audio_release_attempts() 0
#define native_audio_get_state() NATIVE_AUDIO_RUNNING
#define native_audio_recover() AMY_OK
#define native_audio_first_fault() 0
#define native_audio_start(...) AMY_OK
#define amy_esp_audio_fault() AMY_OK
#define xTaskNotifyWait(a,b,c,d) ((void)(c), assert((d) == portMAX_DELAY), request_stop())
#define uxTaskGetStackHighWaterMark(t) 0
#define modula_platform_ready() true
#define modula_platform_init() ESP_OK
#define modula_platform_cleanup_failed_startup() ESP_OK
#define modula_storage_mount(v) ((void)(v), 0)
#define native_ui_startup(q) ESP_OK
#define native_ui_get_status() ((native_ui_status){0})
#define vTaskSuspend(t) abort()
#include "native_main.c"

static void check_stop(const char *name) {
    scenario = name;
    fail_delete = test_case("trs_delete");
    grouped = test_case("grouped");
    missing = test_case("missing");
    if (grouped || missing || test_case("deferred")) free_result = ESP_ERR_NOT_FINISHED;
    if (test_case("uninstall")) uninstall_result = ESP_ERR_INVALID_STATE;
    lv_init();
    assert(lv_display_create(1024, 600) && play_create_ui());
    own_audio();
    bool ok = released;
    printf("%s: flags=%#x pumps=%u uninstalls=%u result=%#x usb=%d\n",
           scenario, (unsigned)lib_flags, pumps, uninstalls, (unsigned)uninstall_result, ok);
    fflush(stdout);
    bool early = test_case("task_wait") || fail_release;
    bool failure = early || missing || test_case("uninstall");
    assert(ok == !failure && deleted == 1 && installed == fail_delete);
    failure |= fail_delete;
    assert(releases == (failure ? 1u : 5u));
    assert(deregistrations == !early && uninstalls == (!early && !missing));
    assert(pumps == (early ? 0u : missing || test_case("deferred") ? 2u : 1u));
    assert(!lib_flags && in_flight == test_case("task_wait") && (transfer != NULL) == in_flight);
    assert(claimed == early && (device != NULL) == early && (client != NULL) == early);
    assert(freed == (test_case("transfer") || test_case("before") || test_case("during") || fail_release));
    if (failure) {
        exchange(NULL);
        lv_indev_read(lv_indev_get_next(NULL));
        lv_obj_send_event(stop_label, LV_EVENT_LONG_PRESSED, NULL);
        assert(!play_usb_command().hold && reads == 3 && !strcmp(lv_label_get_text(stop_label), "STOP failed"));
    }
    assert(!wake_task);
    puts(ui_fault ? "PASS: UI fault" : "PASS: Hold STOP");
}

static void check_trs(bool missing_driver) {
    fail_install = missing_driver;
    lv_init();
    assert(lv_display_create(1024, 600) && play_create_ui());
    assert(play_start());
    cycle();
    exchange(NULL);
    assert(!present && !audible() && !select_input(scan, USB_PORT));
    if (missing_driver) {
        assert(!trs_ready && !trs_token && !select_input(scan, TRS_PORT) && !polls);
        assign();
        packet(0x90, 60, 110);
        cycle();
        audible();
        assert(audible());
        play_panic();
        cycle();
        assert(!audible() && !polls && trs_midi_stop() && !deleted);
        puts("PASS: TRS unavailable, explicit USB only");
        return;
    }
    assert(status.active_port == TRS_PORT && trs_token && !play_usb_command().token);
    for (int i = 0; i < 100; ++i) cycle();
    assert(!counts.received && !counts.disconnects);
    ResetEvent(wake_event);
    schedule_relay();
    assert(!rx_stats.wakes && WaitForSingleObject(wake_event, 0) == WAIT_TIMEOUT);
    MIDI(0x90, 60);
    assert(rx_stats.wakes == 1 && WaitForSingleObject(wake_event, 0) == WAIT_OBJECT_0);
    cycle();
    assert(!audible());
    MIDI(0xf8, 100, 64, 110);
    cycle();
    audible();
    assert(audible() && counts.received == 2 && key_sources[64] && key_sources[60]);
    MIDI(60, 0, 64, 0);
    cycle();
    assert(!key_sources[60] && !key_sources[64]);
    play_panic();
    cycle();
    assert(!audible());
    MIDI(0x9f, 61, 110, 0xf0, 1, 2, 0xf7, 0xf8, 0xb0, 7, 0, 0xe0, 1, 64);
    cycle();
    assert(!audible() && !counts.rx_errors);
    test_noise_input(true);
    MIDI(0xb0, 0, 1, 0xc0, 3);
    cycle();
    assert(published.preset == NOJU_PRESET_INIT);
    MIDI(0xb0, 0, 0, 0xc0, 3);
    cycle();
    assert(published.preset == NOJU_PRESET_PAD);
    MIDI(0xc0, 16, 64, 127);
    cycle();
    assert(published.preset == NOJU_PRESET_INIT && published.cursor == 127);
    MIDI(0xc0, 0);
    cycle();
    for (int i = 1; i <= 16; ++i) {
        select_channel(i);
        cycle();
        assert(!audible());
        MIDI(0x90 + i - 1, 63, 110);
        cycle();
        audible();
        assert(audible());
    }
    select_channel(0);
    cycle();
    MIDI(0x9f, 63, 100, 0x90, 63, 100, 0x8f, 63, 0);
    cycle();
    assert(key_sources[63] == 1);
    play_panic();
    cycle();
    assert(!audible());
    chord();
    LARGE_INTEGER start, end, freq;
    QueryPerformanceFrequency(&freq);
    uint32_t initial_wakes = rx_stats.wakes;
    LONGLONG control = 0;
    QueryPerformanceCounter(&start);
    for (int i = 0; i < 256; ++i) {
        LARGE_INTEGER arrival, serviced;
        QueryPerformanceCounter(&arrival);
        MIDI(0xf8);
        MIDI(0xb0, 32, 0);
        assert(WaitForSingleObject(wake_event, 0) == WAIT_OBJECT_0);
        cycle();
        QueryPerformanceCounter(&serviced);
        control += serviced.QuadPart - arrival.QuadPart;
        if (!(i % 32)) edit_level(31 + i / 32);
        exchange(NULL);
        audible();
    }
    QueryPerformanceCounter(&end);
    assert(audible() && !counts.rx_errors && !counts.rx_dropped);
    assert(rx_stats.wakes - initial_wakes == 256);
    printf("TRS simulated event to control: %.2f us, 512 events, 256 wakes, idle=0\n",
           1e6 * control / freq.QuadPart / 256);
    printf("TRS six voices: 256 blocks %u frames, %.2f us/block, losses=0\n",
           (unsigned)AMY_BLOCK_SIZE, 1e6 * (end.QuadPart - start.QuadPart) / freq.QuadPart / 256);
    // No cable signal. Inactivity must not force a disconnect.
    for (int i = 0; i < 100; ++i) cycle();
    assert(audible() && !counts.disconnects);
    play_panic();
    cycle();
    assert(!audible());
    int faults[] = {UART_FIFO_OVF, UART_BUFFER_FULL, UART_FRAME_ERR, UART_PARITY_ERR, UART_BREAK, -1, -2};
    for (unsigned i = 0; i < sizeof(faults) / sizeof(*faults); ++i) {
        chord();
        uint32_t previous = trs_token;
        MIDI(0x90, 70, 110);
        if (faults[i] == -1) queued = 16;
        else if (faults[i] == -2) fail_read = true;
        else notices[queued++].type = faults[i];
        assert(play_service());
        fail_read = false;
        cycle();
        assert(!audible() && previous != trs_token);
        MIDI(71, 100);
        cycle();
        assert(!audible());
    }
    assert(counts.rx_errors == 4 && counts.rx_dropped == 3);
    assert(rx_stats.fifo == 1 && rx_stats.ring == 1 && rx_stats.queue == 1 && rx_stats.read == 1 &&
           rx_stats.frame == 1 && rx_stats.parity == 1 && rx_stats.breaks == 1);
    ResetEvent(wake_event);
    notices[queued++].type = UART_BREAK;
    schedule_relay();
    assert(WaitForSingleObject(wake_event, 0) == WAIT_OBJECT_0);
    assert(play_service() && rx_stats.breaks == 2);
    cycle();
    inject = true;
    assert(play_service() && !queued && rx_len == 1);
    cycle();
    assert(!rx_len);
    uint8_t clocks[64];
    memset(clocks, 0xf8, sizeof(clocks));
    enqueue(clocks, sizeof(clocks));
    assert(play_service());
    assert(rx_len == 32 && !audible());
    cycle();
    assert(!rx_len && !audible());
    chord();
    MIDI(0x90, 69, 100);
    assign();
    assert(!audible() && !trs_token);
    MIDI(0x90, 69, 100);
    packet(0x90, 63, 120);
    cycle();
    audible();
    assert(audible() && !key_sources[69]);
    assert(select_input(scan, TRS_PORT));
    cycle();
    assert(!audible() && !rx_len && flushing);
    packet(0x90, 65, 100); // USB completion after the switch
    cycle();
    assert(!audible());
    chord();
    disconnect_input();
    packet(0x90, 65, 100);
    cycle();
    assert(audible() && status.active_port == TRS_PORT);
    assert(select_input(scan, UNASSIGNED));
    cycle();
    assert(!audible() && !trs_token && !play_usb_command().token);
    MIDI(0x90, 70, 100);
    assert(select_input(scan, TRS_PORT));
    cycle();
    assert(!audible() && !rx_len);
    chord();
    assert(play_quiesce(false) && !audible() && play_drain());
    MIDI(0x90, 71, 100);
    assert(play_start());
    cycle();
    assert(!audible() && status.active_port == UNASSIGNED);
    assert(select_input(scan, TRS_PORT));
    cycle();
    assert(!audible());
    chord();
    fail_flush = true;
    play_panic();
    cycle();
    assert(rx_stats.flush == 1 && !trs_ready && !audible() && !trs_token && !select_input(scan, TRS_PORT));
    assert(play_quiesce(true) && play_drain() && trs_midi_stop());
    puts("PASS: TRS framing, six voices, faults, switching, silence and restart");
}

static lv_obj_t *at(int x, int y) {
    lv_obj_update_layout(lv_screen_active());
    return lv_indev_search_obj(lv_screen_active(), &(lv_point_t){x, y});
}

static void touch_midi(lv_indev_t *input, int x, int y) {
    point(input, x, y, true);
    lv_tick_inc(15);
    point(input, x, y, false);
}

static void check_menu(void) {
    lv_init();
    assert(lv_display_create(1024, 600) && play_create_ui() && play_start());
    cycle();
    exchange(NULL);
    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    start_touch(input);
    lv_obj_t *under = at(520, 145);
    tap(input, 575);
    lv_obj_t *row = at(520, 145);
    assert(row && row != under && !lv_obj_has_flag(row, LV_OBJ_FLAG_SCROLL_ON_FOCUS));
    touch_midi(input, 941, 82);
    exchange(NULL);
    assert(at(520, 145) == row && !command.hold);
    touch_midi(input, 520, 207); // Active TRS
    assert(at(520, 145) == under && !command.hold);
    tap(input, 575);
    refresh(); // Stale revision, reject synchronously.
    touch_midi(input, 520, 145);
    assert(at(520, 145) == row && !command.hold);
    exchange(NULL);
    touch_midi(input, 520, 145);
    assert(command.hold && status.result == MODULA_MIDI_CHANGE_PENDING);
    touch_midi(input, 520, 207);
    assert(status.requested_port == UNASSIGNED);
    cycle();
    exchange(NULL);
    assert(at(520, 145) == under && status.active_port == UNASSIGNED);
    tap(input, 575);
    touch_midi(input, 520, 207);
    point(input, 426, 30, true); // Dismiss over the next-preset button.
    point(input, 426, 30, false);
    assert(!modula_noju_view_loading() && at(520, 145) == under);
    touch_midi(input, 960, 580);
    lv_obj_t *shield = at(426, 30);
    cycle();
    exchange(NULL);
    assert(status.active_port == TRS_PORT && at(426, 30) == shield);
    touch_midi(input, 426, 30);
    assert(at(426, 30) != shield && !modula_noju_view_loading());
    assert(play_quiesce(true) && play_drain() && trs_midi_stop());
    puts("PASS: MIDI menu refresh, active, rejection, acknowledgement and late reply");
}

// Each invocation starts a fresh process. Only the MM record crosses boots.
static void preference_boot(const char *test, const char *path) {
    bool blank = !strcmp(test, "blank");
    bool legacy = !strcmp(test, "legacy");
    bool early = !strcmp(test, "early");
    bool none = !strcmp(test, "none");
    bool serial = !strcmp(test, "trs");
    bool rejected = !strcmp(test, "rejected");
    bool error = !strcmp(test, "error");
    if (!blank) {
        FILE *file = fopen(path, "rb");
        assert(file);
        strcpy(records[0].key, MIDI_SETTINGS_FILE);
        records[0].size = fread(records[0].bytes, 1, sizeof(records[0].bytes), file);
        assert(records[0].size == 12 && !fclose(file));
    }
    play_init();
    assert(modula_module_load(0) == MODULA_MODULE_OK && modula_module_activate() == MODULA_MODULE_OK);
    lv_init();
    assert(lv_display_create(1024, 600) && play_create_ui());
    if (early) connect_usb();
    assert(play_start());
    cycle();
    exchange(NULL);
    assert(channel == (blank ? 1 : 16) && !midi_writes);
    unsigned writes = 0;
    if (rejected) {
        assert(trs_token && preferred_source == MIDI_R11_TRS);
        connect_usb();
        assert(select_input(scan, USB_PORT));
        cycle();
        uint32_t stale = play_usb_command().token;
        assert(stale && flushing);
        event(&(usb_host_client_event_msg_t){.event = USB_HOST_CLIENT_EVENT_DEV_GONE,
                                             .dev_gone.dev_hdl = device}, NULL);
        play_usb_armed(stale);
        cycle();
        assert(preferred_source == MIDI_R11_TRS && status.active_port == UNASSIGNED);
    } else if (blank || legacy || serial) {
        assert(trs_token && status.active_port == TRS_PORT);
        assert(preferred_source == (serial ? MIDI_R11_TRS : MIDI_R11_DEFAULT));
        if (blank) select_channel(16);
        else assign();
        cycle();
        writes = 1;
    } else if (none) {
        assert(preferred_source == MIDI_R11_UNASSIGNED);
        connect_usb();
        cycle();
        assert(!trs_token && !submitted && status.active_port == UNASSIGNED);
        assert(select_input(scan, TRS_PORT));
        cycle();
        writes = 1;
    } else {
        assert(!trs_token && preferred_source == MIDI_R11_USB);
        if (!early) {
            assert(status.active_port == UNASSIGNED && !select_input(scan, USB_PORT));
            lv_obj_update_layout(lv_screen_active());
            lv_obj_t *button = lv_indev_search_obj(lv_screen_active(), &(lv_point_t){570, 30});
            lv_obj_t *label = lv_obj_get_child(button, 0);
            assert(label && !strcmp(lv_label_get_text(label), "USB MIDI") &&
                   lv_obj_has_state(label, LV_STATE_DISABLED));
        }
        if (early || !strcmp(test, "late")) {
            if (!early) { connect_usb(); cycle(); }
            assert(flushing);
            packet(0x9f, 60, 110);
            cycle();
            assert(submitted && status.active_port == USB_PORT && !audible());
            packet(0x9f, 60, 110);
            packet(0xbf, 64, 127);
            packet(0x8f, 60, 0);
            cycle();
            audible();
            assert(audible());
            event(&(usb_host_client_event_msg_t){.event = USB_HOST_CLIENT_EVENT_DEV_GONE,
                                                 .dev_gone.dev_hdl = device}, NULL);
            cycle();
            packet(0x9f, 61, 110);
            connect_usb();
            cycle();
            packet(0x9f, 62, 110);
            cycle();
            assert(submitted && !trs_token && status.active_port == USB_PORT && !audible());
        } else {
            fail_write = error;
            int port = !strcmp(test, "cancel") ? UNASSIGNED : TRS_PORT;
            if (port == UNASSIGNED) {
                lv_indev_t *input = lv_indev_create();
                lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
                start_touch(input);
                tap(input, 575);
                touch_midi(input, 520, 145);
                assert(status.result == MODULA_MIDI_CHANGE_PENDING);
            } else assert(select_input(scan, port));
            play_usb_present(true, false); // Notification before acknowledgement.
            cycle();
            assert(!command.token && status.active_port == port);
            writes = 1;
        }
    }
    assert(play_quiesce(false) && play_drain());
    assert(midi_writes == writes && preferences.failed == error);
    midi_settings saved;
    assert(midi_settings_load(&memory_store, &saved) == PRESET_OK && saved.channel == 16);
    assert(saved.r11_source == (error ? MIDI_R11_USB : preferred_source));
    FILE *file = fopen(path, "wb");
    assert(file && fwrite(records[0].bytes, 1, records[0].size, file) == 12 && !fclose(file));
    puts("PASS: R11 MIDI preference boot");
}

int main(int argc, char **argv) {
    midi_endpoint found;
    for (unsigned n = 0; n < sizeof(descriptor); ++n)
        assert(!midi_descriptor(descriptor, n, &found));
    assert(midi_descriptor(descriptor, sizeof(descriptor), &found));
    for (unsigned i = 9; i < sizeof(descriptor); ++i) {
        uint8_t bad[sizeof(descriptor)];
        memcpy(bad, descriptor, sizeof(bad));
        bad[i] = 255;
        if (i == 9 || (i >= 12 && i <= 16) || (i >= 18 && i <= 23))
            assert(!midi_descriptor(bad, sizeof(bad), &found));
    }
    uint8_t duplicate[32];
    memcpy(duplicate, descriptor, sizeof(descriptor));
    memcpy(duplicate + 25, descriptor + 18, 7);
    duplicate[2] = sizeof(duplicate);
    duplicate[13] = 2;
    assert(!midi_descriptor(duplicate, sizeof(duplicate), &found));
    duplicate[9] = 0;
    assert(!midi_descriptor(duplicate, sizeof(duplicate), &found));
    assert(!midi_packet((uint8_t[]){4,240,1,2}));
    assert(!midi_packet((uint8_t[]){15,248,0,0}));
    assert(!midi_packet((uint8_t[]){25,144,60,120}));
    assert(midi_packet((uint8_t[]){9,128,64,10}) < 0);
    assert(midi_packet((uint8_t[]){12,192,64,1}) < 0);
    assert(midi_packet((uint8_t[]){8,128,128,0}) < 0);
    wake_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = config.platform.multithread = 0;
    config.features.default_synths = config.features.startup_bleep = 0;
    assert(amy_core_init(config) == AMY_OK);
    if (argc == 3) {
        preference_boot(argv[1], argv[2]);
        return 0;
    }
    play_init();
    assert(modula_module_load(0) == MODULA_MODULE_OK && modula_module_activate() == MODULA_MODULE_OK);
    if (argc == 2) {
#ifdef NOJU_SOUND_TRIAL
        if (!strcmp(argv[1], "gesture")) { check_gesture(); return 0; }
#endif
        if (!strcmp(argv[1], "serial")) check_trs(false);
        else if (!strcmp(argv[1], "no_uart")) check_trs(true);
        else if (!strcmp(argv[1], "pointer")) check_pointer();
        else if (!strcmp(argv[1], "menu")) check_menu();
        else check_stop(argv[1]);
        return 0;
    }
    assert(play_start());
    cycle();
    assert(!present && !audible());
    assign();
    buffer.actual_num_bytes = 65;
    receive(&buffer);
    cycle();
    assert(counts.rx_errors == 1 && !audible());
    buffer.actual_num_bytes = 3;
    receive(&buffer);
    cycle();
    assert(counts.rx_errors == 2 && !audible());
    test_noise_input(false);
    packet(0x9f, 60, 100);
    cycle();
    assert(!audible());
    select_channel(0);
    cycle();
    packet(0x90, 64, 100); // callback from the previous channel
    cycle();
    assert(!audible());
    packet(0xb0, 0, 1);
    packet(0xc0, 3, 0);
    cycle();
    assert(published.preset == NOJU_PRESET_INIT);
    packet(0xb0, 0, 0);
    packet(0xc0, 3, 0);
    cycle();
    assert(published.preset == NOJU_PRESET_PAD);
    packet(0xc0, 0, 0);
    cycle();
    assert(published.preset == NOJU_PRESET_INIT);
    for (int i = 0; i < 6; ++i) packet(0x9f, 55+i, 100);
    packet(0xbf, 64, 127);
    for (int i = 0; i < 6; ++i) packet(0x8f, 55+i, 0);
    edit_level(31);
    for (int i = 0; i < 8; ++i) audible();
    assert(audible());
#ifdef MODULA_PLAY_WRITES
    for (unsigned i = 0; writing_midi || storage.active; ++i) {
        assert(i < 100);
        Sleep(1);
        cycle();
    }
    blocked = CreateEvent(NULL, TRUE, FALSE, NULL);
    resume = CreateEvent(NULL, TRUE, FALSE, NULL);
    save(14);
    assert(WaitForSingleObject(blocked, 1000) == WAIT_OBJECT_0 && published.saving && !published.save_completed);
    edit_level(32);
#else
    save(14);
    assert(published.storage_result == PRESET_IO && !published.save_completed && !records[0].size);
#endif
    for (int i = 0; i < 30; ++i) packet(0xb0, 32, 0);
    assert(play_service()); // 64 byte budget, coalesced wakes
    assert(!play_service());
    uint32_t old = submitted;
    packet(0x90, 70, 100);
    play_panic();
    cycle();
    assert(!audible() && flushing);
    packet(0x90, 71, 100);
    cycle();
    assert(submitted != old && !audible());
    packet(0x90, 72, 100);
    cycle();
    audible();
    assert(audible());
    for (int i = 0; i < 43; ++i) packet(0x90, 60, 100);
    cycle();
    assert(counts.rx_dropped && !audible());
    packet(0x90, 65, 100);
    cycle();
    audible();
    assert(audible());
    event(&(usb_host_client_event_msg_t){.event = USB_HOST_CLIENT_EVENT_DEV_GONE, .dev_gone.dev_hdl = device}, NULL);
    assert(service(play_usb_command()) && !freed);
    cycle();
    assert(!audible() && !freed && status.requested_port != USB_PORT);
    packet(0x90, 65, 100);
    assert(freed == 1);
    connect_usb();
    cycle();
    assert(flushing);
    packet(0x90, 64, 120);
    assert(submitted && !audible());
    packet(0x90, 65, 100);
    cycle();
    audible();
    assert(audible());
#ifdef MODULA_PLAY_WRITES
    assert(play_quiesce(false) && !audible() && !play_drain() && attached);
    assert(modula_module_deactivate() == MODULA_MODULE_DEACTIVATE_FAILED);
    SetEvent(resume);
    assert(play_drain() && save_completed == 14 && save_result == PRESET_OK);
    assert(modula_noju_is_edited());
    assert(modula_module_deactivate() == MODULA_MODULE_OK && modula_module_activate() == MODULA_MODULE_OK);
    assert(play_start());
    cycle();
    assert(published.preset == 64 && published.values[2] == 31 && status.requested_port != USB_PORT && !audible());
    fail_write = true;
    edit_level(33);
    save(15);
    for (int i = 0; published.saving; ++i) { assert(i < 100); Sleep(1); cycle(); }
    assert(save_completed == 15 && save_result == PRESET_IO && published.edited);
    assert(modula_noju_reset() == NOJU_RECALL_OK);
    unsigned level;
    assert(modula_noju_get_parameter(3, &level) && level == 31);
    fail_write = false;
    assert(service(play_usb_command()));
    if (flushing) packet(0x90, 63, 100);
    assert(select_input(scan, 0));
    cycle();
    packet(0x90, 63, 100);
    packet(0x90, 64, 100);
    cycle();
    audible();
    assert(audible());
    ResetEvent(blocked);
    ResetEvent(resume);
    edit_level(34);
    save(16);
    for (unsigned i = 0; WaitForSingleObject(blocked, 1) != WAIT_OBJECT_0; ++i) {
        assert(i < 500);
        cycle();
    }
    ui_fault = ESP_FAIL;
    packet(0x90, 67, 100);
    assert(play_service());
    assert(play_quiesce(true) && !audible() && !play_drain() && attached);
    SetEvent(resume);
    assert(play_drain() && save_completed == 16 && save_result == PRESET_OK);
#endif
    ui_fault = ESP_FAIL;
    if (flushing) packet(0x90, 63, 100);
    assert(play_quiesce(true) && !audible() && play_drain());
    assert(service(play_usb_command()) && in_flight);
    fail_release = true;
    receive(&buffer);
    assert(!service(play_usb_command()) && claimed && device && !transfer);
    assert(modula_module_deactivate() == MODULA_MODULE_OK && modula_module_unload() == MODULA_MODULE_OK);
    puts("PASS: R11 USB, bounded owner, PCM fences, storage and retained cleanup");
    return 0;
}
