/* SPDX-License-Identifier: MIT */
#include "native_validation.h"
#ifdef MODULA_NATIVE_QUALIFICATION
#include "native_qualification.h"
#include "qualification_noju.h"
#endif
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include "amy.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "native_audio.h"
#include "native_ui.h"
#ifdef MODULA_REFILL_PROBE
#include "native_display_refill.h"
#endif
#ifdef MODULA_SCANOUT_DIAGNOSTICS
#include "esp_attr.h"
#if !CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS || !CONFIG_FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER
#error "Scanout diagnostics require the ESP timer FreeRTOS runtime counters"
#endif
#endif

_Static_assert(AMY_SAMPLE_RATE == 44100 && AMY_BLOCK_SIZE == 256 && AMY_NCHANS == 2,
               "Unexpected R11 validation audio profile");

/* Follow the standalone R11 test's linker-wrap observations. Each maximum
 * has a single audio-task writer. Reporting runs only on the main owner. */
static unsigned submissions, write_failures, observe_signal, signal_seen, touch_changes;
static unsigned max_write_us, last_submit_us, max_submit_interval_us, max_render_us[2];
#ifdef MODULA_NATIVE_QUALIFICATION
static unsigned last_failure_us;
#endif

/* The display owner is the sole writer. The main owner reads these counters
 * independently and reports deltas of the cumulative unsigned totals. */
static unsigned stack_init_free, stack_min_free, last_stack_sample_us;
static unsigned handler_calls, handler_total_us, max_handler_us;
static unsigned flushes, flushed_pixels, flush_total_us, max_flush_us;
static unsigned refreshes, last_refresh_us, last_refresh_gap_us;
static unsigned background_updates;

static unsigned sample(const unsigned *value) {
    return __atomic_load_n(value, __ATOMIC_RELAXED);
}

static void record_max(unsigned *value, unsigned elapsed) {
    if (elapsed > sample(value)) __atomic_store_n(value, elapsed, __ATOMIC_RELAXED);
}

esp_err_t __real_i2s_channel_write(i2s_chan_handle_t channel, const void *data,
                                  size_t size, size_t *written, uint32_t timeout_ms);
esp_err_t __wrap_i2s_channel_write(i2s_chan_handle_t channel, const void *data,
                                  size_t size, size_t *written, uint32_t timeout_ms) {
    unsigned start = (unsigned)esp_timer_get_time();
    esp_err_t result;
#ifdef MODULA_NATIVE_QUALIFICATION
    if (native_qualification_short_write()) {
        *written = size / 2;
        result = ESP_OK;
    } else
#endif
    {
        result = __real_i2s_channel_write(channel, data, size, written, timeout_ms);
    }
    unsigned now = (unsigned)esp_timer_get_time();
    record_max(&max_write_us, now - start);
    if (result == ESP_OK && *written == size) {
        if (sample(&submissions)) record_max(&max_submit_interval_us, now - sample(&last_submit_us));
        __atomic_store_n(&last_submit_us, now, __ATOMIC_RELAXED);
        if (sample(&observe_signal) && !sample(&signal_seen)) {
            const int32_t *samples = data;
            for (size_t i = 0; i < size / sizeof(*samples); ++i) {
                if (samples[i]) {
                    __atomic_store_n(&signal_seen, 1, __ATOMIC_RELAXED);
                    break;
                }
            }
        }
        __atomic_fetch_add(&submissions, 1, __ATOMIC_RELAXED);
    } else {
#ifdef MODULA_NATIVE_QUALIFICATION
        __atomic_store_n(&last_failure_us, now, __ATOMIC_RELAXED);
#endif
        __atomic_fetch_add(&write_failures, 1, __ATOMIC_RELAXED);
    }
    return result;
}

