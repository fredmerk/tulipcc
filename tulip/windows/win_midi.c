/* SPDX-License-Identifier: MIT */
#include "win_midi.h"

#include <windows.h>
#include <mmsystem.h>
#include <mmddk.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

enum { QUEUE_SIZE = 256, BATCH_SIZE = 32 };
enum { SESSION_READY = 1, INPUT_ACTIVE = 2, OUTPUT_ACTIVE = 4, SESSION_STARTING = 8 };
enum { STOP_CHECK_MS = 250, CLOSE_FENCE_MS = 5000, INPUT_INTERFACE_CHARS = 512 };
enum { WM_MIDI_ADMIT_INPUT = WM_APP + 1 };
typedef struct {
    SRWLOCK lock;
    unsigned head, count;
    bool input_lost;
    bool input_changing;
    win_midi_message items[QUEUE_SIZE];
} midi_queue;

static midi_queue rx = { .lock = SRWLOCK_INIT }, tx = { .lock = SRWLOCK_INIT };
static HANDLE worker, ready, stop, rx_pending, tx_pending;
static int input_id = -1, output_id;
static bool discovery_enabled;
static DWORD worker_id;
static volatile LONG refresh_requested;
static SRWLOCK inputs_lock = SRWLOCK_INIT;
static modula_midi_inputs published_inputs;
static uint32_t inputs_revision;
static uint32_t requested_revision;
static modula_midi_change_status input_change = { .requested_port = -1, .active_port = -1 };
static volatile LONG change_pending, release_applied;
static volatile LONG acknowledged_port = -1;
static volatile LONG running, input_dropped, output_dropped, output_sent, errors;
static volatile LONG rx_notification_error, tx_notification_error;
static volatile LONG stop_requested, ports_released;

#ifdef WIN_MIDI_BASELINE
/* Harness-only instrumentation. Each sample buffer has one consumer. */
enum { BASELINE_SAMPLES = 8192 };
typedef struct {
    unsigned high_water, accepted, discarded, count, excess;
    int64_t ticks[BASELINE_SAMPLES];
} midi_baseline;
static midi_baseline rx_baseline, tx_baseline;
static unsigned worker_wakes, worker_timeouts;
static midi_baseline tx_signal_baseline;

static int64_t baseline_now(void) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

static void baseline_sample(midi_baseline *stats, int64_t enqueue_ticks) {
    if (stats->count < BASELINE_SAMPLES)
        stats->ticks[stats->count++] = baseline_now() - enqueue_ticks;
    else ++stats->excess;
}
#endif

static LONG read_counter(volatile LONG *counter) {
    return InterlockedCompareExchange(counter, 0, 0);
}

/* Called with rx.lock held. Fail closed on an event API error. The control
 * wait checks the latched error even if the RX event cannot wake it. */
static void rx_notification_failed(void) {
    DWORD error = GetLastError();
    InterlockedExchange(&rx_notification_error, error ? error : ERROR_GEN_FAILURE);
    InterlockedIncrement(&errors);
    InterlockedAnd(&running, ~INPUT_ACTIVE);
    rx.input_lost = true;
}

/* Called under tx.lock, including on the render-side producer path. The
 * worker reports the latched failure outside the queue lock. */
static void tx_notification_failed(void) {
    DWORD error = GetLastError();
    InterlockedExchange(&tx_notification_error, error ? error : ERROR_GEN_FAILURE);
    InterlockedIncrement(&errors);
    InterlockedAnd(&running, ~OUTPUT_ACTIVE);
}

static bool signal_tx(void) {
#ifdef WIN_MIDI_BASELINE
    int64_t start = baseline_now();
#endif
    bool ok = SetEvent(tx_pending);
    if (!ok) tx_notification_failed();
#ifdef WIN_MIDI_BASELINE
    baseline_sample(&tx_signal_baseline, start);
#endif
    return ok;
}

static unsigned short_length(uint8_t status) {
    if (status < 0x80) return 0;
    if (status < 0xc0) return 3;
    if (status < 0xe0) return 2;
    if (status < 0xf0) return 3;
    switch (status) {
        case 0xf1: case 0xf3: return 2;
        case 0xf2: return 3;
        case 0xf6: case 0xf8: case 0xfa: case 0xfb:
        case 0xfc: case 0xfe: case 0xff: return 1;
        default: return 0;
    }
}

static bool valid(const uint8_t *bytes, size_t length) {
    if (!bytes || length == 0 || length != short_length(bytes[0])) return false;
    for (size_t i = 1; i < length; ++i) {
        if (bytes[i] >= 0x80) return false;
    }
    return true;
}

