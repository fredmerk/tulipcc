/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_midi_ingress.h"
#include "freertos/semphr.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)
#define COUNT(items) (sizeof(items) / sizeof((items)[0]))
#define TEST_DEADLINE 3000

static HANDLE wait_entered;
static HANDLE before_wait;
static HANDLE allow_wait;
static SemaphoreHandle_t test_doorbell;
static unsigned coalesced_gives;
static unsigned checks;
static bool stop_on_doorbell_create;

static HANDLE new_event(void) {
    HANDLE event = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(event != NULL);
    return event;
}

static void await_event(HANDLE event, const char *description) {
    if (WaitForSingleObject(event, TEST_DEADLINE) != WAIT_OBJECT_0) {
        fprintf(stderr, "Timed out waiting for %s\n", description);
        exit(1);
    }
}

SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage) {
    InitializeSRWLock(&storage->lock);
    InitializeConditionVariable(&storage->available);
    storage->pending = FALSE;
    test_doorbell = storage;
    if (stop_on_doorbell_create) modula_midi_ingress_request_stop();
    return storage;
}

int xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t wait) {
    /* A notification-specific wait can only finish on a give. The coordinator
     * has its own failure deadline and never wakes a timed-out test owner. */
    CHECK(wait == 0 || wait == INFINITE);
    if (wait && before_wait) {
        CHECK(SetEvent(before_wait));
        await_event(allow_wait, "permission to enter the semaphore wait");
    }

    AcquireSRWLockExclusive(&semaphore->lock);
    while (wait && !semaphore->pending) {
        /* Give must acquire the same lock that the condition wait releases.
         * Once registration is visible it cannot miss the wait transition. */
        if (wait_entered) CHECK(SetEvent(wait_entered));
        CHECK(SleepConditionVariableSRW(&semaphore->available, &semaphore->lock,
                                        INFINITE, 0));
    }
    BOOL taken = semaphore->pending;
    semaphore->pending = FALSE;
    ReleaseSRWLockExclusive(&semaphore->lock);
    return taken;
}

int xSemaphoreGive(SemaphoreHandle_t semaphore) {
    AcquireSRWLockExclusive(&semaphore->lock);
    BOOL gave = !semaphore->pending;
    if (gave) {
        semaphore->pending = TRUE;
        WakeConditionVariable(&semaphore->available);
    } else {
        ++coalesced_gives;
    }
    ReleaseSRWLockExclusive(&semaphore->lock);
    return gave;
}

typedef struct {
    modula_midi_source source;
    uint8_t bytes[3];
    size_t length;
    unsigned flags;
} observed;

static observed events[256];
static size_t event_count;
static size_t checked;
static uint32_t tokens[MODULA_MIDI_SOURCE_COUNT];
static bool stop_in_callback;
static DWORD expected_owner;
static HANDLE dispatch_entered;
static HANDLE allow_dispatch_return;

static void received(void *context, modula_midi_source source, const uint8_t *bytes,
                     size_t length) {
    CHECK(context == events && GetCurrentThreadId() == expected_owner);
    CHECK(event_count < COUNT(events) && length >= 1 && length <= 3);
    CHECK(bytes[0] >= 0x80 && bytes[0] != 0xf0 && bytes[0] != 0xf7);
    observed *event = &events[event_count++];
    *event = (observed){.source = source, .length = length};
    memcpy(event->bytes, bytes, length);
    if (dispatch_entered && event_count == 1) {
        CHECK(SetEvent(dispatch_entered));
        await_event(allow_dispatch_return, "permission to finish the in-flight callback");
    }
    if (stop_in_callback) {
        CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_WRONG_OWNER);
        modula_midi_ingress_request_stop();
    }
}

static void notice(void *context, modula_midi_source source, unsigned flags) {
    CHECK(context == events && GetCurrentThreadId() == expected_owner);
    CHECK(event_count < COUNT(events) && flags);
    events[event_count++] = (observed){.source = source, .flags = flags};
}

static void begin(void) {
    expected_owner = GetCurrentThreadId();
    checked = 0;
    event_count = 0;
    CHECK(modula_midi_ingress_start(received, notice, events));
    CHECK(!modula_midi_ingress_start(received, notice, events));
    for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i) {
        tokens[i] = modula_midi_ingress_open(i);
        CHECK(tokens[i] != 0);
        CHECK(modula_midi_ingress_open(i) == 0);
    }
}

