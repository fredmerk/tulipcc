/* SPDX-License-Identifier: MIT */
/* Native queue/codec regression, without a device or MicroPython. */
#ifndef WINVER
#define WINVER 0x0602
#endif
#include <windows.h>
#include <cfgmgr32.h>
#include <mmsystem.h>
#include <mmddk.h>
#include <stdbool.h>
#include <assert.h>
#include <wchar.h>
#include <stdlib.h>

#ifdef NDEBUG
#error "The WinMM test requires assertions"
#endif

static PCM_NOTIFY_CALLBACK mock_notify;
static CONFIGRET register_result, unregister_result;

static CONFIGRET WINAPI test_register(PCM_NOTIFY_FILTER filter, void *context,
                                      PCM_NOTIFY_CALLBACK callback, PHCMNOTIFICATION watch) {
    assert(!mock_notify && !context && filter->FilterType == CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE);
    if (register_result) return register_result;
    mock_notify = callback;
    *watch = (HCMNOTIFICATION)&mock_notify;
    return CR_SUCCESS;
}

static CONFIGRET WINAPI test_unregister(HCMNOTIFICATION watch) {
    assert(watch == (HCMNOTIFICATION)&mock_notify && mock_notify);
    if (unregister_result) return unregister_result;
    mock_notify = NULL;
    return CR_SUCCESS;
}

#define CM_Register_Notification test_register
#define CM_Unregister_Notification test_unregister

static void notify_interface(CM_NOTIFY_ACTION action, const WCHAR *path) {
    union {
        CM_NOTIFY_EVENT_DATA event;
        WCHAR storage[128];
    } data = {0};
    data.event.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
    wcscpy(data.event.u.DeviceInterface.SymbolicLink, path);
    assert(mock_notify);
    assert(mock_notify(NULL, NULL, action, &data.event, sizeof(data)) == ERROR_SUCCESS);
}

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
enum { SWITCH_HANDLE = 0x2000, PRE_ACTIVATION_NOTE = 0x00645590 };
static bool switch_mock, switch_defer_close;
static DWORD switch_thread;
static volatile LONG switch_identity[2], switch_device_count, switch_open_count, switch_live;
static MMRESULT switch_open_result;
static HANDLE switch_open_entered, switch_open_continue, switch_close_entered;
#ifdef WIN_MIDI_RENDER_TEST
static HANDLE switch_reset_entered, switch_reset_continue;
#endif

static UINT WINAPI test_input_count(void) {
    if (switch_mock) {
        if (discovery_entered) {
            assert(SetEvent(discovery_entered));
            assert(WaitForSingleObject(discovery_continue, 5000) == WAIT_OBJECT_0);
        }
        return InterlockedCompareExchange(&switch_device_count, 0, 0);
    }
    if (!mock_discovery) return midiInGetNumDevs();
    assert(GetCurrentThreadId() != discovery_test_thread);
    if (discovery_entered) {
        assert(SetEvent(discovery_entered));
        assert(WaitForSingleObject(discovery_continue, 5000) == WAIT_OBJECT_0);
    }
    return InterlockedCompareExchange(&mock_device_count, 0, 0);
}

