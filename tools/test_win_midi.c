/* SPDX-License-Identifier: MIT */
/* Native queue/codec regression, without a device or MicroPython. */
#include <windows.h>
#include <mmsystem.h>
#include <stdbool.h>

#ifdef WIN_MIDI_BASELINE
static bool use_real_driver;
/* A successful no-op driver boundary, so the real worker uses its 2 ms TX
 * polling path even on a machine without a MIDI device. */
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
#endif

static volatile LONG fail_worker_wait;

static DWORD test_worker_wait(DWORD count, const HANDLE *handles, DWORD timeout, DWORD mask, DWORD flags) {
    if (InterlockedExchange(&fail_worker_wait, 0)) {
        SetLastError(ERROR_INVALID_HANDLE);
        return WAIT_FAILED;
    }
    return MsgWaitForMultipleObjectsEx(count, handles, timeout, mask, flags);
}

#define MsgWaitForMultipleObjectsEx test_worker_wait
#include "../tulip/windows/win_midi.c"
#undef MsgWaitForMultipleObjectsEx
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#ifdef WIN_MIDI_BASELINE
static unsigned control_wakes;
static DWORD WINAPI baseline_control(void *event) {
    win_midi_message message;
    while (WaitForSingleObject(event, 2) == WAIT_TIMEOUT) {
        ++control_wakes;
        /* Same drain budget as tulip_win_midi_poll, without AMY routing. */
        for (unsigned i = 0; i < 64; ++i)
            if (win_midi_receive(&message) == WIN_MIDI_EMPTY) break;
    }
    return 0;
}

static int compare_ticks(const void *a, const void *b) {
    int64_t left = *(const int64_t *)a, right = *(const int64_t *)b;
    return (left > right) - (left < right);
}

static void print_latency(const char *name, int64_t *samples, unsigned count, double ticks_per_ms) {
    if (!count) {
        printf("%s samples=0 latency=N/A\n", name);
        return;
    }
    qsort(samples, count, sizeof(*samples), compare_ticks);
    double median = (samples[(count - 1) / 2] / 2.0 + samples[count / 2] / 2.0) / ticks_per_ms;
    printf("%s samples=%u median=%.3f p95=%.3f max=%.3f ms\n", name, count, median,
           samples[(count * 95 + 99) / 100 - 1] / ticks_per_ms, samples[count - 1] / ticks_per_ms);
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
    worker_wakes = control_wakes = 0;
    LARGE_INTEGER frequency;
    assert(QueryPerformanceFrequency(&frequency));
    int64_t start = baseline_now();
    uint64_t cpu = process_cpu();
    assert(win_midi_start(input, output));
    if (!use_real_driver) InterlockedOr(&running, INPUT_ACTIVE);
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
            win_midi_send(bytes, sizeof(bytes));
        }
        Sleep(interval);
    }
    /* Allow the existing bounded polls to drain the last batch. */
    Sleep(150);
    if (use_real_driver && batch) {
        const uint8_t off[] = {0x80, 60, 0};
        ++offered;
        win_midi_send(off, sizeof(off));
        Sleep(150);
    }
    SetEvent(event);
    assert(WaitForSingleObject(control, 5000) == WAIT_OBJECT_0);
    CloseHandle(control);
    CloseHandle(event);
    win_midi_stop();
    double seconds = (double)(baseline_now() - start) / frequency.QuadPart;
    double cpu_ms = (process_cpu() - cpu) / 10000.0;
    win_midi_stats stats = win_midi_get_stats();
    assert(!rx_baseline.excess && !tx_baseline.excess);
    assert(tx_baseline.accepted + stats.output_dropped == offered);
    printf("%s seconds=%.3f synthetic_RX_offered=%u TX_offered=%u worker_wakes=%u (%.2f/s) control_wakes=%u (%.2f/s) cpu=%.2f%% one-core\n",
           name, seconds, use_real_driver ? 0 : offered, offered, worker_wakes, worker_wakes / seconds, control_wakes, control_wakes / seconds,
           cpu_ms / (seconds * 10));
    printf("RX accepted=%u high_water=%u dropped=%u recovery_discarded=%u outstanding=%u\n",
           rx_baseline.accepted, rx_baseline.high_water, stats.input_dropped, rx_baseline.discarded,
           rx_baseline.accepted - rx_baseline.count - rx_baseline.discarded);
    printf("TX accepted=%u high_water=%u dropped=%u submitted=%u outstanding=%u errors=%u\n",
           tx_baseline.accepted, tx_baseline.high_water, stats.output_dropped, stats.output_sent,
           tx_baseline.accepted - tx_baseline.count, stats.driver_errors);
    print_latency("RX", rx_baseline.ticks, rx_baseline.count, frequency.QuadPart / 1000.0);
    print_latency(use_real_driver ? "TX WinMM submission" : "TX mock submission",
                  tx_baseline.ticks, tx_baseline.count, frequency.QuadPart / 1000.0);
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