static void send_bytes(modula_midi_source source, const uint8_t *bytes, size_t length) {
    CHECK(modula_midi_ingress_submit(source, tokens[source], bytes, length) ==
          MODULA_MIDI_RX_ACCEPTED);
}

#define SEND(source, ...) send_bytes(source, (const uint8_t[]){__VA_ARGS__}, \
                                     sizeof((const uint8_t[]){__VA_ARGS__}))

static void drain(void) {
    for (unsigned i = 0; i < 12; ++i) {
        modula_midi_owner_result result = modula_midi_ingress_process(0);
        if (result == MODULA_MIDI_IDLE) return;
        CHECK(result == MODULA_MIDI_MORE);
    }
    CHECK(false);
}

static void expect_message(modula_midi_source source, const uint8_t *bytes, size_t length) {
    CHECK(checked < event_count);
    const observed *event = &events[checked++];
    CHECK(event->source == source && event->length == length && !event->flags);
    CHECK(memcmp(event->bytes, bytes, length) == 0);
    ++checks;
}

#define MESSAGE(source, ...) expect_message(source, (const uint8_t[]){__VA_ARGS__}, \
                                           sizeof((const uint8_t[]){__VA_ARGS__}))

static void expect_notice(modula_midi_source source, unsigned flags) {
    CHECK(checked < event_count);
    const observed *event = &events[checked++];
    CHECK(event->source == source && !event->length && event->flags == flags);
    ++checks;
}

static void end(void) {
    CHECK(checked == event_count);
    modula_midi_ingress_request_stop();
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_STOPPED);
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_WRONG_OWNER);
}

static void test_interleaving(void) {
    begin();
    SEND(MODULA_MIDI_UART, 0x90, 60);
    SEND(MODULA_MIDI_USB, 0xc3);
    SEND(MODULA_MIDI_LOCAL, 0xb1, 7);
    drain();
    CHECK(!event_count);

    SEND(MODULA_MIDI_UART, 0xf8, 100, 61, 0xfa, 101);
    SEND(MODULA_MIDI_USB, 9, 10);
    SEND(MODULA_MIDI_LOCAL, 127);
    drain();
    MESSAGE(MODULA_MIDI_UART, 0xf8);
    MESSAGE(MODULA_MIDI_USB, 0xc3, 9);
    MESSAGE(MODULA_MIDI_LOCAL, 0xb1, 7, 127);
    MESSAGE(MODULA_MIDI_UART, 0x90, 60, 100);
    MESSAGE(MODULA_MIDI_USB, 0xc3, 10);
    MESSAGE(MODULA_MIDI_UART, 0xfa);
    MESSAGE(MODULA_MIDI_UART, 0x90, 61, 101);

    SEND(MODULA_MIDI_UART, 0xf2, 1, 0xfd, 0xfe, 2, 62, 90, 0x91, 63, 0x80, 64, 0);
    SEND(MODULA_MIDI_LOCAL, 0xf6, 3, 4);
    drain();
    MESSAGE(MODULA_MIDI_LOCAL, 0xf6);
    MESSAGE(MODULA_MIDI_UART, 0xfe);
    MESSAGE(MODULA_MIDI_UART, 0xf2, 1, 2);
    MESSAGE(MODULA_MIDI_UART, 0x80, 64, 0);
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_UART, tokens[MODULA_MIDI_UART],
                                     (uint8_t[]){0}, SIZE_MAX) == MODULA_MIDI_RX_INVALID);
    SEND(MODULA_MIDI_UART, 0x90, 60, 0xf4, 90, 0xf9, 0xfd, 0x90, 62, 90);
    drain();
    MESSAGE(MODULA_MIDI_UART, 0x90, 62, 90);
    SEND(MODULA_MIDI_USB, 0xf1, 1, 2, 0xf3, 3, 4, 0xc0, 5, 0xf4, 6, 0xf7, 7, 0xf9);
    drain();
    MESSAGE(MODULA_MIDI_USB, 0xf1, 1);
    MESSAGE(MODULA_MIDI_USB, 0xf3, 3);
    MESSAGE(MODULA_MIDI_USB, 0xc0, 5);
    end();
}