static MMRESULT WINAPI test_input_caps(UINT_PTR device, LPMIDIINCAPSW info, UINT size) {
    if (switch_mock) {
        assert(device < 2 || device == SWITCH_HANDLE || device == SWITCH_HANDLE + 1);
        wcscpy(info->szPname, L"Identical controller names");
        return MMSYSERR_NOERROR;
    }
    if (!mock_discovery) return midiInGetDevCapsW(device, info, size);
    assert(GetCurrentThreadId() != discovery_test_thread && size == sizeof(*info));
    if (device == 1) return MMSYSERR_NODRIVER;
    wcscpy(info->szPname, device == OPENED_INPUT ? L"Opened keyboard" : L"Scan\nkeyboard");
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI test_input_message(HMIDIIN input, UINT message, DWORD_PTR arg, DWORD_PTR size) {
    if (use_real_driver) return midiInMessage(input, message, arg, size);
    if (!switch_mock) return MMSYSERR_NOTSUPPORTED;
    unsigned port = (UINT_PTR)input;
    assert(port < 2 && (message == DRV_QUERYDEVICEINTERFACESIZE || message == DRV_QUERYDEVICEINTERFACE));
    LONG identity = InterlockedCompareExchange(&switch_identity[port], 0, 0);
    if (!identity) return MMSYSERR_NOTSUPPORTED;
    WCHAR name[] = L"Mock interface A";
    name[15] = identity;
    if (message == DRV_QUERYDEVICEINTERFACESIZE) *(DWORD *)arg = sizeof(name);
    else {
        assert(size == sizeof(name));
        wcscpy((WCHAR *)arg, name);
    }
    return MMSYSERR_NOERROR;
}

static MMRESULT WINAPI test_input_open(LPHMIDIIN input, UINT id, DWORD_PTR callback,
                                       DWORD_PTR instance, DWORD flags) {
    if (use_real_driver) return midiInOpen(input, id, callback, instance, flags);
    if (switch_mock) {
        assert(id < 2 && flags == CALLBACK_THREAD && callback == GetCurrentThreadId());
        switch_thread = callback;
        InterlockedIncrement(&switch_open_count);
        if (switch_open_entered) {
            assert(SetEvent(switch_open_entered));
            assert(WaitForSingleObject(switch_open_continue, 5000) == WAIT_OBJECT_0);
        }
        if (switch_open_result) return switch_open_result;
        unsigned slot = id;
        assert(InterlockedOr(&switch_live, 1 << slot) == 0);
        *input = (HMIDIIN)(UINT_PTR)(SWITCH_HANDLE + slot);
        return MMSYSERR_NOERROR;
    }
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
    if (switch_mock)
        assert(PostThreadMessage(switch_thread, MM_MIM_DATA, (WPARAM)input, PRE_ACTIVATION_NOTE));
    return input_start_result;
}
static MMRESULT WINAPI test_input_stop(HMIDIIN input) {
    return use_real_driver ? midiInStop(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_reset(HMIDIIN input) {
#ifdef WIN_MIDI_RENDER_TEST
    if (switch_mock && switch_reset_entered) {
        assert(SetEvent(switch_reset_entered));
        assert(WaitForSingleObject(switch_reset_continue, 5000) == WAIT_OBJECT_0);
    }
#endif
    return use_real_driver ? midiInReset(input) : MMSYSERR_NOERROR;
}
static MMRESULT WINAPI test_input_close(HMIDIIN input) {
    if (use_real_driver) return midiInClose(input);
    InterlockedIncrement(&input_closes);
    if (switch_mock && !input_close_result) {
        unsigned slot = (UINT_PTR)input - SWITCH_HANDLE;
        assert(slot < 2 && (InterlockedAnd(&switch_live, ~(1 << slot)) & (1 << slot)));
        assert(PostThreadMessage(switch_thread, MM_MIM_DATA, (WPARAM)input, PRE_ACTIVATION_NOTE));
        if (!switch_defer_close)
            assert(PostThreadMessage(switch_thread, MM_MIM_CLOSE, (WPARAM)input, 0));
        if (switch_close_entered) assert(SetEvent(switch_close_entered));
    }
    return input_close_result;
}
#define midiInOpen test_input_open
#define midiInStart test_input_start
#define midiInStop test_input_stop
#define midiInReset test_input_reset
#define midiInClose test_input_close
#define midiInGetNumDevs test_input_count
#define midiInGetDevCapsW test_input_caps
#define midiInMessage test_input_message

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
#ifdef WIN_MIDI_RENDER_TEST
#define tulip_win_midi_route observe_midi_route
#define tulip_win_midi_release_notes observe_midi_release
#endif
#include "../tulip/windows/win_midi.c"
#include "../tulip/shared/modula/record.h"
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
static bool held_key, sustain;
#ifdef WIN_MIDI_RENDER_TEST
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <psapi.h>
#include "amy.h"
#include "display.h"
#include "modula/module.h"
#include "modula/noju_presets.h"
#undef tulip_win_midi_route
#undef tulip_win_midi_release_notes
void tulip_win_midi_route(uint8_t *bytes, size_t length);
void tulip_win_midi_release_notes(void);
#define ROUTE_HOOK observe_midi_route
#define RELEASE_HOOK observe_midi_release
static bool render_switch;
#else
#define ROUTE_HOOK tulip_win_midi_route
#define RELEASE_HOOK tulip_win_midi_release_notes
#endif
void ROUTE_HOOK(uint8_t *bytes, size_t length) {
    ++routed;
    if (length > 1) last_note = bytes[1];
    if (switch_mock && length == 3) {
        if (bytes[0] == 0x90) held_key = bytes[2] != 0;
        if (bytes[0] == 0xb0 && bytes[1] == 64) sustain = bytes[2] != 0;
    }
#ifdef WIN_MIDI_RENDER_TEST
    if (render_switch) tulip_win_midi_route(bytes, length);
#endif
}
void RELEASE_HOOK(void) {
    ++released;
    held_key = sustain = false;
#ifdef WIN_MIDI_RENDER_TEST
    if (render_switch) tulip_win_midi_release_notes();
#endif
}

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
            if (!use_real_driver) assert(PostThreadMessage(id, MM_MIM_DATA, 1, value));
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
        PostThreadMessage(id, MM_MIM_DATA, 1, 0x00403c90);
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
        assert(PostThreadMessage(GetThreadId(worker), MM_MIM_DATA, 1, 0x00400090 | (i << 8)));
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
    CloseHandle(discovery_entered);
    CloseHandle(discovery_continue);
    discovery_entered = discovery_continue = NULL;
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

static bool read_catalog(uint32_t revision, modula_midi_inputs *catalog) {
    modula_midi_change_status status;
    return win_midi_read_input_change(&status, catalog) && catalog->revision != revision;
}

static modula_midi_input_state read_assignment(int *port) {
    modula_midi_change_status status;
    assert(win_midi_read_input_change(&status, NULL));
    *port = status.active_port;
    return status.active_state;
}

static void await_catalog(uint32_t revision, modula_midi_inputs *catalog) {
    ULONGLONG start = GetTickCount64();
    catalog->revision = revision;
    while (!read_catalog(revision, catalog)) {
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
    assert(read_assignment(&port) == MODULA_MIDI_UNASSIGNED && port == -1);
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
    assert(read_assignment(&port) == MODULA_MIDI_ACTIVE && port == 1);
    assert(!read_catalog(0, &catalog));
    assert(SetEvent(discovery_continue));
    await_catalog(0, &catalog);
    assert(!strcmp(catalog.active_name, "Opened keyboard") && !catalog.names[port][0]);
    LONG closes = InterlockedCompareExchange(&input_closes, 0, 0);
    InterlockedExchange(&mock_device_count, 0);
    assert(win_midi_refresh_inputs());
    assert(WaitForSingleObject(discovery_entered, 5000) == WAIT_OBJECT_0);
    assert(!read_catalog(catalog.revision, &catalog));
    assert(read_assignment(&port) == MODULA_MIDI_ACTIVE && port == 1);
    assert(PostThreadMessage(GetThreadId(thread), MM_MIM_DATA, OPENED_INPUT, 0x00643c90));
    assert(win_midi_refresh_inputs()); // Coalesce while the driver is blocked.
    assert(SetEvent(discovery_continue));
    await_catalog(catalog.revision, &catalog);
    assert(catalog.total == 0 && !strcmp(catalog.active_name, "Opened keyboard"));
    win_midi_message note;
    assert(win_midi_receive(&note) == WIN_MIDI_MESSAGE && note.bytes[1] == 60);
    assert(InterlockedCompareExchange(&input_closes, 0, 0) == closes);
    win_midi_quiesce();
    assert(read_assignment(&port) == MODULA_MIDI_UNAVAILABLE && port == 1);
    assert(!win_midi_refresh_inputs());
    win_midi_stop();
    CloseHandle(discovery_entered);
    CloseHandle(discovery_continue);
    discovery_entered = discovery_continue = NULL;
    mock_discovery = false;
    puts("PASS: MIDI discovery, active handle identity, refresh and queued MIDI delivery");
}

static void wait_input_change(modula_midi_change_result result, int port) {
    ULONGLONG deadline = GetTickCount64() + 7000;
    modula_midi_change_status status;
    for (;;) {
        if (win_midi_read_input_change(&status, NULL)) {
            if (status.result == result) {
                assert(status.active_port == port);
                return;
            }
            assert(status.result == MODULA_MIDI_CHANGE_PENDING);
        }
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
}

static void request_input(uint32_t revision, int port) {
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (!win_midi_request_input(revision, port)) {
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
}

static void begin_switch_session(modula_midi_inputs *catalog, int output) {
    HANDLE readiness, thread;
    switch_mock = true;
    switch_open_count = 0;
    InterlockedExchange(&switch_device_count, 2);
    InterlockedExchange(&switch_identity[0], L'A');
    InterlockedExchange(&switch_identity[1], L'B');
    assert(win_midi_begin(-1, output, true, &readiness, &thread));
    assert(WaitForSingleObject(readiness, 5000) == WAIT_OBJECT_0);
    assert(win_midi_is_ready() && win_midi_has_rx_wake());
    await_catalog(0, catalog);
    assert(catalog->total == 2 && !strcmp(catalog->names[0], catalog->names[1]));
}

static void route_held_note(HANDLE shutdown, UINT_PTR handle, unsigned pitch) {
    unsigned before = routed;
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, handle, 0x00640090 | (pitch << 8)));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(routed == before + 1 && held_key && last_note == pitch);
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, handle, 0x007f40b0));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(routed == before + 2 && sustain);
}

// In-memory durable boundary for restart, malformed record and WinMM races.
static uint8_t settings_bytes[1300];
static size_t settings_size;
static unsigned settings_writes;
static bool fail_read, fail_write;
static HANDLE settings_entered, settings_resume;

static preset_result settings_read(const char *key, uint8_t *bytes, size_t capacity, size_t *length) {
    assert(!strcmp(key, MIDI_SETTINGS_FILE));
    if (fail_read) return PRESET_IO;
    if (!settings_size) return PRESET_EMPTY;
    *length = settings_size < capacity ? settings_size : capacity;
    memcpy(bytes, settings_bytes, *length);
    return PRESET_OK;
}

static bool settings_replace(const char *key, const uint8_t *bytes, size_t length) {
    assert(!strcmp(key, MIDI_SETTINGS_FILE) && length <= sizeof(settings_bytes));
    if (settings_entered && !settings_writes) {
        assert(SetEvent(settings_entered));
        assert(WaitForSingleObject(settings_resume, 15000) == WAIT_OBJECT_0);
        assert(bytes[3] == 1 && bytes[8 + 2 * 15] == 'A');
    }
    if (fail_write) return false;
    memcpy(settings_bytes, bytes, length);
    settings_size = length;
    ++settings_writes;
    return true;
}

static const preset_store settings_disk = {settings_read, settings_replace};

static void commit_settings(void) {
    assert(win_midi_stage_settings());
    win_midi_write_settings();
    win_midi_finish_settings();
    assert(!win_midi_stage_settings());
}

static void test_settings_records(void) {
    midi_settings s;
    assert(midi_settings_load(&settings_disk, &s) == PRESET_EMPTY && s.channel == 1 && !s.id[0]);
    s.channel = 0;
    assert(midi_settings_write(&settings_disk, &s));
    assert(midi_settings_load(&settings_disk, &s) == PRESET_OK && !s.channel && !s.id[0]);
    wcscpy(s.id, L"Mock interface A");
    strcpy(s.label, "Keyboard");
    assert(midi_settings_write(&settings_disk, &s));
    size_t valid_size = settings_size;
    uint8_t original[sizeof(settings_bytes)];
    memcpy(original, settings_bytes, valid_size);
    for (unsigned i = 0; i < 10; ++i) {
        memcpy(settings_bytes, original, valid_size);
        settings_size = valid_size;
        switch (i) {
            case 0: --settings_size; break;
            case 1: settings_size = sizeof(settings_bytes); break;
            case 2: settings_bytes[2] = 2; break;
            case 3: settings_bytes[3] = 17; break;
            case 4: settings_bytes[4] = 99; break;
            case 5: settings_bytes[8] = 0; break;
            case 6: settings_bytes[9] = 0xd8; break;
            case 7: settings_bytes[5] = 255; break;
            case 8: fail_read = true; break;
            case 9: settings_bytes[0] ^= 1; break;
        }
        if (i >= 2 && i < 8)
            record_put32(settings_bytes + valid_size - 4, record_checksum(settings_bytes, valid_size - 4));
        assert(midi_settings_load(&settings_disk, &s) != PRESET_OK && s.channel == 1 && !s.id[0]);
        fail_read = false;
    }
    assert(settings_writes == 2);
    memcpy(settings_bytes, original, valid_size);
    settings_bytes[8] ^= 1;
    assert(midi_settings_load(&settings_disk, &s) == PRESET_CORRUPT && s.channel == 1);
    memcpy(settings_bytes, original, valid_size);
    settings_size = valid_size;
}

static void test_midi_preferences(HANDLE shutdown) {
    test_settings_records();
    modula_midi_inputs catalog = {0};
    midi_settings saved;
    modula_midi_change_status status;
    // Duplicate labels, two ordinals, one preferred identity. Restore exactly once.
    for (unsigned i = 0; i < 6; ++i) {
        begin_switch_session(&catalog, -1);
        if (i == 0) { switch_identity[0] = L'B'; switch_identity[1] = L'A'; }
        if (i == 1) switch_identity[1] = L'a';
        if (i == 2) switch_identity[0] = 0;
        if (i == 3) switch_open_result = MMSYSERR_ALLOCATED;
        if (i == 4) input_start_result = MMSYSERR_ERROR;
        if (i == 5) switch_identity[0] = L'C';
        assert(win_midi_load_settings(&settings_disk, NULL) == 0);
        await_catalog(catalog.revision, &catalog);
        if (i == 0) {
            wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
            assert(switch_open_count == 1 && !win_midi_stage_settings());
            notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface B");
            assert(switch_live == 2);
            notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface A");
            notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL, L"Mock interface A");
            expect_rx(shutdown);
            tulip_win_midi_drain();
            wait_input_change(MODULA_MIDI_CHANGE_DISCONNECTED, -1);
            await_catalog(0, &catalog);
            assert(win_midi_refresh_inputs());
            await_catalog(catalog.revision, &catalog);
            assert(!switch_live && switch_open_count == 1);
        } else if (i == 3 || i == 4) {
            wait_input_change(MODULA_MIDI_CHANGE_DRIVER_FAILED, -1);
            assert(!switch_live && switch_open_count == 1);
            switch_open_result = input_start_result = 0;
        } else {
            assert(!switch_open_count && !switch_live);
            if (i == 1) assert(catalog.blocked == 3);
            if (i == 2) assert(catalog.blocked == 1);
        }
        assert(win_midi_read_input_change(&status, NULL) && !strcmp(status.preferred, "Keyboard"));
        assert(!win_midi_stage_settings() && settings_writes == 2);
        win_midi_stop();
    }
    // A CLI ordinal is session-only, including when the channel is edited.
    HANDLE ready_event, thread;
    switch_identity[0] = L'A';
    assert(win_midi_begin(1, -1, true, &ready_event, &thread));
    assert(WaitForSingleObject(ready_event, 5000) == WAIT_OBJECT_0 && win_midi_is_ready());
    assert(win_midi_load_settings(&settings_disk, NULL) == 0);
    await_catalog(0, &catalog);
    assert(switch_live == 2 && !win_midi_stage_settings());
    win_midi_ack_channel(16);
    commit_settings();
    assert(midi_settings_load(&settings_disk, &saved) == PRESET_OK &&
           saved.channel == 16 && !wcscmp(saved.id, L"Mock interface A"));
    win_midi_stop();

    begin_switch_session(&catalog, -1);
    switch_identity[0] = L'C';
    assert(win_midi_load_settings(&settings_disk, NULL) == 16);
    await_catalog(catalog.revision, &catalog);
    request_input(catalog.revision, -1);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, -1);
    commit_settings();
    assert(midi_settings_load(&settings_disk, &saved) == PRESET_OK && !saved.id[0] && saved.channel == 16);
    await_catalog(0, &catalog);
    request_input(catalog.revision, 1);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
    assert(win_midi_stage_settings());
    await_catalog(0, &catalog);
    switch_open_result = MMSYSERR_ALLOCATED;
    request_input(catalog.revision, 0);
    expect_rx(shutdown);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_DRIVER_FAILED, -1);
    switch_open_result = 0;
    win_midi_write_settings();
    win_midi_finish_settings();
    assert(!win_midi_stage_settings() && midi_settings_load(&settings_disk, &saved) == PRESET_OK &&
           !wcscmp(saved.id, L"Mock interface B"));
    win_midi_ack_channel(16);
    assert(!win_midi_stage_settings());
    win_midi_ack_channel(4);
    fail_write = true;
    commit_settings();
    assert(win_midi_read_input_change(&status, NULL) && status.settings_failed);
    assert(midi_settings_load(&settings_disk, &saved) == PRESET_OK && saved.channel == 16);
    fail_write = false;
    win_midi_stop();
    begin_switch_session(&catalog, -1);
    assert(win_midi_load_settings(&settings_disk, NULL) == 16);
    await_catalog(catalog.revision, &catalog);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
    assert(!win_midi_stage_settings());
    win_midi_stop();
    switch_mock = false;
    puts("PASS: MIDI preference validation, unique restore, override, removal, clear and failure");
}

