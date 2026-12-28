/* SPDX-License-Identifier: MIT */
/* Actual patched ESP api.c/i2s.c with concurrent host RTOS/driver mocks.
 * The engine leaf functions are mocked; its real core is separately tested. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "amy.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/i2s_std.h"
#include "modula/module_registry.h"
#include "native_audio.h"

enum { OWNER, RENDER, FILL, ROLE_COUNT };
enum Fault {
    NONE, NEW_TX, NEW_RX, INIT_TX, INIT_RX, ENABLE_TX, ENABLE_RX,
    CREATE_SEM, CREATE_RENDER, CREATE_FILL, WRITE_ERROR, WRITE_SHORT,
    READ_ERROR, READ_SHORT, DISABLE_TX, DELETE_TX, INIT_PM_OOM
};
static volatile LONG fault;
static volatile LONG tasks, channels, io_active, core_allocated;
static volatile LONG dispatches, mixes, submissions, rendered_cores;
static volatile LONG pre_render_phase;
static volatile LONG midi_starts, midi_stops, transfers;
static volatile LONG release_checks;
enum { INSTRUMENT_LOCK_MS = 100 };
static HANDLE render_lock, timed_wait_entered;
static SemaphoreHandle_t completion;
static _Thread_local TaskHandle_t current_task;
static HANDLE render_gate, write_gate, park_gate[ROLE_COUNT], done_dropped;
static HANDLE render_entered, write_entered, park_entered[ROLE_COUNT];
static volatile LONG drop_completion, drop_render_exit_notification;
static volatile LONG hold_render, hold_write, hold_park[ROLE_COUNT];
static volatile LONG request_self_stop, self_stop_rejected;
static volatile LONG expected_capture;
static volatile LONG legacy;
static HANDLE fault_event;
static volatile LONG fault_bits, fault_notifications, trip_overload;
static volatile LONG instrument_active, fail_instrument_activate;

static LONG read_long(volatile LONG *value) {
    return InterlockedCompareExchange(value, 0, 0);
}

static bool failing(enum Fault expected) {
    return read_long(&fault) == expected;
}

static void assert_no_consumers(void) {
    assert(!read_long(&tasks));
    assert(!read_long(&io_active));
    InterlockedIncrement(&release_checks);
}

struct mock_task {
    HANDLE thread, notifications, retire;
    void (*entry)(void *);
    void *argument;
    LONG role;
    volatile LONG state;
};
static struct mock_task owner;
void park_main(void);
static bool main_script;
static uint32_t wait_for_late_ui(void);

TaskHandle_t xTaskGetCurrentTaskHandle(void) {
    return current_task ? current_task : &owner;
}

static DWORD WINAPI task_entry(LPVOID arg) {
    struct mock_task *task = arg;
    current_task = task;
    InterlockedExchange(&task->state, eRunning);
    task->entry(task->argument);
    assert(!"AMY worker returned without parking");
    return 1;
}

BaseType_t xTaskCreatePinnedToCore(void (*entry)(void *), const char *name,
                                  uint32_t stack, void *arg, unsigned priority,
                                  TaskHandle_t *handle, BaseType_t core) {
    int role = !strcmp(name, AMY_RENDER_TASK_NAME) ? RENDER : FILL;
    assert(priority == 24);
    assert(core == (role == RENDER ? 0 : 1));
    assert(stack == (role == RENDER ? 12u * 1024 : 16u * 1024));
    assert(read_long(&core_allocated));
    if (failing(role == RENDER ? CREATE_RENDER : CREATE_FILL)) return pdFALSE;
    struct mock_task *task = calloc(1, sizeof(*task));
    assert(task);
    task->entry = entry;
    task->argument = arg;
    task->role = role;
    task->notifications = CreateSemaphore(NULL, 0, LONG_MAX, NULL);
    task->retire = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(task->notifications && task->retire);
    task->thread = CreateThread(NULL, 0, task_entry, task, CREATE_SUSPENDED, NULL);
    assert(task->thread);
    *handle = task;  // Publish the handle before the worker can run.
    InterlockedIncrement(&tasks);
    assert(ResumeThread(task->thread) != (DWORD)-1);
    return pdPASS;
}

void xTaskNotifyGive(TaskHandle_t task) {
    assert(task && read_long(&task->state) != eDeleted);
    if (task->role == RENDER) {
        if (xTaskGetCurrentTaskHandle()->role == FILL) {
            InterlockedIncrement(&dispatches);
        } else if (InterlockedExchange(&drop_render_exit_notification, 0)) {
            return;  // Simulate a missing worker shutdown acknowledgement.
        }
    }
    assert(ReleaseSemaphore(task->notifications, 1, NULL));
}

uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t ticks) {
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    if (self == &owner && main_script) {
        assert(clear && ticks == portMAX_DELAY);
        return wait_for_late_ui();
    }
    InterlockedExchange(&self->state, eBlocked);
    DWORD result = WaitForSingleObject(self->notifications, ticks);
    InterlockedExchange(&self->state, eRunning);
    if (result == WAIT_TIMEOUT) return 0;
    assert(result == WAIT_OBJECT_0);
    uint32_t count = 1;
    if (clear) {
        while (WaitForSingleObject(self->notifications, 0) == WAIT_OBJECT_0) ++count;
    }
    return count;
}

void vTaskDelay(TickType_t ticks) { Sleep(ticks); }
TickType_t xTaskGetTickCount(void) { return (TickType_t)GetTickCount64(); }

void vTaskSuspend(TaskHandle_t task) {
    assert(!task);
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    if (self == &owner) park_main();  // app_main parking its owner task.
    assert(self->role == RENDER || self->role == FILL);
    // The production task has already published its final ack. Simulate a
    // delayed suspend to prove the owner also checks the actual task state.
    if (read_long(&hold_park[self->role])) {
        SetEvent(park_entered[self->role]);
        assert(WaitForSingleObject(park_gate[self->role], INFINITE) == WAIT_OBJECT_0);
    }
    InterlockedExchange(&self->state, eSuspended);
    assert(WaitForSingleObject(self->retire, INFINITE) == WAIT_OBJECT_0);
    ExitThread(0);
}

eTaskState eTaskGetState(TaskHandle_t task) {
    assert(task);
    return (eTaskState)read_long(&task->state);
}

void vTaskDelete(TaskHandle_t task) {
    assert(task && task != &owner && eTaskGetState(task) == eSuspended);
    SetEvent(task->retire);
    assert(WaitForSingleObject(task->thread, 5000) == WAIT_OBJECT_0);
    InterlockedExchange(&task->state, eDeleted);
    CloseHandle(task->thread);
    CloseHandle(task->retire);
    CloseHandle(task->notifications);
    free(task);
    InterlockedDecrement(&tasks);
}

// Native owner notification. Only an AMY audio task may raise it.
BaseType_t xTaskNotify(TaskHandle_t task, uint32_t value, eNotifyAction action) {
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    assert(task == &owner && action == eSetBits && value);
    assert(self->role == RENDER || self->role == FILL);
    InterlockedOr(&fault_bits, (LONG)value);
    InterlockedIncrement(&fault_notifications);
    SetEvent(fault_event);
    return pdPASS;
}

SemaphoreHandle_t xSemaphoreCreateBinary(void) {
    assert(!completion);
    if (failing(CREATE_SEM)) return NULL;
    completion = CreateSemaphore(NULL, 0, 1, NULL);
    assert(completion);
    return completion;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks) {
    assert(sem && sem == completion);
    assert(ticks != portMAX_DELAY);
    DWORD result = WaitForSingleObject(sem, ticks);
    assert(result == WAIT_OBJECT_0 || result == WAIT_TIMEOUT);
    return result == WAIT_OBJECT_0;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t sem) {
    assert(sem && sem == completion);
    if (InterlockedExchange(&drop_completion, 0)) {
        SetEvent(done_dropped);
        return pdTRUE;
    }
    return ReleaseSemaphore(sem, 1, NULL) != 0;
}

void vSemaphoreDelete(SemaphoreHandle_t sem) {
    assert_no_consumers();
    assert(sem && sem == completion);
    CloseHandle(sem);
    completion = NULL;
}

struct mock_channel {
    bool allocated, configured, enabled, tx;
};
static struct mock_channel tx_channel, rx_channel;

static void acquire_channel(struct mock_channel *channel, bool tx) {
    assert(!channel->allocated);
    *channel = (struct mock_channel){ .allocated = true, .tx = tx };
    InterlockedIncrement(&channels);
}

esp_err_t i2s_new_channel(const i2s_chan_config_t *config, i2s_chan_handle_t *tx,
                         i2s_chan_handle_t *rx) {
    assert(config->id == I2S_NUM_AUTO && config->role == I2S_ROLE_MASTER);
    assert(config->dma_desc_num == 6 && config->dma_frame_num == 256);
    assert(!config->auto_clear_before_cb);
#ifdef MODULA_NATIVE_I2S_AUTO_CLEAR
    assert(config->auto_clear_after_cb);
#else
    assert(!config->auto_clear_after_cb);
#endif
    assert(tx && !!rx == !!read_long(&expected_capture));
    assert(!*tx && (!rx || !*rx));
    if (failing(NEW_TX)) return ESP_ERR_NO_MEM;
    acquire_channel(&tx_channel, true);
    *tx = &tx_channel;
    if (rx) {
        // IDF can publish TX before its RX registration fails.
        if (failing(NEW_RX)) return ESP_ERR_NO_MEM;
        acquire_channel(&rx_channel, false);
        *rx = &rx_channel;
    }
    return ESP_OK;
}

esp_err_t i2s_channel_init_std_mode(i2s_chan_handle_t channel, const i2s_std_config_t *config) {
    assert(channel && channel->allocated && !channel->configured);
    assert(config->clk_cfg.sample_rate_hz == 44100);
    assert(config->slot_cfg.data_bit_width == 32 && config->slot_cfg.slot_mode == 2);
    assert(config->slot_cfg.philips);
    assert(config->gpio_cfg.ws == 2 && config->gpio_cfg.bclk == 8 && config->gpio_cfg.dout == 5);
    assert(config->gpio_cfg.mclk == -1);
    if (channel->tx && failing(INIT_PM_OOM)) return ESP_ERR_NO_MEM;
    if (failing(channel->tx ? INIT_TX : INIT_RX)) return ESP_ERR_INVALID_STATE;
    channel->configured = true;
    return ESP_OK;
}

esp_err_t i2s_channel_enable(i2s_chan_handle_t channel) {
    assert(channel && channel->allocated && channel->configured && !channel->enabled);
    if (failing(channel->tx ? ENABLE_TX : ENABLE_RX)) return ESP_ERR_INVALID_STATE;
    channel->enabled = true;
    return ESP_OK;
}

esp_err_t i2s_channel_disable(i2s_chan_handle_t channel) {
    assert_no_consumers();
    assert(channel && channel->allocated && channel->enabled);
    if (channel->tx && failing(DISABLE_TX)) return ESP_ERR_INVALID_STATE;
    channel->enabled = false;
    return ESP_OK;
}

esp_err_t i2s_del_channel(i2s_chan_handle_t channel) {
    assert_no_consumers();
    assert(channel && channel->allocated && !channel->enabled);
    assert(!(channel->tx && failing(INIT_PM_OOM)));
    if (channel->tx && failing(DELETE_TX)) return ESP_ERR_INVALID_STATE;
    channel->allocated = false;
    InterlockedDecrement(&channels);
    return ESP_OK;
}

esp_err_t i2s_channel_write(i2s_chan_handle_t channel, const void *buffer,
                           size_t size, size_t *written, uint32_t timeout_ms) {
    assert(channel && channel->allocated && channel->enabled && channel->tx);
    assert(buffer && size == 2048 && timeout_ms > 0 && timeout_ms <= 100);
    assert(read_long(&core_allocated) && read_long(&mixes) > read_long(&submissions));
    assert(InterlockedIncrement(&io_active) == 1);
    if (read_long(&hold_write)) {
        SetEvent(write_entered);
        // Can simulate a driver failing to respect the supplied timeout.
        assert(WaitForSingleObject(write_gate, INFINITE) == WAIT_OBJECT_0);
    }
    Sleep(2);  // Simulate DMA pacing.
    esp_err_t result = failing(WRITE_ERROR) ? ESP_ERR_TIMEOUT : ESP_OK;
    *written = (result != ESP_OK || failing(WRITE_SHORT)) ? size / 2 : size;
    if (result == ESP_OK && *written == size) InterlockedIncrement(&submissions);
    InterlockedDecrement(&io_active);
    return result;
}

esp_err_t i2s_channel_read(i2s_chan_handle_t channel, void *buffer, size_t size,
                          size_t *read, uint32_t timeout_ms) {
    assert(channel && channel->allocated && channel->enabled && !channel->tx);
    assert(size == 2048 && timeout_ms > 0 && timeout_ms <= 100);
    assert(InterlockedIncrement(&io_active) == 1);
    memset(buffer, 0, size);
    esp_err_t result = failing(READ_ERROR) ? ESP_ERR_TIMEOUT : ESP_OK;
    *read = (result != ESP_OK || failing(READ_SHORT)) ? size / 2 : size;
    InterlockedDecrement(&io_active);
    return result;
}

/* Core stubs. api.c's real ownership and checked lifecycle call these. */
global_state_t amy_global;
static output_sample_type input_block[AMY_BLOCK_SIZE * AMY_NCHANS];
static output_sample_type output_block[AMY_BLOCK_SIZE * AMY_NCHANS];
output_sample_type *amy_in_block = input_block;
output_sample_type *amy_external_in_block = input_block;
output_sample_type *amy_out_block = output_block;

