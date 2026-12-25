/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/semphr.h"
#include "native_midi_tx.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)
#define COUNT(array) (sizeof(array) / sizeof((array)[0]))
#define UART MODULA_MIDI_TX_UART
#define USB MODULA_MIDI_TX_USB
#define TRANSFER_TICKS 5

static SemaphoreHandle_t doorbell;
static portMUX_TYPE *queue_lock;
static HANDLE wait_entered;
static HANDLE before_take;
static HANDLE allow_take;
static unsigned blocking_takes;
static unsigned successful_gives;
static unsigned coalesced_gives;
static TickType_t ticks;
static TickType_t expected_wait;

BOOL portTRY_ENTER_CRITICAL(portMUX_TYPE *lock, int timeout) {
    CHECK(timeout == 0);
    queue_lock = lock;
    return TryAcquireSRWLockExclusive(lock);
}

TickType_t xTaskGetTickCount(void) {
    return ticks;
}

SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *storage) {
    InitializeSRWLock(&storage->lock);
    InitializeConditionVariable(&storage->available);
    doorbell = storage;
    return storage;
}

int xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t wait) {
    if (wait && before_take) {
        ++blocking_takes;
        CHECK(SetEvent(before_take));
        CHECK(WaitForSingleObject(allow_take, 3000) == WAIT_OBJECT_0);
    }
    AcquireSRWLockExclusive(&semaphore->lock);
    while (wait && !semaphore->pending) {
        if (expected_wait) {
            CHECK(wait == expected_wait);
            ticks += wait;
            expected_wait = 0;
            break;
        }
        CHECK(wait_entered != NULL);
        CHECK(SetEvent(wait_entered));
        /* No timeout fallback in a notification assertion. The notification
         * publisher acquires this same lock after the wait has registered. */
        CHECK(SleepConditionVariableSRW(&semaphore->available, &semaphore->lock, INFINITE, 0));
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
        ++successful_gives;
        semaphore->pending = TRUE;
        WakeConditionVariable(&semaphore->available);
    } else {
        ++coalesced_gives;
    }
    ReleaseSRWLockExclusive(&semaphore->lock);
    return gave;
}

typedef struct {
    const uint8_t *borrowed;
    uint32_t ticket;
    size_t length;
    uint8_t saved[3];
    unsigned cancel_calls;
    bool reject;
    bool immediate;
    bool cancel_releases;
    bool complete_during_cancel;
    bool disconnect_during_submit;
} fake_destination;

typedef struct {
    modula_midi_tx_destination destination;
    uint8_t bytes[3];
    size_t length;
} submission;

typedef struct {
    modula_midi_tx_destination destination;
    modula_midi_tx_event event;
} report;

static fake_destination fake[MODULA_MIDI_TX_DESTINATIONS];
static submission submissions[128];
static report reports[256];
static unsigned submitted, reported;
static DWORD owner_id;
static uint32_t session, tokens[MODULA_MIDI_TX_DESTINATIONS];

static void finish(modula_midi_tx_destination dest, bool success, size_t length) {
    fake_destination *driver = &fake[dest];
    CHECK(driver->borrowed != NULL);
    CHECK(!memcmp(driver->borrowed, driver->saved, driver->length));
    driver->borrowed = NULL;
    CHECK(modula_midi_tx_complete(dest, driver->ticket, success, length));
}

static bool submit(void *context, modula_midi_tx_destination dest, uint32_t ticket,
                   const uint8_t *bytes, size_t length) {
    CHECK(context == fake && owner_id == GetCurrentThreadId());
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_WRONG_OWNER);
    fake_destination *driver = &fake[dest];
    CHECK(!driver->borrowed && ticket && submitted < COUNT(submissions));
    submission *entry = &submissions[submitted++];
    *entry = (submission){.destination = dest, .length = length};
    memcpy(entry->bytes, bytes, length);
    if (driver->reject) return false;
    driver->borrowed = bytes;
    driver->ticket = ticket;
    driver->length = length;
    memcpy(driver->saved, bytes, length);
    if (driver->disconnect_during_submit) CHECK(modula_midi_tx_disconnect(dest, tokens[dest]));
    if (driver->immediate) finish(dest, true, length);
    return true;
}