static void test_runtime_input_change(HANDLE shutdown) {
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    request_input(catalog.revision - 1, 0);
    wait_input_change(MODULA_MIDI_CHANGE_STALE, -1);
    InterlockedExchange(&switch_identity[1], 0);
    assert(win_midi_refresh_inputs());
    await_catalog(catalog.revision, &catalog);
    assert(catalog.names[1][0]);
    request_input(catalog.revision, 1);
    wait_input_change(MODULA_MIDI_CHANGE_STALE, -1);
    InterlockedExchange(&switch_identity[1], L'a');
    assert(win_midi_refresh_inputs());
    await_catalog(catalog.revision, &catalog);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_STALE, -1);
    InterlockedExchange(&switch_identity[1], L'B');
    assert(win_midi_refresh_inputs());
    await_catalog(catalog.revision, &catalog);
    InterlockedExchange(&switch_identity[0], L'C');
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_STALE, -1);
    assert(read_counter(&switch_open_count) == 0);
    InterlockedExchange(&switch_identity[0], L'A');

    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    await_catalog(catalog.revision, &catalog);
    assert(!strcmp(catalog.active_name, catalog.names[0]));
    assert(WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    route_held_note(shutdown, SWITCH_HANDLE, 60);

    unsigned before_release = released;
    switch_open_result = MMSYSERR_ALLOCATED;
    request_input(catalog.revision, 1);
    expect_rx(shutdown);
    assert(read_counter(&switch_open_count) == 1);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_DRIVER_FAILED, -1);
    assert(!read_counter(&switch_live) && !held_key && !sustain && released == before_release + 1);
    switch_open_result = 0;
    input_start_result = MMSYSERR_ERROR;
    request_input(catalog.revision, 1);
    wait_input_change(MODULA_MIDI_CHANGE_DRIVER_FAILED, -1);
    assert(!read_counter(&switch_live) && !held_key && !sustain && released == before_release + 1);
    input_start_result = 0;
    await_catalog(catalog.revision, &catalog);

    switch_open_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    switch_open_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_open_entered && switch_open_continue);
    request_input(catalog.revision, 1);
    assert(WaitForSingleObject(switch_open_entered, 5000) == WAIT_OBJECT_0);
    InterlockedExchange(&switch_identity[1], L'C');
    assert(SetEvent(switch_open_continue));
    wait_input_change(MODULA_MIDI_CHANGE_STALE, -1);
    assert(!read_counter(&switch_live) && !held_key && !sustain && released == before_release + 1);
    InterlockedExchange(&switch_identity[1], L'B');
    CloseHandle(switch_open_entered);
    CloseHandle(switch_open_continue);
    switch_open_entered = switch_open_continue = NULL;
    await_catalog(catalog.revision, &catalog);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    await_catalog(catalog.revision, &catalog);
    route_held_note(shutdown, SWITCH_HANDLE, 61);

    switch_defer_close = true;
    switch_close_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_close_entered);
    unsigned before_route = routed;
    request_input(catalog.revision, 1);
    expect_rx(shutdown);
    LONG opens_before_close = read_counter(&switch_open_count);
    assert(WaitForSingleObject(switch_close_entered, 0) == WAIT_TIMEOUT);
    assert(!win_midi_request_input(0, -1));
    tulip_win_midi_drain();
    assert(WaitForSingleObject(switch_close_entered, 5000) == WAIT_OBJECT_0);
    assert(read_counter(&switch_open_count) == opens_before_close);
    assert(released == before_release + 2 && !held_key && !sustain && routed == before_route);
    wait_input_change(MODULA_MIDI_CHANGE_PENDING, -1);
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE + 1, PRE_ACTIVATION_NOTE));
    assert(PostThreadMessage(switch_thread, MM_MIM_CLOSE, SWITCH_HANDLE, 0));
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
    switch_defer_close = false;
    CloseHandle(switch_close_entered);
    switch_close_entered = NULL;
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, PRE_ACTIVATION_NOTE));
    route_held_note(shutdown, SWITCH_HANDLE + 1, 62);

    request_input(0, -1);
    expect_rx(shutdown);
    wait_input_change(MODULA_MIDI_CHANGE_PENDING, -1);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, -1);
    assert(released == before_release + 3 && !held_key && !sustain && read_counter(&switch_live) == 0);
    await_catalog(catalog.revision, &catalog);
    assert(!catalog.active_name[0]);

    // The mock reuses the first handle. Inject a stale callback while
    // opening that handle and verify a subsequent fresh note routes alone.
    switch_open_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    switch_open_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_open_entered && switch_open_continue);
    request_input(catalog.revision, 0);
    assert(WaitForSingleObject(switch_open_entered, 5000) == WAIT_OBJECT_0);
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, PRE_ACTIVATION_NOTE));
    assert(SetEvent(switch_open_continue));
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    assert(read_counter(&switch_live) == 1);
    CloseHandle(switch_open_entered);
    CloseHandle(switch_open_continue);
    switch_open_entered = switch_open_continue = NULL;
    route_held_note(shutdown, SWITCH_HANDLE, 63);
    win_midi_stop();
    assert(read_counter(&switch_live) == 0);
    puts("PASS: all input assignments, identity rejection, failed assignment, release, close fence and handle reuse");
}