int8_t global_init(amy_config_t config) {
    assert(!read_long(&core_allocated));
    memset(&amy_global, 0, sizeof(amy_global));
    amy_global.config = config;
    InterlockedExchange(&mixes, 0);
    InterlockedExchange(&submissions, 0);
    InterlockedExchange(&rendered_cores, 0);
    InterlockedExchange(&core_allocated, 1);
    return AMY_OK;
}
int8_t oscs_init(void) { assert(read_long(&core_allocated)); return AMY_OK; }
void amy_profiles_init(void) {}
void oscs_deinit(void) {
    assert_no_consumers();
    assert(!completion && !read_long(&channels));
    assert(read_long(&core_allocated));
}
void global_deinit(void) {
    assert_no_consumers();
    assert(!read_long(&instrument_active));  // Never free a core an instrument uses.
    assert(InterlockedExchange(&core_allocated, 0) == 1);
}

// ESP-IDF uses a timed mutex. Sleep-based probes can miss every gap
// between render blocks. Keep the existing blocking take for the fill
// task and a single bounded take for the instrument owner.
void amy_grab_render_lock(void) {
    assert(WaitForSingleObject(render_lock, INFINITE) == WAIT_OBJECT_0);
}
void amy_release_render_lock(void) {
    assert(ReleaseMutex(render_lock));
}