static bool push(midi_queue *queue, const win_midi_message *message) {
    bool receiving = queue == &rx;
    if (receiving) {
        // The WinMM worker, unlike audio-side senders, can wait for a copy.
        AcquireSRWLockExclusive(&queue->lock);
    } else if (!TryAcquireSRWLockExclusive(&queue->lock)) {
        return false;
    }
    LONG direction = receiving ? INPUT_ACTIVE : OUTPUT_ACTIVE;
    bool active = (read_counter(&running) & direction) != 0;
    bool notify = receiving && active && !queue->count && !queue->input_lost;
    bool accepted = active && queue->count < QUEUE_SIZE;
    if (accepted) {
        queue->items[(queue->head + queue->count) % QUEUE_SIZE] = *message;
#ifdef WIN_MIDI_BASELINE
        queue->items[(queue->head + queue->count) % QUEUE_SIZE].enqueue_ticks = baseline_now();
#endif
        ++queue->count;
        if (!receiving && queue->count == 1 && !signal_tx()) {
            // Publication failed; reject this first item and count the drop
            // in win_midi_send. No consumer can observe it under the lock.
            --queue->count;
            accepted = false;
        }
#ifdef WIN_MIDI_BASELINE
        if (accepted) {
            midi_baseline *stats = receiving ? &rx_baseline : &tx_baseline;
            ++stats->accepted;
            if (queue->count > stats->high_water) stats->high_water = queue->count;
        }
#endif
    } else if (receiving && active) {
        queue->input_lost = true;
        InterlockedIncrement(&input_dropped);
    }
    if (notify && !SetEvent(rx_pending)) rx_notification_failed();
    ReleaseSRWLockExclusive(&queue->lock);
    return accepted;
}

static win_midi_input pop(midi_queue *queue, win_midi_message *message) {
    // Both single consumers can wait for the short queue copy. TX producers
    // retain try-lock acquisition, including from the render callback.
    AcquireSRWLockExclusive(&queue->lock);
    LONG direction = queue == &rx ? INPUT_ACTIVE : OUTPUT_ACTIVE;
    win_midi_input result = WIN_MIDI_EMPTY;
    if (queue->input_changing) {
        queue->input_changing = false;
        result = WIN_MIDI_INPUT_CHANGING;
    } else if (queue->input_lost) {
#ifdef WIN_MIDI_BASELINE
        rx_baseline.discarded += queue->count;
#endif
        queue->head = queue->count = 0;
        queue->input_lost = false;
        result = WIN_MIDI_INPUT_LOST;
    } else if ((read_counter(&running) & direction) && queue->count != 0) {
        *message = queue->items[queue->head];
        queue->head = (queue->head + 1) % QUEUE_SIZE;
        --queue->count;
#ifdef WIN_MIDI_BASELINE
        if (queue == &rx) baseline_sample(&rx_baseline, message->enqueue_ticks);
#endif
        result = WIN_MIDI_MESSAGE;
    }
    if (queue == &rx && result != WIN_MIDI_EMPTY && !queue->count && !queue->input_lost &&
        !read_counter(&rx_notification_error) &&
        !ResetEvent(rx_pending)) rx_notification_failed();
    if (queue == &tx && result == WIN_MIDI_MESSAGE && !queue->count &&
        !ResetEvent(tx_pending)) tx_notification_failed();
    ReleaseSRWLockExclusive(&queue->lock);
    return result;
}

static void clear(midi_queue *queue) {
    AcquireSRWLockExclusive(&queue->lock);
    queue->head = queue->count = 0;
    queue->input_lost = false;
    queue->input_changing = false;
    ReleaseSRWLockExclusive(&queue->lock);
}

unsigned win_midi_device_count(bool input) {
    return input ? midiInGetNumDevs() : midiOutGetNumDevs();
}

static bool input_name(UINT_PTR device, char name[WIN_MIDI_DEVICE_NAME_BYTES]) {
    MIDIINCAPSW info = {0};
    if (midiInGetDevCapsW(device, &info, sizeof(info)) != MMSYSERR_NOERROR) return false;
    info.szPname[MAXPNAMELEN - 1] = 0;
    if (!WideCharToMultiByte(CP_UTF8, 0, info.szPname, -1, name,
                             WIN_MIDI_DEVICE_NAME_BYTES, NULL, NULL)) return false;
    for (char *c = name; *c; ++c)
        if ((unsigned char)*c < 32) *c = ' ';
    return name[0] != 0;
}

/* System-intercepted WinMM queries on an ordinal. An empty identity leaves
 * the port visible in discovery but ineligible for runtime selection. */
static bool input_interface(unsigned port, WCHAR name[INPUT_INTERFACE_CHARS]) {
    HMIDIIN ordinal = (HMIDIIN)(UINT_PTR)port;
    DWORD bytes = 0;
    name[0] = 0;
    if (midiInMessage(ordinal, DRV_QUERYDEVICEINTERFACESIZE, (DWORD_PTR)&bytes, 0) ||
        bytes < sizeof(WCHAR) || bytes > INPUT_INTERFACE_CHARS * sizeof(WCHAR) ||
        bytes % sizeof(WCHAR)) return false;
    memset(name, 0, bytes);
    if (!midiInMessage(ordinal, DRV_QUERYDEVICEINTERFACE, (DWORD_PTR)name, bytes) &&
        name[0] && !name[bytes / sizeof(WCHAR) - 1]) return true;
    name[0] = 0;
    return false;
}