static void test_shutdown_during_input_open(void) {
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    switch_open_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    switch_open_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_open_entered && switch_open_continue);
    request_input(catalog.revision, 0);
    assert(WaitForSingleObject(switch_open_entered, 5000) == WAIT_OBJECT_0);
    wait_input_change(MODULA_MIDI_CHANGE_PENDING, -1);
    LONG closes = read_counter(&input_closes);
    win_midi_quiesce();
    wait_input_change(MODULA_MIDI_CHANGE_CANCELLED, -1);
    win_midi_request_stop();
    assert(!win_midi_finish_stop() && win_midi_has_rx_wake());
    assert(SetEvent(switch_open_continue));
    win_midi_stop();
    assert(read_counter(&input_closes) == closes + 1 && read_counter(&switch_live) == 0);
    wait_input_change(MODULA_MIDI_CHANGE_CANCELLED, -1);
    CloseHandle(switch_open_entered);
    CloseHandle(switch_open_continue);
    switch_open_entered = switch_open_continue = NULL;
    switch_mock = false;
    puts("PASS: shutdown cancels a blocked input change and closes the late handle");
}

static void test_removal_lifetime(void) {
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    register_result = CR_FAILURE;
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_DRIVER_FAILED, -1);
    assert(!mock_notify && !switch_open_count);
    register_result = CR_SUCCESS;

    switch_open_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    switch_open_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_open_entered && switch_open_continue);
    request_input(catalog.revision, 0);
    assert(WaitForSingleObject(switch_open_entered, 5000) == WAIT_OBJECT_0);
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface A");
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL, L"Mock interface A");
    assert(SetEvent(switch_open_continue));
    wait_input_change(MODULA_MIDI_CHANGE_DISCONNECTED, -1);
    assert(!mock_notify && !switch_live && WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    CloseHandle(switch_open_entered);
    CloseHandle(switch_open_continue);
    switch_open_entered = switch_open_continue = NULL;

    await_catalog(catalog.revision, &catalog);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    unregister_result = CR_FAILURE;
    request_input(0, -1);
    assert(WaitForSingleObject(rx_pending, 5000) == WAIT_OBJECT_0);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED, -1);
    assert(mock_notify && !switch_live && !win_midi_request_input(catalog.revision, 0));
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface A");
    assert(WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    unregister_result = CR_SUCCESS;
    win_midi_stop();
    assert(!mock_notify);
    switch_mock = false;
    puts("PASS: PnP registration failure, removal during open, unregister retention and shutdown retry");
}

static void test_disconnect_during_notes(void) {
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    HANDLE shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(shutdown);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    await_catalog(catalog.revision, &catalog);
    route_held_note(shutdown, SWITCH_HANDLE, 60);

    // A partial identity scan does not establish that the opened source is gone.
    InterlockedExchange(&switch_identity[0], 0);
    InterlockedExchange(&switch_device_count, 1);
    assert(win_midi_refresh_inputs());
    await_catalog(catalog.revision, &catalog);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    assert(held_key && sustain && WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);

    // Refresh updates the list only, even when B has taken the previous ordinal.
    InterlockedExchange(&switch_identity[0], L'B');
    assert(win_midi_refresh_inputs());
    await_catalog(catalog.revision, &catalog);
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface B");
    assert(held_key && sustain && WaitForSingleObject(rx_pending, 0) == WAIT_TIMEOUT);
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"MOCK INTERFACE a");
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEARRIVAL, L"Mock interface A");
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface A");
    expect_rx(shutdown);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_DISCONNECTED, -1);
    assert(!held_key && !sustain && !read_counter(&switch_live));
    await_catalog(catalog.revision, &catalog);

    // Reappearance at another ordinal does not open anything until requested.
    InterlockedExchange(&switch_identity[1], L'A');
    InterlockedExchange(&switch_device_count, 2);
    LONG opens = read_counter(&switch_open_count);
    assert(win_midi_refresh_inputs());
    await_catalog(catalog.revision, &catalog);
    wait_input_change(MODULA_MIDI_CHANGE_DISCONNECTED, -1);
    assert(read_counter(&switch_open_count) == opens);
    request_input(catalog.revision, 1);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
    route_held_note(shutdown, SWITCH_HANDLE + 1, 62);

    // If WinMM does signal a close, no manual refresh or second close is needed.
    LONG closes = read_counter(&input_closes);
    assert(InterlockedExchange(&switch_live, 0) == 2);
    assert(PostThreadMessage(switch_thread, MM_MIM_CLOSE, SWITCH_HANDLE + 1, 0));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE + 1, PRE_ACTIVATION_NOTE));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_DISCONNECTED, -1);
    assert(!held_key && !sustain);
    win_midi_stop();
    assert(read_counter(&input_closes) == closes);
    CloseHandle(shutdown);
    switch_mock = false;
    puts("PASS: disconnect releases held keys and sustain, manual reconnection, confirmed callback close");
}

