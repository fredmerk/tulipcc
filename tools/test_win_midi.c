/* SPDX-License-Identifier: MIT */
/* Native queue/codec regression, without a device or MicroPython. */
#include <windows.h>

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

int main(void) {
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