bool win_midi_device_name(bool input, unsigned index, char name[WIN_MIDI_DEVICE_NAME_BYTES]) {
    if (!name || index >= win_midi_device_count(input)) return false;
    if (input) return input_name(index, name);
    MIDIOUTCAPSW info;
    return midiOutGetDevCapsW(index, &info, sizeof(info)) == MMSYSERR_NOERROR &&
        WideCharToMultiByte(CP_UTF8, 0, info.szPname, -1, name, WIN_MIDI_DEVICE_NAME_BYTES, NULL, NULL) > 0;
}

void win_midi_list(void) {
    char name[WIN_MIDI_DEVICE_NAME_BYTES];
    for (unsigned i = 0; i < win_midi_device_count(true); ++i)
        if (win_midi_device_name(true, i, name)) printf("MIDI in %u: %s\n", i, name);
    for (unsigned i = 0; i < win_midi_device_count(false); ++i)
        if (win_midi_device_name(false, i, name)) printf("MIDI out %u: %s\n", i, name);
}

static bool checked(const char *operation, MMRESULT result) {
    if (!result) return true;
    InterlockedIncrement(&errors);
    fprintf(stderr, "%s failed (WinMM %u)\n", operation, result);
    return false;
}

static void report_midi_error(const char *operation, DWORD error) {
    InterlockedIncrement(&errors);
    fprintf(stderr, "%s failed (%lu)\n", operation, (unsigned long)error);
}

/* Requires inputs_lock. */
static void cancel_input_change(void) {
    if (input_change.result == MODULA_MIDI_CHANGE_PENDING)
        input_change.result = MODULA_MIDI_CHANGE_CANCELLED;
    InterlockedExchange(&change_pending, 0);
}

static void midi_worker_failed(void) {
    AcquireSRWLockExclusive(&inputs_lock);
    AcquireSRWLockExclusive(&rx.lock);
    if (InterlockedExchange(&running, 0) & INPUT_ACTIVE) {
        rx.input_lost = true;
        if (!SetEvent(rx_pending)) rx_notification_failed();
    }
    ReleaseSRWLockExclusive(&rx.lock);
    cancel_input_change();
    ReleaseSRWLockExclusive(&inputs_lock);
}

typedef struct {
    modula_midi_inputs catalog;
    WCHAR interfaces[MODULA_MIDI_INPUT_LIMIT][INPUT_INTERFACE_CHARS];
    unsigned next;
    bool counting_done;
} input_scan;

static void publish_inputs(input_scan *scan) {
    if (++inputs_revision == 0) ++inputs_revision;
    scan->catalog.revision = inputs_revision;
    published_inputs = scan->catalog;
}

/* At most one potentially blocking driver call per turn. RX and TX are
 * serviced before advancing the scan. Driver calls run outside all locks. */
static void scan_inputs_step(input_scan *scan, HMIDIIN opened_input) {
    if (!scan->counting_done) {
        scan->catalog.total = win_midi_device_count(true);
        scan->next = 0;
        scan->counting_done = true;
        return;
    }
    if (scan->next < scan->catalog.total && scan->next < MODULA_MIDI_INPUT_LIMIT) {
        unsigned index = scan->next++;
        char *name = scan->catalog.names[index];
        if (!input_name(index, name)) name[0] = 0;
        input_interface(index, scan->interfaces[index]);
        return;
    }
    if (opened_input && !scan->catalog.active_name[0]) {
        if (!input_name((UINT_PTR)opened_input, scan->catalog.active_name))
            scan->catalog.active_name[0] = 0;
    }
    AcquireSRWLockExclusive(&inputs_lock);
    publish_inputs(scan);
    InterlockedExchange(&refresh_requested, 0);
    ReleaseSRWLockExclusive(&inputs_lock);
    scan->counting_done = false;
}

typedef enum {
    CHANGE_IDLE, CHANGE_IDENTIFY, CHANGE_OPEN, CHANGE_VERIFY, CHANGE_START, CHANGE_COMMIT, CHANGE_STOP,
    CHANGE_RESET, CHANGE_CLOSE, CHANGE_CLOSE_FENCE, CHANGE_RELEASE,
    CHANGE_ADMIT, CHANGE_BLOCKED
} change_phase;

typedef struct {
    change_phase phase;
    int port;
    unsigned identity_index;
    HMIDIIN candidate, retiring, retained;
    ULONGLONG close_started;
    modula_midi_change_result result;
    char name[WIN_MIDI_DEVICE_NAME_BYTES];
} input_switch;