static DWORD wait_render_mutex(DWORD timeout_ms) {
    if (timed_wait_entered && timeout_ms) {
        assert(timeout_ms == INSTRUMENT_LOCK_MS);
        assert(SetEvent(timed_wait_entered));
    }
    return WaitForSingleObject(render_lock, timeout_ms);
}

bool amy_try_grab_render_lock(uint32_t timeout_ms) {
    DWORD result = wait_render_mutex(timeout_ms);
    assert(result == WAIT_OBJECT_0 || result == WAIT_TIMEOUT);
    return result == WAIT_OBJECT_0;
}

void amy_execute_deltas(void) {
    assert(read_long(&core_allocated));
    InterlockedExchange(&rendered_cores, 0);
    if (amy_global.config.amy_external_pre_render_hook)
        assert(InterlockedCompareExchange(&pre_render_phase, 1, 0) == 0);
}
void amy_render(uint16_t start, uint16_t end, uint8_t core) {
    assert(read_long(&core_allocated));
    assert(end > start);
    if (amy_global.config.amy_external_pre_render_hook) {
        assert(read_long(&pre_render_phase) == 2);
        if (core == 1) assert(!amy_try_grab_render_lock(0));
    }
    if (core == 1 && InterlockedExchange(&request_self_stop, 0)) {
        assert(amy_esp_audio_stop() == AMY_CORE_ERR_BUSY);
        assert(amy_core_deinit() == AMY_CORE_ERR_BUSY);
        InterlockedExchange(&self_stop_rejected, 1);
    }
    if (core == 1 && read_long(&hold_render)) {
        SetEvent(render_entered);
        assert(WaitForSingleObject(render_gate, INFINITE) == WAIT_OBJECT_0);
    }
    InterlockedOr(&rendered_cores, 1L << core);
}
int16_t *amy_fill_buffer(void) {
    assert(read_long(&core_allocated));
    assert(read_long(&rendered_cores) == (amy_global.config.platform.multicore ? 3 : 1));
    if (amy_global.config.amy_external_pre_render_hook)
        assert(InterlockedCompareExchange(&pre_render_phase, 0, 2) == 2);
    if (InterlockedExchange(&trip_overload, 0)) {
        amy_global.overload_threshold_us = 1;
        amy_global.render_us = 32000;
        amy_global.overload_blocks = 0;
    }
    InterlockedIncrement(&mixes);
    return output_block;
}
int64_t amy_get_us(void) { return (int64_t)GetTickCount64() * 1000; }
void transfer_init(void) {
    assert(read_long(&legacy));
    InterlockedIncrement(&transfers);
}
void run_midi(void) {
    assert(read_long(&legacy));
    assert(amy_esp_audio_status() ==
           (amy_global.config.platform.multithread ? AMY_OK : AMY_ESP_ERR_NOT_READY));
    InterlockedIncrement(&midi_starts);
}
void stop_midi(void) {
    assert(read_long(&legacy));
    assert_no_consumers();
    InterlockedIncrement(&midi_stops);
}
void esp_poll_midi(void) { assert(0); }

/* Unused engine/parse paths referenced by the legacy and overload functions
 * in api.c. A call is a test failure, including any file operation. */