void __real_amy_render(uint16_t start, uint16_t end, uint8_t core);
void __wrap_amy_render(uint16_t start, uint16_t end, uint8_t core) {
#ifdef MODULA_NATIVE_QUALIFICATION
    native_qualification_render_gate(core);
#endif
    unsigned before = (unsigned)esp_timer_get_time();
    __real_amy_render(start, end, core);
    unsigned now = (unsigned)esp_timer_get_time();
    if (core < 2) record_max(&max_render_us[core], now - before);
#ifdef MODULA_NATIVE_QUALIFICATION
    native_qualification_audio_stack(core, now);
#endif
}

void native_validation_touch(bool background_updated) {
    __atomic_fetch_add(&touch_changes, 1, __ATOMIC_RELAXED);
    if (background_updated)
        __atomic_store_n(&background_updates, sample(&background_updates) + 1, __ATOMIC_RELAXED);
}

static void add_display_sample(unsigned *counter, unsigned amount) {
    __atomic_store_n(counter, sample(counter) + amount, __ATOMIC_RELAXED);
}

void native_validation_display_initialized(void) {
    _Static_assert(sizeof(StackType_t) == 1, "R11 stack watermark must be in bytes");
    unsigned free_bytes = (unsigned)uxTaskGetStackHighWaterMark(NULL);
    __atomic_store_n(&stack_init_free, free_bytes, __ATOMIC_RELAXED);
    __atomic_store_n(&stack_min_free, free_bytes, __ATOMIC_RELAXED);
}

void native_validation_display_handler_done(unsigned start_us) {
    unsigned now = (unsigned)esp_timer_get_time();
    unsigned elapsed = now - start_us;
    unsigned calls = sample(&handler_calls);
    record_max(&max_handler_us, elapsed);
    add_display_sample(&handler_total_us, elapsed);
    __atomic_store_n(&handler_calls, calls + 1, __ATOMIC_RELAXED);

    // The fill scan is cumulative. Throttle it even when touch wakes the
    // display task more often than the normal LVGL refresh period.
    if (!calls || now - last_stack_sample_us >= 250000u) {
        unsigned free_bytes = (unsigned)uxTaskGetStackHighWaterMark(NULL);
        if (free_bytes < sample(&stack_min_free))
            __atomic_store_n(&stack_min_free, free_bytes, __ATOMIC_RELAXED);
        last_stack_sample_us = now;
    }
}

void native_validation_display_flush(unsigned start_us, unsigned pixels, bool last) {
    unsigned now = (unsigned)esp_timer_get_time();
    unsigned elapsed = now - start_us;
    add_display_sample(&flushes, 1);
    add_display_sample(&flushed_pixels, pixels);
    add_display_sample(&flush_total_us, elapsed);
    record_max(&max_flush_us, elapsed);
    if (last) {
        if (sample(&refreshes))
            __atomic_store_n(&last_refresh_gap_us, now - last_refresh_us, __ATOMIC_RELAXED);
        last_refresh_us = now;
        add_display_sample(&refreshes, 1);
    }
}

static unsigned display_delta(const unsigned *counter, unsigned *previous) {
    unsigned current = sample(counter);
    unsigned delta = current - *previous;
    *previous = current;
    return delta;
}

#ifdef MODULA_SCANOUT_DIAGNOSTICS
static DRAM_ATTR unsigned vsync_events, frame_buffer_events;
static unsigned writebacks, writeback_us, max_writeback_us, writeback_errors;

void IRAM_ATTR native_validation_scanout_event(bool frame_buffer_event) {
    // Bounce completion can come from EOF or VSYNC prefill on the panel core.
    unsigned *counter = frame_buffer_event ? &frame_buffer_events : &vsync_events;
    unsigned level = portSET_INTERRUPT_MASK_FROM_ISR();
    __atomic_store_n(counter, __atomic_load_n(counter, __ATOMIC_RELAXED) + 1, __ATOMIC_RELAXED);
    portCLEAR_INTERRUPT_MASK_FROM_ISR(level);
}