static void finish_input_change(input_switch *change, modula_midi_change_result result) {
    AcquireSRWLockExclusive(&inputs_lock);
    if (input_change.result == MODULA_MIDI_CHANGE_PENDING) {
        input_change.result = result;
        if (!(read_counter(&running) & INPUT_ACTIVE)) {
            input_change.active_port = -1;
            input_change.active_revision = 0;
            InterlockedExchange(&acknowledged_port, -1);
        }
    }
    InterlockedExchange(&change_pending, 0);
    ReleaseSRWLockExclusive(&inputs_lock);
    change->phase = result == MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED ? CHANGE_BLOCKED : CHANGE_IDLE;
}

static bool valid_identity(const input_scan *scan, int port, uint32_t revision) {
    if (!revision || scan->catalog.revision != revision ||
        scan->catalog.total > MODULA_MIDI_INPUT_LIMIT ||
        (unsigned)port >= scan->catalog.total || port >= MODULA_MIDI_INPUT_LIMIT ||
        !scan->catalog.names[port][0] || !scan->interfaces[port][0]) return false;
    for (unsigned i = 0; i < scan->catalog.total && i < MODULA_MIDI_INPUT_LIMIT; ++i)
        if (i != (unsigned)port &&
            CompareStringOrdinal(scan->interfaces[i], -1, scan->interfaces[port], -1, TRUE) == CSTR_EQUAL)
            return false;
    return true;
}

static bool revalidate_input(const input_scan *scan, int port) {
    WCHAR current[INPUT_INTERFACE_CHARS];
    return input_interface(port, current) && wcscmp(current, scan->interfaces[port]) == 0;
}

/* Flush and gate the old source. Only the control consumer can acknowledge
 * release, after any message it already popped has finished routing. */
static void gate_input(void) {
    AcquireSRWLockExclusive(&rx.lock);
    InterlockedAnd(&running, ~INPUT_ACTIVE);
    rx.head = rx.count = 0;
    rx.input_lost = false;
    rx.input_changing = true;
    InterlockedExchange(&release_applied, 0);
    if (!SetEvent(rx_pending)) rx_notification_failed();
    ReleaseSRWLockExclusive(&rx.lock);
}

static void retire_input(input_switch *change, HMIDIIN *input, modula_midi_change_result result) {
    change->result = result;
    change->retiring = *input;
    *input = NULL;
    change->phase = change->retiring ? CHANGE_STOP : CHANGE_RELEASE;
}

static void input_release_unconfirmed(input_switch *change) {
    if (change->candidate) {
        change->retained = change->retiring;
        retire_input(change, &change->candidate, MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED);
    } else {
        finish_input_change(change, MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED);
    }
}

/* The admission message orders activation after all input already posted
 * when the worker established the new source boundary. */
static void admit_input(input_switch *change, input_scan *scan, HMIDIIN *input) {
    AcquireSRWLockExclusive(&inputs_lock);
    AcquireSRWLockExclusive(&rx.lock);
    if ((read_counter(&running) & SESSION_READY) && !read_counter(&rx_notification_error)) {
        *input = change->candidate;
        change->candidate = NULL;
        input_change.active_port = change->port;
        input_change.result = MODULA_MIDI_CHANGE_APPLIED;
        InterlockedExchange(&acknowledged_port, change->port);
        strcpy(scan->catalog.active_name, change->name);
        publish_inputs(scan);
        input_change.active_revision = *input ? scan->catalog.revision : 0;
        if (*input) InterlockedOr(&running, INPUT_ACTIVE);
        InterlockedExchange(&change_pending, 0);
        change->phase = CHANGE_IDLE;
    }
    ReleaseSRWLockExclusive(&rx.lock);
    ReleaseSRWLockExclusive(&inputs_lock);
}

