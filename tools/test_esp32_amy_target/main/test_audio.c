/* SPDX-License-Identifier: MIT */
/* App-only R11 validation. Real pinned AMY, shared NOJU and patched IDF.
 * Fault wrappers are confined to this executable. The main task owns control
 * and all reporting; audio tasks only update bounded counters or signal it. */
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "amy.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_pm.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "i2s_private.h"
#include "native_audio.h"
#include "native_ui.h"
// Standalone audio fixture has no display.
esp_err_t native_ui_fault(void) { return ESP_OK; }
#include "pins.h"

#if !CONFIG_PM_ENABLE || defined(NDEBUG)
#error "Target audio test requires PM support and assertions"
#endif
_Static_assert(AMY_SAMPLE_RATE == 44100 && AMY_BLOCK_SIZE == 256 && AMY_NCHANS == 2,
               "Unexpected R11 audio profile");
_Static_assert(CONFIG_I2S_LRCLK == 2 && CONFIG_I2S_BCLK == 8 && CONFIG_I2S_DOUT == 5 &&
               CONFIG_I2S_DIN == -1 && CONFIG_I2S_MCLK == -1, "Unexpected R11 pins");

enum { FAULT_BIT = 1u, STALL_LIMIT_MS = 2500, HEAP_SETTLE_MS = 100,
       HEAP_LOSS_LIMIT = 1024, TEST_BLOCK_BYTES = 2048 };
enum fault { NONE, CORE_ALLOC, DMA_TABLE, PM_LOCK, NEW_TX, ENABLE_TX,
             CREATE_FILL, SHORT_WRITE, STALL_RENDER };
static unsigned fault, injections;
static unsigned allocation_point, matches;
static unsigned submissions, max_write_us, first_pending, render_entered, render_expired;
static unsigned max_render_us[2], last_submit_us, max_submit_interval_us, observe_signal, signal_seen;
static unsigned audio_deletes, unsafe_deletes, notifications;
static unsigned first_fault_time_us;
static int notified_error;
static TaskHandle_t owner;
static StaticSemaphore_t gate_storage;
static SemaphoreHandle_t render_gate;
extern TaskHandle_t amy_render_handle, amy_fill_buffer_handle;
extern i2s_chan_handle_t tx_handle;