static void test_runtime_input_close_unconfirmed(void) {
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    HANDLE shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(shutdown);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    await_catalog(catalog.revision, &catalog);
    route_held_note(shutdown, SWITCH_HANDLE, 60);
    input_close_result = MMSYSERR_ERROR;
    request_input(catalog.revision, 1);
    expect_rx(shutdown);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED, -1);
    assert(!held_key && !sustain && read_counter(&switch_live) == 1);
    assert(read_counter(&switch_open_count) == 1);
    assert(!win_midi_request_input(0, -1));
    retention_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(retention_entered);
    win_midi_request_stop();
    assert(WaitForSingleObject(retention_entered, 5000) == WAIT_OBJECT_0);
    assert(!win_midi_finish_stop() && win_midi_has_rx_wake());
    CloseHandle(shutdown);
    puts("PASS: runtime close failure refuses activation and retains unconfirmed resources");
}

#ifdef WIN_MIDI_RENDER_TEST
#include "../tulip/windows/win_noju.h"
extern bool native_lvgl_init(bool report_volume);

static lv_point_t midi_pointer;
static lv_indev_state_t midi_pointer_state;

static void read_midi_pointer(lv_indev_t *device, lv_indev_data_t *data) {
    (void)device;
    data->point = midi_pointer;
    data->state = midi_pointer_state;
}

static void click_midi_popup(int x, int y) {
    lv_indev_t *device = lv_indev_get_next(NULL);
    midi_pointer = (lv_point_t){x, y};
    midi_pointer_state = LV_INDEV_STATE_PRESSED;
    lv_indev_read(device);
    midi_pointer_state = LV_INDEV_STATE_RELEASED;
    lv_indev_read(device);
}

static lv_obj_t *visible_midi_label(lv_obj_t *parent, const char *text) {
    if (lv_obj_has_flag(parent, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(parent, &lv_label_class) && !strcmp(lv_label_get_text(parent), text))
        return parent;
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); ++i) {
        lv_obj_t *found = visible_midi_label(lv_obj_get_child(parent, i), text);
        if (found) return found;
    }
    return NULL;
}

static void wait_midi_label(const char *text) {
    ULONGLONG deadline = GetTickCount64() + 5000;
    do {
        lv_tick_inc(100);
        lv_timer_handler();
        if (visible_midi_label(lv_screen_active(), text)) return;
        Sleep(1);
    } while (GetTickCount64() < deadline);
    fprintf(stderr, "MIDI popup did not display '%s'\n", text);
    assert(false);
}

static void select_midi_row(lv_obj_t *popup, const char *text) {
    lv_obj_update_layout(popup);
    lv_obj_t *label = visible_midi_label(popup, text);
    assert(label && !lv_obj_has_state(lv_obj_get_parent(label), LV_STATE_DISABLED));
    assert(!lv_obj_has_flag(lv_obj_get_parent(label), LV_OBJ_FLAG_SCROLL_ON_FOCUS));
    lv_area_t area;
    lv_obj_get_coords(label, &area);
    click_midi_popup(area.x1 + 8, (area.y1 + area.y2) / 2);
}

static void reopen_after_ack(lv_obj_t *popup) {
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (!lv_obj_has_flag(popup, LV_OBJ_FLAG_HIDDEN)) {
        assert(GetTickCount64() < deadline);
        lv_tick_inc(100);
        lv_timer_handler();
        Sleep(1);
    }
    click_midi_popup(575, 30); // One click proves the capture layer was released.
    assert(!lv_obj_has_flag(popup, LV_OBJ_FLAG_HIDDEN));
}

static bool render_audible(unsigned blocks) {
    bool audible = false;
    while (blocks--) {
        const int16_t *samples = amy_simple_fill_buffer();
        assert(samples);
        for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)
            audible |= samples[i] < -8 || samples[i] > 8;
    }
    return audible;
}

static void start_midi_audio_test(void) {
    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_TIMER | SDL_INIT_EVENTS) == 0);
    assert(display_init() && native_lvgl_init(false));
    lv_tick_set_cb(NULL);
    lv_indev_set_read_cb(lv_indev_get_next(NULL), read_midi_pointer);

    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = 0;
    config.platform.multithread = 0;
    config.features.default_synths = 0;
    config.features.startup_bleep = 0;
    assert(amy_core_init(config) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    render_switch = true;
}

static void finish_midi_audio_test(void) {
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    lv_deinit();
    display_teardown();
    SDL_Quit();
}

static void test_runtime_input_audio(void) {
    start_midi_audio_test();
    lv_obj_t *screen = lv_screen_active();
    HANDLE shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(shutdown);
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    lv_obj_update_layout(screen);
    click_midi_popup(575, 30);
    wait_midi_label("0  Identical controller names");
    midi_settings missing = {.channel = 1, .label = "Offline keys"};
    wcscpy(missing.id, L"Mock interface C");
    assert(midi_settings_write(&settings_disk, &missing));
    assert(win_midi_load_settings(&settings_disk, NULL) == 1);
    await_catalog(catalog.revision, &catalog);
    wait_midi_label("Unavailable: Offline keys");
    lv_obj_t *unavailable = visible_midi_label(screen, "Unavailable: Offline keys");
    assert(unavailable && lv_obj_has_state(unavailable, LV_STATE_DISABLED));
    select_midi_row(lv_obj_get_parent(unavailable), "Unassigned");
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, -1);
    fail_write = true;
    commit_settings();
    wait_midi_label("MIDI unsaved");
    wait_midi_label("MIDI settings unavailable on disk. Changes may be lost.");
    fail_write = false;
    wait_midi_label("MIDI input unassigned");
    lv_obj_t *popup = lv_obj_get_parent(visible_midi_label(screen, "MIDI input unassigned"));
    assert(visible_midi_label(popup, "Unassigned"));
    select_midi_row(popup, "0  Identical controller names");
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    commit_settings();
    reopen_after_ack(popup);
    select_midi_row(popup, "0  Identical controller names");
    assert(lv_obj_has_flag(popup, LV_OBJ_FLAG_HIDDEN));
    reopen_after_ack(popup);
    wait_midi_label("Active input 0: Identical controller names");
    route_held_note(shutdown, SWITCH_HANDLE, 60);
    assert(render_audible(8));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00003c80));
    expect_rx(shutdown);
    tulip_win_midi_drain();

    // Advance beyond the patch release time with only the pedal holding C4.
    render_audible(200);
    assert(render_audible(4));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00644390));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(render_audible(8));

    InterlockedExchange(&switch_identity[1], L'C');
    select_midi_row(popup, "1  Identical controller names");
    wait_input_change(MODULA_MIDI_CHANGE_STALE, 0);
    wait_midi_label("Input changed or lacks a unique ID. Refresh if devices changed.");
    InterlockedExchange(&switch_identity[1], L'B');
    switch_open_result = MMSYSERR_ALLOCATED;
    select_midi_row(popup, "1  Identical controller names");
    expect_rx(shutdown);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_DRIVER_FAILED, -1);
    wait_midi_label("Could not switch MIDI input. Check that the device is available.");
    assert(visible_midi_label(popup, "Unavailable: Identical controller names"));
    switch_open_result = 0;
    select_midi_row(popup, "0  Identical controller names");
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    reopen_after_ack(popup);
    wait_midi_label("Active input 0: Identical controller names");
    route_held_note(shutdown, SWITCH_HANDLE, 65);
    assert(render_audible(8));

    switch_open_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    switch_open_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_open_entered && switch_open_continue);
    select_midi_row(popup, "1  Identical controller names");
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(WaitForSingleObject(switch_open_entered, 5000) == WAIT_OBJECT_0);
    wait_input_change(MODULA_MIDI_CHANGE_PENDING, -1);
    wait_midi_label("Switching to MIDI input 1...");
    assert(visible_midi_label(popup, "Unavailable: Identical controller names"));
    lv_obj_t *unassigned = visible_midi_label(popup, "Unassigned");
    assert(unassigned && lv_obj_has_state(lv_obj_get_parent(unassigned), LV_STATE_DISABLED));
    click_midi_popup(575, 30);
    assert(lv_obj_has_flag(popup, LV_OBJ_FLAG_HIDDEN));
    click_midi_popup(575, 30);
    assert(visible_midi_label(popup, "Switching to MIDI input 1..."));
    render_audible(200);
    assert(!render_audible(4));
    assert(SetEvent(switch_open_continue));
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
    // This opening has no request of its own. A late ACK cannot dismiss it.
    wait_midi_label("Active input 1: Identical controller names");
    assert(!visible_midi_label(popup, "Switching to MIDI input 1..."));
    render_audible(200);
    assert(!render_audible(4));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, PRE_ACTIVATION_NOTE));
    route_held_note(shutdown, SWITCH_HANDLE + 1, 64);
    assert(render_audible(8));
    select_midi_row(popup, "Unassigned");
    expect_rx(shutdown);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, -1);
    reopen_after_ack(popup);
    wait_midi_label("MIDI input unassigned");
    select_midi_row(popup, "Unassigned");
    assert(lv_obj_has_flag(popup, LV_OBJ_FLAG_HIDDEN));
    render_audible(200);
    assert(!render_audible(4));
    win_midi_stop();
    CloseHandle(switch_open_entered);
    CloseHandle(switch_open_continue);
    CloseHandle(shutdown);
    finish_midi_audio_test();
    puts("PASS: MIDI popup selection, pending and active readback, rejection and failure, and PCM release");
}