void native_validation_writeback(unsigned elapsed_us, bool success) {
    add_display_sample(&writebacks, 1);
    add_display_sample(&writeback_us, elapsed_us);
    record_max(&max_writeback_us, elapsed_us);
    if (!success) add_display_sample(&writeback_errors, 1);
}

static void report_scanout(void) {
    static unsigned prev_time, prev_idle[2], prev_vsync, prev_frame, prev_calls, prev_us;
    unsigned now = (unsigned)esp_timer_get_time();
    unsigned idle0 = (unsigned)ulTaskGetIdleRunTimeCounterForCore(0);
    unsigned idle1 = (unsigned)ulTaskGetIdleRunTimeCounterForCore(1);
#ifdef MODULA_DIRECT_PSRAM
    const char *mode = "direct-psram";
#else
    const char *mode = "bounce";
#endif
    printf("B3C-2c scanout mode=%s elapsed_us=%u idle0_us=%u idle1_us=%u"
           " vsync=%u frame_buffer_events=%u writebacks=%u writeback_us=%u max_writeback_us=%u writeback_errors=%u\n",
           mode, now - prev_time, idle0 - prev_idle[0], idle1 - prev_idle[1],
           display_delta(&vsync_events, &prev_vsync), display_delta(&frame_buffer_events, &prev_frame),
           display_delta(&writebacks, &prev_calls), display_delta(&writeback_us, &prev_us),
           sample(&max_writeback_us), sample(&writeback_errors));
    prev_time = now;
    prev_idle[0] = idle0;
    prev_idle[1] = idle1;
}
#endif

static void report_display(void) {
    static unsigned prev_calls, prev_handler_us, prev_flushes, prev_pixels, prev_flush_us, prev_refreshes;
    printf("B3C-2c display stack_init_free_bytes=%u stack_min_free_bytes=%u"
           " handler_calls=%u handler_us=%u max_handler_us=%u"
           " flushes=%u flushed_px=%u flush_us=%u max_flush_us=%u"
           " refreshes=%u last_refresh_gap_us=%u background_updates=%u\n",
           sample(&stack_init_free), sample(&stack_min_free),
           display_delta(&handler_calls, &prev_calls), display_delta(&handler_total_us, &prev_handler_us),
           sample(&max_handler_us), display_delta(&flushes, &prev_flushes),
           display_delta(&flushed_pixels, &prev_pixels), display_delta(&flush_total_us, &prev_flush_us),
           sample(&max_flush_us), display_delta(&refreshes, &prev_refreshes),
           sample(&last_refresh_gap_us), sample(&background_updates));
}

#ifdef MODULA_REFILL_PROBE
static void report_refill(void) {
#ifdef MODULA_BACKGROUND_REFILL
    const char *mode = "background";
#else
    const char *mode = "compositor";
#endif
    static native_refill_stats previous;
    native_refill_stats current;
    if (!native_display_refill_snapshot(&current)) {
        printf("B3C-2c refill mode=%s snapshot_unavailable=1\n", mode);
        return;
    }
    printf("B3C-2c refill mode=%s count=%u total_us=%u max_us=%u invalid=%u\n",
           mode, (unsigned)(current.count - previous.count),
           (unsigned)(current.total_us - previous.total_us),
           (unsigned)current.max_us, (unsigned)current.invalid);
    previous = current;
}
#endif

static void print_heap(const char *name, uint32_t caps) {
    _Static_assert(SIZE_MAX <= UINT_MAX, "Heap byte counts must fit unsigned int");
    multi_heap_info_t info;
    heap_caps_get_info(&info, caps);
    printf(" %s=%u/%u/%u", name, (unsigned)info.total_free_bytes,
           (unsigned)info.largest_free_block, (unsigned)info.minimum_free_bytes);
}

