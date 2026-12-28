/* SPDX-License-Identifier: MIT */
#include "native_qualification.h"
#include "native_validation.h"
#include "native_qualification_trace.h"
#include "native_storage.h"

#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <unistd.h>
#include "esp_attr.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lfs2.h"

DRAM_ATTR const void *volatile qualification_cache_lock[2];
DRAM_ATTR uint32_t qualification_mask_start[2];
DRAM_ATTR qualification_timing qualification_mask[2];
DRAM_ATTR qualification_timing qualification_i2s_clear;
DRAM_ATTR qualification_timing qualification_i2s_irq_gap;
DRAM_ATTR uint32_t qualification_i2s_last_irq;

static bool commands_ready, drain_before_recovery;
static uint32_t full_redraw, writeback_fault, delete_fault, short_write, render_stall;
static TaskHandle_t scratch_owner;
static qualification_timing scratch_read, scratch_write, scratch_erase;
static qualification_timing noju_lock_acquired, noju_lock_timeout;
static unsigned audio_stack_min[2] = {UINT_MAX, UINT_MAX};
static unsigned audio_stack_sample[2];
static unsigned flush_peak_us, flush_peak_size, flush_peak_start_us, flush_peak_sequence;

bool __real_amy_try_grab_render_lock(uint32_t timeout_ms);
bool __wrap_amy_try_grab_render_lock(uint32_t timeout_ms) {
    unsigned start = (unsigned)esp_timer_get_time();
    bool acquired = __real_amy_try_grab_render_lock(timeout_ms);
    qualification_record(acquired ? &noju_lock_acquired : &noju_lock_timeout,
                         (unsigned)esp_timer_get_time() - start);
    return acquired;
}

static void record_storage(qualification_timing *stats, const esp_partition_t *partition, unsigned start) {
    TaskHandle_t owner = __atomic_load_n(&scratch_owner, __ATOMIC_ACQUIRE);
    if (owner && partition && partition->address == 0xa30000 && owner == xTaskGetCurrentTaskHandle()) {
        qualification_record(stats, (unsigned)esp_timer_get_time() - start);
    }
}

esp_err_t __real_esp_partition_read(const esp_partition_t *, size_t, void *, size_t);
esp_err_t __wrap_esp_partition_read(const esp_partition_t *partition, size_t offset, void *data, size_t size) {
    unsigned start = (unsigned)esp_timer_get_time();
    esp_err_t result = __real_esp_partition_read(partition, offset, data, size);
    record_storage(&scratch_read, partition, start);
    return result;
}

esp_err_t __real_esp_partition_write(const esp_partition_t *, size_t, const void *, size_t);
esp_err_t __wrap_esp_partition_write(const esp_partition_t *partition, size_t offset, const void *data, size_t size) {
    unsigned start = (unsigned)esp_timer_get_time();
    esp_err_t result = __real_esp_partition_write(partition, offset, data, size);
    record_storage(&scratch_write, partition, start);
    return result;
}

esp_err_t __real_esp_partition_erase_range(const esp_partition_t *, size_t, size_t);
esp_err_t __wrap_esp_partition_erase_range(const esp_partition_t *partition, size_t offset, size_t size) {
    unsigned start = (unsigned)esp_timer_get_time();
    esp_err_t result = __real_esp_partition_erase_range(partition, offset, size);
    record_storage(&scratch_erase, partition, start);
    return result;
}

static bool take_request(uint32_t *request) {
    return __atomic_load_n(request, __ATOMIC_RELAXED) &&
           __atomic_exchange_n(request, 0, __ATOMIC_RELAXED);
}

static void arm_request(uint32_t *request) {
    __atomic_store_n(request, 1, __ATOMIC_RELAXED);
}

// UART0 is the existing lab console. Only a complete !<letter> line arms an action.
static unsigned length;
static bool discard_commands, stop_pending;
static char next_command(void) {
    static char line[2];
    char c;
    for (unsigned i = 0; i < 32; ++i) {
        if (read(STDIN_FILENO, &c, 1) != 1) {
            if (discard_commands) length = 0;
            discard_commands = false;
            break;
        }
        if (c == '\r' || c == '\n') {
            char command = length == 2 && line[0] == '!' ? line[1] : 0;
            length = 0;
            if (command && (!discard_commands || command == 'T')) return command;
        } else if (length < sizeof(line)) {
            line[length++] = c;
        } else {
            length = sizeof(line) + 1;
        }
    }
    return 0;
}