static void test_panic_fence(void) {
    start_midi_audio_test();
    HANDLE shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(shutdown);
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    route_held_note(shutdown, SWITCH_HANDLE, 60);
    assert(render_audible(8));
    discovery_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    discovery_continue = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(discovery_entered && discovery_continue && win_midi_refresh_inputs());
    assert(WaitForSingleObject(discovery_entered, 5000) == WAIT_OBJECT_0);

    win_midi_message on = {.bytes = {0x90, 65, 100}, .length = 3};
    win_midi_message pedal = {.bytes = {0xb0, 64, 127}, .length = 3}, inflight;
    assert(push(&rx, &on) && win_midi_receive(&inflight) == WIN_MIDI_MESSAGE);
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) assert(push(&rx, i % 2 ? &on : &pedal));
    win_midi_request_panic();
    assert(rx.count == 0 && !win_midi_get_stats().input_dropped);
    assert(!push(&rx, &on) && !win_midi_get_stats().input_dropped);
    win_midi_message clock_tick = {.bytes = {0xf8}, .length = 1};
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) assert(push(&rx, &clock_tick));
    assert(!push(&rx, &clock_tick) && win_midi_get_stats().input_dropped == 1);
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00644690));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x007f40b0));
    win_midi_request_panic();
    win_midi_request_panic();
    tulip_win_midi_route(inflight.bytes, inflight.length);
    assert(!render_audible(2)); // Owner has not serviced the request yet.
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00644890));
    assert(SetEvent(discovery_continue));
    await_catalog(catalog.revision, &catalog);
    expect_rx(shutdown);
    assert(win_midi_receive(&inflight) == WIN_MIDI_EMPTY);
    win_midi_service_channel();
    assert(!render_audible(4));
    unsigned before = routed;
    tulip_win_midi_drain();
    assert(routed == before + 1 && last_note == 72 && render_audible(8));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00004880));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    render_audible(200);
    assert(!render_audible(4) && win_midi_get_stats().input_dropped == 1);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    assert(win_midi_channel() == 1);
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00644590));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(render_audible(8));
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface A");
    win_midi_request_panic();
    win_midi_service_channel();
    assert(!render_audible(1) && win_midi_get_stats().disconnects == 1);
    tulip_win_midi_drain();
    wait_input_change(MODULA_MIDI_CHANGE_DISCONNECTED, -1);
    win_midi_stop();
    CloseHandle(discovery_entered);
    CloseHandle(discovery_continue);
    CloseHandle(shutdown);
    finish_midi_audio_test();
    puts("PASS: PANIC queued, in flight, stalled WinMM, new input and removal");
}

static void test_loss_release_during_failed_cleanup(void) {
    start_midi_audio_test();
    HANDLE shutdown = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(shutdown);
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, -1);
    request_input(catalog.revision, 0);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 0);
    route_held_note(shutdown, SWITCH_HANDLE, 60);
    assert(render_audible(8));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00003c80));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    render_audible(200);
    assert(render_audible(4)); // Pedal alone is holding the first note.
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00644390));
    expect_rx(shutdown);
    tulip_win_midi_drain();

    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x000001c0));
    expect_rx(shutdown);
    tulip_win_midi_drain();
    assert(modula_noju_current_preset() == NOJU_PRESET_BASS);
    assert(render_audible(1)); // Confirm loss during the active transition.

    // Hold the existing worker inside a driver count call before the loss.
    discovery_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    discovery_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(discovery_entered && discovery_continue && win_midi_refresh_inputs());
    assert(WaitForSingleObject(discovery_entered, 5000) == WAIT_OBJECT_0);
    // The driver can fail teardown after source loss was independently confirmed.
    switch_reset_entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    switch_reset_continue = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(switch_reset_entered && switch_reset_continue);
    input_close_result = MMSYSERR_ERROR;
    notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface A");
    expect_rx(shutdown);
    wait_input_change(MODULA_MIDI_CHANGE_PENDING, -1);
    assert(!(read_counter(&running) & INPUT_ACTIVE) && !read_counter(&release_applied));
    assert(WaitForSingleObject(switch_reset_entered, 0) == WAIT_TIMEOUT);
    tulip_win_midi_drain();
    assert(read_counter(&release_applied) && read_counter(&switch_live));
    render_audible(200);
    assert(!render_audible(4)); // No worker progress was needed to silence AMY.
    assert(SetEvent(discovery_continue));
    assert(WaitForSingleObject(switch_reset_entered, 5000) == WAIT_OBJECT_0);
    assert(read_counter(&release_applied) && read_counter(&switch_live));
    render_audible(200);
    assert(!render_audible(4)); // PCM is silent while the worker is still inside reset.
    assert(SetEvent(switch_reset_continue));
    wait_input_change(MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED, -1);
    assert(read_counter(&switch_live) && !win_midi_request_input(0, -1));
    unsigned before = routed;
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, PRE_ACTIVATION_NOTE));
    assert(win_midi_wait_rx(shutdown, &shutdown_flag) == WAIT_TIMEOUT);
    assert(routed == before && !render_audible(4));

    // Let the existing shutdown path retry with a recovering mock driver.
    input_close_result = MMSYSERR_NOERROR;
    HANDLE reset_entered = switch_reset_entered;
    HANDLE reset_continue = switch_reset_continue;
    switch_reset_entered = switch_reset_continue = NULL;
    win_midi_stop();
    assert(!read_counter(&switch_live));
    CloseHandle(discovery_entered);
    CloseHandle(discovery_continue);
    discovery_entered = discovery_continue = NULL;
    CloseHandle(reset_entered);
    CloseHandle(reset_continue);
    CloseHandle(shutdown);
    finish_midi_audio_test();
    puts("PASS: confirmed input loss releases PCM before blocked reset or unconfirmed close");
}

extern bool modula_amy_instrument_idle(int instrument_number);

typedef struct {
    HANDLE timer;
    int64_t frequency, started, previous_block;
    unsigned blocks, over_period, long_gaps;
    double max_render_us, sum_render_us, max_gap_us;
    bool audible;
} midi_load;