static unsigned read_counter(const unsigned *value) {
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static bool on_owner(void) {
    return xTaskGetCurrentTaskHandle() == __atomic_load_n(&owner, __ATOMIC_ACQUIRE);
}

static bool take_fault(enum fault expected) {
    unsigned value = expected;
    if (!__atomic_compare_exchange_n(&fault, &value, NONE, false,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return false;
    __atomic_fetch_add(&injections, 1, __ATOMIC_RELAXED);
    return true;
}

static void arm(enum fault next, unsigned point) {
    assert(read_counter(&fault) == NONE);
    allocation_point = point;
    matches = 0;
    __atomic_store_n(&injections, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&fault, next, __ATOMIC_RELEASE);
}

static void injected_once(void) {
    assert(read_counter(&fault) == NONE && read_counter(&injections) == 1);
}

/* Allocation injection follows B3A's core-allocation and B3B2's two DMA
 * pointer-table cases. Scope allocations to the main task during the call. */
void *__real_heap_caps_malloc(size_t size, uint32_t caps);
void *__wrap_heap_caps_malloc(size_t size, uint32_t caps) {
    if (read_counter(&fault) == CORE_ALLOC && on_owner() &&
        caps == MALLOC_CAP_SPIRAM && ++matches == allocation_point && take_fault(CORE_ALLOC))
        return NULL;
    return __real_heap_caps_malloc(size, caps);
}

void *__real_heap_caps_calloc(size_t n, size_t size, uint32_t caps);
void *__wrap_heap_caps_calloc(size_t n, size_t size, uint32_t caps) {
    if (read_counter(&fault) == DMA_TABLE && on_owner() &&
        n == 6 && size == sizeof(void *) && caps == I2S_MEM_ALLOC_CAPS &&
        ++matches == allocation_point && take_fault(DMA_TABLE)) return NULL;
    return __real_heap_caps_calloc(n, size, caps);
}

esp_err_t __real_esp_pm_lock_create(esp_pm_lock_type_t type, int arg, const char *name,
                                   esp_pm_lock_handle_t *out);
esp_err_t __wrap_esp_pm_lock_create(esp_pm_lock_type_t type, int arg, const char *name,
                                   esp_pm_lock_handle_t *out) {
    if (on_owner() && name && !strcmp(name, "i2s_driver") &&
        take_fault(PM_LOCK)) return ESP_ERR_NO_MEM;
    return __real_esp_pm_lock_create(type, arg, name, out);
}

esp_err_t __real_i2s_new_channel(const i2s_chan_config_t *config, i2s_chan_handle_t *tx,
                                  i2s_chan_handle_t *rx);
esp_err_t __wrap_i2s_new_channel(const i2s_chan_config_t *config, i2s_chan_handle_t *tx,
                                  i2s_chan_handle_t *rx) {
    if (on_owner() && take_fault(NEW_TX)) return ESP_ERR_NO_MEM;
    return __real_i2s_new_channel(config, tx, rx);
}

esp_err_t __real_i2s_channel_enable(i2s_chan_handle_t channel);
esp_err_t __wrap_i2s_channel_enable(i2s_chan_handle_t channel) {
    if (on_owner() && take_fault(ENABLE_TX)) return ESP_ERR_INVALID_STATE;
    return __real_i2s_channel_enable(channel);
}

BaseType_t __real_xTaskCreatePinnedToCore(TaskFunction_t entry, const char *name,
    uint32_t stack, void *arg, UBaseType_t priority, TaskHandle_t *handle, BaseType_t core);
BaseType_t __wrap_xTaskCreatePinnedToCore(TaskFunction_t entry, const char *name,
    uint32_t stack, void *arg, UBaseType_t priority, TaskHandle_t *handle, BaseType_t core) {
    if (on_owner() && name && !strcmp(name, AMY_FILL_BUFFER_TASK_NAME) &&
        take_fault(CREATE_FILL)) return errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY;
    return __real_xTaskCreatePinnedToCore(entry, name, stack, arg, priority, handle, core);
}

void __real_vTaskDelete(TaskHandle_t task);
void __wrap_vTaskDelete(TaskHandle_t task) {
    if (on_owner() && task && (task == amy_render_handle || task == amy_fill_buffer_handle)) {
        if (eTaskGetState(task) != eSuspended)
            __atomic_fetch_add(&unsafe_deletes, 1, __ATOMIC_RELAXED);
        __atomic_fetch_add(&audio_deletes, 1, __ATOMIC_RELAXED);
    }
    __real_vTaskDelete(task);
}

esp_err_t __real_i2s_channel_write(i2s_chan_handle_t channel, const void *data,
                                   size_t size, size_t *written, uint32_t timeout_ms);
esp_err_t __wrap_i2s_channel_write(i2s_chan_handle_t channel, const void *data,
                                   size_t size, size_t *written, uint32_t timeout_ms) {
    if (take_fault(SHORT_WRITE)) {
        *written = 0;
        return ESP_OK;
    }
    bool first = read_counter(&submissions) == 0;
    if (first) {
        // Hold the first submission briefly so readiness must still be absent.
        vTaskDelay(pdMS_TO_TICKS(25));
        if (amy_esp_audio_status() == AMY_ESP_ERR_NOT_READY)
            __atomic_store_n(&first_pending, 1, __ATOMIC_RELEASE);
    }
    int64_t start = esp_timer_get_time();
    esp_err_t result = __real_i2s_channel_write(channel, data, size, written, timeout_ms);
    unsigned now = (unsigned)esp_timer_get_time();
    unsigned elapsed = now - (unsigned)start;
    if (elapsed > read_counter(&max_write_us)) __atomic_store_n(&max_write_us, elapsed, __ATOMIC_RELAXED);
    if (result == ESP_OK && *written == TEST_BLOCK_BYTES && size == TEST_BLOCK_BYTES) {
        unsigned previous = read_counter(&last_submit_us);
        if (!first && now - previous > read_counter(&max_submit_interval_us))
            __atomic_store_n(&max_submit_interval_us, now - previous, __ATOMIC_RELAXED);
        __atomic_store_n(&last_submit_us, now, __ATOMIC_RELAXED);
        if (read_counter(&observe_signal) && !read_counter(&signal_seen)) {
            const int32_t *samples = data;
            for (size_t i = 0; i < size / sizeof(*samples); ++i) {
                if (samples[i]) {
                    __atomic_store_n(&signal_seen, 1, __ATOMIC_RELEASE);
                    break;
                }
            }
        }
        __atomic_fetch_add(&submissions, 1, __ATOMIC_RELEASE);
    }
    return result;
}

void __real_amy_render(uint16_t start, uint16_t end, uint8_t core);
void __wrap_amy_render(uint16_t start, uint16_t end, uint8_t core) {
    if (core == 1 && take_fault(STALL_RENDER)) {
        __atomic_store_n(&render_entered, 1, __ATOMIC_RELEASE);
        if (xSemaphoreTake(render_gate, pdMS_TO_TICKS(STALL_LIMIT_MS)) != pdTRUE)
            __atomic_store_n(&render_expired, 1, __ATOMIC_RELEASE);
    }
    unsigned before = (unsigned)esp_timer_get_time();
    __real_amy_render(start, end, core);
    unsigned elapsed = (unsigned)esp_timer_get_time() - before;
    if (core < 2 && elapsed > read_counter(&max_render_us[core]))
        __atomic_store_n(&max_render_us[core], elapsed, __ATOMIC_RELAXED);
}

static void notify_fault(amy_err_t error, void *context) {
    __atomic_store_n(&notified_error, error, __ATOMIC_RELAXED);
    __atomic_store_n(&first_fault_time_us, (unsigned)esp_timer_get_time(), __ATOMIC_RELAXED);
    __atomic_fetch_add(&notifications, 1, __ATOMIC_RELEASE);
    xTaskNotify((TaskHandle_t)context, FAULT_BIT, eSetBits);
}

static void reset_observations(void) {
    // Called only after the previous tasks and driver have been released.
    assert(!amy_esp_platform_owned());
    uint32_t ignored;
    xTaskNotifyWait(0, UINT32_MAX, &ignored, 0);
    __atomic_store_n(&submissions, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&first_pending, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&max_write_us, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&max_render_us[0], 0, __ATOMIC_RELAXED);
    __atomic_store_n(&max_render_us[1], 0, __ATOMIC_RELAXED);
    __atomic_store_n(&max_submit_interval_us, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&last_submit_us, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&observe_signal, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&signal_seen, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&notifications, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&audio_deletes, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&render_entered, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&render_expired, 0, __ATOMIC_RELAXED);
    assert(!read_counter(&unsafe_deletes));
}

static amy_config_t r11_config(void) {
    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_I2S;
    config.midi = AMY_MIDI_IS_NONE;
    config.i2s_lrc = CONFIG_I2S_LRCLK;
    config.i2s_bclk = CONFIG_I2S_BCLK;
    config.i2s_dout = CONFIG_I2S_DOUT;
    config.i2s_din = CONFIG_I2S_DIN;
    config.i2s_mclk = CONFIG_I2S_MCLK;
    return config;
}

static void wait_fault(amy_err_t expected) {
    uint32_t bits = 0;
    assert(xTaskNotifyWait(0, FAULT_BIT, &bits, pdMS_TO_TICKS(1000)) == pdTRUE);
    assert(bits == FAULT_BIT && amy_esp_audio_status() == expected && amy_esp_audio_fault() == expected);
}

static void check_released(void) {
    assert(!amy_esp_platform_owned() && !amy_render_handle && !amy_fill_buffer_handle && !tx_handle);
    assert(amy_esp_audio_status() == AMY_ESP_ERR_NOT_READY);
    assert(amy_core_pin() == AMY_CORE_ERR_NOT_READY);
    assert(amy_esp_audio_stop() == AMY_OK && !read_counter(&unsafe_deletes));
}

struct heap_sample { size_t internal, dma, psram; };
static struct heap_sample heap_sample(const char *label) {
    const uint32_t caps[] = {MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT,
                             MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA, MALLOC_CAP_SPIRAM};
    size_t free_bytes[3];
    for (unsigned i = 0; i < 3; ++i) {
        free_bytes[i] = heap_caps_get_free_size(caps[i]);
        printf("HEAP %s caps=%" PRIx32 " free=%zu largest=%zu min=%zu\n", label, caps[i],
               free_bytes[i], heap_caps_get_largest_free_block(caps[i]), heap_caps_get_minimum_free_size(caps[i]));
    }
    return (struct heap_sample){free_bytes[0], free_bytes[1], free_bytes[2]};
}

static void check_heap(struct heap_sample baseline) {
    vTaskDelay(pdMS_TO_TICKS(HEAP_SETTLE_MS));
    struct heap_sample after = heap_sample("released");
    assert(heap_caps_check_integrity_all(true));
    assert(after.internal + HEAP_LOSS_LIMIT >= baseline.internal &&
           after.dma + HEAP_LOSS_LIMIT >= baseline.dma && after.psram + HEAP_LOSS_LIMIT >= baseline.psram);
}

static void check_running_profile(void) {
    assert(amy_render_handle && amy_fill_buffer_handle && tx_handle);
    assert(tx_handle->state == I2S_CHAN_STATE_RUNNING && tx_handle->role == I2S_ROLE_MASTER);
    assert(tx_handle->dma.desc_num == 6 && tx_handle->dma.frame_num == 256 &&
           tx_handle->dma.buf_size == TEST_BLOCK_BYTES && tx_handle->dma.auto_clear_after_cb &&
           !tx_handle->dma.auto_clear_before_cb);
    const i2s_std_config_t *config = tx_handle->mode_info;
    assert(config && config->clk_cfg.sample_rate_hz == 44100 &&
           config->slot_cfg.data_bit_width == I2S_DATA_BIT_WIDTH_32BIT &&
           config->slot_cfg.slot_mode == I2S_SLOT_MODE_STEREO && config->slot_cfg.bit_shift);
    assert(config->gpio_cfg.ws == 2 && config->gpio_cfg.bclk == 8 && config->gpio_cfg.dout == 5 &&
           config->gpio_cfg.din == I2S_GPIO_UNUSED && config->gpio_cfg.mclk == I2S_GPIO_UNUSED);
}

static void start_checked(void) {
    reset_observations();
    assert(amy_esp_audio_set_fault_notifier(notify_fault, owner) == AMY_OK);
    int64_t start = esp_timer_get_time();
    assert(amy_esp_audio_start(r11_config()) == AMY_OK);
    int64_t elapsed = esp_timer_get_time() - start;
    assert(amy_esp_audio_status() == AMY_OK && read_counter(&submissions) && read_counter(&first_pending));
    assert(elapsed < 2000000);
    check_running_profile();
    printf("READY first block start_us=%" PRId64 "\n", elapsed);
}

static void stop_checked(void) {
    int64_t start = esp_timer_get_time();
    assert(amy_esp_audio_stop() == AMY_OK);
    int64_t elapsed = esp_timer_get_time() - start;
    assert(elapsed < 1200000 && read_counter(&audio_deletes) == 2);
    check_released();
    printf("STOP us=%" PRId64 " submissions=%u max_write_us=%u max_submit_interval_us=%u"
           " max_render0_us=%u max_render1_us=%u\n", elapsed, read_counter(&submissions),
           read_counter(&max_write_us), read_counter(&max_submit_interval_us),
           read_counter(&max_render_us[0]), read_counter(&max_render_us[1]));
}

static void test_sdk_allocation(void) {
    // B3B2's allocation matchers, now through public standard-mode init.
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = 8, .ws = 2, .dout = 5, .din = I2S_GPIO_UNUSED},
    };
    for (unsigned point = 1; point <= 3; ++point) {
        i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
        channel_config.dma_desc_num = 6;
        channel_config.dma_frame_num = 256;
        i2s_chan_handle_t channel = NULL;
        assert(i2s_new_channel(&channel_config, &channel, NULL) == ESP_OK);
        arm(point <= 2 ? DMA_TABLE : PM_LOCK, point);
        assert(i2s_channel_init_std_mode(channel, &config) == ESP_ERR_NO_MEM);
        injected_once();
        assert(channel->state == I2S_CHAN_STATE_REGISTER && !channel->pm_lock);
        if (point <= 2) assert(!channel->dma.desc && !channel->dma.bufs && !channel->dma.buf_size);
        assert(xSemaphoreTake(channel->mutex, pdMS_TO_TICKS(100)) == pdTRUE);
        assert(xSemaphoreGive(channel->mutex) == pdTRUE);
        assert(i2s_del_channel(channel) == ESP_OK);
        channel = NULL;
        assert(i2s_new_channel(&channel_config, &channel, NULL) == ESP_OK);
        assert(i2s_channel_init_std_mode(channel, &config) == ESP_OK);
        assert(i2s_del_channel(channel) == ESP_OK);
        printf("PASS SDK public initialization fault %u\n", point);
    }
}

static void test_start_failure(enum fault point, unsigned allocation, amy_err_t expected, unsigned deletes) {
    reset_observations();
    assert(amy_esp_audio_set_fault_notifier(notify_fault, owner) == AMY_OK);
    arm(point, allocation);
    assert(amy_esp_audio_start(r11_config()) == expected);
    injected_once();
    check_released();
    assert(!read_counter(&submissions));
    assert(read_counter(&audio_deletes) == deletes);
    if (point == SHORT_WRITE) assert(read_counter(&notifications) == 1);
    else assert(!read_counter(&notifications));
    start_checked();
    stop_checked();
    printf("PASS startup fault %d point=%u error=%d\n", point, allocation, expected);
}

static void test_runtime(void) {
    start_checked();
    vTaskDelay(pdMS_TO_TICKS(200));
    assert(read_counter(&submissions) >= 16);
    unsigned armed_at = (unsigned)esp_timer_get_time();
    arm(SHORT_WRITE, 0);
    wait_fault(AMY_ESP_ERR_IO);
    injected_once();
    assert(read_counter(&notifications) == 1 && __atomic_load_n(&notified_error, __ATOMIC_RELAXED) == AMY_ESP_ERR_IO);
    unsigned fault_us = read_counter(&first_fault_time_us) - armed_at;
    unsigned wake_us = (unsigned)esp_timer_get_time() - read_counter(&first_fault_time_us);
    assert(amy_esp_platform_owned() && tx_handle && amy_core_deinit() == AMY_CORE_ERR_BUSY);
    unsigned before = read_counter(&submissions);
    vTaskDelay(pdMS_TO_TICKS(100));
    assert(read_counter(&notifications) == 1 && read_counter(&submissions) == before);
    stop_checked();
    assert(amy_esp_audio_fault() == AMY_ESP_ERR_IO);
    printf("PASS runtime notification fault_us=%u owner_wake_us=%u\n", fault_us, wake_us);
}

static void test_native_recovery(void) {
    reset_observations();
    assert(native_audio_start(owner, FAULT_BIT) == AMY_OK);
    assert(native_audio_get_state() == NATIVE_AUDIO_RUNNING && read_counter(&first_pending));
    check_running_profile();
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    assert(amy_try_grab_render_lock(100));
    assert(instrument_get_num_voices(1, voices) == 6);
    amy_release_render_lock();
    amy_event note = amy_default_event();
    note.synth = 1;
    note.midi_note = 60;
    note.velocity = 0.1f;
    __atomic_store_n(&observe_signal, 1, __ATOMIC_RELEASE);
    amy_add_event(&note);
    vTaskDelay(pdMS_TO_TICKS(200));
    assert(read_counter(&signal_seen));
    printf("NOJU signal submitted max_render0_us=%u max_render1_us=%u max_submit_interval_us=%u\n",
        read_counter(&max_render_us[0]), read_counter(&max_render_us[1]), read_counter(&max_submit_interval_us));
    TaskHandle_t render = amy_render_handle, fill = amy_fill_buffer_handle;
    i2s_chan_handle_t tx = tx_handle;
    arm(STALL_RENDER, 0);
    wait_fault(AMY_ESP_ERR_TIMEOUT);
    injected_once();
    assert(read_counter(&render_entered) && !read_counter(&render_expired));
    int64_t start = esp_timer_get_time();
    assert(native_audio_recover() == AMY_ESP_ERR_TIMEOUT);
    int64_t elapsed = esp_timer_get_time() - start;
    assert(elapsed >= 1000000 && elapsed < 1800000);
    assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED && amy_esp_platform_owned());
    assert(native_audio_first_fault() == AMY_ESP_ERR_TIMEOUT && !read_counter(&render_expired));
    assert(amy_render_handle == render && amy_fill_buffer_handle == fill && tx_handle == tx);
    assert(!read_counter(&audio_deletes) && amy_core_deinit() == AMY_CORE_ERR_BUSY);
    assert(native_audio_start(owner, FAULT_BIT) == AMY_CORE_ERR_BUSY);
    unsigned before = read_counter(&submissions);
    printf("PASS retained render resources, bounded release_us=%" PRId64 "\n", elapsed);
    assert(xSemaphoreGive(render_gate) == pdTRUE);
    assert(native_audio_recover() == AMY_OK);
    assert(native_audio_get_state() == NATIVE_AUDIO_RUNNING && native_audio_first_fault() == AMY_ESP_ERR_TIMEOUT);
    assert(amy_esp_audio_status() == AMY_OK && read_counter(&submissions) > before && read_counter(&audio_deletes) == 2);
    check_running_profile();
    assert(amy_try_grab_render_lock(100));
    assert(instrument_get_num_voices(1, voices) == 6);
    amy_release_render_lock();
    assert(native_audio_stop() == AMY_OK && read_counter(&audio_deletes) == 4);
    check_released();
    puts("PASS shared NOJU recovery after confirmed quiescence");
}

