/* SPDX-License-Identifier: MIT */
/* Native queue/codec regression, without a device or MicroPython. */
#include "../tulip/windows/win_midi.c"
#include <assert.h>

static DWORD WINAPI producer(void *arg) {
    unsigned *accepted = arg;
    for (unsigned i = 0; i < 5000; ++i) {
        const uint8_t note[] = { 0x90, i & 127, 64 };
        *accepted += win_midi_send(note, sizeof(note));
    }
    return 0;
}

int main(void) {
    assert(short_length(0xc0) == 2 && short_length(0xf2) == 3 && short_length(0xf8) == 1);
    assert(!valid(NULL, 0));
    assert(!valid((uint8_t[]){0xf0, 1, 0xf7}, 3));
    assert(!valid((uint8_t[]){0x90, 60}, 2));
    assert(!valid((uint8_t[]){0x90, 0x80, 1}, 3));
    InterlockedExchange(&running, 1);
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
    assert(push(&rx, &message));
    win_midi_stop();
    assert(!win_midi_receive(&message));
    assert(!win_midi_send(message.bytes, message.length));
    InterlockedExchange(&running, 1);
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
    assert(PostThreadMessage(thread_id, MM_MIM_DATA, 0, 0x00403c90));
    ULONGLONG deadline = GetTickCount64() + 5000;
    while (!win_midi_receive(&message)) {
        assert(GetTickCount64() < deadline);
        Sleep(1);
    }
    assert(message.length == 3 && message.bytes[0] == 0x90 &&
           message.bytes[1] == 60 && message.bytes[2] == 64);
    win_midi_stop();
    assert(!win_midi_receive(&message));
    puts("PASS: validation, copy, wraparound, concurrent saturation, messages and joined shutdown");
}