static void test_sysex(void) {
    begin();
    /* AMY wire-command prefix and a synthetic transfer/dump payload. */
    SEND(MODULA_MIDI_USB, 0xc0, 1, 0xf0, 0x00, 0x03);
    drain();
    MESSAGE(MODULA_MIDI_USB, 0xc0, 1);
    SEND(MODULA_MIDI_USB, 0x45, 'z', 'D', 0xf8, 0xf7, 2);
    SEND(MODULA_MIDI_UART, 0x90, 64, 100);
    drain();
    MESSAGE(MODULA_MIDI_UART, 0x90, 64, 100);
    MESSAGE(MODULA_MIDI_USB, 0xf8);
    expect_notice(MODULA_MIDI_USB, MODULA_MIDI_SYSEX_BLOCKED);

    SEND(MODULA_MIDI_LOCAL, 0xf0, 1, 0xf0, 2, 0x94, 65, 90, 0xf7);
    drain();
    expect_notice(MODULA_MIDI_LOCAL, MODULA_MIDI_SYSEX_CANCELLED);
    expect_notice(MODULA_MIDI_LOCAL, MODULA_MIDI_SYSEX_CANCELLED);
    MESSAGE(MODULA_MIDI_LOCAL, 0x94, 65, 90);

    uint8_t payload[MODULA_MIDI_RX_FRAGMENT] = {0};
    for (unsigned overflow = 0; overflow <= 1; ++overflow) {
        SEND(MODULA_MIDI_UART, 0xf0);
        for (unsigned i = 0; i < MODULA_MIDI_SYSEX_LIMIT; i += sizeof(payload)) {
            send_bytes(MODULA_MIDI_UART, payload, sizeof(payload));
            drain();
        }
        if (overflow) SEND(MODULA_MIDI_UART, 1, 2, 3);
        SEND(MODULA_MIDI_UART, 0xfc, 0xf7, 60, 100, 0x90, 61, 99);
        drain();
        if (overflow) expect_notice(MODULA_MIDI_UART, MODULA_MIDI_SYSEX_OVERFLOW);
        MESSAGE(MODULA_MIDI_UART, 0xfc);
        if (!overflow) expect_notice(MODULA_MIDI_UART, MODULA_MIDI_SYSEX_BLOCKED);
        MESSAGE(MODULA_MIDI_UART, 0x90, 61, 99);
    }
    end();
}

static void test_loss_and_reconnect(void) {
    begin();
    SEND(MODULA_MIDI_USB, 0x90, 60);
    SEND(MODULA_MIDI_UART, 0x91, 61);
    drain();
    uint32_t old_usb = tokens[MODULA_MIDI_USB];
    CHECK(modula_midi_ingress_disconnect(MODULA_MIDI_USB, old_usb));
    CHECK(modula_midi_ingress_open(MODULA_MIDI_USB) == 0);
    SEND(MODULA_MIDI_UART, 100);
    drain();
    MESSAGE(MODULA_MIDI_UART, 0x91, 61, 100);
    expect_notice(MODULA_MIDI_USB, MODULA_MIDI_DISCONNECTED);
    tokens[MODULA_MIDI_USB] = modula_midi_ingress_open(MODULA_MIDI_USB);
    CHECK(tokens[MODULA_MIDI_USB] && tokens[MODULA_MIDI_USB] != old_usb);
    const uint8_t stale[] = {127};
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_USB, old_usb, stale, 1) == MODULA_MIDI_RX_CLOSED);
    CHECK(!modula_midi_ingress_lost(MODULA_MIDI_USB, old_usb));
    CHECK(!modula_midi_ingress_disconnect(MODULA_MIDI_USB, old_usb));
    SEND(MODULA_MIDI_USB, 127, 0x95, 62, 100);
    drain();
    MESSAGE(MODULA_MIDI_USB, 0x95, 62, 100);

    uint8_t backlog[MODULA_MIDI_RX_FRAGMENT];
    memset(backlog, 0xf8, sizeof(backlog));
    for (unsigned i = 0; i < MODULA_MIDI_RX_CAPACITY / sizeof(backlog); ++i)
        send_bytes(MODULA_MIDI_UART, backlog, sizeof(backlog));
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_UART, tokens[MODULA_MIDI_UART], backlog, 1) ==
          MODULA_MIDI_RX_OVERFLOW);
    SEND(MODULA_MIDI_UART, 63, 100, 0x90, 64, 101);
    SEND(MODULA_MIDI_LOCAL, 0xc1, 50);
    drain();
    expect_notice(MODULA_MIDI_UART, MODULA_MIDI_RX_LOST | MODULA_MIDI_RX_FULL);
    MESSAGE(MODULA_MIDI_LOCAL, 0xc1, 50);
    MESSAGE(MODULA_MIDI_UART, 0x90, 64, 101);

    SEND(MODULA_MIDI_LOCAL, 0xf0, 0x00, 0x03);
    drain();
    CHECK(modula_midi_ingress_lost(MODULA_MIDI_LOCAL, tokens[MODULA_MIDI_LOCAL]));
    SEND(MODULA_MIDI_LOCAL, 0x45, 'z', 'D', 0xf7, 0xd2, 99);
    drain();
    expect_notice(MODULA_MIDI_LOCAL, MODULA_MIDI_RX_LOST | MODULA_MIDI_SYSEX_CANCELLED);
    MESSAGE(MODULA_MIDI_LOCAL, 0xd2, 99);
    end();
}