static void switch_input_step(input_switch *change, const input_scan *scan, HMIDIIN *input) {
    switch (change->phase) {
        case CHANGE_IDLE: {
            if (!read_counter(&change_pending)) return;
            AcquireSRWLockShared(&inputs_lock);
            change->port = input_change.requested_port;
            uint32_t revision = requested_revision;
            ReleaseSRWLockShared(&inputs_lock);
            change->name[0] = 0;
            if (change->port < 0) {
                if (*input) gate_input();
                else InterlockedExchange(&release_applied, 1);
                retire_input(change, input, MODULA_MIDI_CHANGE_APPLIED);
            } else if (scan->counting_done || !valid_identity(scan, change->port, revision) ||
                       win_midi_device_count(true) != scan->catalog.total) {
                finish_input_change(change, MODULA_MIDI_CHANGE_STALE);
            } else {
                change->identity_index = 0;
                change->phase = CHANGE_IDENTIFY;
            }
            break;
        }
        case CHANGE_IDENTIFY: {
            WCHAR current[INPUT_INTERFACE_CHARS];
            unsigned index = change->identity_index++;
            input_interface(index, current);
            if (wcscmp(current, scan->interfaces[index]))
                finish_input_change(change, MODULA_MIDI_CHANGE_STALE);
            else if (change->identity_index == scan->catalog.total)
                change->phase = CHANGE_OPEN;
            break;
        }
        case CHANGE_OPEN: {
            HMIDIIN opened = NULL;
            if (checked("midiInOpen (input change)", midiInOpen(&opened, change->port,
                         worker_id, 0, CALLBACK_THREAD))) {
                change->candidate = opened;
                change->phase = CHANGE_VERIFY;
            } else {
                finish_input_change(change, MODULA_MIDI_CHANGE_DRIVER_FAILED);
            }
            break;
        }
        case CHANGE_VERIFY:
            if (!revalidate_input(scan, change->port) ||
                !input_name((UINT_PTR)change->candidate, change->name) ||
                strcmp(change->name, scan->catalog.names[change->port])) {
                retire_input(change, &change->candidate, MODULA_MIDI_CHANGE_STALE);
            } else {
                change->phase = CHANGE_START;
            }
            break;
        case CHANGE_START:
            if (!checked("midiInStart (input change)", midiInStart(change->candidate))) {
                retire_input(change, &change->candidate, MODULA_MIDI_CHANGE_DRIVER_FAILED);
            } else {
                change->phase = CHANGE_COMMIT;
            }
            break;
        case CHANGE_COMMIT:
            if (!revalidate_input(scan, change->port)) {
                retire_input(change, &change->candidate, MODULA_MIDI_CHANGE_STALE);
            } else if (win_midi_is_ready()) {
                if (*input) gate_input();
                else InterlockedExchange(&release_applied, 1);
                retire_input(change, input, MODULA_MIDI_CHANGE_APPLIED);
            }
            break;
        case CHANGE_STOP:
            checked("midiInStop (input change)", midiInStop(change->retiring));
            change->phase = CHANGE_RESET;
            break;
        case CHANGE_RESET:
            checked("midiInReset (input change)", midiInReset(change->retiring));
            change->phase = CHANGE_CLOSE;
            break;
        case CHANGE_CLOSE:
            if (checked("midiInClose (input change)", midiInClose(change->retiring))) {
                change->close_started = GetTickCount64();
                change->phase = CHANGE_CLOSE_FENCE;
            } else {
                input_release_unconfirmed(change);
            }
            break;
        case CHANGE_CLOSE_FENCE:
            if (GetTickCount64() - change->close_started >= CLOSE_FENCE_MS) {
                report_midi_error("MIDI input close notification", ERROR_TIMEOUT);
                change->retiring = NULL; // Close succeeded. Never use this handle again.
                input_release_unconfirmed(change);
            }
            break;
        case CHANGE_RELEASE:
            if (change->result != MODULA_MIDI_CHANGE_APPLIED) {
                finish_input_change(change, change->result);
            } else if (read_counter(&rx_notification_error)) {
                retire_input(change, &change->candidate, MODULA_MIDI_CHANGE_DRIVER_FAILED);
            } else if (read_counter(&release_applied)) {
                if (PostThreadMessage(worker_id, WM_MIDI_ADMIT_INPUT, 0, 0)) {
                    change->phase = CHANGE_ADMIT;
                } else {
                    report_midi_error("MIDI input admission", GetLastError());
                    retire_input(change, &change->candidate, MODULA_MIDI_CHANGE_DRIVER_FAILED);
                }
            }
            break;
        case CHANGE_ADMIT:
        case CHANGE_BLOCKED:
            break;
    }
}

static bool close_input(HMIDIIN input) {
    if (!input) return true;
    checked("midiInStop", midiInStop(input));
    checked("midiInReset", midiInReset(input));
    return checked("midiInClose", midiInClose(input));
}