void amy_grab_lock(void) { assert(0); }
void amy_release_lock(void) { assert(0); }
void amy_deltas_reset(void) { assert(0); }
int peek_stack(const char *tag) { (void)tag; return 0; }
void *malloc_caps(uint32_t size, uint32_t caps) { (void)size; (void)caps; assert(0); return NULL; }
void amy_oom(const char *fmt, ...) { (void)fmt; assert(0); }
int sprint_event(amy_event *e, char *s, size_t len, bool wirecode) {
    (void)e; (void)s; (void)len; (void)wirecode; assert(0); return 0;
}
void patches_reset_patch(int number) { (void)number; assert(0); }
void amy_event_to_deltas_queue(amy_event *e, uint16_t osc, uint16_t count, struct delta **queue) {
    (void)e; (void)osc; (void)count; (void)queue; assert(0);
}
void juno_filter_midi_handler(uint8_t *bytes, uint16_t len, uint8_t sysex) {
    (void)bytes; (void)len; (void)sysex; assert(0);
}
size_t yield_event_from_message(char *message, amy_event *e, size_t pos) {
    (void)message; (void)e; (void)pos; assert(0); return 0;
}
void parse_transfer_message(char *message, uint16_t len) {
    (void)message; (void)len; assert(0);
}
void handle_ticks_message(char *message) { (void)message; assert(0); }

/* A registered "noju" with the production instrument's core pin and bounded
 * render-lock protocol. Engine access asserts that the core is still alive. */
static bool test_instrument_init(unsigned char *state) { state[0] = 0; return true; }
static void test_instrument_deinit(unsigned char *state) { assert(state[0] == 0); }
static bool mixed_fault, keep_sound;
static unsigned resumed;
static void inject_write_fault(void);
static bool test_instrument_activate(unsigned char *state) {
    if (amy_core_pin() != AMY_OK) return false;
    if (!amy_try_grab_render_lock(INSTRUMENT_LOCK_MS)) {
        amy_core_unpin();
        return false;
    }
    assert(read_long(&core_allocated));
    bool activated = !read_long(&fail_instrument_activate);
    amy_release_render_lock();
    if (!activated) {
        amy_core_unpin();
        return false;
    }
    state[0] = 1;
    InterlockedExchange(&instrument_active, 1);
    if (mixed_fault && keep_sound) {
        keep_sound = false; // Successful activation consumes the one-shot RAM slot.
        if (++resumed == 1) inject_write_fault(); // Before the owner's status check.
    }
    return true;
}
static esp_err_t ui_fault;
static bool lose_ui_on_release;
static bool test_instrument_deactivate(unsigned char *state) {
    if (lose_ui_on_release) ui_fault = ESP_ERR_NO_MEM;
    assert(state[0] == 1);
    if (!amy_try_grab_render_lock(INSTRUMENT_LOCK_MS)) return false;
    assert(read_long(&core_allocated));
    amy_release_render_lock();
    amy_core_unpin();
    state[0] = 0;
    InterlockedExchange(&instrument_active, 0);
    return true;
}
static const modula_module_descriptor test_instrument = {
    .identifier = "noju", .name = "NOJU test", .version = "1",
    .state_size = 1, .state_alignment = 1,
    .init = test_instrument_init, .deinit = test_instrument_deinit,
    .activate = test_instrument_activate, .deactivate = test_instrument_deactivate,
};
static const modula_module_descriptor *const test_instruments[] = { &test_instrument };
const modula_module_registry modula_instruments = { test_instruments, 1 };

static amy_config_t config(bool capture) {
    amy_config_t c = amy_default_config();
    c.audio = AMY_AUDIO_IS_I2S;
    c.midi = AMY_MIDI_IS_NONE;
    c.features.audio_in = capture;
    c.features.default_synths = 0;
    c.features.startup_bleep = 0;
    c.i2s_lrc = 2;
    c.i2s_bclk = 8;
    c.i2s_dout = 5;
    c.i2s_din = capture ? 6 : -1;
    c.i2s_mclk = -1;
    InterlockedExchange(&expected_capture, capture);
    return c;
}

static void check_released(void) {
    assert(!read_long(&tasks) && !completion && !read_long(&channels));
    assert(!read_long(&core_allocated) && !amy_esp_platform_owned());
    assert(amy_esp_audio_status() == AMY_ESP_ERR_NOT_READY);
    assert(amy_esp_audio_stop() == AMY_OK);
}

static void check_retained(void) {
    assert(read_long(&core_allocated) && amy_esp_platform_owned());
    assert(amy_core_deinit() == AMY_CORE_ERR_BUSY);
    assert(read_long(&channels) > 0);
}

static void wait_event(HANDLE event) {
    assert(WaitForSingleObject(event, 5000) == WAIT_OBJECT_0);
}

static DWORD WINAPI acquire_between_blocks(LPVOID unused) {
    (void)unused;
    assert(!amy_try_grab_render_lock(0));
    assert(amy_try_grab_render_lock(INSTRUMENT_LOCK_MS));
    amy_release_render_lock();
    return 0;
}

static void test_render_lock_handoff(void) {
    // Hold the first block until a bounded wait is requested. Repeated
    // zero-time probes cannot trigger the release. No sleep races.
    timed_wait_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(timed_wait_entered);
    amy_grab_render_lock();
    HANDLE waiter = CreateThread(NULL, 0, acquire_between_blocks, NULL, 0, NULL);
    assert(waiter);
    wait_event(timed_wait_entered);
    amy_release_render_lock();
    wait_event(waiter);
    assert(amy_try_grab_render_lock(0));
    amy_release_render_lock();
    CloseHandle(waiter);
    CloseHandle(timed_wait_entered);
    timed_wait_entered = NULL;
    puts("Timed render-lock handoff and next block acquisition passed");
}

static void reset_gate(HANDLE gate, HANDLE entered, volatile LONG *flag) {
    ResetEvent(gate);
    ResetEvent(entered);
    InterlockedExchange(flag, 1);
}

static void release_gate(HANDLE gate, volatile LONG *flag) {
    InterlockedExchange(flag, 0);
    SetEvent(gate);
}