static bool cancel(void *context, modula_midi_tx_destination dest, uint32_t ticket) {
    CHECK(context == fake && owner_id == GetCurrentThreadId());
    fake_destination *driver = &fake[dest];
    CHECK(driver->borrowed && ticket == driver->ticket);
    CHECK(!memcmp(driver->borrowed, driver->saved, driver->length));
    ++driver->cancel_calls;
    if (driver->cancel_releases) driver->borrowed = NULL;
    if (driver->complete_during_cancel) finish(dest, false, 0);
    return driver->cancel_releases;
}

static void observe(void *context, modula_midi_tx_destination dest, modula_midi_tx_event event) {
    CHECK(context == fake && owner_id == GetCurrentThreadId());
    CHECK(reported < COUNT(reports));
    reports[reported++] = (report){dest, event};
}

static const modula_midi_tx_hooks hooks = {submit, cancel, observe};

static void begin(void) {
    owner_id = GetCurrentThreadId();
    memset(fake, 0, sizeof(fake));
    submitted = reported = 0;
    ticks = 0;
    session = modula_midi_tx_start(&hooks, fake, TRANSFER_TICKS);
    CHECK(session);
    for (unsigned i = 0; i < MODULA_MIDI_TX_DESTINATIONS; ++i) {
        tokens[i] = modula_midi_tx_open(i);
        CHECK(tokens[i]);
        CHECK(!modula_midi_tx_open(i));
    }
}

static modula_midi_tx_result note(modula_midi_tx_destination dest, uint8_t number) {
    return modula_midi_tx_enqueue(dest, tokens[dest], (uint8_t[]){0x90, number, 100}, 3);
}

static void drain(void) {
    for (unsigned i = 0; i < 12; ++i) {
        modula_midi_tx_owner_result result = modula_midi_tx_process(0);
        if (result == MODULA_MIDI_TX_IDLE) return;
        CHECK(result == MODULA_MIDI_TX_MORE);
    }
    CHECK(false);
}

static void stop(void) {
    CHECK(modula_midi_tx_request_stop(session));
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_STOPPED);
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_WRONG_OWNER);
}

static void expect_report(unsigned index, modula_midi_tx_destination dest, modula_midi_tx_event event) {
    CHECK(index < reported && reports[index].destination == dest && reports[index].event == event);
}

static void join(HANDLE thread, const char *description) {
    if (WaitForSingleObject(thread, 3000) != WAIT_OBJECT_0) {
        fprintf(stderr, "Timed out waiting for %s\n", description);
        exit(1);
    }
    CHECK(CloseHandle(thread));
}

static void test_independent_progress(void) {
    begin();
    fake[USB].immediate = true;
    uint8_t message[] = {0x90, 40, 100};
    CHECK(modula_midi_tx_enqueue(UART, tokens[UART], message, sizeof(message)) == MODULA_MIDI_TX_QUEUED);
    message[1] = 99;
    drain();
    CHECK(fake[UART].borrowed && fake[UART].borrowed[1] == 40 && reported == 0);
    CHECK(note(UART, 41) == MODULA_MIDI_TX_QUEUED);
    for (unsigned i = 0; i < 3; ++i) CHECK(note(USB, 50 + i) == MODULA_MIDI_TX_QUEUED);
    drain();
    CHECK(submitted == 4 && reported == 3);
    for (unsigned i = 0; i < 3; ++i) {
        CHECK(submissions[i + 1].destination == USB && submissions[i + 1].bytes[1] == 50 + i);
        expect_report(i, USB, MODULA_MIDI_TX_SENT);
    }
    uint32_t first = fake[UART].ticket;
    finish(UART, true, 3);
    CHECK(!modula_midi_tx_complete(UART, first, true, 3));
    drain();
    CHECK(submitted == 5 && fake[UART].borrowed[1] == 41);
    CHECK(!modula_midi_tx_complete(UART, first, true, 3));
    finish(UART, true, 3);
    drain();
    expect_report(3, UART, MODULA_MIDI_TX_SENT);
    expect_report(4, UART, MODULA_MIDI_TX_SENT);
    CHECK(reported == 5);

    fake[USB].immediate = false;
    fake[UART].immediate = true;
    CHECK(note(USB, 56) == MODULA_MIDI_TX_QUEUED);
    drain();
    CHECK(note(UART, 46) == MODULA_MIDI_TX_QUEUED);
    drain();
    expect_report(5, UART, MODULA_MIDI_TX_SENT);
    CHECK(reported == 6 && fake[USB].borrowed[1] == 56);
    finish(USB, true, 3);
    drain();
    expect_report(6, USB, MODULA_MIDI_TX_SENT);
    CHECK(reported == 7);
    stop();
}