static void test_stop_restart(void) {
    begin();
    CHECK(modula_midi_ingress_open(MODULA_MIDI_SOURCE_COUNT) == 0);
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_UART, tokens[MODULA_MIDI_UART], NULL, 1) ==
          MODULA_MIDI_RX_INVALID);
    const uint8_t packet[] = {0x90, 60, 100};
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_UART, tokens[MODULA_MIDI_UART], packet,
                                    MODULA_MIDI_RX_FRAGMENT + 1) == MODULA_MIDI_RX_INVALID);
    SEND(MODULA_MIDI_LOCAL, 0x90, 55);
    drain();
    uint32_t old_tokens[MODULA_MIDI_SOURCE_COUNT];
    memcpy(old_tokens, tokens, sizeof(old_tokens));
    SEND(MODULA_MIDI_UART, 0x90, 60, 100, 61, 101);
    stop_in_callback = true;
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_STOPPED);
    stop_in_callback = false;
    MESSAGE(MODULA_MIDI_UART, 0x90, 60, 100);
    CHECK(checked == event_count);
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_LOCAL, old_tokens[MODULA_MIDI_LOCAL],
                                     packet, sizeof(packet)) ==
          MODULA_MIDI_RX_CLOSED);

    begin();
    for (unsigned source = 0; source < MODULA_MIDI_SOURCE_COUNT; ++source) {
        CHECK(tokens[source] != old_tokens[source]);
        CHECK(modula_midi_ingress_submit(source, old_tokens[source], packet, sizeof(packet)) ==
              MODULA_MIDI_RX_CLOSED);
        CHECK(!modula_midi_ingress_lost(source, old_tokens[source]));
        CHECK(!modula_midi_ingress_disconnect(source, old_tokens[source]));
    }
    SEND(MODULA_MIDI_LOCAL, 100, 0x92, 65, 99);
    drain();
    MESSAGE(MODULA_MIDI_LOCAL, 0x92, 65, 99);
    end();
}

static void test_stop_during_start(void) {
    stop_on_doorbell_create = true;
    CHECK(modula_midi_ingress_start(received, notice, events));
    CHECK(modula_midi_ingress_open(MODULA_MIDI_UART) == 0);
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_STOPPED);
    stop_on_doorbell_create = false;
}

static void test_full_queue_drain(void) {
    begin();
    uint8_t fragment[MODULA_MIDI_RX_FRAGMENT];
    memset(fragment, 0xf8, sizeof(fragment));
    for (unsigned i = 0; i < MODULA_MIDI_RX_CAPACITY / sizeof(fragment); ++i)
        send_bytes(MODULA_MIDI_UART, fragment, sizeof(fragment));
    SEND(MODULA_MIDI_USB, 0x90, 50, 75);
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_MORE);
    CHECK(event_count > 1 && event_count < MODULA_MIDI_RX_CAPACITY);
    drain();
    MESSAGE(MODULA_MIDI_UART, 0xf8);
    MESSAGE(MODULA_MIDI_UART, 0xf8);
    MESSAGE(MODULA_MIDI_UART, 0xf8);
    MESSAGE(MODULA_MIDI_USB, 0x90, 50, 75);
    for (unsigned i = 3; i < MODULA_MIDI_RX_CAPACITY; ++i) MESSAGE(MODULA_MIDI_UART, 0xf8);
    end();
}

typedef struct {
    bool prime;
    modula_midi_owner_result result;
} wait_case;

static DWORD WINAPI waiting_owner(void *argument) {
    wait_case *test = argument;
    begin();
    if (test->prime) {
        SEND(MODULA_MIDI_LOCAL, 0xc0, 3);
        drain();
        xSemaphoreTake(test_doorbell, 0);
    }
    test->result = modula_midi_ingress_process(INFINITE);
    if (test->result != MODULA_MIDI_STOPPED) {
        drain();
        modula_midi_ingress_request_stop();
        CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_STOPPED);
    }
    return 0;
}