static DWORD WINAPI run_midi_worker(void *unused) {
    (void)unused;
    HMIDIIN input = NULL;
    HMIDIOUT output = NULL;
    MSG event;
    PeekMessage(&event, NULL, 0, 0, PM_NOREMOVE); /* create thread message queue */
    bool ok = read_counter(&running) == SESSION_STARTING;
    if (ok && output_id >= 0)
        ok = checked("midiOutOpen", midiOutOpen(&output, output_id, 0, 0, CALLBACK_NULL));
    if (ok && input_id >= 0 && read_counter(&running) == SESSION_STARTING) {
        ok = checked("midiInOpen", midiInOpen(&input, input_id, GetCurrentThreadId(), 0, CALLBACK_THREAD));
        if (ok && read_counter(&running) == SESSION_STARTING)
            ok = checked("midiInStart", midiInStart(input));
    }
    LONG active = SESSION_READY | (input_id >= 0 ? INPUT_ACTIVE : 0) |
                  (output_id >= 0 ? OUTPUT_ACTIVE : 0);
    bool started = InterlockedCompareExchange(&running, ok ? active : 0,
                                               SESSION_STARTING) == SESSION_STARTING && ok;
    if (!SetEvent(ready)) {
        DWORD error = GetLastError();
        InterlockedExchange(&running, 0);
        report_midi_error("MIDI worker ready signal", error);
        started = false;
    }

    HANDLE events[] = { stop, output ? tx_pending : NULL };
    input_scan scan = {0};
    input_switch change = {0};
    while (started && !read_counter(&stop_requested)) {
        if (!read_counter(&running)) {
            // Traffic is closed. Main requests port shutdown after the audio owner exits.
            DWORD wait = WaitForSingleObject(stop, STOP_CHECK_MS);
            if (wait == WAIT_OBJECT_0) break;
            if (wait == WAIT_FAILED) {
                report_midi_error("MIDI stop wait", GetLastError());
                break;
            }
            continue;
        }
        LONG notification_error = read_counter(&tx_notification_error);
        if (notification_error) {
            midi_worker_failed();
            fprintf(stderr, "MIDI TX notification failed (%lu)\n", (unsigned long)notification_error);
            break;
        }
        // A bounded timeout detects failed TX or stop signals; it never
        // services the queues unless a scan is in progress. A work wake
        // services both bounded batches.
        bool switching = read_counter(&change_pending);
        bool refresh = !switching && discovery_enabled && read_counter(&refresh_requested);
        bool advance = switching && change.phase != CHANGE_CLOSE_FENCE &&
                       change.phase != CHANGE_ADMIT &&
                       (change.phase != CHANGE_RELEASE || read_counter(&release_applied) ||
                        read_counter(&rx_notification_error) || change.result != MODULA_MIDI_CHANGE_APPLIED);
        DWORD timeout = input && !output ? 100 : STOP_CHECK_MS;
        DWORD wait = MsgWaitForMultipleObjectsEx(output ? 2 : 1, events, refresh || advance ? 0 : timeout,
                                                 QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (wait == WAIT_FAILED) {
            DWORD error = GetLastError();
            midi_worker_failed();
            report_midi_error("MIDI worker wait", error);
            break;
        }
        if (wait == WAIT_OBJECT_0) break;
        if (!read_counter(&running)) continue;
#ifdef WIN_MIDI_BASELINE
        ++worker_wakes;
        if (wait == WAIT_TIMEOUT) ++worker_timeouts;
#endif
        if ((wait == WAIT_TIMEOUT && !refresh && !switching) || read_counter(&tx_notification_error)) continue;
        for (unsigned i = 0; i < BATCH_SIZE && PeekMessage(&event, NULL, 0, 0, PM_REMOVE); ++i) {
            if (change.phase == CHANGE_CLOSE_FENCE && event.message == MM_MIM_CLOSE &&
                (HMIDIIN)event.wParam == change.retiring) {
                change.retiring = NULL;
                change.phase = CHANGE_RELEASE;
            }
            if (change.phase == CHANGE_ADMIT && event.message == WM_MIDI_ADMIT_INPUT)
                admit_input(&change, &scan, &input);
            if (!input || (HMIDIIN)event.wParam != input) continue;
            if (event.message == MM_MIM_ERROR) InterlockedIncrement(&errors);
            if (event.message != MM_MIM_DATA) continue;
            DWORD packed = (DWORD)event.lParam;
            win_midi_message message = {
                .timestamp_ms = event.time,
                .bytes = { packed & 255, (packed >> 8) & 255, (packed >> 16) & 255 },
                .length = short_length(packed & 255)
            };
            if (valid(message.bytes, message.length)) push(&rx, &message);
        }
        win_midi_message message;
        for (unsigned i = 0; i < BATCH_SIZE && output && pop(&tx, &message) == WIN_MIDI_MESSAGE; ++i) {
            DWORD packed = message.bytes[0] | ((DWORD)message.bytes[1] << 8) | ((DWORD)message.bytes[2] << 16);
#ifdef WIN_MIDI_BASELINE
            baseline_sample(&tx_baseline, message.enqueue_ticks);
#endif
            if (midiOutShortMsg(output, packed)) InterlockedIncrement(&errors);
            else InterlockedIncrement(&output_sent);
        }
        if (switching && !read_counter(&stop_requested) && win_midi_is_ready() &&
            !read_counter(&tx_notification_error)) {
            switch_input_step(&change, &scan, &input);
        } else if (refresh && !read_counter(&stop_requested) && win_midi_is_ready() &&
            !read_counter(&tx_notification_error) &&
            (!input || !PeekMessage(&event, NULL, MM_MIM_DATA, MM_MIM_DATA, PM_NOREMOVE)) &&
            (!output || WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT))
            scan_inputs_step(&scan, input);
    }
    bool input_closed = close_input(input), output_closed = true;
    if (!close_input(change.candidate)) input_closed = false;
    if (change.phase != CHANGE_CLOSE_FENCE && !close_input(change.retiring)) input_closed = false;
    if (!close_input(change.retained)) input_closed = false;
    if (output) {
        checked("midiOutReset", midiOutReset(output));
        output_closed = checked("midiOutClose", midiOutClose(output));
    }
    if (!input_closed || !output_closed) {
        fprintf(stderr, "MIDI port release unconfirmed; retaining the worker and session\n");
        // A failed close can leave the input driver posting to this thread.
        // Keep its callback target alive, discard messages, and refuse session reuse.
        for (;;) {
            if (MsgWaitForMultipleObjectsEx(0, NULL, INFINITE, QS_ALLINPUT,
                                            MWMO_INPUTAVAILABLE) == WAIT_FAILED) Sleep(STOP_CHECK_MS);
            for (unsigned i = 0; i < BATCH_SIZE && PeekMessage(&event, NULL, 0, 0, PM_REMOVE); ++i) { }
        }
    }
    InterlockedExchange(&ports_released, 1);
    return 0;
}

bool win_midi_begin(int input, int output, bool discover, HANDLE *readiness, HANDLE *owner) {
    *readiness = *owner = NULL;
    if (worker || stop || ready || rx_pending || tx_pending || input < -1 || output < -1) return false;
    input_id = input;
    output_id = output;
    discovery_enabled = discover;
    if (input < 0 && output < 0 && !discover) return true;
    AcquireSRWLockExclusive(&inputs_lock);
    published_inputs = (modula_midi_inputs){0};
    input_change = (modula_midi_change_status){ .requested_port = -1, .active_port = input };
    InterlockedExchange(&acknowledged_port, input);
    requested_revision = 0;
    ReleaseSRWLockExclusive(&inputs_lock);
    InterlockedExchange(&change_pending, 0);
    InterlockedExchange(&release_applied, 0);
    InterlockedExchange(&refresh_requested, discover);
    InterlockedExchange(&input_dropped, 0);
    InterlockedExchange(&output_dropped, 0);
    InterlockedExchange(&output_sent, 0);
    InterlockedExchange(&errors, 0);
    InterlockedExchange(&rx_notification_error, 0);
    InterlockedExchange(&tx_notification_error, 0);
    InterlockedExchange(&stop_requested, 0);
    InterlockedExchange(&ports_released, 0);
    stop = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (stop) ready = CreateEvent(NULL, TRUE, FALSE, NULL);
    bool need_rx = input >= 0 || discover;
    if (ready && need_rx) rx_pending = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (ready && (!need_rx || rx_pending) && output >= 0) tx_pending = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (ready && (!need_rx || rx_pending) && (output < 0 || tx_pending)) {
        InterlockedExchange(&running, SESSION_STARTING);
        worker = CreateThread(NULL, 0, run_midi_worker, NULL, 0, &worker_id);
    }
    if (!worker) {
        DWORD error = GetLastError();
        InterlockedExchange(&running, 0);
        report_midi_error("MIDI startup", error);
        return false;
    }
    *readiness = ready;
    *owner = worker;
    return true;
}

bool win_midi_is_ready(void) {
    return (read_counter(&running) & SESSION_READY) != 0;
}

bool win_midi_refresh_inputs(void) {
    if (!discovery_enabled || !win_midi_is_ready()) return false;
    if (!InterlockedExchange(&refresh_requested, 1))
        PostThreadMessage(worker_id, WM_NULL, 0, 0); // The bounded wait also checks the flag.
    return true;
}

bool win_midi_read_inputs(uint32_t revision, modula_midi_inputs *inputs) {
    if (!TryAcquireSRWLockShared(&inputs_lock)) return false;
    bool changed = revision != published_inputs.revision;
    if (changed) *inputs = published_inputs;
    ReleaseSRWLockShared(&inputs_lock);
    return changed;
}

modula_midi_input_state win_midi_input_status(int *port) {
    *port = read_counter(&acknowledged_port);
    if (*port < 0) return MODULA_MIDI_UNASSIGNED;
    return (read_counter(&running) & INPUT_ACTIVE) ? MODULA_MIDI_ACTIVE : MODULA_MIDI_UNAVAILABLE;
}

bool win_midi_request_input(uint32_t revision, int port) {
    if (port < -1 || !TryAcquireSRWLockExclusive(&inputs_lock)) return false;
    bool accepted = discovery_enabled && win_midi_is_ready() &&
                    !read_counter(&refresh_requested) && !read_counter(&rx_notification_error) &&
                    input_change.result != MODULA_MIDI_CHANGE_PENDING &&
                    input_change.result != MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED;
    if (accepted) {
        requested_revision = revision;
        input_change.requested_port = port;
        input_change.result = MODULA_MIDI_CHANGE_PENDING;
        InterlockedExchange(&change_pending, 1);
    }
    ReleaseSRWLockExclusive(&inputs_lock);
    if (accepted) PostThreadMessage(worker_id, WM_NULL, 0, 0);
    return accepted;
}

bool win_midi_read_input_change(modula_midi_change_status *status, modula_midi_inputs *inputs) {
    if (!status || !TryAcquireSRWLockShared(&inputs_lock)) return false;
    *status = input_change;
    LONG session = read_counter(&running);
    status->ready = (session & SESSION_READY) != 0;
    if (status->active_port >= 0)
        status->active_state = (session & INPUT_ACTIVE) ||
                               (status->ready && status->result == MODULA_MIDI_CHANGE_PENDING)
                               ? MODULA_MIDI_ACTIVE : MODULA_MIDI_UNAVAILABLE;
    if (inputs && inputs->revision != published_inputs.revision) *inputs = published_inputs;
    ReleaseSRWLockShared(&inputs_lock);
    return true;
}

bool win_midi_has_rx_wake(void) {
    return rx_pending != NULL;
}

void win_midi_quiesce(void) {
    AcquireSRWLockExclusive(&inputs_lock);
    InterlockedExchange(&running, 0);
    cancel_input_change();
    ReleaseSRWLockExclusive(&inputs_lock);
}

void win_midi_request_stop(void) {
    win_midi_quiesce();
    if (worker && !InterlockedExchange(&stop_requested, 1) && !SetEvent(stop))
        report_midi_error("MIDI stop signal", GetLastError());
}

static bool close_session_handle(HANDLE *handle) {
    if (!*handle) return true;
    if (!CloseHandle(*handle)) {
        report_midi_error("MIDI session handle close", GetLastError());
        return false;
    }
    *handle = NULL;
    return true;
}

bool win_midi_finish_stop(void) {
    if (worker) {
        if (!read_counter(&ports_released) || WaitForSingleObject(worker, 0) != WAIT_OBJECT_0)
            return false;
        if (!close_session_handle(&worker)) return false;
    }
    bool closed = close_session_handle(&stop);
    if (!close_session_handle(&ready)) closed = false;
    if (!close_session_handle(&rx_pending)) closed = false;
    clear(&rx);
    clear(&tx);
    // running is zero and clear joined any in-flight producer critical
    // section, so no producer can signal this handle after closing it.
    if (!close_session_handle(&tx_pending)) closed = false;
    return closed;
}

bool win_midi_send(const uint8_t *bytes, size_t length) {
    if (!(read_counter(&running) & OUTPUT_ACTIVE) || !valid(bytes, length)) return false;
    win_midi_message message = { .length = length };
    for (size_t i = 0; i < length; ++i) message.bytes[i] = bytes[i];
    if (push(&tx, &message)) return true;
    InterlockedIncrement(&output_dropped);
    return false;
}

win_midi_input win_midi_receive(win_midi_message *message) {
    return message ? pop(&rx, message) : WIN_MIDI_EMPTY;
}

DWORD win_midi_wait_rx_or_control(HANDLE shutdown, volatile LONG *shutdown_requested, HANDLE control) {
    enum { FAILURE_CHECK_MS = 250 };
    HANDLE events[] = { shutdown, rx_pending, control };
    if (read_counter(shutdown_requested)) return WAIT_OBJECT_0;
    // The bounded timeout detects failed SetEvent calls, including shutdown.
    // Normal delivery is driven exclusively by rx_pending.
    DWORD wait = WaitForMultipleObjects(control ? 3 : 2, events, FALSE, FAILURE_CHECK_MS);
    if (wait == WAIT_OBJECT_0 || read_counter(shutdown_requested)) return WAIT_OBJECT_0;
    LONG error = read_counter(&rx_notification_error);
    if (error) {
        SetLastError((DWORD)error);
        return WAIT_FAILED;
    }
    return wait;
}

DWORD win_midi_wait_rx(HANDLE shutdown, volatile LONG *shutdown_requested) {
    return win_midi_wait_rx_or_control(shutdown, shutdown_requested, NULL);
}

void tulip_win_midi_drain(void) {
    enum { INPUT_BATCH_SIZE = 64 };
    win_midi_message message;
    for (unsigned i = 0; i < INPUT_BATCH_SIZE; ++i) {
        win_midi_input input = win_midi_receive(&message);
        if (input == WIN_MIDI_EMPTY || read_counter(&rx_notification_error)) return;
        if (input == WIN_MIDI_INPUT_CHANGING) {
            tulip_win_midi_release_notes();
            InterlockedExchange(&release_applied, 1);
            PostThreadMessage(worker_id, WM_NULL, 0, 0);
        } else if (input == WIN_MIDI_INPUT_LOST) tulip_win_midi_release_notes();
        else tulip_win_midi_route(message.bytes, message.length);
    }
}

win_midi_stats win_midi_get_stats(void) {
    return (win_midi_stats){ read_counter(&input_dropped), read_counter(&output_dropped),
                             read_counter(&output_sent), read_counter(&errors) };
}