static DWORD WINAPI contending_producer(void *unused) {
    (void)unused;
    CHECK(note(USB, 44) == MODULA_MIDI_TX_BUSY);
    return 0;
}

static void test_queue_limits(void) {
    begin();
    fake[UART].immediate = fake[USB].immediate = true;
    for (unsigned i = 0; i < MODULA_MIDI_TX_CAPACITY; ++i) CHECK(note(UART, i) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(UART, 100) == MODULA_MIDI_TX_FULL);
    CHECK(note(USB, 41) == MODULA_MIDI_TX_QUEUED);
    CHECK(modula_midi_tx_enqueue(UART, tokens[UART], (uint8_t[]){0xf0}, 1) == MODULA_MIDI_TX_INVALID);
    CHECK(modula_midi_tx_enqueue(UART, tokens[UART], (uint8_t[]){0x90, 0xf8, 1}, 3) == MODULA_MIDI_TX_INVALID);

    /* Hold the actual queue mutex until the competing thread has returned. */
    AcquireSRWLockExclusive(queue_lock);
    HANDLE thread = CreateThread(NULL, 0, contending_producer, NULL, 0, NULL);
    CHECK(thread != NULL);
    join(thread, "nonblocking producer under queue contention");
    ReleaseSRWLockExclusive(queue_lock);

    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_MORE);
    CHECK(submitted == MODULA_MIDI_TX_BATCH / 2 && reported == MODULA_MIDI_TX_BATCH / 2);
    CHECK(submissions[0].destination == UART && submissions[1].destination == USB);
    drain();
    CHECK(submitted == MODULA_MIDI_TX_CAPACITY + 1 && submitted == reported);
    unsigned next = 0;
    for (unsigned i = 0; i < submitted; ++i) {
        if (submissions[i].destination == UART) CHECK(submissions[i].bytes[1] == next++);
    }
    CHECK(next == MODULA_MIDI_TX_CAPACITY);
    stop();
}

static void test_failures(void) {
    begin();
    fake[UART].reject = true;
    CHECK(note(UART, 40) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(UART, 41) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(USB, 42) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(USB, 43) == MODULA_MIDI_TX_QUEUED);
    drain();
    CHECK(submitted == 2);
    expect_report(0, UART, MODULA_MIDI_TX_SUBMIT_FAILED);
    CHECK(note(UART, 44) == MODULA_MIDI_TX_CLOSED);
    finish(USB, true, 1);
    drain();
    expect_report(1, USB, MODULA_MIDI_TX_PARTIAL);
    CHECK(submitted == 2 && note(USB, 44) == MODULA_MIDI_TX_CLOSED);
    tokens[USB] = modula_midi_tx_open(USB);
    CHECK(tokens[USB]);
    CHECK(note(USB, 45) == MODULA_MIDI_TX_QUEUED);
    drain();
    finish(USB, false, 0);
    drain();
    expect_report(2, USB, MODULA_MIDI_TX_TRANSFER_FAILED);
    CHECK(reported == 3 && !fake[UART].cancel_calls && !fake[USB].cancel_calls);
    stop();
}

static void test_timeout(void) {
    begin();
    ticks = UINT32_MAX - 2;
    CHECK(note(USB, 48) == MODULA_MIDI_TX_QUEUED);
    drain();
    xSemaphoreTake(doorbell, 0);
    ticks += 2;
    expected_wait = TRANSFER_TICKS - 2;
    CHECK(modula_midi_tx_process(portMAX_DELAY) == MODULA_MIDI_TX_IDLE);
    CHECK(!expected_wait && ticks == 2 && fake[USB].cancel_calls == 1);
    expect_report(0, USB, MODULA_MIDI_TX_TIMED_OUT);
    expect_report(1, USB, MODULA_MIDI_TX_RETAINED);
    CHECK(fake[USB].borrowed[1] == 48 && !modula_midi_tx_open(USB));
    CHECK(note(USB, 49) == MODULA_MIDI_TX_CLOSED);
    fake[UART].immediate = true;
    CHECK(note(UART, 50) == MODULA_MIDI_TX_QUEUED);
    drain();
    expect_report(2, UART, MODULA_MIDI_TX_SENT);
    finish(USB, false, 0);
    drain();
    expect_report(3, USB, MODULA_MIDI_TX_RELEASED);
    CHECK(reported == 4 && modula_midi_tx_open(USB));
    stop();
}