int main(int argc, char **argv) {
#ifdef WIN_MIDI_BASELINE
    if (argc == 2 && strcmp(argv[1], "--baseline") == 0) {
        baseline_run("idle", 0, 20, -1, 0);
        baseline_run("normal", 1, 20, -1, 0);
        baseline_run("burst", 320, 300, -1, 0);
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
    InterlockedExchange(&running, SESSION_READY | INPUT_ACTIVE | OUTPUT_ACTIVE);
    output_id = 0;
    win_midi_message message;
    for (unsigned i = 0; i < QUEUE_SIZE * 4; ++i) {
        uint8_t source[] = {0x90, i & 127, 1};
        assert(win_midi_send(source, sizeof(source)));
        source[1] ^= 127;
        assert(pop(&tx, &message) && message.bytes[1] == (i & 127));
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

    // A lost Note Off makes the queued history unsafe. The native consumer must
    // see the loss before any stale Note On and be able to accept new input.
    const win_midi_message note_on = { .bytes = {0x90, 60, 64}, .length = 3 };
    const win_midi_message note_off = { .bytes = {0x80, 60, 0}, .length = 3 };
    for (unsigned i = 0; i < QUEUE_SIZE; ++i) assert(push(&rx, &note_on));
    assert(!push(&rx, &note_off));
    assert(win_midi_get_stats().input_dropped == 1);
    assert(win_midi_receive(&message) == WIN_MIDI_INPUT_LOST);
    assert(win_midi_receive(&message) == WIN_MIDI_EMPTY);
    assert(push(&rx, &note_on));
    assert(win_midi_receive(&message) == WIN_MIDI_MESSAGE && message.bytes[0] == 0x90);

    assert(push(&rx, &message));
    win_midi_stop();
    assert(!win_midi_receive(&message));
    assert(!win_midi_send(message.bytes, message.length));
    InterlockedExchange(&running, SESSION_READY | INPUT_ACTIVE);
    InterlockedExchange(&input_dropped, 0);
    assert(!win_midi_receive(&message)); /* new session has no stale input */
    win_midi_stop();

    /* Use the actual worker message loop without opening a physical driver. */
    input_id = output_id = -1;
    stop = CreateEvent(NULL, TRUE, FALSE, NULL);
    ready = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(stop && ready);
    DWORD thread_id;
    worker = CreateThread(NULL, 0, run_midi_worker, NULL, 0, &thread_id);
    assert(worker && WaitForSingleObject(ready, 5000) == WAIT_OBJECT_0);
    InterlockedOr(&running, INPUT_ACTIVE);
    AcquireSRWLockExclusive(&rx.lock);
    assert(PostThreadMessage(thread_id, MM_MIM_DATA, 0, 0x00403d90));
    Sleep(25);
    ReleaseSRWLockExclusive(&rx.lock);
    ULONGLONG contention_deadline = GetTickCount64() + 5000;
    while (!win_midi_receive(&message)) {
        assert(GetTickCount64() < contention_deadline);
        Sleep(1);
    }
    assert(message.bytes[1] == 61 && win_midi_get_stats().input_dropped == 0);
    const DWORD packed[] = {0x00403c90, 0x00003c80, 0x004001b0, 0x004000e0, 0x000001c0, 0x000000f8};
    const uint8_t expected_length[] = {3, 3, 3, 3, 2, 1};
    for (unsigned i = 0; i < sizeof(expected_length); ++i) {
        assert(PostThreadMessage(thread_id, MM_MIM_DATA, 0, packed[i]));
        ULONGLONG deadline = GetTickCount64() + 5000;
        while (!win_midi_receive(&message)) {
            assert(GetTickCount64() < deadline);
            Sleep(1);
        }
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
    win_midi_stop();
    assert(WaitForSingleObject(flood, 5000) == WAIT_OBJECT_0);
    CloseHandle(flood);
    assert(!win_midi_receive(&message));
    stop = CreateEvent(NULL, TRUE, FALSE, NULL);
    ready = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(stop && ready);
    worker = CreateThread(NULL, 0, run_midi_worker, NULL, 0, NULL);
    assert(worker && WaitForSingleObject(ready, 5000) == WAIT_OBJECT_0);
    InterlockedOr(&running, INPUT_ACTIVE);
    assert(push(&rx, &note_on));
    unsigned previous_errors = win_midi_get_stats().driver_errors;
    InterlockedExchange(&fail_worker_wait, 1);
    assert(WaitForSingleObject(worker, 5000) == WAIT_OBJECT_0);
    assert(read_counter(&running) == 0);
    assert(win_midi_get_stats().driver_errors == previous_errors + 1);
    assert(win_midi_receive(&message) == WIN_MIDI_INPUT_LOST);
    assert(win_midi_receive(&message) == WIN_MIDI_EMPTY);
    win_midi_stop();
    assert(!worker && !stop && !ready);
    puts("PASS: MIDI messages, overflow recovery, shutdown and worker wait failure");
}