static HANDLE start_thread(LPTHREAD_START_ROUTINE entry, void *argument) {
    HANDLE thread = CreateThread(NULL, 0, entry, argument, 0, NULL);
    CHECK(thread != NULL);
    return thread;
}

static void join_thread(HANDLE thread, const char *description) {
    await_event(thread, description);
    CHECK(CloseHandle(thread));
}

static void test_blocked_owner_wake(bool stop) {
    xSemaphoreTake(test_doorbell, 0);
    wait_entered = new_event();
    wait_case test = {0};
    HANDLE thread = start_thread(waiting_owner, &test);
    await_event(wait_entered, "owner to block on an empty ingress semaphore");
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_WRONG_OWNER);
    if (stop) {
        modula_midi_ingress_request_stop();
        join_thread(thread, "stop notification to wake the blocked owner");
        CHECK(test.result == MODULA_MIDI_STOPPED);
    } else {
        SEND(MODULA_MIDI_UART, 0x90, 44, 88);
        join_thread(thread, "input notification to wake the blocked owner");
        CHECK(test.result == MODULA_MIDI_IDLE);
        MESSAGE(MODULA_MIDI_UART, 0x90, 44, 88);
    }
    CHECK(CloseHandle(wait_entered));
    wait_entered = NULL;
    CHECK(checked == event_count);
}

static void test_drain_to_wait(bool burst) {
    before_wait = new_event();
    allow_wait = new_event();
    wait_case test = {.prime = true};
    HANDLE thread = start_thread(waiting_owner, &test);
    await_event(before_wait, "owner to drain and reach the next semaphore take");

    if (burst) {
        unsigned before = coalesced_gives;
        uint8_t fragment[MODULA_MIDI_RX_FRAGMENT];
        memset(fragment, 0xf8, sizeof(fragment));
        for (unsigned i = 0; i < 3; ++i) send_bytes(MODULA_MIDI_UART, fragment, sizeof(fragment));
        CHECK(coalesced_gives - before == 2);
    } else {
        SEND(MODULA_MIDI_USB, 0x91, 45, 89);
    }
    CHECK(SetEvent(allow_wait));
    join_thread(thread, "owner to take the pending signal and drain input");
    CHECK(CloseHandle(before_wait));
    CHECK(CloseHandle(allow_wait));
    before_wait = NULL;
    allow_wait = NULL;

    MESSAGE(MODULA_MIDI_LOCAL, 0xc0, 3);
    if (burst) {
        CHECK(test.result == MODULA_MIDI_MORE);
        for (unsigned i = 0; i < 3 * MODULA_MIDI_RX_FRAGMENT; ++i) MESSAGE(MODULA_MIDI_UART, 0xf8);
    } else {
        CHECK(test.result == MODULA_MIDI_IDLE);
        MESSAGE(MODULA_MIDI_USB, 0x91, 45, 89);
    }
    CHECK(checked == event_count);
}

typedef struct {
    modula_midi_source source;
    HANDLE start;
    HANDLE partial_sent;
    HANDLE resume;
} producer_case;

static DWORD WINAPI publish_fragments(void *argument) {
    producer_case *producer = argument;
    modula_midi_source source = producer->source;
    await_event(producer->start, "concurrent producer start");
    SEND(source, 0x90 + source, 50 + source);
    CHECK(SetEvent(producer->partial_sent));
    await_event(producer->resume, "owner to retain all three partial messages");
    SEND(source, 80 + source, 60 + source, 90 + source);
    return 0;
}