static int64_t load_now(void) {
    LARGE_INTEGER value;
    assert(QueryPerformanceCounter(&value));
    return value.QuadPart;
}

static uint64_t cpu_100ns(HANDLE thread) {
    FILETIME created, exited, kernel, user;
    if (thread) assert(GetThreadTimes(thread, &created, &exited, &kernel, &user));
    else assert(GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user));
    return ((uint64_t)kernel.dwHighDateTime << 32 | kernel.dwLowDateTime) +
           ((uint64_t)user.dwHighDateTime << 32 | user.dwLowDateTime);
}

static SIZE_T private_bytes(void) {
    PROCESS_MEMORY_COUNTERS_EX memory = {0};
    assert(K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&memory, sizeof(memory)));
    return memory.PrivateUsage;
}

static void load_blocks(midi_load *load, unsigned blocks) {
    const double period = (double)AMY_BLOCK_SIZE / AMY_SAMPLE_RATE;
    while (blocks--) {
        uint64_t previous_ms = (uint64_t)load->blocks * AMY_BLOCK_SIZE * 1000 / AMY_SAMPLE_RATE;
        uint64_t next_ms = (uint64_t)(load->blocks + 1) * AMY_BLOCK_SIZE * 1000 / AMY_SAMPLE_RATE;
        lv_tick_inc(next_ms - previous_ms);
        lv_timer_handler();
        win_midi_service_channel();
        win_noju_service();
        tulip_win_midi_drain();

        int64_t deadline = load->started + load->blocks * period * load->frequency;
        int64_t remaining = deadline - load_now();
        if (remaining > 0) {
            LARGE_INTEGER due = { .QuadPart = -(1 + remaining * 10000000 / load->frequency) };
            assert(SetWaitableTimer(load->timer, &due, 0, NULL, NULL, FALSE));
            assert(WaitForSingleObject(load->timer, 1000) == WAIT_OBJECT_0);
        }
        int64_t start = load_now();
        const int16_t *samples = amy_simple_fill_buffer();
        double render_us = (load_now() - start) * 1000000.0 / load->frequency;
        assert(samples);
        load->sum_render_us += render_us;
        if (render_us > load->max_render_us) load->max_render_us = render_us;
        load->over_period += render_us > period * 1000000.0;
        if (load->blocks) {
            double gap = (start - load->previous_block) * 1000000.0 / load->frequency;
            if (gap > load->max_gap_us) load->max_gap_us = gap;
            load->long_gaps += gap > period * 1500000.0;
        }
        load->previous_block = start;
        ++load->blocks;
        load->audible = false;
        for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)
            load->audible |= samples[i] < -8 || samples[i] > 8;
    }
}

static void load_await_change(midi_load *load, modula_midi_change_result result, int port) {
    for (unsigned i = 0; i < 800; ++i) {
        modula_midi_change_status status;
        if (win_midi_read_input_change(&status, NULL) && status.result == result) {
            assert(status.active_port == port);
            return;
        }
        load_blocks(load, 1);
    }
    assert(!"MIDI change did not complete during paced workload");
}

static void post_load_chord(UINT_PTR handle, unsigned channel) {
    for (unsigned pitch = 48; pitch < 54; ++pitch)
        assert(PostThreadMessage(switch_thread, MM_MIM_DATA, handle, 0x00640090 | channel | (pitch << 8)));
    assert(PostThreadMessage(switch_thread, MM_MIM_DATA, handle, 0x007f40b0 | channel));
    for (unsigned pitch = 48; pitch < 51; ++pitch)
        assert(PostThreadMessage(switch_thread, MM_MIM_DATA, handle, 0x00000080 | channel | (pitch << 8)));
}

static void test_combined_midi_load(void) {
    enum { CYCLES = 16, CHORD_MESSAGES = 10 };
    start_midi_audio_test();
    HANDLE entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    HANDLE resume = CreateEvent(NULL, FALSE, FALSE, NULL);
    midi_load load = { .timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                     TIMER_ALL_ACCESS) };
    if (!load.timer) load.timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    assert(load.timer && entered && resume);
    LARGE_INTEGER frequency;
    assert(QueryPerformanceFrequency(&frequency));
    load.frequency = frequency.QuadPart;
    DWORD handles_before, handles_after;
    assert(GetProcessHandleCount(GetCurrentProcess(), &handles_before));
    modula_midi_inputs catalog;
    begin_switch_session(&catalog, 0);
    // No instrument bank attached. Delay the first settings replace until
    // all 16 cycles have run through the real control and WinMM owners.
    settings_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    settings_resume = CreateEvent(NULL, TRUE, FALSE, NULL);
    HANDLE wake = CreateEvent(NULL, FALSE, FALSE, NULL);
    assert(wake && settings_entered && settings_resume);
    assert(win_midi_load_settings(&settings_disk, wake) == 1);
    win_noju_bind_wake(wake);
    assert(win_noju_started());
    lv_obj_update_layout(lv_screen_active());
    click_midi_popup(575, 30);
    wait_midi_label("0  Identical controller names");
    SIZE_T memory_start = private_bytes(), memory_peak = memory_start;
    uint64_t cpu_start = cpu_100ns(NULL), worker_start = cpu_100ns(worker);
    load.started = load_now();
    unsigned rx_before = routed, sent = 0;
    const uint8_t clock_message[] = {0xf8};
    for (unsigned cycle = 0; cycle < CYCLES; ++cycle) {
        win_midi_request_channel(1);
        assert(win_midi_read_input_change(&(modula_midi_change_status){0}, &catalog));
        request_input(catalog.revision, 0);
        load_await_change(&load, MODULA_MIDI_CHANGE_APPLIED, 0);
        post_load_chord(SWITCH_HANDLE, 0);
        load_blocks(&load, 24);
        assert(load.audible && !modula_amy_instrument_idle(1));
        assert(WaitForSingleObject(settings_entered, 0) == WAIT_OBJECT_0);

        assert(win_midi_read_input_change(&(modula_midi_change_status){0}, &catalog));
        switch_open_entered = entered;
        switch_open_continue = resume;
        request_input(catalog.revision, 1);
        unsigned blocked_since = load.blocks;
        while (WaitForSingleObject(entered, 0) == WAIT_TIMEOUT) {
            assert(load.blocks - blocked_since < 800);
            load_blocks(&load, 1);
        }
        load_blocks(&load, 4);
        win_midi_request_channel(2);
        sent += win_midi_send(clock_message, sizeof(clock_message));
        load_blocks(&load, 4);
        assert(win_midi_channel() == 2 && modula_amy_instrument_idle(1));
        load_await_change(&load, MODULA_MIDI_CHANGE_PENDING, -1);
        assert(SetEvent(resume));
        load_await_change(&load, MODULA_MIDI_CHANGE_APPLIED, 1);
        switch_open_entered = switch_open_continue = NULL;

        // Reject the retired source and filter a live message on the old channel.
        assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE, 0x00643c91));
        assert(PostThreadMessage(switch_thread, MM_MIM_DATA, SWITCH_HANDLE + 1, 0x00643c90));
        load_blocks(&load, 4);
        assert(modula_amy_instrument_idle(1));
        post_load_chord(SWITCH_HANDLE + 1, 1);
        load_blocks(&load, 24);
        assert(load.audible && !modula_amy_instrument_idle(1));

        if (cycle == CYCLES - 1) {
            // Lose B with notes and sustain live, without a catalog request.
            notify_interface(CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL, L"Mock interface B");
            load_await_change(&load, MODULA_MIDI_CHANGE_DISCONNECTED, -1);
        } else {
            request_input(0, -1);
            load_await_change(&load, MODULA_MIDI_CHANGE_APPLIED, -1);
        }
        SIZE_T sample = private_bytes();
        if (sample > memory_peak) memory_peak = sample;
    }
    load_blocks(&load, 8);
    double wall_ms = (load_now() - load.started) * 1000.0 / load.frequency;
    uint64_t cpu_total = cpu_100ns(NULL) - cpu_start;
    uint64_t worker_total = cpu_100ns(worker) - worker_start;
    win_midi_stats stats = win_midi_get_stats();
    assert(routed - rx_before == CYCLES * (CHORD_MESSAGES * 2 + 1));
    assert(stats.input_dropped == 0 && stats.output_sent == sent && stats.driver_errors == 0);
    assert(stats.output_sent + stats.output_dropped == CYCLES);
    assert(modula_amy_instrument_idle(1));
    wait_midi_label("MIDI input disconnected. Refresh after reconnecting.");
    render_audible(200);
    assert(!render_audible(4));

    win_midi_quiesce();
    assert(SetEvent(settings_resume) && win_noju_stop(2000));
    midi_settings latest;
    assert(settings_writes == 2 && midi_settings_load(&settings_disk, &latest) == PRESET_OK &&
           latest.channel == 2 && !wcscmp(latest.id, L"Mock interface B"));
    win_noju_bind_wake(NULL);
    CloseHandle(wake);
    CloseHandle(settings_entered);
    CloseHandle(settings_resume);
    settings_entered = settings_resume = NULL;
    puts("PASS: blocked MIDI write coalesced to device B channel 2 after disconnect");
    win_midi_stop();
    assert(!read_counter(&switch_live));
    assert(GetProcessHandleCount(GetCurrentProcess(), &handles_after));
    SIZE_T memory_end = private_bytes();
    begin_switch_session(&catalog, 0);
    assert(win_midi_load_settings(&settings_disk, NULL) == 2);
    await_catalog(catalog.revision, &catalog);
    wait_input_change(MODULA_MIDI_CHANGE_APPLIED, 1);
    wait_midi_label("Active input 1: Identical controller names");
    assert(!win_midi_stage_settings());
    win_midi_stop();
    assert(!read_counter(&switch_live) && !win_midi_has_rx_wake());
    CloseHandle(entered);
    CloseHandle(resume);
    CloseHandle(load.timer);
    finish_midi_audio_test();
    printf("Combined MIDI workload: %u cycles, %.1f ms, %u blocks, RX %u/dropped %u, TX %u/dropped %u\n",
           CYCLES, wall_ms, load.blocks, routed - rx_before, stats.input_dropped, stats.output_sent, stats.output_dropped);
    printf("CPU: process %.1f ms (%.2f%% of one core), WinMM worker %.1f ms\n",
           cpu_total / 10000.0, cpu_total / (100.0 * wall_ms), worker_total / 10000.0);
    printf("Private KiB start / sampled peak / stopped: %zu / %zu / %zu. Process handles before / after: %lu / %lu\n",
           memory_start / 1024, memory_peak / 1024, memory_end / 1024,
           (unsigned long)handles_before, (unsigned long)handles_after);
    printf("Render us mean / max: %.1f / %.1f, %u over period. Max start gap %.1f us, %u gaps over 1.5 periods\n",
           load.sum_render_us / load.blocks, load.max_render_us, load.over_period, load.max_gap_us, load.long_gaps);
    puts("PASS: combined port and channel changes, repeated assignments, queue continuity, disconnect and restart");
}
#endif

