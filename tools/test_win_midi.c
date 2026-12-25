/* SPDX-License-Identifier: MIT */
/* Native queue/codec regression, without a device or MicroPython. */
#include <windows.h>
#include <mmsystem.h>
#include <stdbool.h>
#include <assert.h>

static bool use_real_driver;
static MMRESULT WINAPI test_input_open(LPHMIDIIN input, UINT id, DWORD_PTR callback,
                                       DWORD_PTR instance, DWORD flags) {
    if (use_real_driver) return midiInOpen(input, id, callback, instance, flags);
    *input = (HMIDIIN)(UINT_PTR)1;
    return MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_start(HMIDIIN input) {
    return use_real_driver ? midiInStart(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_stop(HMIDIIN input) {
    return use_real_driver ? midiInStop(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_reset(HMIDIIN input) {
    return use_real_driver ? midiInReset(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_close(HMIDIIN input) {
    return use_real_driver ? midiInClose(input) : MMSYSERR_NOERROR;
}
#define midiInOpen test_input_open
#define midiInStart test_input_start
#define midiInStop test_input_stop
#define midiInReset test_input_reset
#define midiInClose test_input_close

/* A successful no-op driver boundary, with an optional regression gate at
 * a selected submission to test the worker's batch and shutdown ordering. */
static HANDLE driver_entered, driver_continue;
static volatile LONG driver_calls, driver_pause_at;
static MMRESULT WINAPI baseline_open(LPHMIDIOUT output, UINT id, DWORD_PTR callback,
                                      DWORD_PTR instance, DWORD flags) {
    if (use_real_driver) return midiOutOpen(output, id, callback, instance, flags);
    (void)id; (void)callback; (void)instance; (void)flags;
    *output = (HMIDIOUT)(UINT_PTR)1;
    return MMSYSERR_NOERROR;
}
static MMRESULT WINAPI baseline_send(HMIDIOUT output, DWORD message) {
    if (use_real_driver) return midiOutShortMsg(output, message);
    (void)output; (void)message;
    if (driver_entered && InterlockedIncrement(&driver_calls) == InterlockedCompareExchange(&driver_pause_at, 0, 0)) {
        assert(ResetEvent(driver_continue));
        assert(SetEvent(driver_entered));
        assert(WaitForSingleObject(driver_continue, 5000) == WAIT_OBJECT_0);
    }
    return MMSYSERR_NOERROR;
}
static MMRESULT WINAPI baseline_close(HMIDIOUT output) {
    if (use_real_driver) return midiOutClose(output);
    (void)output;
    return MMSYSERR_NOERROR;
}
static MMRESULT WINAPI baseline_reset(HMIDIOUT output) {
    if (use_real_driver) return midiOutReset(output);
    return MMSYSERR_NOERROR;
}
#define midiOutOpen baseline_open
#define midiOutShortMsg baseline_send
#define midiOutReset baseline_reset
#define midiOutClose baseline_close

static volatile LONG fail_worker_wait;
static HANDLE notification_target, reset_entered, reset_continue;
static volatile LONG fail_signal, fail_reset;
static bool fail_startup_tx_event;
static unsigned startup_event_attempts, startup_events_closed;
static HANDLE startup_events[3];

static HANDLE test_create_event(LPSECURITY_ATTRIBUTES attributes, BOOL manual_reset,
                                BOOL initial_state, LPCSTR name) {
    if (!fail_startup_tx_event) return CreateEventA(attributes, manual_reset, initial_state, name);
    unsigned slot = startup_event_attempts++;
    if (slot == sizeof(startup_events) / sizeof(startup_events[0])) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
    assert(slot < sizeof(startup_events) / sizeof(startup_events[0]));
    HANDLE event = CreateEventA(attributes, manual_reset, initial_state, name);
    assert(event);
    startup_events[slot] = event;
    return event;
}

static BOOL test_close_handle(HANDLE handle) {
    if (fail_startup_tx_event) {
        unsigned i = 0;
        while (i < sizeof(startup_events) / sizeof(startup_events[0]) && startup_events[i] != handle) ++i;
        assert(i < sizeof(startup_events) / sizeof(startup_events[0]));
        startup_events[i] = NULL;
        ++startup_events_closed;
    }
    return CloseHandle(handle);
}

static BOOL test_set_event(HANDLE event) {
    if (event == notification_target && InterlockedExchange(&fail_signal, 0)) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    return SetEvent(event);
}

static BOOL test_reset_event(HANDLE event) {
    if (event == notification_target) {
        if (InterlockedExchange(&fail_reset, 0)) {
            SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        if (reset_entered) {
            SetEvent(reset_entered);
            WaitForSingleObject(reset_continue, 5000);
        }
    }
    return ResetEvent(event);
}

static DWORD test_worker_wait(DWORD count, const HANDLE *handles, DWORD timeout, DWORD mask, DWORD flags) {
    if (InterlockedExchange(&fail_worker_wait, 0)) {
        SetLastError(ERROR_INVALID_HANDLE);
        return WAIT_FAILED;
    }
    return MsgWaitForMultipleObjectsEx(count, handles, timeout, mask, flags);
}

#define MsgWaitForMultipleObjectsEx test_worker_wait
#undef CreateEvent
#define CreateEvent test_create_event
#define CloseHandle test_close_handle
#define SetEvent test_set_event
#define ResetEvent test_reset_event
#include "../tulip/windows/win_midi.c"
#undef MsgWaitForMultipleObjectsEx
#undef CreateEvent
#define CreateEvent CreateEventA
#undef CloseHandle
#undef SetEvent
#undef ResetEvent
#include <stdlib.h>
#include <string.h>

static unsigned routed, released;
static uint8_t last_note;
void tulip_win_midi_route(uint8_t *bytes, uint8_t length) {
    ++routed;
    if (length > 1) last_note = bytes[1];
}
void tulip_win_midi_release_notes(void) { ++released; }

#ifdef WIN_MIDI_BASELINE
static unsigned control_wakes;
static unsigned control_timeouts;
static volatile LONG control_stop;
static midi_baseline producer_signal, producer_backlog, producer_rejected;
static DWORD WINAPI baseline_control(void *event) {
    for (;;) {
        DWORD wait = win_midi_wait_rx(event, &control_stop);
        if (wait == WAIT_OBJECT_0) break;
        ++control_wakes;
        if (wait == WAIT_TIMEOUT) ++control_timeouts;
        else {
            assert(wait == WAIT_OBJECT_0 + 1);
            tulip_win_midi_drain();
        }
    }
    return 0;
}

static int compare_ticks(const void *a, const void *b) {
    int64_t left = *(const int64_t *)a, right = *(const int64_t *)b;
    return (left > right) - (left < right);
}

static void print_latency(const char *name, int64_t *samples, unsigned count, double ticks_per_unit, const char *unit) {
    if (!count) {
        printf("%s samples=0 latency=N/A\n", name);
        return;
    }
    qsort(samples, count, sizeof(*samples), compare_ticks);
    double median = (samples[(count - 1) / 2] / 2.0 + samples[count / 2] / 2.0) / ticks_per_unit;
    printf("%s samples=%u median=%.3f p95=%.3f max=%.3f %s\n", name, count, median,
           samples[(count * 95 + 99) / 100 - 1] / ticks_per_unit, samples[count - 1] / ticks_per_unit, unit);
}

/* Only the measurement producer calls win_midi_send during these workloads.
 * Time the complete call and classify it by the signal count and result. */
static void measure_send(const uint8_t *bytes, size_t length) {
    unsigned signals = tx_signal_baseline.count;
    int64_t start = baseline_now();
    bool sent = win_midi_send(bytes, length);
    int64_t ticks = baseline_now() - start;
    midi_baseline *stats = !sent ? &producer_rejected :
        signals != tx_signal_baseline.count ? &producer_signal : &producer_backlog;
    assert(stats->count < BASELINE_SAMPLES);
    stats->ticks[stats->count++] = ticks;
}

static uint64_t process_cpu(void) {
    FILETIME creation, exit, kernel, user;
    assert(GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user));
    return (((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) +
           (((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime);
}

static void baseline_run(const char *name, unsigned batch, DWORD interval, int input, int output) {
    memset(&rx_baseline, 0, sizeof(rx_baseline));
    memset(&tx_baseline, 0, sizeof(tx_baseline));
    memset(&tx_signal_baseline, 0, sizeof(tx_signal_baseline));
    memset(&producer_signal, 0, sizeof(producer_signal));
    memset(&producer_backlog, 0, sizeof(producer_backlog));
    memset(&producer_rejected, 0, sizeof(producer_rejected));
    worker_wakes = worker_timeouts = control_wakes = control_timeouts = 0;
    InterlockedExchange(&control_stop, 0);
    LARGE_INTEGER frequency;
    assert(QueryPerformanceFrequency(&frequency));
    int64_t start = baseline_now();
    uint64_t cpu = process_cpu();
    assert(win_midi_start(input, output));
    DWORD id = GetThreadId(worker);
    HANDLE event = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(event);
    HANDLE control = CreateThread(NULL, 0, baseline_control, event, 0, NULL);
    assert(control);
    unsigned offered = 0;
    unsigned iteration = 0;
    const DWORD packed[] = {0x00403c90, 0x004001b0, 0x00003c80};
    while (baseline_now() - start < 3 * frequency.QuadPart) {
        /* Alternate a drainable burst and an overload burst. */
        unsigned messages = batch == 320 && iteration++ % 2 == 0 ? 128 : batch;
        for (unsigned i = 0; i < messages; ++i) {
            DWORD value = packed[offered++ % 3];
            uint8_t bytes[] = {value & 255, (value >> 8) & 255, (value >> 16) & 255};
            if (!use_real_driver) assert(PostThreadMessage(id, MM_MIM_DATA, 0, value));
            measure_send(bytes, sizeof(bytes));
        }
        Sleep(interval);
    }
    /* Allow the worker to drain the last batch. */
    Sleep(150);
    if (use_real_driver && batch) {
        const uint8_t off[] = {0x80, 60, 0};
        ++offered;
        measure_send(off, sizeof(off));
        Sleep(150);
    }
    InterlockedExchange(&control_stop, 1);
    SetEvent(event);
    assert(WaitForSingleObject(control, 5000) == WAIT_OBJECT_0);
    CloseHandle(control);
    CloseHandle(event);
    win_midi_stop();
    double seconds = (double)(baseline_now() - start) / frequency.QuadPart;
    double cpu_ms = (process_cpu() - cpu) / 10000.0;
    win_midi_stats stats = win_midi_get_stats();
    assert(!rx_baseline.excess && !tx_baseline.excess && !tx_signal_baseline.excess);
    assert(tx_baseline.accepted + stats.output_dropped == offered);
    assert(producer_signal.count == tx_signal_baseline.count);
    assert(producer_signal.count + producer_backlog.count == tx_baseline.accepted);
    assert(producer_rejected.count == stats.output_dropped);
    printf("%s seconds=%.3f synthetic_RX_offered=%u TX_offered=%u worker_wakes=%u (%.2f/s) control_wakes=%u (%.2f/s) cpu=%.2f%% one-core\n",
           name, seconds, use_real_driver ? 0 : offered, offered, worker_wakes, worker_wakes / seconds, control_wakes, control_wakes / seconds,
           cpu_ms / (seconds * 10));
    printf("worker_failure_check_timeouts=%u control_failure_check_timeouts=%u\n", worker_timeouts, control_timeouts);
    printf("RX accepted=%u high_water=%u dropped=%u recovery_discarded=%u outstanding=%u\n",
           rx_baseline.accepted, rx_baseline.high_water, stats.input_dropped, rx_baseline.discarded,
           rx_baseline.accepted - rx_baseline.count - rx_baseline.discarded);
    printf("TX accepted=%u high_water=%u dropped=%u submitted=%u outstanding=%u errors=%u\n",
           tx_baseline.accepted, tx_baseline.high_water, stats.output_dropped, stats.output_sent,
           tx_baseline.accepted - tx_baseline.count, stats.driver_errors);
    print_latency("RX", rx_baseline.ticks, rx_baseline.count, frequency.QuadPart / 1000.0, "ms");
    print_latency(use_real_driver ? "TX WinMM submission" : "TX mock submission",
                  tx_baseline.ticks, tx_baseline.count, frequency.QuadPart / 1000.0, "ms");
    print_latency("TX SetEvent", tx_signal_baseline.ticks, tx_signal_baseline.count, frequency.QuadPart / 1000000.0, "us");
    print_latency("TX producer signal", producer_signal.ticks, producer_signal.count, frequency.QuadPart / 1000000.0, "us");
    print_latency("TX producer backlog", producer_backlog.ticks, producer_backlog.count, frequency.QuadPart / 1000000.0, "us");
    print_latency("TX producer rejected", producer_rejected.ticks, producer_rejected.count, frequency.QuadPart / 1000000.0, "us");
}
#endif

static DWORD WINAPI producer(void *arg) {
    unsigned *accepted = arg;
    for (unsigned i = 0; i < 5000; ++i) {
        const uint8_t note[] = { 0x90, i & 127, 64 };
        *accepted += win_midi_send(note, sizeof(note));
    }
    return 0;
}

static DWORD WINAPI post_input(void *arg) {
    DWORD id = *(DWORD *)arg;
    for (unsigned i = 0; i < 4096; ++i) {
        PostThreadMessage(id, MM_MIM_DATA, 0, 0x00403c90);
        if (i % 32 == 0) Sleep(1);
    }
    return 0;
}

static volatile LONG shutdown_flag;
static void expect_rx(HANDLE shutdown) {
    ULONGLONG deadline = GetTickCount64() + 5000;
    DWORD wait;
    do {
        wait = win_midi_wait_rx(shutdown, &shutdown_flag);
        assert(GetTickCount64() < deadline);
    } while (wait == WAIT_TIMEOUT);
    assert(wait == WAIT_OBJECT_0 + 1);
}

static DWORD WINAPI consume_one(void *unused) {
    (void)unused;
    win_midi_message message;
    assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE);
    return 0;
}

static DWORD WINAPI consume_batch(void *entered) {
    assert(SetEvent(entered));
    tulip_win_midi_drain();
    return 0;
}

static DWORD WINAPI test_tx_contention(void *unused) {
    (void)unused;
    const uint8_t note[] = {0x90, 60, 64};
    assert(!win_midi_send(note, sizeof(note)));
    return 0;
}

static DWORD WINAPI consume_tx_one(void *entered) {
    assert(SetEvent(entered));
    win_midi_message message;
    assert(pop(&tx, &message) == WIN_MIDI_MESSAGE && message.bytes[1] == 60);
    return 0;
}

static DWORD WINAPI test_control(void *shutdown) {
    for (;;) {
        DWORD wait = win_midi_wait_rx(shutdown, &shutdown_flag);
        if (wait == WAIT_OBJECT_0) return 0;
        if (wait == WAIT_TIMEOUT) continue;
        assert(wait == WAIT_OBJECT_0 + 1);
        tulip_win_midi_drain();
    }
}

static void expect_submitted(unsigned count) {
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (win_midi_get_stats().output_sent < count) {
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
    assert(win_midi_get_stats().output_sent == count);
}

static DWORD WINAPI stop_worker(void *unused) {
    (void)unused;
    win_midi_stop();
    return 0;
}

static void test_tx_worker(HANDLE shutdown) {
    const uint8_t note[] = {0x90, 60, 64};
    win_midi_message message;
    driver_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    driver_continue = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(driver_entered && driver_continue);
    InterlockedExchange(&driver_calls, 0);
    InterlockedExchange(&driver_pause_at, 1);
    assert(win_midi_start(0, 0));
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT);
    assert(win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(driver_entered, 5000) == WAIT_OBJECT_0);
    // The driver is blocked outside the queue lock. Both directions get
    // work while the first TX submission is in flight.
    for (unsigned i = 0; i < 65; ++i) assert(win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_OBJECT_0);
    for (unsigned i = 0; i < 64; ++i)
        assert(PostThreadMessage(GetThreadId(worker), MM_MIM_DATA, 0, 0x00400090 | (i << 8)));
    InterlockedExchange(&driver_pause_at, 33);
    assert(ResetEvent(driver_entered));
    assert(SetEvent(driver_continue));
    assert(WaitForSingleObject(driver_entered, 5000) == WAIT_OBJECT_0);
    // Between the two TX batches the worker must service exactly one RX
    // batch, even though the TX event remains signaled.
    assert(win_midi_get_stats().output_sent == 32);
    AcquireSRWLockExclusive(&rx.lock);
    assert(rx.count == 32);
    ReleaseSRWLockExclusive(&rx.lock);
    assert(SetEvent(driver_continue));
    expect_submitted(66);
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT);
    expect_rx(shutdown);
    for (unsigned i = 0; i < 64; ++i)
        assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE && message.bytes[1] == i);
    assert(WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    assert(win_midi_get_stats().input_dropped == 0 && win_midi_get_stats().output_dropped == 0);
    win_midi_stop();
    assert(!worker && !tx_pending && !rx_pending);

    // During an actual driver submission, shutdown must prevent a further
    // TX batch and join the worker before destroying the event.
    InterlockedExchange(&driver_calls, 0);
    InterlockedExchange(&driver_pause_at, 1);
    assert(ResetEvent(driver_entered));
    assert(win_midi_start(-1, 0));
    assert(win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(driver_entered, 5000) == WAIT_OBJECT_0);
    for (unsigned i = 0; i < 65; ++i) assert(win_midi_send(note, sizeof(note)));
    HANDLE stopper = CreateThread(NULL, 0, stop_worker, NULL, 0, NULL);
    assert(stopper);
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (read_counter(&running)) {
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
    assert(WaitForSingleObject(stopper, 0) == WAIT_TIMEOUT);
    assert(SetEvent(driver_continue));
    assert(WaitForSingleObject(stopper, 5000) == WAIT_OBJECT_0);
    CloseHandle(stopper);
    assert(win_midi_get_stats().output_sent == 1 && !worker && !tx_pending);
    CloseHandle(driver_entered);
    CloseHandle(driver_continue);
    driver_entered = driver_continue = NULL;
    InterlockedExchange(&driver_pause_at, 0);

    // Pause the production ResetEvent under tx.lock, reject a contending
    // producer, and ensure a later empty-to-nonempty transition wakes again.
    assert(win_midi_start(-1, 0));
    notification_target = tx_pending;
    reset_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    reset_continue = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(reset_entered && reset_continue && win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(reset_entered, 5000) == WAIT_OBJECT_0);
    assert(!win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_OBJECT_0);
    assert(SetEvent(reset_continue));
    expect_submitted(1);
    CloseHandle(reset_entered);
    CloseHandle(reset_continue);
    reset_entered = reset_continue = NULL;
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT);
    assert(win_midi_send(note, sizeof(note)));
    expect_submitted(2);
    assert(win_midi_get_stats().output_dropped == 1);
    win_midi_stop();
    notification_target = NULL;

    // Signal failure rejects the first enqueue; the bounded wait discovers
    // the error and publishes RX loss even when no work event was delivered.
    assert(win_midi_start(0, 0));
    notification_target = tx_pending;
    InterlockedExchange(&fail_signal, 1);
    assert(!win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    assert(win_midi_get_stats().output_dropped == 1 && win_midi_get_stats().output_sent == 0);
    assert(win_midi_get_stats().driver_errors == 1 && !read_counter(&running));
    expect_rx(shutdown);
    assert(win_midi_receive(&message) == WIN_MIDI_INPUT_LOST);
    win_midi_stop();
    notification_target = NULL;

    assert(win_midi_start(0, 0));
    notification_target = tx_pending;
    InterlockedExchange(&fail_reset, 1);
    assert(win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    assert(win_midi_get_stats().driver_errors == 1 && win_midi_get_stats().output_sent == 1);
    expect_rx(shutdown);
    assert(win_midi_receive(&message) == WIN_MIDI_INPUT_LOST);
    win_midi_stop();
    notification_target = NULL;

    assert(win_midi_start(0, 0));
    InterlockedExchange(&fail_worker_wait, 1);
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    assert(win_midi_get_stats().driver_errors == 1 && !win_midi_send(note, sizeof(note)));
    expect_rx(shutdown);
    assert(win_midi_receive(&message) == WIN_MIDI_INPUT_LOST);
    win_midi_stop();

    assert(win_midi_start(-1, 0));
    notification_target = stop;
    InterlockedExchange(&fail_signal, 1);
    win_midi_stop();
    assert(!worker && !tx_pending && win_midi_get_stats().driver_errors == 1);
    notification_target = NULL;
    assert(win_midi_start(-1, 0));
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT);
    assert(win_midi_send(note, sizeof(note)));
    expect_submitted(1);
    win_midi_stop();
    assert(!worker && !tx_pending);
}

static void test_partial_startup_cleanup(void) {
    fail_startup_tx_event = true;
    assert(!win_midi_start(0, 0));
    fail_startup_tx_event = false;
    assert(startup_event_attempts == 4 && startup_events_closed == 3);
    assert(!worker && !stop && !ready && !rx_pending && !tx_pending);
    assert(win_midi_get_stats().driver_errors == 1);
    assert(win_midi_start(0, 0));
    win_midi_stop();
    assert(!worker && !stop && !ready && !rx_pending && !tx_pending);
}

int main(int argc, char **argv) {
#ifdef WIN_MIDI_BASELINE
    if (argc == 2 && strcmp(argv[1], "--baseline") == 0) {
        baseline_run("idle", 0, 20, 0, 0);
        baseline_run("normal", 1, 20, 0, 0);
        baseline_run("burst", 320, 300, 0, 0);
        return 0;
    }
    if (argc == 4 && strcmp(argv[1], "--baseline-device") == 0) {
        int input = atoi(argv[2]), output = atoi(argv[3]);
        assert(input >= 0 && (unsigned)input < win_midi_device_count(true));
        assert(output >= 0 && (unsigned)output < win_midi_device_count(false));
        use_real_driver = true;
        baseline_run("device idle", 0, 20, input, output);
        baseline_run("device normal TX", 1, 20, input, output);
        baseline_run("device burst TX", 320, 300, input, output);
        return 0;
    }
#else
    (void)argc; (void)argv;
#endif
    test_partial_startup_cleanup();
    const uint8_t lengths[] = {3, 3, 3, 3, 2, 2, 3};
    for (unsigned family = 0; family < sizeof(lengths); ++family) {
        for (unsigned channel = 0; channel < 16; ++channel) {
            uint8_t bytes[] = {0x80 + (family << 4) + channel, 60, 64};
            assert(valid(bytes, lengths[family]));
            assert(!valid(bytes, lengths[family] - 1));
        }
    }
    assert(short_length(0xf2) == 3 && short_length(0xf8) == 1);
    assert(valid((uint8_t[]){0xf8}, 1));
    assert(!win_midi_device_name(true, UINT_MAX, (char[WIN_MIDI_DEVICE_NAME_BYTES]){0}));
    assert(!valid(NULL, 0));
    assert(!valid((uint8_t[]){0xf0, 1, 0xf7}, 3));
    assert(!valid((uint8_t[]){0x90, 60}, 2));
    assert(!valid((uint8_t[]){0x90, 0x80, 1}, 3));
    // Direct TX ring tests own the consumer, with the worker's output closed.
    tx_pending = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(tx_pending);
    assert(win_midi_start(0, -1));
    InterlockedOr(&running, OUTPUT_ACTIVE);
    HANDLE shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(shutdown);
    output_id = 0;
    win_midi_message message;
    for (unsigned i = 0; i < QUEUE_SIZE * 4; ++i) {
        uint8_t source[] = {0x90, i & 127, 1};
        assert(win_midi_send(source, sizeof(source)));
        assert(WaitForSingleObject(tx_pending, 0) == WAIT_OBJECT_0);
        source[1] ^= 127;
        assert(pop(&tx, &message) && message.bytes[1] == (i & 127));
        assert(WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT);
    }
    unsigned accepted[2] = {0};
    HANDLE threads[] = { CreateThread(NULL, 0, producer, &accepted[0], 0, NULL),
                         CreateThread(NULL, 0, producer, &accepted[1], 0, NULL) };
    assert(threads[0] && threads[1]);
    assert(WaitForMultipleObjects(2, threads, TRUE, 10000) == WAIT_OBJECT_0);
    CloseHandle(threads[0]);
    CloseHandle(threads[1]);
    assert(accepted[0] + accepted[1] == QUEUE_SIZE);
    assert(win_midi_get_stats().output_dropped == 10000 - QUEUE_SIZE);
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) {
        assert(pop(&tx, &message));
        assert(message.length == 3 && message.bytes[0] == 0x90 && message.bytes[2] == 64);
    }
    assert(!pop(&tx, &message));

    const uint8_t queued_note[] = {0x90, 60, 64};
    assert(win_midi_send(queued_note, sizeof(queued_note)));
    AcquireSRWLockExclusive(&tx.lock);
    HANDLE contender = CreateThread(NULL, 0, test_tx_contention, NULL, 0, NULL);
    assert(contender && WaitForSingleObject(contender, 5000) == WAIT_OBJECT_0);
    CloseHandle(contender);
    HANDLE tx_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(tx_entered);
    contender = CreateThread(NULL, 0, consume_tx_one, tx_entered, 0, NULL);
    assert(contender && WaitForSingleObject(tx_entered, 5000) == WAIT_OBJECT_0);
    assert(WaitForSingleObject(contender, 25) == WAIT_TIMEOUT);
    assert(tx.count == 1 && WaitForSingleObject(tx_pending, 0) == WAIT_OBJECT_0);
    ReleaseSRWLockExclusive(&tx.lock);
    assert(WaitForSingleObject(contender, 5000) == WAIT_OBJECT_0);
    CloseHandle(contender);
    CloseHandle(tx_entered);
    assert(win_midi_get_stats().output_dropped == 10000 - QUEUE_SIZE + 1);
    assert(WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT);

    // A lost Note Off makes the queued history unsafe. The native consumer must
    // see the loss before any stale Note On and be able to accept new input.
    const win_midi_message note_on = { .bytes = {0x90, 60, 64}, .length = 3 };
    const win_midi_message note_off = { .bytes = {0x80, 60, 0}, .length = 3 };
    assert(WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    for (unsigned i = 0; i < 65; ++i) assert(push(&rx, &note_on));
    expect_rx(shutdown);
    AcquireSRWLockExclusive(&rx.lock);
    HANDLE entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(entered);
    HANDLE consumer = CreateThread(NULL, 0, consume_batch, entered, 0, NULL);
    assert(consumer && WaitForSingleObject(entered, 5000) == WAIT_OBJECT_0);
    assert(WaitForSingleObject(consumer, 25) == WAIT_TIMEOUT);
    assert(rx.count == 65);
    assert(WaitForSingleObject(rx_pending, 0) == WAIT_OBJECT_0);
    ReleaseSRWLockExclusive(&rx.lock);
    assert(WaitForSingleObject(consumer, 5000) == WAIT_OBJECT_0);
    CloseHandle(consumer);
    CloseHandle(entered);
    assert(routed == 64);
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(routed == 65 && WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) assert(push(&rx, &note_on));
    assert(!push(&rx, &note_off));
    assert(win_midi_get_stats().input_dropped == 1);
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(released == 1 && routed == 65);
    assert(win_midi_receive(&message) == WIN_MIDI_EMPTY);
    assert(push(&rx, &note_on));
    assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE && message.bytes[0] == 0x90);

    // Pause ResetEvent under rx.lock while the worker attempts a new enqueue.
    notification_target = rx_pending;
    reset_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    reset_continue = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(reset_entered && reset_continue && push(&rx, &note_on));
    consumer = CreateThread(NULL, 0, consume_one, NULL, 0, NULL);
    assert(consumer && WaitForSingleObject(reset_entered, 5000) == WAIT_OBJECT_0);
    assert(PostThreadMessage(GetThreadId(worker), MM_MIM_DATA, 0, 0x00403d90));
    Sleep(25);
    SetEvent(reset_continue);
    assert(WaitForSingleObject(consumer, 5000) == WAIT_OBJECT_0);
    CloseHandle(consumer);
    CloseHandle(reset_entered);
    CloseHandle(reset_continue);
    reset_entered = reset_continue = NULL;
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(last_note == 61 && WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);

    assert(push(&rx, &message));
    SetEvent(shutdown);
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_OBJECT_0);
    ResetEvent(shutdown);
    InterlockedExchange(&shutdown_flag, 1);
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_OBJECT_0);
    InterlockedExchange(&shutdown_flag, 0);
    win_midi_stop();
    notification_target = NULL;
    assert(!win_midi_receive(&message));
    assert(!win_midi_send(message.bytes, message.length));
    assert(win_midi_start(0, -1));
    assert(!win_midi_receive(&message)); /* new session has no stale input */
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_TIMEOUT);
    consumer = CreateThread(NULL, 0, test_control, shutdown, 0, NULL);
    assert(consumer && WaitForSingleObject(consumer, 25) == WAIT_TIMEOUT);
    SetEvent(shutdown);
    assert(WaitForSingleObject(consumer, 5000) == WAIT_OBJECT_0);
    CloseHandle(consumer);
    ResetEvent(shutdown);
    consumer = CreateThread(NULL, 0, test_control, shutdown, 0, NULL);
    assert(consumer && WaitForSingleObject(consumer, 25) == WAIT_TIMEOUT);
    InterlockedExchange(&shutdown_flag, 1); // failed shutdown signal fallback
    assert(WaitForSingleObject(consumer, 1000) == WAIT_OBJECT_0);
    CloseHandle(consumer);
    InterlockedExchange(&shutdown_flag, 0);
    win_midi_stop();

    /* Use the actual worker message loop without opening a physical driver. */
    assert(win_midi_start(0, -1));
    DWORD thread_id = GetThreadId(worker);
    AcquireSRWLockExclusive(&rx.lock);
    assert(PostThreadMessage(thread_id, MM_MIM_DATA, 0, 0x00403d90));
    Sleep(25);
    ReleaseSRWLockExclusive(&rx.lock);
    expect_rx(shutdown);
    assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE);
    assert(message.bytes[1] == 61 && win_midi_get_stats().input_dropped == 0);
    const DWORD packed[] = {0x00403c90, 0x00003c80, 0x004001b0, 0x004000e0, 0x000001c0, 0x000000f8};
    const uint8_t expected_length[] = {3, 3, 3, 3, 2, 1};
    for (unsigned i = 0; i < sizeof(expected_length); ++i) {
        assert(PostThreadMessage(thread_id, MM_MIM_DATA, 0, packed[i]));
        expect_rx(shutdown);
        assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE);
        assert(message.length == expected_length[i]);
        for (unsigned j = 0; j < message.length; ++j)
            assert(message.bytes[j] == ((packed[i] >> (8 * j)) & 255));
    }
    HANDLE flood = CreateThread(NULL, 0, post_input, &thread_id, 0, NULL);
    assert(flood);
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (win_midi_get_stats().input_dropped == 0) {
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
    assert(WaitForSingleObject(flood, 0) == WAIT_TIMEOUT);
    consumer = CreateThread(NULL, 0, test_control, shutdown, 0, NULL);
    assert(consumer);
    SetEvent(shutdown);
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_OBJECT_0);
    assert(WaitForSingleObject(consumer, 5000) == WAIT_OBJECT_0);
    CloseHandle(consumer);
    ResetEvent(shutdown);
    win_midi_stop();
    assert(WaitForSingleObject(flood, 5000) == WAIT_OBJECT_0);
    CloseHandle(flood);
    assert(!win_midi_receive(&message));
    assert(win_midi_start(0, -1));
    unsigned previous_errors = win_midi_get_stats().driver_errors;
    InterlockedExchange(&fail_worker_wait, 1);
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    assert(read_counter(&running) == 0);
    assert(win_midi_get_stats().driver_errors == previous_errors + 1);
    expect_rx(shutdown);
    unsigned before_release = released;
    tulip_win_midi_drain();
    assert(released == before_release + 1);
    assert(win_midi_receive(&message) == WIN_MIDI_EMPTY);
    win_midi_stop();
    assert(!worker && !stop && !ready && !rx_pending);

    assert(win_midi_start(0, -1));
    notification_target = rx_pending;
    InterlockedExchange(&fail_signal, 1);
    assert(push(&rx, &note_on));
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_FAILED);
    assert(GetLastError() == ERROR_INVALID_HANDLE && win_midi_get_stats().driver_errors == 1);
    assert(win_midi_receive(&message) == WIN_MIDI_INPUT_LOST);
    win_midi_stop();
    notification_target = NULL;

    assert(win_midi_start(0, -1));
    notification_target = rx_pending;
    assert(push(&rx, &note_on));
    InterlockedExchange(&fail_reset, 1);
    assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE);
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_FAILED);
    assert(GetLastError() == ERROR_INVALID_HANDLE && win_midi_get_stats().driver_errors == 1);
    win_midi_stop();
    notification_target = NULL;
    assert(win_midi_start(0, -1));
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_TIMEOUT);
    win_midi_stop();
    test_tx_worker(shutdown);
    CloseHandle(shutdown);
    puts("PASS: MIDI messages, RX/TX notification/reset, backlog, contention, fairness, recovery, shutdown, failures and restart");
}