static void test_acquisition_failures(void) {
    const enum Fault cases[] = { NEW_TX, NEW_RX, INIT_TX, INIT_RX, ENABLE_TX, ENABLE_RX,
        CREATE_SEM, CREATE_RENDER, CREATE_FILL, WRITE_ERROR, WRITE_SHORT, READ_ERROR, READ_SHORT };
    const amy_err_t expected[] = { ESP_ERR_NO_MEM, ESP_ERR_NO_MEM,
        ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_STATE, ESP_ERR_INVALID_STATE,
        AMY_ESP_ERR_SEMAPHORE, AMY_ESP_ERR_TASK, AMY_ESP_ERR_TASK,
        ESP_ERR_TIMEOUT, AMY_ESP_ERR_IO, ESP_ERR_TIMEOUT, AMY_ESP_ERR_IO };
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
        amy_config_t c = config(true);
        InterlockedExchange(&fault, cases[i]);
        assert(amy_esp_audio_start(c) == expected[i]);
        check_released();
        InterlockedExchange(&fault, NONE);
        assert(amy_esp_audio_start(c) == AMY_OK);
        assert(amy_esp_audio_status() == AMY_OK);
        assert(amy_esp_audio_stop() == AMY_OK);
        check_released();
    }
    printf("13 acquisition/first-block failures with successful cleanup and retry passed\n");
}

static DWORD WINAPI release_first_write(LPVOID arg) {
    (void)arg;
    wait_event(write_entered);
    assert(amy_esp_audio_status() == AMY_ESP_ERR_NOT_READY);
    assert(read_long(&io_active) == 1);
    Sleep(25);
    release_gate(write_gate, &hold_write);
    return 0;
}

static void verify_pre_render_order(void) {
    assert(xTaskGetCurrentTaskHandle()->role == FILL);
    assert(InterlockedCompareExchange(&pre_render_phase, 2, 1) == 1);
}

static void test_actual_ready(void) {
    amy_config_t c = config(false);
    c.platform.multicore = 1;
    c.amy_external_pre_render_hook = verify_pre_render_order;
    reset_gate(write_gate, write_entered, &hold_write);
    HANDLE helper = CreateThread(NULL, 0, release_first_write, NULL, 0, NULL);
    assert(helper);
    assert(amy_esp_audio_start(c) == AMY_OK);
    assert(amy_esp_audio_status() == AMY_OK);
    wait_event(helper);
    CloseHandle(helper);
    assert(amy_esp_audio_start(c) == AMY_CORE_ERR_BUSY);
    assert(amy_core_deinit() == AMY_CORE_ERR_BUSY);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    puts("Readiness requires first completed I2S submission; block hook precedes both render cores");
}

static void assert_stop_timeout(void) {
    ULONGLONG started = GetTickCount64();
    assert(amy_esp_audio_stop() == AMY_ESP_ERR_TIMEOUT);
    ULONGLONG elapsed = GetTickCount64() - started;
    assert(elapsed >= 900 && elapsed < 2500);
    check_retained();
    assert(read_long(&tasks) == 2 && completion);
}

static void test_inflight(bool rendering) {
    amy_config_t c = config(false);
    assert(amy_esp_audio_start(c) == AMY_OK);
    HANDLE gate = rendering ? render_gate : write_gate;
    HANDLE entered = rendering ? render_entered : write_entered;
    volatile LONG *hold = rendering ? &hold_render : &hold_write;
    reset_gate(gate, entered, hold);
    wait_event(entered);
    LONG before = read_long(&dispatches);
    assert_stop_timeout();
    assert(read_long(&dispatches) == before);
    release_gate(gate, hold);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    printf("Stop timeout during in-flight %s retained resources; retry passed\n",
           rendering ? "secondary render" : "I2S write");
}

struct delayed_release {
    HANDLE gate;
    volatile LONG *hold;
};

static DWORD WINAPI release_after_delay(LPVOID arg) {
    struct delayed_release *release = arg;
    TickType_t start = xTaskGetTickCount();
    while (amy_esp_audio_status() == AMY_OK) {
        assert((TickType_t)(xTaskGetTickCount() - start) < 5000);
        Sleep(1);
    }
    Sleep(25);
    release_gate(release->gate, release->hold);
    return 0;
}

static void test_inflight_completion(bool rendering) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    struct delayed_release release = {
        .gate = rendering ? render_gate : write_gate,
        .hold = rendering ? &hold_render : &hold_write
    };
    HANDLE entered = rendering ? render_entered : write_entered;
    reset_gate(release.gate, entered, release.hold);
    wait_event(entered);
    LONG before = read_long(&dispatches);
    HANDLE helper = CreateThread(NULL, 0, release_after_delay, &release, 0, NULL);
    assert(helper);
    assert(amy_esp_audio_stop() == AMY_OK);
    wait_event(helper);
    CloseHandle(helper);
    assert(read_long(&dispatches) == before);
    check_released();
    printf("Normal stop joined in-flight %s before release\n",
           rendering ? "secondary render" : "I2S write");
}

static void test_runtime_failure(void) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    InterlockedExchange(&fault, WRITE_SHORT);
    TickType_t start = xTaskGetTickCount();
    while (amy_esp_audio_status() == AMY_OK) {
        assert((TickType_t)(xTaskGetTickCount() - start) < 5000);
        Sleep(1);
    }
    assert(amy_esp_audio_status() == AMY_ESP_ERR_IO);
    check_retained();
    InterlockedExchange(&fault, NONE);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    puts("Runtime short write revoked readiness and retained core until stop");
}

static uint32_t forbidden_open(char *filename, const char *mode) {
    (void)filename; (void)mode; assert(0); return 0;
}

static void test_config_guard(void) {
    amy_config_t c = config(false);
    c.midi = AMY_MIDI_IS_UART;
    assert(amy_esp_audio_start(c) == AMY_ESP_ERR_CONFIG);
    check_released();
    c = config(false);
    c.platform.multithread = 0;
    assert(amy_esp_audio_start(c) == AMY_ESP_ERR_CONFIG);
    check_released();
    c = config(false);
    c.amy_external_midi_input_hook = juno_filter_midi_handler;
    assert(amy_esp_audio_start(c) == AMY_ESP_ERR_CONFIG);
    check_released();
    c = config(false);
    c.amy_external_fopen_hook = forbidden_open;
    assert(amy_esp_audio_start(c) == AMY_ESP_ERR_CONFIG);
    check_released();
    puts("Checked native backend rejected incompatible ownership, MIDI and file configs");
}