#ifdef WIN_MIDI_BASELINE
static bool parse_device_index(const char *text, bool input, int *index) {
    if (!text[0] || text[strspn(text, "0123456789")] != '\0') return false;
    unsigned long value = strtoul(text, NULL, 10);
    if (value > INT_MAX || value >= win_midi_device_count(input)) return false;
    *index = (int)value;
    return true;
}
#endif

static int run_tests(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--input-disconnect") == 0) {
        test_removal_lifetime();
        test_disconnect_during_notes();
        return 0;
    }
#ifdef WIN_MIDI_RENDER_TEST
    if (argc == 2 && strcmp(argv[1], "--panic-fence") == 0) {
        test_panic_fence();
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--input-change-audio") == 0) {
        test_runtime_input_audio();
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--combined-midi-load") == 0) {
        test_combined_midi_load();
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--loss-release-during-failed-cleanup") == 0) {
        test_loss_release_during_failed_cleanup();
        return 0;
    }
#endif
    if (argc == 2 && strcmp(argv[1], "--input-change-unconfirmed") == 0) {
        test_runtime_input_close_unconfirmed();
        return 0;
    }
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
        int input, output;
        if (!parse_device_index(argv[2], true, &input) ||
            !parse_device_index(argv[3], false, &output)) {
            fputs("Invalid WinMM baseline device index\n", stderr);
            return 2;
        }
        use_real_driver = true;
        baseline_run("device idle", 0, 20, input, output);
        baseline_run("device normal TX", 1, 20, input, output);
        baseline_run("device burst TX", 320, 300, input, output);
        return 0;
    }
#endif
    if (argc != 1) {
        fprintf(stderr, "Unsupported WinMM test mode or argument count for this build: %s\n", argv[1]);
        return 2;
    }
    test_partial_startup_cleanup();
    test_cancellation_and_release();
    test_input_discovery();
    const uint8_t lengths[] = {3, 3, 3, 3, 2, 2, 3};
    for (unsigned family = 0; family < sizeof(lengths); ++family) {
        for (unsigned channel = 0; channel < 16; ++channel) {
            uint8_t bytes[] = {0x80 + (family << 4) + channel, 60, 64};
            assert(modula_midi_short_valid(bytes, lengths[family]));
            assert(!modula_midi_short_valid(bytes, lengths[family] - 1));
        }
    }
    assert(modula_midi_short_length(0xf2) == 3 && modula_midi_short_length(0xf8) == 1);
    assert(modula_midi_short_valid((uint8_t[]){0xf8}, 1));
    assert(!win_midi_device_name(true, UINT_MAX, (char[WIN_MIDI_DEVICE_NAME_BYTES]){0}));
    assert(!modula_midi_short_valid(NULL, 0));
    assert(!modula_midi_short_valid((uint8_t[]){0xf0, 1, 0xf7}, 3));
    assert(!modula_midi_short_valid((uint8_t[]){0x90, 60}, 2));
    assert(!modula_midi_short_valid((uint8_t[]){0x90, 0x80, 1}, 3));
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
    assert(PostThreadMessage(GetThreadId(worker), MM_MIM_DATA, 1, 0x00403d90));
    Sleep(25);
    SetEvent(reset_continue);
    assert(WaitForSingleObject(consumer, 5000) == WAIT_OBJECT_0);
    CloseHandle(consumer);
    CloseHandle(discovery_entered);
    CloseHandle(discovery_continue);
    discovery_entered = discovery_continue = NULL;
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
    assert(PostThreadMessage(thread_id, MM_MIM_DATA, 1, 0x00403d90));
    Sleep(25);
    ReleaseSRWLockExclusive(&rx.lock);
    expect_rx(shutdown);
    assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE);
    assert(message.bytes[1] == 61 && win_midi_get_stats().input_dropped == 0);
    const DWORD packed[] = {0x00403c90, 0x00003c80, 0x004001b0, 0x004000e0, 0x000001c0, 0x000000f8};
    const uint8_t expected_length[] = {3, 3, 3, 3, 2, 1};
    for (unsigned i = 0; i < sizeof(expected_length); ++i) {
        assert(PostThreadMessage(thread_id, MM_MIM_DATA, 1, packed[i]));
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
    test_runtime_input_change(shutdown);
    test_shutdown_during_input_open();
    test_midi_preferences(shutdown);
    CloseHandle(shutdown);
    puts("PASS: MIDI messages, RX/TX notification/reset, backlog, contention, fairness, recovery, shutdown, failures and restart");
    return 0;
}

int main(int argc, char **argv) {
    int status = run_tests(argc, argv);
    if (status == 0) printf("PASS: WinMM scenario %s\n", argc == 1 ? "default" : argv[1]);
    return status;
}