void native_qualification_boot(void) {
    int flags = fcntl(STDIN_FILENO, F_GETFL);
    commands_ready = flags >= 0 && fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) == 0;
    printf("B3C qualification console=%s boot_window_ms=3000\n", commands_ready ? "ready" : "unavailable");
    if (!commands_ready) return;
    for (unsigned i = 0; i < 30; ++i) {
        if (next_command() == 'B') {
            puts("B3C qualification armed initial writeback failure");
            arm_request(&writeback_fault);
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static int scratch_roundtrip(void) {
    enum { BLOCK = 4096, BLOCKS = 16 };
    static uint8_t buffer[BLOCK];
    const char *path = "/.modula-b3c-qual.tmp";
    int32_t handle = modula_storage_open(MODULA_STORAGE_USER, path, MODULA_STORAGE_READ);
    if (handle > 0) {
        int closed = modula_storage_close(handle);
        return closed < 0 ? closed : LFS2_ERR_EXIST;
    }
    if (handle != LFS2_ERR_NOENT) return handle;
    handle = modula_storage_open(MODULA_STORAGE_USER, path, MODULA_STORAGE_WRITE);
    if (handle <= 0) return handle;

    int result = 0;
    for (unsigned block = 0; block < BLOCKS; ++block) {
        for (unsigned i = 0; i < BLOCK; ++i) buffer[i] = (uint8_t)(i + block);
        int written = modula_storage_write(handle, buffer, BLOCK);
        if (written != BLOCK) {
            result = written < 0 ? written : LFS2_ERR_IO;
            break;
        }
    }
    if (!result) result = modula_storage_sync(handle);
    int closed = modula_storage_close(handle);
    if (result || closed) return result ? result : closed;

    handle = modula_storage_open(MODULA_STORAGE_USER, path, MODULA_STORAGE_READ);
    if (handle <= 0) return handle;
    for (unsigned block = 0; block < BLOCKS && !result; ++block) {
        int got = modula_storage_read(handle, buffer, BLOCK);
        if (got != BLOCK) {
            result = got < 0 ? got : LFS2_ERR_IO;
            break;
        }
        for (unsigned i = 0; i < BLOCK; ++i) {
            if (buffer[i] != (uint8_t)(i + block)) {
                result = LFS2_ERR_CORRUPT;
                break;
            }
        }
    }
    if (!result && modula_storage_read(handle, buffer, 1) != 0) result = LFS2_ERR_IO;
    closed = modula_storage_close(handle);
    if (result || closed) return result ? result : closed;
    return modula_storage_remove(MODULA_STORAGE_USER, path);
}

// Drain only a bounded nonblocking slice. Keep discarding until an empty
// read separates old input from new commands. Never discard a shutdown.
void native_qualification_after_recovery(void) {
    if (commands_ready && discard_commands && next_command() == 'T') stop_pending = true;
}

bool native_qualification_poll(void) {
    if (stop_pending) return true;
    if (!commands_ready) return false;
    char command = next_command();
    if (!command) return false;
    printf("B3C qualification command=%c t_low_us=%u\n", command, (unsigned)esp_timer_get_time());
    switch (command) {
    case 'F': arm_request(&full_redraw); break;
    case 'P': take_request(&full_redraw); break;
    case 'W': {
        scratch_read = scratch_write = scratch_erase = (qualification_timing){0};
        __atomic_store_n(&scratch_owner, xTaskGetCurrentTaskHandle(), __ATOMIC_RELEASE);
        unsigned start = (unsigned)esp_timer_get_time();
        int result = scratch_roundtrip();
        unsigned elapsed = (unsigned)esp_timer_get_time() - start;
        __atomic_store_n(&scratch_owner, NULL, __ATOMIC_RELEASE);
        printf("B3C qualification storage result=%d elapsed_us=%u read=%u/%u write=%u/%u erase=%u/%u\n",
               result, elapsed, scratch_read.count, scratch_read.peak, scratch_write.count, scratch_write.peak,
               scratch_erase.count, scratch_erase.peak);
        break;
    }
    case 'A':
        drain_before_recovery = true;
        arm_request(&short_write);
        break;
    case 'L': arm_request(&render_stall); break;
    case 'R': arm_request(&delete_fault); // Exercise retention after the scanout fault.
        /* fall through */
    case 'D': arm_request(&writeback_fault); break;
    case 'T': return true;
    default: native_validation_play(command); break;
    }
    return false;
}

bool native_qualification_full_redraw(void) { return __atomic_load_n(&full_redraw, __ATOMIC_RELAXED); }
bool native_qualification_fail_writeback(void) { return take_request(&writeback_fault); }
bool native_qualification_fail_panel_delete(void) { return take_request(&delete_fault); }
bool native_qualification_short_write(void) { return take_request(&short_write); }

void native_qualification_render_gate(unsigned core) {
    if (core == 1 && take_request(&render_stall)) vTaskDelay(pdMS_TO_TICKS(1600));
}

void native_qualification_audio_stack(unsigned core, unsigned now_us) {
    if (core >= 2) return;
    unsigned previous = __atomic_load_n(&audio_stack_min[core], __ATOMIC_RELAXED);
    if (previous != UINT_MAX && now_us - audio_stack_sample[core] < 1000000u) return;
    audio_stack_sample[core] = now_us;
    unsigned free_bytes = (unsigned)uxTaskGetStackHighWaterMark(NULL);
    if (free_bytes < previous) {
        __atomic_store_n(&audio_stack_min[core], free_bytes, __ATOMIC_RELAXED);
    }
}

void native_qualification_before_recovery(unsigned last_submit_us, unsigned last_failure_us) {
    length = 0;
    discard_commands = true;
    if (drain_before_recovery) {
        drain_before_recovery = false;
        printf("B3C qualification DMA drain submit_low_us=%u failed_write_low_us=%u\n",
               last_submit_us, last_failure_us);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void native_qualification_flush(unsigned start_us, unsigned width, unsigned height) {
    unsigned duration = (unsigned)esp_timer_get_time() - start_us;
    if (duration > __atomic_load_n(&flush_peak_us, __ATOMIC_RELAXED)) {
        unsigned sequence = __atomic_load_n(&flush_peak_sequence, __ATOMIC_RELAXED);
        __atomic_store_n(&flush_peak_sequence, sequence + 1, __ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_RELEASE);
        __atomic_store_n(&flush_peak_start_us, start_us, __ATOMIC_RELAXED);
        __atomic_store_n(&flush_peak_size, (width << 16) | height, __ATOMIC_RELAXED);
        __atomic_store_n(&flush_peak_us, duration, __ATOMIC_RELAXED);
        __atomic_store_n(&flush_peak_sequence, sequence + 2, __ATOMIC_RELEASE);
    }
}

void native_qualification_report(void) {
    const qualification_timing *stats[] = {&qualification_mask[0], &qualification_mask[1],
                                           &qualification_i2s_clear, &qualification_i2s_irq_gap};
    const char *names[] = {"mask0", "mask1", "i2s_clear", "i2s_irq_gap"};
    printf("B3C qualification cycles count/peak");
    for (unsigned i = 0; i < sizeof(stats) / sizeof(stats[0]); ++i) {
        printf(" %s=%u/%u", names[i], __atomic_load_n(&stats[i]->count, __ATOMIC_RELAXED),
               __atomic_load_n(&stats[i]->peak, __ATOMIC_RELAXED));
    }
    printf(" main_stack_free_bytes=%u audio_stack_min_free_bytes=%u/%u\n",
           (unsigned)uxTaskGetStackHighWaterMark(NULL),
           __atomic_load_n(&audio_stack_min[0], __ATOMIC_RELAXED),
           __atomic_load_n(&audio_stack_min[1], __ATOMIC_RELAXED));
    printf("B3C qualification noju_lock count/peak_us acquired=%u/%u timeout=%u/%u\n",
           noju_lock_acquired.count, noju_lock_acquired.peak, noju_lock_timeout.count, noju_lock_timeout.peak);
    unsigned sequence = __atomic_load_n(&flush_peak_sequence, __ATOMIC_ACQUIRE);
    unsigned duration = __atomic_load_n(&flush_peak_us, __ATOMIC_RELAXED);
    unsigned size = __atomic_load_n(&flush_peak_size, __ATOMIC_RELAXED);
    unsigned start = __atomic_load_n(&flush_peak_start_us, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (!(sequence & 1u) && sequence == __atomic_load_n(&flush_peak_sequence, __ATOMIC_RELAXED)) {
        printf("B3C qualification flush_peak_us=%u area=%ux%u t_low_us=%u\n", duration, size >> 16,
               size & 0xffffu, start);
    }
}