static void test_self_stop(void) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    InterlockedExchange(&request_self_stop, 1);
    TickType_t start = xTaskGetTickCount();
    while (!read_long(&self_stop_rejected)) {
        assert((TickType_t)(xTaskGetTickCount() - start) < 5000);
        Sleep(1);
    }
    assert(amy_esp_audio_status() == AMY_OK);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    puts("Render-task self-stop and core teardown rejected");
}
static void test_park_ack(int role) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    reset_gate(park_gate[role], park_entered[role], &hold_park[role]);
    assert_stop_timeout();
    wait_event(park_entered[role]);
    release_gate(park_gate[role], &hold_park[role]);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    printf("Acknowledged but unsuspended %s task retained until retry\n",
           role == FILL ? "fill" : "render");
}

static void test_missing_render_completion(void) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    ResetEvent(done_dropped);
    InterlockedExchange(&drop_completion, 1);
    wait_event(done_dropped);
    assert_stop_timeout();
    assert(ReleaseSemaphore(completion, 1, NULL));  // Simulate delayed acknowledgement.
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    puts("Missing render-completion acknowledgement retained resources; retry passed");
}

static void test_missing_worker_ack(void) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    InterlockedExchange(&drop_render_exit_notification, 1);
    assert_stop_timeout();
    assert(!read_long(&drop_render_exit_notification));
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    puts("Missing worker shutdown acknowledgement retained resources; retry passed");
}

static void test_start_timeout(void) {
    reset_gate(write_gate, write_entered, &hold_write);
    ULONGLONG started = GetTickCount64();
    assert(amy_esp_audio_start(config(false)) == AMY_ESP_ERR_TIMEOUT);
    assert(GetTickCount64() - started < 3000);
    wait_event(write_entered);
    check_retained();
    assert(read_long(&tasks) == 2 && completion);
    release_gate(write_gate, &hold_write);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    puts("Startup timeout with driver still in flight retained resources; retry passed");
}

static void test_driver_release_failure(enum Fault failure) {
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    InterlockedExchange(&fault, failure);
    assert(amy_esp_audio_stop() == ESP_ERR_INVALID_STATE);
    check_retained();
    assert(!read_long(&tasks) && !completion && read_long(&channels) == 1);
    InterlockedExchange(&fault, NONE);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
}

static void test_legacy(void) {
    InterlockedExchange(&legacy, 1);
    InterlockedExchange(&fault, CREATE_FILL);
    assert(amy_start_with_core_check(config(false)) == AMY_ESP_ERR_TASK);
    assert(!read_long(&midi_starts));
    assert(amy_stop_checked() == AMY_OK);
    check_released();
    InterlockedExchange(&fault, NONE);
    assert(amy_start_with_core_check(config(false)) == AMY_OK);
    assert(read_long(&midi_starts) == 1);
    reset_gate(write_gate, write_entered, &hold_write);
    wait_event(write_entered);
    assert(amy_stop_checked() == AMY_ESP_ERR_TIMEOUT);
    check_retained();
    assert(!read_long(&midi_stops));
    assert(amy_start_with_core_check(config(false)) == AMY_CORE_ERR_BUSY);
    release_gate(write_gate, &hold_write);
    assert(amy_stop_checked() == AMY_OK);
    assert(read_long(&midi_stops) == 1);
    check_released();
    InterlockedExchange(&legacy, 0);
    puts("Legacy checked startup and retained failed shutdown passed");
}

static void test_legacy_modes(void) {
    InterlockedExchange(&legacy, 1);
    amy_config_t c = config(false);
    c.platform.multithread = 0;
    amy_start(c);
    assert(amy_esp_audio_status() == AMY_ESP_ERR_NOT_READY);
    assert(amy_update() != NULL);
    assert(amy_esp_audio_status() == AMY_OK);
    amy_stop();
    check_released();

    c = config(false);
    c.audio = AMY_AUDIO_IS_NONE;
    amy_start(c);
    assert(amy_esp_audio_status() == AMY_OK);
    assert(amy_update() != NULL);
    amy_stop();
    check_released();
    InterlockedExchange(&legacy, 0);
    puts("Legacy synchronous I2S and caller-paced non-I2S success modes passed");
}

static void reset_fault_notifications(void) {
    ResetEvent(fault_event);
    InterlockedExchange(&fault_bits, 0);
    InterlockedExchange(&fault_notifications, 0);
}

static volatile LONG notified_fault;
static void *volatile notified_context;
static void record_fault(amy_err_t error, void *context) {
    TaskHandle_t self = xTaskGetCurrentTaskHandle();
    assert(self->role == RENDER || self->role == FILL);
    InterlockedExchange(&notified_fault, error);
    notified_context = context;
    InterlockedIncrement(&fault_notifications);
    SetEvent(fault_event);
}

static void test_fault_notifier(void) {
    static int marker;
    reset_fault_notifications();
    assert(amy_esp_audio_set_fault_notifier(record_fault, &marker) == AMY_OK);
    // Owner-detected failures are returned directly, without a notification.
    InterlockedExchange(&fault, CREATE_FILL);
    assert(amy_esp_audio_start(config(false)) == AMY_ESP_ERR_TASK);
    InterlockedExchange(&fault, NONE);
    check_released();
    assert(!read_long(&fault_notifications) && amy_esp_audio_fault() == AMY_ESP_ERR_TASK);

    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    assert(amy_esp_audio_fault() == AMY_OK);
    assert(amy_esp_audio_set_fault_notifier(NULL, NULL) == AMY_CORE_ERR_BUSY);
    InterlockedExchange(&fault, WRITE_SHORT);
    wait_event(fault_event);
    InterlockedExchange(&fault, NONE);
    assert(read_long(&notified_fault) == AMY_ESP_ERR_IO && notified_context == &marker);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    // One notification per start; the cause survives the successful stop.
    assert(read_long(&fault_notifications) == 1 && amy_esp_audio_fault() == AMY_ESP_ERR_IO);
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    assert(amy_esp_audio_fault() == AMY_OK);
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();
    assert(amy_esp_audio_set_fault_notifier(NULL, NULL) == AMY_OK);
    puts("Audio-task fault notified once with its cause; owner failures returned directly");
}

