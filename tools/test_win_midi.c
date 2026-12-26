/* SPDX-License-Identifier: MIT */
/* Native queue/codec regression, without a device or MicroPython. */
#include <windows.h>
#include <mmsystem.h>
#include <stdbool.h>
#include <assert.h>
#include <wchar.h>

static bool use_real_driver;
static HANDLE input_start_entered, input_start_continue;
static HANDLE output_close_entered, output_close_continue, retention_entered;
static MMRESULT input_start_result, input_close_result, output_close_result;
static volatile LONG input_closes, output_closes;
static DWORD retained_callback_thread;
static bool mock_discovery;
static volatile LONG mock_device_count;
static DWORD discovery_test_thread;
static HANDLE discovery_entered, discovery_continue;
enum { OPENED_INPUT = 0x1000 };

static UINT WINAPI test_input_count(void) {
    if (!mock_discovery) return midiInGetNumDevs();
    assert(GetCurrentThreadId() != discovery_test_thread);
    if (discovery_entered) {
        assert(SetEvent(discovery_entered));
        assert(WaitForSingleObject(discovery_continue, 5000) == WAIT_OBJECT_0);
    }
    return InterlockedCompareExchange(&mock_device_count, 0, 0);
}

static MMRESULT WINAPI test_input_caps(UINT_PTR device, LPMIDIINCAPSW info, UINT size) {
    if (!mock_discovery) return midiInGetDevCapsW(device, info, size);
    assert(GetCurrentThreadId() != discovery_test_thread && size == sizeof(*info));
    if (device == 1) return MMSYSERR_NODRIVER;
    wcscpy(info->szPname, device == OPENED_INPUT ? L"Opened keyboard" : L"Scan\nkeyboard");
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI test_input_open(LPHMIDIIN input, UINT id, DWORD_PTR callback,
                                       DWORD_PTR instance, DWORD flags) {
    if (use_real_driver) return midiInOpen(input, id, callback, instance, flags);
    if (input_close_result != MMSYSERR_NOERROR) {
        assert(flags == CALLBACK_THREAD && callback == GetCurrentThreadId());
        retained_callback_thread = (DWORD)callback;
    }
    *input = (HMIDIIN)(UINT_PTR)(mock_discovery ? OPENED_INPUT : 1);
    return MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_start(HMIDIIN input) {
    if (use_real_driver) return midiInStart(input);
    if (input_start_entered) {
        assert(SetEvent(input_start_entered));
        assert(WaitForSingleObject(input_start_continue, 5000) == WAIT_OBJECT_0);
    }
    return input_start_result;
}
static MMRESULT WINAPI test_input_stop(HMIDIIN input) {
    return use_real_driver ? midiInStop(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_reset(HMIDIIN input) {
    return use_real_driver ? midiInReset(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_close(HMIDIIN input) {
    if (use_real_driver) return midiInClose(input);
    InterlockedIncrement(&input_closes);
    return input_close_result;
}
#define midiInOpen test_input_open
#define midiInStart test_input_start
#define midiInStop test_input_stop
#define midiInReset test_input_reset
#define midiInClose test_input_close
#define midiInGetNumDevs test_input_count
#define midiInGetDevCapsW test_input_caps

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
    InterlockedIncrement(&output_closes);
    if (output_close_entered) {
        assert(SetEvent(output_close_entered));
        assert(WaitForSingleObject(output_close_continue, 5000) == WAIT_OBJECT_0);
    }
    return output_close_result;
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
static HANDLE late_rx_discarded;
static bool late_rx_removed;
enum { LATE_RX_NOTE = 0x00404590 };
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
    if (retention_entered && count == 0) {
        assert(SetEvent(retention_entered));
        // A second wait after the matching peek proves the discard batch completed.
        if (late_rx_removed) assert(SetEvent(late_rx_discarded));
    }
    if (InterlockedExchange(&fail_worker_wait, 0)) {
        SetLastError(ERROR_INVALID_HANDLE);
        return WAIT_FAILED;
    }
    return MsgWaitForMultipleObjectsEx(count, handles, timeout, mask, flags);
}

static BOOL test_peek_message(LPMSG message, HWND window, UINT first, UINT last, UINT flags) {
    BOOL found = PeekMessage(message, window, first, last, flags);
    if (late_rx_discarded && found && (flags & PM_REMOVE) && message->message == MM_MIM_DATA &&
        message->wParam == (WPARAM)1 && message->lParam == LATE_RX_NOTE)
        late_rx_removed = true;
    return found;
}

#define MsgWaitForMultipleObjectsEx test_worker_wait
#undef PeekMessage
#define PeekMessage test_peek_message
#undef CreateEvent
#define CreateEvent test_create_event
#define CloseHandle test_close_handle
#define SetEvent test_set_event
#define ResetEvent test_reset_event
#include "../tulip/windows/win_midi.c"
#undef MsgWaitForMultipleObjectsEx
#undef PeekMessage
#undef CreateEvent
#define CreateEvent CreateEventA
#undef CloseHandle
#undef SetEvent
#undef ResetEvent

// Keep the queue regressions synchronous while production main owns its waits.
static void win_midi_stop(void) {
    win_midi_request_stop();
    if (worker) assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    assert(win_midi_finish_stop());
}

static bool win_midi_start(int input, int output) {
    HANDLE readiness, thread;
    if (win_midi_begin(input, output, false, &readiness, &thread)) {
        if (!thread) return true;
        const HANDLE signals[] = { readiness, thread };
        if (WaitForMultipleObjects(2, signals, FALSE, 5000) == WAIT_OBJECT_0 && win_midi_is_ready())
            return true;
    }
    win_midi_stop();
    return false;
}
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

static void test_cancellation_and_release(void) {
    input_start_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    input_start_continue = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(input_start_entered && input_start_continue);
    HANDLE readiness, thread;
    assert(win_midi_begin(0, 0, false, &readiness, &thread));
    assert(WaitForSingleObject(input_start_entered, 5000) == WAIT_OBJECT_0);
    assert(WaitForSingleObject(readiness, 0) == WAIT_TIMEOUT && !win_midi_is_ready());
    win_midi_quiesce();
    win_midi_request_stop();
    assert(!win_midi_finish_stop() && rx_pending && tx_pending);
    assert(SetEvent(input_start_continue));
    assert(WaitForSingleObject(thread, 5000) == WAIT_OBJECT_0);
    assert(!win_midi_is_ready() && win_midi_get_stats().driver_errors == 0);
    assert(win_midi_finish_stop());
    CloseHandle(input_start_entered);
    CloseHandle(input_start_continue);
    input_start_entered = input_start_continue = NULL;

    LONG prior_input_closes = read_counter(&input_closes);
    LONG prior_output_closes = read_counter(&output_closes);
    input_start_result = MMSYSERR_ERROR;
    assert(!win_midi_start(0, 0));
    input_start_result = MMSYSERR_NOERROR;
    assert(read_counter(&input_closes) == prior_input_closes + 1);
    assert(read_counter(&output_closes) == prior_output_closes + 1);
    assert(win_midi_get_stats().driver_errors == 1);

    output_close_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    output_close_continue = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(output_close_entered && output_close_continue);
    assert(win_midi_start(0, 0));
    win_midi_quiesce();
    const uint8_t note[] = {0x90, 60, 64};
    assert(!win_midi_send(note, sizeof(note)));
    assert(WaitForSingleObject(output_close_entered, 0) == WAIT_TIMEOUT);
    win_midi_request_stop();
    assert(WaitForSingleObject(output_close_entered, 5000) == WAIT_OBJECT_0);
    assert(!win_midi_finish_stop() && rx_pending && tx_pending);
    assert(!win_midi_begin(0, 0, false, &readiness, &thread));
    assert(SetEvent(output_close_continue));
    win_midi_stop();
    assert(!worker && !rx_pending && !tx_pending);
    CloseHandle(output_close_entered);
    CloseHandle(output_close_continue);
    output_close_entered = output_close_continue = NULL;
    assert(win_midi_start(0, 0));
    win_midi_stop();
}

static void test_failed_close_retains_session(void) {
    // This case runs in its own process. The simulated failed close retains
    // the worker and notification handles until the harness process exits.
    retention_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(retention_entered);
    output_close_result = MMSYSERR_ERROR;
    assert(win_midi_start(0, 0));
    win_midi_request_stop();
    assert(WaitForSingleObject(retention_entered, 5000) == WAIT_OBJECT_0);
    assert(!win_midi_finish_stop() && worker && rx_pending && tx_pending);
    assert(WaitForSingleObject(worker, 0) == WAIT_TIMEOUT);
    assert(win_midi_get_stats().driver_errors == 1);
    HANDLE readiness, thread;
    assert(!win_midi_begin(0, 0, false, &readiness, &thread));
    puts("PASS: failed close retains the MIDI session and rejects restart");
}

static void test_late_rx_after_failed_input_close(void) {
    retention_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    late_rx_discarded = CreateEvent(NULL, TRUE, FALSE, NULL);
    HANDLE audio_shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(retention_entered && late_rx_discarded && audio_shutdown);
    input_close_result = MMSYSERR_ERROR;
    assert(win_midi_start(0, 0));
    assert(retained_callback_thread == GetThreadId(worker));

    // Prove the live RX path routes a note, then quiesce the harness's sole
    // audio consumer before requesting port shutdown, as main does in production.
    assert(PostThreadMessage(retained_callback_thread, MM_MIM_DATA, 1, 0x00403c90));
    assert(WaitForSingleObject(rx_pending, 5000) == WAIT_OBJECT_0);
    assert(win_midi_wait_rx(audio_shutdown, &shutdown_flag) == WAIT_OBJECT_0 + 1);
    tulip_win_midi_drain();
    assert(routed == 1 && last_note == 60 && released == 0);
    win_midi_quiesce();
    const uint8_t note[] = {0x90, 60, 64};
    assert(!win_midi_is_ready() && !win_midi_send(note, sizeof(note)));
    assert(SetEvent(audio_shutdown));
    assert(win_midi_wait_rx(audio_shutdown, &shutdown_flag) == WAIT_OBJECT_0);
    win_midi_request_stop();

    // The worker enters this wait only after recording the input close failure.
    assert(WaitForSingleObject(retention_entered, 5000) == WAIT_OBJECT_0);
    assert(read_counter(&input_closes) == 1 && win_midi_get_stats().driver_errors == 1);
    assert(WaitForSingleObject(worker, 0) == WAIT_TIMEOUT);
    assert(PostThreadMessage(retained_callback_thread, MM_MIM_DATA, 1, LATE_RX_NOTE));
    assert(WaitForSingleObject(late_rx_discarded, 5000) == WAIT_OBJECT_0);

    AcquireSRWLockShared(&rx.lock);
    assert(rx.count == 0 && !rx.input_lost);
    ReleaseSRWLockShared(&rx.lock);
    assert(WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    assert(win_midi_get_stats().input_dropped == 0);
    tulip_win_midi_drain();
    assert(routed == 1 && last_note == 60 && released == 0);
    assert(!win_midi_finish_stop());
    const HANDLE retained[] = { worker, stop, ready, rx_pending, tx_pending };
    for (unsigned i = 0; i < sizeof(retained) / sizeof(retained[0]); ++i) {
        DWORD flags;
        assert(GetHandleInformation(retained[i], &flags));
    }
    assert(GetThreadId(worker) == retained_callback_thread);
    assert(WaitForSingleObject(worker, 0) == WAIT_TIMEOUT);
    HANDLE readiness, thread;
    assert(!win_midi_begin(0, 0, false, &readiness, &thread));
    CloseHandle(audio_shutdown);
    puts("PASS: retained input worker discards late RX without publication or routing");
}

static void await_catalog(uint32_t revision, modula_midi_inputs *catalog) {
    ULONGLONG start = GetTickCount64();
    while (!win_midi_read_inputs(revision, catalog)) {
        assert(GetTickCount64() - start < 5000);
        Sleep(1);
    }
}

static uint64_t worker_cpu_ticks(HANDLE thread) {
    FILETIME created, exited, kernel, user;
    assert(GetThreadTimes(thread, &created, &exited, &kernel, &user));
    return ((uint64_t)kernel.dwHighDateTime << 32 | kernel.dwLowDateTime) +
           ((uint64_t)user.dwHighDateTime << 32 | user.dwLowDateTime);
}

static void test_input_discovery(void) {
    mock_discovery = true;
    discovery_test_thread = GetCurrentThreadId();
    InterlockedExchange(&mock_device_count, MODULA_MIDI_INPUT_LIMIT + 1);
    HANDLE readiness, thread;
    int port;
    modula_midi_inputs catalog;
    assert(win_midi_begin(-1, -1, true, &readiness, &thread));
    assert(WaitForSingleObject(readiness, 5000) == WAIT_OBJECT_0 && win_midi_is_ready());
    assert(win_midi_input_status(&port) == MODULA_MIDI_UNASSIGNED && port == -1);
    await_catalog(0, &catalog);
    assert(catalog.total == MODULA_MIDI_INPUT_LIMIT + 1);
    assert(!strcmp(catalog.names[0], "Scan keyboard") && !catalog.names[1][0]);
    assert(catalog.names[MODULA_MIDI_INPUT_LIMIT - 1][0]);
    ULONG64 cycles_before, cycles_after;
    uint64_t before = worker_cpu_ticks(thread);
    assert(QueryThreadCycleTime(thread, &cycles_before));
    Sleep(1000);
    assert(QueryThreadCycleTime(thread, &cycles_after));
    printf("Discovery-only worker CPU over 1 s idle: %.3f ms, %llu cycles\n",
           (worker_cpu_ticks(thread) - before) / 10000.0, (unsigned long long)(cycles_after - cycles_before));
    LARGE_INTEGER freq, start, end;
    assert(QueryPerformanceFrequency(&freq) && QueryPerformanceCounter(&start));
    before = worker_cpu_ticks(thread);
    assert(QueryThreadCycleTime(thread, &cycles_before));
    for (unsigned i = 0; i < 64; ++i) {
        assert(win_midi_refresh_inputs());
        await_catalog(catalog.revision, &catalog);
    }
    assert(QueryPerformanceCounter(&end));
    assert(QueryThreadCycleTime(thread, &cycles_after));
    printf("64 discovery refreshes with 32 mock inputs: %.3f ms worker CPU, %llu cycles, %.2f ms mean wall\n",
           (worker_cpu_ticks(thread) - before) / 10000.0,
           (unsigned long long)(cycles_after - cycles_before),
           (end.QuadPart - start.QuadPart) * 1000.0 / freq.QuadPart / 64);
    win_midi_stop();

    discovery_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    discovery_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(discovery_entered && discovery_continue);
    assert(win_midi_begin(1, -1, true, &readiness, &thread));
    assert(WaitForSingleObject(readiness, 5000) == WAIT_OBJECT_0 && win_midi_is_ready());
    assert(WaitForSingleObject(discovery_entered, 5000) == WAIT_OBJECT_0);
    assert(win_midi_input_status(&port) == MODULA_MIDI_ACTIVE && port == 1);
    assert(!win_midi_read_inputs(0, &catalog));
    assert(SetEvent(discovery_continue));
    await_catalog(0, &catalog);
    assert(!strcmp(catalog.active_name, "Opened keyboard") && !catalog.names[port][0]);
    LONG closes = InterlockedCompareExchange(&input_closes, 0, 0);
    InterlockedExchange(&mock_device_count, 0);
    assert(win_midi_refresh_inputs());
    assert(WaitForSingleObject(discovery_entered, 5000) == WAIT_OBJECT_0);
    assert(!win_midi_read_inputs(catalog.revision, &catalog));
    assert(win_midi_input_status(&port) == MODULA_MIDI_ACTIVE && port == 1);
    assert(PostThreadMessage(GetThreadId(thread), MM_MIM_DATA, OPENED_INPUT, 0x00643c90));
    assert(win_midi_refresh_inputs()); // Coalesce while the driver is blocked.
    assert(SetEvent(discovery_continue));
    await_catalog(catalog.revision, &catalog);
    assert(catalog.total == 0 && !strcmp(catalog.active_name, "Opened keyboard"));
    win_midi_message note;
    assert(win_midi_receive(&note) == WIN_MIDI_MESSAGE && note.bytes[1] == 60);
    assert(InterlockedCompareExchange(&input_closes, 0, 0) == closes);
    win_midi_quiesce();
    assert(win_midi_input_status(&port) == MODULA_MIDI_UNAVAILABLE && port == 1);
    assert(!win_midi_refresh_inputs());
    win_midi_stop();
    CloseHandle(discovery_entered);
    CloseHandle(discovery_continue);
    discovery_entered = discovery_continue = NULL;
    mock_discovery = false;
    puts("PASS: MIDI discovery, active handle identity, refresh and queued MIDI delivery");
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--retained-close") == 0) {
        test_failed_close_retains_session();
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--late-rx-retained-input") == 0) {
        test_late_rx_after_failed_input_close();
        return 0;
    }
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
#endif
    test_partial_startup_cleanup();
    test_cancellation_and_release();
    test_input_discovery();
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
    assert(win_midi_start(0, -1));
    tx_pending = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(tx_pending);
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

    HANDLE instrument_control = CreateEvent(NULL, FALSE, TRUE, NULL);
    assert(instrument_control);
    assert(win_midi_wait_rx_or_control(shutdown, &shutdown_flag, instrument_control) == WAIT_OBJECT_0 + 2);
    assert(push(&rx, &message));
    assert(SetEvent(instrument_control));
    SetEvent(shutdown);
    assert(win_midi_wait_rx_or_control(shutdown, &shutdown_flag, instrument_control) == WAIT_OBJECT_0);
    ResetEvent(shutdown);
    assert(win_midi_wait_rx_or_control(shutdown, &shutdown_flag, instrument_control) == WAIT_OBJECT_0 + 1);
    CloseHandle(instrument_control);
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