static void test_disconnect(void) {
    begin();
    fake[USB].disconnect_during_submit = true;
    fake[USB].complete_during_cancel = true;
    CHECK(note(USB, 52) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(USB, 53) == MODULA_MIDI_TX_QUEUED);
    drain();
    expect_report(0, USB, MODULA_MIDI_TX_DISCONNECTED);
    expect_report(1, USB, MODULA_MIDI_TX_RETAINED);
    expect_report(2, USB, MODULA_MIDI_TX_RELEASED);
    CHECK(submitted == 1 && reported == 3 && fake[USB].cancel_calls == 1);
    CHECK(!fake[USB].borrowed && note(USB, 54) == MODULA_MIDI_TX_CLOSED);
    CHECK(modula_midi_tx_open(USB));
    stop();
}

static void test_restart(void) {
    begin();
    fake[UART].cancel_releases = true;
    CHECK(note(UART, 60) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(USB, 61) == MODULA_MIDI_TX_QUEUED);
    CHECK(note(USB, 62) == MODULA_MIDI_TX_QUEUED);
    drain();
    uint32_t old_ticket = fake[USB].ticket;
    uint32_t old_session = session;
    uint32_t old_usb = tokens[USB];
    CHECK(modula_midi_tx_request_stop(session));
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_STOP_RETAINED);
    expect_report(0, UART, MODULA_MIDI_TX_RELEASED);
    expect_report(1, USB, MODULA_MIDI_TX_RETAINED);
    CHECK(!fake[UART].borrowed && fake[USB].borrowed[1] == 61);
    CHECK(!modula_midi_tx_complete(UART, fake[UART].ticket, false, 0));
    CHECK(!modula_midi_tx_start(&hooks, fake, TRANSFER_TICKS) && !modula_midi_tx_open(USB));
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_STOP_RETAINED);
    CHECK(submitted == 2 && fake[USB].cancel_calls == 1);
    finish(USB, false, 0);
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_STOPPED);
    expect_report(2, USB, MODULA_MIDI_TX_RELEASED);

    begin();
    CHECK(session != old_session && tokens[USB] != old_usb);
    CHECK(!modula_midi_tx_request_stop(old_session));
    CHECK(!modula_midi_tx_disconnect(USB, old_usb));
    CHECK(modula_midi_tx_enqueue(USB, old_usb, (uint8_t[]){0x90, 61, 100}, 3) == MODULA_MIDI_TX_CLOSED);
    CHECK(note(USB, 63) == MODULA_MIDI_TX_QUEUED);
    drain();
    CHECK(submitted == 1 && fake[USB].borrowed[1] == 63);
    CHECK(!modula_midi_tx_complete(USB, old_ticket, true, 3));
    finish(USB, true, 3);
    drain();
    expect_report(0, USB, MODULA_MIDI_TX_SENT);
    CHECK(reported == 1);
    stop();
}

typedef enum { INPUT_WAKE, COMPLETION_WAKE, STOP_WAKE } wake_case;

static DWORD WINAPI waiting_owner(void *argument) {
    wake_case test = *(wake_case *)argument;
    begin();
    if (test == COMPLETION_WAKE) {
        CHECK(note(USB, 67) == MODULA_MIDI_TX_QUEUED);
        drain();
        CHECK(fake[USB].borrowed);
    } else {
        fake[USB].immediate = true;
    }
    xSemaphoreTake(doorbell, 0);
    modula_midi_tx_owner_result result = modula_midi_tx_process(portMAX_DELAY);
    if (test == STOP_WAKE) CHECK(result == MODULA_MIDI_TX_STOPPED);
    else {
        CHECK(result == MODULA_MIDI_TX_IDLE && reported == 1);
        expect_report(0, USB, MODULA_MIDI_TX_SENT);
        stop();
    }
    return 0;
}

static void test_wake(wake_case test) {
    wait_entered = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(wait_entered != NULL);
    HANDLE thread = CreateThread(NULL, 0, waiting_owner, &test, 0, NULL);
    CHECK(thread != NULL);
    CHECK(WaitForSingleObject(wait_entered, 3000) == WAIT_OBJECT_0);
    CHECK(modula_midi_tx_process(0) == MODULA_MIDI_TX_WRONG_OWNER);
    const char *description;
    if (test == INPUT_WAKE) {
        CHECK(note(USB, 68) == MODULA_MIDI_TX_QUEUED);
        description = "enqueue notification";
    } else if (test == COMPLETION_WAKE) {
        finish(USB, true, 3);
        description = "completion notification";
    } else {
        CHECK(modula_midi_tx_request_stop(session));
        description = "stop notification";
    }
    join(thread, description);
    CHECK(CloseHandle(wait_entered));
    wait_entered = NULL;
}