void app_main(void) {
    __atomic_store_n(&owner, xTaskGetCurrentTaskHandle(), __ATOMIC_RELEASE);
    render_gate = xSemaphoreCreateBinaryStatic(&gate_storage);
    assert(render_gate && esp_psram_is_initialized());
    puts("BEGIN M1-012B3C-1c R11 audio validation (app-only)");
    heap_sample("boot");
    test_sdk_allocation();
    start_checked();
    heap_sample("running");
    stop_checked();
    // Warm up the real shared module and SDK lazy allocations before comparing heaps.
    assert(native_audio_start(owner, FAULT_BIT) == AMY_OK);
    assert(native_audio_stop() == AMY_OK);
    check_released();
    vTaskDelay(pdMS_TO_TICKS(HEAP_SETTLE_MS));
    struct heap_sample baseline = heap_sample("baseline");
    test_start_failure(CORE_ALLOC, 1, AMY_CORE_ERR_ALLOC, 0);
    test_start_failure(CORE_ALLOC, 3, AMY_CORE_ERR_ALLOC, 0);
    test_start_failure(NEW_TX, 0, ESP_ERR_NO_MEM, 0);
    test_start_failure(ENABLE_TX, 0, ESP_ERR_INVALID_STATE, 0);
    test_start_failure(CREATE_FILL, 0, AMY_ESP_ERR_TASK, 1);
    test_start_failure(SHORT_WRITE, 0, AMY_ESP_ERR_IO, 2);
    check_heap(baseline);
    test_runtime();
    check_heap(baseline);
    test_native_recovery();
    check_heap(baseline);
    // Last case intentionally retains ambiguous driver ownership. The SDK
    // direct tests above proved cleanup; AMY's conservative policy still applies.
    reset_observations();
    arm(PM_LOCK, 0);
    assert(native_audio_start(owner, FAULT_BIT) == AMY_ESP_ERR_DRIVER_STATE);
    injected_once();
    assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED && amy_esp_platform_owned());
    assert(!amy_render_handle && !amy_fill_buffer_handle && tx_handle);
    assert(native_audio_recover() == NATIVE_AUDIO_ERR_TERMINAL);
    assert(native_audio_start(owner, FAULT_BIT) == AMY_CORE_ERR_BUSY);
    assert(amy_core_deinit() == AMY_CORE_ERR_BUSY);
    assert(heap_caps_check_integrity_all(true));
    heap_sample("terminal-retained");
    puts("PASS ambiguous driver state retained; reset into ROM for restoration");
    puts("PASS M1-012B3C-1c ALL CASES (terminal resources intentionally retained)");
    fflush(stdout);
    for (;;) vTaskSuspend(NULL);
}