static void test_pinned_core(void) {
    assert(amy_core_pin() == AMY_CORE_ERR_NOT_READY);
    assert(amy_esp_audio_start(config(false)) == AMY_OK);
    assert(amy_core_pin() == AMY_OK);
    // The backend is released, but a pinned core is never freed.
    assert(amy_esp_audio_stop() == AMY_CORE_ERR_BUSY);
    assert(!read_long(&tasks) && !completion && !read_long(&channels));
    assert(read_long(&core_allocated) && !amy_esp_platform_owned());
    assert(amy_core_deinit() == AMY_CORE_ERR_BUSY);
    assert(amy_esp_audio_start(config(false)) == AMY_CORE_ERR_BUSY);
    amy_core_unpin();
    assert(amy_esp_audio_stop() == AMY_OK);
    check_released();

    InterlockedExchange(&legacy, 1);
    assert(amy_start_with_core_check(config(false)) == AMY_OK);
    assert(amy_core_pin() == AMY_OK);
    assert(amy_stop_checked() == AMY_CORE_ERR_BUSY);
    assert(read_long(&core_allocated) && !read_long(&tasks));
    amy_core_unpin();
    assert(amy_stop_checked() == AMY_OK);
    check_released();
    InterlockedExchange(&legacy, 0);
    puts("Pinned core retained after backend release; unpinned retry released it");
}

enum { NATIVE_FAULT_BIT = 1u << 2 };

static void expect_native(native_audio_state expected) {
    assert(native_audio_get_state() == expected);
    if (expected == NATIVE_AUDIO_RUNNING) {
        assert(read_long(&instrument_active) && amy_esp_audio_status() == AMY_OK);
        assert(amy_core_deinit() == AMY_CORE_ERR_BUSY);
    }
}

static void inject_runtime_fault(void) {
    reset_fault_notifications();
    InterlockedExchange(&fault, WRITE_SHORT);
    wait_event(fault_event);
    InterlockedExchange(&fault, NONE);
    assert(read_long(&fault_bits) == NATIVE_FAULT_BIT && read_long(&fault_notifications) == 1);
}

static void test_native_audio_cycle(void) {
    InterlockedExchange(&expected_capture, 0);
    reset_fault_notifications();
    assert(native_audio_start(NULL, NATIVE_FAULT_BIT) == AMY_ESP_ERR_CONFIG);
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_OK);
    expect_native(NATIVE_AUDIO_RUNNING);
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_CORE_ERR_BUSY);
    assert(native_audio_recover() == AMY_OK);  // No fault recorded: stale wake.
    assert(native_audio_stop() == AMY_OK);
    expect_native(NATIVE_AUDIO_STOPPED);
    assert(!read_long(&instrument_active));
    check_released();
    assert(native_audio_recover() == AMY_OK && !read_long(&fault_notifications));

    InterlockedExchange(&fail_instrument_activate, 1);
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == NATIVE_AUDIO_ERR_MODULE);
    InterlockedExchange(&fail_instrument_activate, 0);
    expect_native(NATIVE_AUDIO_STOPPED);
    check_released();
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_OK);  // Slot was unloaded.
    assert(native_audio_stop() == AMY_OK);
    check_released();
    puts("Native audio owner start/stop and instrument activation failure passed");
}

static void test_native_audio_runtime_fault(void) {
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_OK);
    for (unsigned restart = 1; restart <= NATIVE_AUDIO_MAX_RESTARTS; ++restart) {
        inject_runtime_fault();
        assert(native_audio_recover() == AMY_OK);
        expect_native(NATIVE_AUDIO_RUNNING);
        assert(native_audio_first_fault() == AMY_ESP_ERR_IO);
    }
    inject_runtime_fault();
    assert(native_audio_recover() == NATIVE_AUDIO_ERR_TERMINAL);
    expect_native(NATIVE_AUDIO_STOPPED);
    check_released();
    assert(native_audio_recover() == NATIVE_AUDIO_ERR_TERMINAL);
    assert(native_audio_first_fault() == AMY_ESP_ERR_IO);
    assert(native_audio_stop() == AMY_OK);
    printf("Runtime fault notified the owner; %d bounded restarts, then terminal stop\n",
           NATIVE_AUDIO_MAX_RESTARTS);
}

static void stall_render_and_wait_fault(void) {
    reset_fault_notifications();
    reset_gate(render_gate, render_entered, &hold_render);
    wait_event(render_entered);
    wait_event(fault_event);  // The fill task's bounded join reports the stall.
    assert(amy_esp_audio_fault() == AMY_ESP_ERR_TIMEOUT);
}

static void expect_retained_instrument(void) {
    expect_native(NATIVE_AUDIO_RETAINED);
    assert(read_long(&instrument_active) && read_long(&core_allocated));
    assert(read_long(&tasks) == 2 && amy_core_deinit() == AMY_CORE_ERR_BUSY);
}

static void test_native_audio_stalled_render(void) {
    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_OK);
    stall_render_and_wait_fault();
    // The fill task still holds the render lock: bounded deactivation fails,
    // the stop deadline expires, and everything stays retained.
    ULONGLONG started = GetTickCount64();
    assert(native_audio_recover() == AMY_ESP_ERR_TIMEOUT);
    ULONGLONG elapsed = GetTickCount64() - started;
    assert(elapsed >= 1000 && elapsed < 2500);
    expect_retained_instrument();
    release_gate(render_gate, &hold_render);
    assert(native_audio_recover() == AMY_OK);
    expect_native(NATIVE_AUDIO_RUNNING);
    assert(native_audio_first_fault() == AMY_ESP_ERR_TIMEOUT);
    assert(native_audio_stop() == AMY_OK);
    check_released();

    assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_OK);
    stall_render_and_wait_fault();
    for (unsigned attempt = 0; attempt < NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS; ++attempt) {
        assert(native_audio_recover() == AMY_ESP_ERR_TIMEOUT);
    }
    started = GetTickCount64();
    assert(native_audio_recover() == NATIVE_AUDIO_ERR_TERMINAL);
    assert(GetTickCount64() - started < 50);  // No further engine or driver calls.
    expect_retained_instrument();
    release_gate(render_gate, &hold_render);
    assert(native_audio_stop() == AMY_OK);
    assert(!read_long(&instrument_active));
    check_released();
    printf("Stalled render: bounded instrument lock, retained resources, %d release attempts\n",
           NATIVE_AUDIO_MAX_RELEASE_ATTEMPTS);
}