typedef struct {
    unsigned per_destination;
    unsigned full_batches;
} publication_case;

static DWORD WINAPI publication_owner(void *argument) {
    publication_case *test = argument;
    begin();
    fake[UART].immediate = fake[USB].immediate = true;
    xSemaphoreTake(doorbell, 0);

    modula_midi_tx_owner_result result;
    do {
        unsigned actions_before = submitted + reported;
        result = modula_midi_tx_process(portMAX_DELAY);
        CHECK(submitted + reported - actions_before <= MODULA_MIDI_TX_BATCH);
        if (result == MODULA_MIDI_TX_MORE) ++test->full_batches;
    } while (result == MODULA_MIDI_TX_MORE);
    CHECK(result == MODULA_MIDI_TX_IDLE);
    CHECK(submitted == 2 * test->per_destination && reported == submitted);
    stop();
    return 0;
}

static void test_publication_before_take(unsigned per_destination) {
    publication_case test = {.per_destination = per_destination};
    before_take = CreateEvent(NULL, TRUE, FALSE, NULL);
    allow_take = CreateEvent(NULL, TRUE, FALSE, NULL);
    CHECK(before_take && allow_take);
    blocking_takes = 0;
    HANDLE thread = CreateThread(NULL, 0, publication_owner, &test, 0, NULL);
    CHECK(thread != NULL);
    CHECK(WaitForSingleObject(before_take, 3000) == WAIT_OBJECT_0);

    /* The owner has scanned both empty queues and cannot take the doorbell
     * until these two empty-to-nonempty publications have coalesced. */
    unsigned gives_before = successful_gives;
    unsigned coalesced_before = coalesced_gives;
    for (unsigned i = 0; i < per_destination; ++i) {
        CHECK(note(UART, 30 + i) == MODULA_MIDI_TX_QUEUED);
        CHECK(note(USB, 60 + i) == MODULA_MIDI_TX_QUEUED);
    }
    CHECK(successful_gives - gives_before == 1);
    CHECK(coalesced_gives - coalesced_before == 1);
    CHECK(SetEvent(allow_take));
    join(thread, "one pending notification to drive both queues to idle");

    /* Synchronous completion can give the doorbell again. The owner must
     * finish these batches without taking another signal or polling. */
    CHECK(blocking_takes == 1);
    if (per_destination == 1) CHECK(test.full_batches == 0);
    else CHECK(test.full_batches >= 2);
    unsigned next[MODULA_MIDI_TX_DESTINATIONS] = {0};
    for (unsigned i = 0; i < submitted; ++i) {
        modula_midi_tx_destination dest = submissions[i].destination;
        CHECK((unsigned)dest < MODULA_MIDI_TX_DESTINATIONS);
        CHECK(submissions[i].length == 3 && submissions[i].bytes[1] ==
              (dest == UART ? 30 : 60) + next[dest]++);
    }
    CHECK(submissions[0].destination != submissions[1].destination);
    CHECK(next[UART] == per_destination && next[USB] == per_destination);
    for (unsigned i = 0; i < reported; ++i) CHECK(reports[i].event == MODULA_MIDI_TX_SENT);

    CHECK(CloseHandle(before_take));
    CHECK(CloseHandle(allow_take));
    before_take = allow_take = NULL;
}

int main(int argc, char **argv) {
    if (argc == 2) {
        if (!strcmp(argv[1], "enqueue")) test_wake(INPUT_WAKE);
        else if (!strcmp(argv[1], "completion")) test_wake(COMPLETION_WAKE);
        else if (!strcmp(argv[1], "stop")) test_wake(STOP_WAKE);
        else if (!strcmp(argv[1], "stale")) test_restart();
        else CHECK(false);
        printf("M2-001G %s passed\n", argv[1]);
        return 0;
    }
    CHECK(argc == 1);
    test_independent_progress();
    test_queue_limits();
    test_failures();
    test_timeout();
    test_disconnect();
    test_restart();
    test_wake(INPUT_WAKE);
    test_wake(COMPLETION_WAKE);
    test_wake(STOP_WAKE);
    test_publication_before_take(1);
    test_publication_before_take(20);
    puts("M2-001G TX: 11 scenarios passed");
    return 0;
}