static void test_concurrent_producers(void) {
    begin();
    HANDLE start = new_event();
    HANDLE resume = new_event();
    producer_case producers[MODULA_MIDI_SOURCE_COUNT];
    HANDLE threads[MODULA_MIDI_SOURCE_COUNT];
    for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i) {
        producers[i] = (producer_case){.source = i, .start = start,
                                       .partial_sent = new_event(), .resume = resume};
        threads[i] = start_thread(publish_fragments, &producers[i]);
    }
    CHECK(SetEvent(start));
    for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i)
        await_event(producers[i].partial_sent, "producer's first fragment");
    drain();
    CHECK(event_count == 0);
    CHECK(SetEvent(resume));
    while (event_count < 2 * MODULA_MIDI_SOURCE_COUNT)
        CHECK(modula_midi_ingress_process(INFINITE) == MODULA_MIDI_IDLE);
    for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i) {
        join_thread(threads[i], "producer to finish");
        CHECK(CloseHandle(producers[i].partial_sent));
    }
    CHECK(CloseHandle(start));
    CHECK(CloseHandle(resume));
    drain();

    unsigned messages[MODULA_MIDI_SOURCE_COUNT] = {0};
    while (checked < event_count) {
        modula_midi_source source = events[checked].source;
        CHECK((unsigned)source < MODULA_MIDI_SOURCE_COUNT && messages[source] < 2);
        if (messages[source]++ == 0) {
            MESSAGE(source, 0x90 + source, 50 + source, 80 + source);
        } else {
            MESSAGE(source, 0x90 + source, 60 + source, 90 + source);
        }
    }
    for (unsigned i = 0; i < MODULA_MIDI_SOURCE_COUNT; ++i) CHECK(messages[i] == 2);
    end();
}

static DWORD WINAPI dispatching_owner(void *unused) {
    (void)unused;
    begin();
    SEND(MODULA_MIDI_UART, 0x90, 40);
    SEND(MODULA_MIDI_USB, 0x91, 41);
    SEND(MODULA_MIDI_LOCAL, 0x92, 42);
    drain();
    SEND(MODULA_MIDI_USB, 0xf8);
    drain();
    modula_midi_ingress_request_stop();
    CHECK(modula_midi_ingress_process(0) == MODULA_MIDI_STOPPED);
    return 0;
}

static void test_inflight_overflow_disconnect(void) {
    dispatch_entered = new_event();
    allow_dispatch_return = new_event();
    HANDLE thread = start_thread(dispatching_owner, NULL);
    await_event(dispatch_entered, "owner to enter USB callback with partial messages pending");

    uint8_t fragment[MODULA_MIDI_RX_FRAGMENT] = {0};
    for (unsigned i = 0; i < MODULA_MIDI_RX_CAPACITY / sizeof(fragment); ++i)
        send_bytes(MODULA_MIDI_UART, fragment, sizeof(fragment));
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_UART, tokens[MODULA_MIDI_UART], fragment, 1) ==
          MODULA_MIDI_RX_OVERFLOW);
    SEND(MODULA_MIDI_UART, 100, 0x90, 49, 101);
    SEND(MODULA_MIDI_USB, 100);
    CHECK(modula_midi_ingress_disconnect(MODULA_MIDI_USB, tokens[MODULA_MIDI_USB]));
    CHECK(modula_midi_ingress_submit(MODULA_MIDI_USB, tokens[MODULA_MIDI_USB], fragment, 1) ==
          MODULA_MIDI_RX_CLOSED);
    SEND(MODULA_MIDI_LOCAL, 102);

    CHECK(SetEvent(allow_dispatch_return));
    join_thread(thread, "owner to finish the in-flight callback and recover");
    CHECK(CloseHandle(dispatch_entered));
    CHECK(CloseHandle(allow_dispatch_return));
    dispatch_entered = NULL;
    allow_dispatch_return = NULL;
    MESSAGE(MODULA_MIDI_USB, 0xf8);
    MESSAGE(MODULA_MIDI_LOCAL, 0x92, 42, 102);
    expect_notice(MODULA_MIDI_UART, MODULA_MIDI_RX_LOST | MODULA_MIDI_RX_FULL);
    expect_notice(MODULA_MIDI_USB, MODULA_MIDI_DISCONNECTED);
    MESSAGE(MODULA_MIDI_UART, 0x90, 49, 101);
    CHECK(checked == event_count);
}

int main(int argc, char **argv) {
    test_stop_during_start();
    if (argc == 2) {
        CHECK(!strcmp(argv[1], "input-wake") || !strcmp(argv[1], "stop-wake"));
        test_blocked_owner_wake(!strcmp(argv[1], "stop-wake"));
        printf("M2-001F %s passed\n", argv[1]);
        return 0;
    }
    CHECK(argc == 1);
    test_interleaving();
    test_sysex();
    test_loss_and_reconnect();
    test_stop_restart();
    test_full_queue_drain();
    test_blocked_owner_wake(false);
    test_blocked_owner_wake(true);
    test_drain_to_wait(false);
    test_drain_to_wait(true);
    test_concurrent_producers();
    test_inflight_overflow_disconnect();
    printf("M2-001F ingress: 12 scenarios passed, %u observed messages/notices checked\n", checks);
    return 0;
}