void native_validation_heap(const char *stage) {
    printf("B3C-2c heap stage=%s free/largest/minimum bytes", stage);
    print_heap("internal", MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    print_heap("dma", MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    print_heap("psram", MALLOC_CAP_SPIRAM);
    putchar('\n');
}

/* Newlib Nano cannot print a 64-bit integer. Keep the timestamp in decimal
 * microseconds and pass it to printf as a string. */
static const char *format_time_us(int64_t time_us, char *end) {
    uint64_t magnitude = (uint64_t)time_us;
    if (time_us < 0) magnitude = UINT64_C(0) - magnitude;
    *--end = '\0';
    do {
        *--end = (char)('0' + magnitude % 10);
        magnitude /= 10;
    } while (magnitude);
    if (time_us < 0) *--end = '-';
    return end;
}

void native_validation_report(void) {
    native_ui_status ui = native_ui_get_status();
    char time_us[sizeof("-9223372036854775808")];
    const char *timestamp = format_time_us(esp_timer_get_time(), time_us + sizeof(time_us));
    printf("B3C-2c t_us=%s ui=%d ui_error=%d touch_error=%d touch_changes=%u"
           " audio=%d backend=%d first_fault=%d submissions=%u write_failures=%u signal=%u"
           " max_render_us=%u/%u max_write_us=%u max_submit_interval_us=%u\n",
           timestamp, (int)ui.state, ui.error, ui.touch_result, sample(&touch_changes),
           (int)native_audio_get_state(), amy_esp_audio_status(), native_audio_first_fault(),
           sample(&submissions), sample(&write_failures), sample(&signal_seen),
           sample(&max_render_us[0]), sample(&max_render_us[1]), sample(&max_write_us),
           sample(&max_submit_interval_us));
    native_validation_heap("running");
    report_display();
#ifdef MODULA_REFILL_PROBE
    report_refill();
#endif
#ifdef MODULA_SCANOUT_DIAGNOSTICS
    report_scanout();
#endif
#ifdef MODULA_NATIVE_QUALIFICATION
    native_qualification_report();
#endif
}

#ifdef MODULA_NATIVE_QUALIFICATION
void native_validation_before_recovery(void) {
    native_qualification_before_recovery(sample(&last_submit_us), sample(&last_failure_us));
}
#endif

#ifdef MODULA_NATIVE_QUALIFICATION
void native_validation_play(char command) {
    if (native_audio_get_state() != NATIVE_AUDIO_RUNNING) return;
    if (command == 'N' && !amy_voice_panic_pending()) {
        native_validation_note();
        return;
    }
    if (command == 'H') __atomic_store_n(&observe_signal, 1, __ATOMIC_RELAXED);
    int result = qualification_noju(command);
    unsigned pitch = 0;
    bool valid = modula_noju_get_parameter(NOJU_PARAM_TONE_A_PITCH, &pitch);
    printf("B3C NOJU command=%c result=%d preset=%d edited=%d pitch_valid=%d pitch=%u pending=%d\n",
           command, result, (int)modula_noju_current_preset(), modula_noju_is_edited(),
           valid, pitch, amy_voice_panic_pending());
}
#endif

void native_validation_note(void) {
    if (native_audio_get_state() != NATIVE_AUDIO_RUNNING) return;
    // The startup owner queues the same isolated NOJU note as the standalone test.
    amy_event note = amy_default_event();
    note.synth = 1;
    note.midi_note = 60;
    note.velocity = 0.1f;
    note.time = amy_sysclock();
    amy_event release = note;
    release.time += 750;
    release.velocity = 0;
    __atomic_store_n(&observe_signal, 1, __ATOMIC_RELAXED);
    amy_add_event(&note);
    amy_add_event(&release);
#ifdef MODULA_NATIVE_QUALIFICATION
    printf("B3C qualification note_on_ms=%u note_off_ms=%u t_low_us=%u\n",
           (unsigned)note.time, (unsigned)release.time, (unsigned)esp_timer_get_time());
#endif
}