#include "test_native_main.inc"

static int run_tests(int argc, char **argv) {
    owner.role = OWNER;
    owner.notifications = CreateSemaphore(NULL, 0, LONG_MAX, NULL);
    write_gate = CreateEvent(NULL, TRUE, TRUE, NULL);
    write_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    render_gate = CreateEvent(NULL, TRUE, TRUE, NULL);
    render_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    done_dropped = CreateEvent(NULL, TRUE, FALSE, NULL);
    for (int role = RENDER; role <= FILL; ++role) {
        park_gate[role] = CreateEvent(NULL, TRUE, TRUE, NULL);
        park_entered[role] = CreateEvent(NULL, TRUE, FALSE, NULL);
        assert(park_gate[role] && park_entered[role]);
    }
    assert(write_gate && write_entered && render_gate && render_entered && done_dropped);
    fault_event = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(fault_event);
#ifndef MODULA_NATIVE_I2S_AUTO_CLEAR
    if (argc == 2 && !strcmp(argv[1], "legacy-dma-config")) {
        test_legacy();
        test_legacy_modes();
        puts("Legacy channel setup preserves both SDK DMA auto-clear defaults");
        return 0;
    }
#endif
    if (argc == 2 && !strcmp(argv[1], "pm-retain")) {
        InterlockedExchange(&fault, INIT_PM_OOM);
        assert(amy_esp_audio_start(config(false)) == AMY_ESP_ERR_DRIVER_STATE);
        check_retained();
        assert(!read_long(&tasks) && !completion && read_long(&channels) == 1);
        assert(amy_esp_audio_stop() == AMY_ESP_ERR_DRIVER_STATE);
        puts("Ambiguous SDK configuration OOM retained without deleting mutex/channel");
        return 0;  // Isolated process models the required external recovery.
    }
    if (argc == 2 && !strcmp(argv[1], "native-pm-retain")) {
        InterlockedExchange(&expected_capture, 0);
        InterlockedExchange(&fault, INIT_PM_OOM);
        assert(native_audio_start(&owner, NATIVE_FAULT_BIT) == AMY_ESP_ERR_DRIVER_STATE);
        assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED);
        check_retained();
        assert(native_audio_recover() == NATIVE_AUDIO_ERR_TERMINAL);
        assert(native_audio_stop() == AMY_ESP_ERR_DRIVER_STATE);
        assert(native_audio_get_state() == NATIVE_AUDIO_RETAINED && read_long(&channels) == 1);
        puts("Native owner treats ambiguous driver ownership as terminal and retained");
        return 0;
    }
    if (argc == 2 && !strncmp(argv[1], "main-", 5)) {
        main_script = true;
        InterlockedExchange(&expected_capture, 0);
        if (!strcmp(argv[1], "main-runtime")) test_main_runtime();
        else if (!strcmp(argv[1], "main-ui-stall")) {
            ui_stall = true;
            test_runtime_faults(false, false);
        } else if (!strcmp(argv[1], "main-ui-recovery")) {
            lose_ui_on_release = true;
            test_runtime_faults(false, false);
        }
        else if (!strcmp(argv[1], "main-overload")) test_runtime_faults(true, false);
        else if (!strcmp(argv[1], "main-ui")) test_runtime_faults(false, false);
        else if (!strcmp(argv[1], "main-ui-retain")) test_runtime_faults(false, true);
        else if (!strcmp(argv[1], "main-mixed")) test_mixed_fault();
        else if (!strcmp(argv[1], "main-late-ui")) test_late_ui(false);
        else if (!strcmp(argv[1], "main-late-retained")) test_late_ui(true);
        else if (!strcmp(argv[1], "main-start-failure")) test_main_start_failure();
        else if (!strcmp(argv[1], "main-start-retained")) test_main_start_retained();
        else if (!strcmp(argv[1], "main-start-ambiguous")) test_main_start_ambiguous();
        else if (!strcmp(argv[1], "main-runtime-retained")) test_main_runtime_retained();
        else if (!strcmp(argv[1], "main-restart-failure")) test_main_restart_failure();
        else return 2;
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "pair")) {
        test_native_audio_cycle();
        test_native_audio_runtime_fault();
        return 0;
    }
    assert(argc == 1);
    test_render_lock_handoff();
    test_config_guard();
    test_acquisition_failures();
    test_actual_ready();
    test_self_stop();
    test_inflight_completion(true);
    test_inflight_completion(false);
    test_inflight(true);
    test_inflight(false);
    test_park_ack(FILL);
    test_park_ack(RENDER);
    test_missing_render_completion();
    test_missing_worker_ack();
    test_start_timeout();
    test_runtime_failure();
    test_driver_release_failure(DISABLE_TX);
    test_driver_release_failure(DELETE_TX);
    assert(!read_long(&midi_starts) && !read_long(&transfers));
    test_legacy();
    test_legacy_modes();
    test_fault_notifier();
    test_pinned_core();
    test_native_audio_cycle();
    test_native_audio_runtime_fault();
    test_native_audio_stalled_render();
    printf("Driver release failures, repeated cycles, and %ld consumer-quiescence checks passed\n",
           read_long(&release_checks));
    return 0;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    render_lock = CreateMutex(NULL, FALSE, NULL);
    assert(render_lock);
    int result = run_tests(argc, argv);
    assert(!read_long(&tasks));
    assert(CloseHandle(render_lock));
    return result;
}
