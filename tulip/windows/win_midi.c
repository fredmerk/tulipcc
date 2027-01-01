/* SPDX-License-Identifier: MIT */
#ifndef WINVER
#define WINVER 0x0602
#endif
#include "win_midi.h"
#include "../shared/modula/midi_short.h"
#include <cfgmgr32.h>

#include <windows.h>
#include <mmsystem.h>
#include <mmddk.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

enum { QUEUE_SIZE = 256, BATCH_SIZE = 32 };
enum { SESSION_READY = 1, INPUT_ACTIVE = 2, OUTPUT_ACTIVE = 4, SESSION_STARTING = 8 };
enum { STOP_CHECK_MS = 250, CLOSE_FENCE_MS = 5000, INPUT_INTERFACE_CHARS = MIDI_ID_UNITS };
enum { WM_MIDI_ADMIT_INPUT = WM_APP + 1, WM_MIDI_FENCE };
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
// inputs_lock protects acknowledged choices. The writer borrows only the snapshot
// and the immutable store pointer until the storage owner takes completion.
static const preset_store *settings_store;
static midi_preferences preferences;
static HANDLE settings_wake;
static bool restore_once, explicit_input;

static void settings_changed(void) {
    preferences.pending = true;
    if (settings_wake) SetEvent(settings_wake);
}

uint8_t win_midi_load_settings(const preset_store *store, HANDLE wake) {
    midi_settings initial;
    preset_result result = midi_settings_load(store, &initial);
    if (initial.r11_source || (initial.label[0] && !MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, initial.label, -1, NULL, 0))) {
        initial = (midi_settings){.channel = MODULA_MIDI_DEFAULT_CHANNEL};
        result = PRESET_CORRUPT;
    }
    AcquireSRWLockExclusive(&inputs_lock);
    settings_store = store;
    settings_wake = wake;
    preferences.current = initial;
    preferences.failed = result == PRESET_IO;
    strcpy(input_change.preferred, preferences.current.label);
    restore_once = preferences.current.id[0] && input_id < 0 && discovery_enabled;
    if (restore_once) InterlockedExchange(&refresh_requested, 1);
    ReleaseSRWLockExclusive(&inputs_lock);
    if (worker && initial.id[0] && input_id < 0) PostThreadMessage(worker_id, WM_NULL, 0, 0);
    return initial.channel;
}

void win_midi_ack_channel(uint8_t channel) {
    AcquireSRWLockExclusive(&inputs_lock);
    if (settings_store && preferences.current.channel != channel) {
        preferences.current.channel = channel;
        settings_changed();
    }
    ReleaseSRWLockExclusive(&inputs_lock);
}

bool win_midi_settings_enabled(void) {
    return settings_store != NULL;
}

bool win_midi_stage_settings(void) {
    AcquireSRWLockExclusive(&inputs_lock);
    bool stage = midi_preferences_stage(&preferences);
    ReleaseSRWLockExclusive(&inputs_lock);
    return stage;
}

void win_midi_write_settings(void) {
    preferences.ok = midi_settings_write(settings_store, &preferences.snapshot);
    if (!preferences.ok) fprintf(stderr, "MIDI settings write failed\n");
}

void win_midi_finish_settings(void) {
    AcquireSRWLockExclusive(&inputs_lock);
    midi_preferences_complete(&preferences);
    ReleaseSRWLockExclusive(&inputs_lock);
}

static volatile LONG received, rx_errors, tx_errors, disconnects;
// Protected by rx.lock. The marker orders even same-tick CALLBACK_THREAD
// messages already posted, or dequeued but not yet copied into RX.
static DWORD fence, admitted;
static volatile LONG retry_marker;
static bool (*held)(void);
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
    InterlockedIncrement(&rx_errors);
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

static bool musical(const win_midi_message *m) {
#ifdef MODULA_PRODUCT
    /* The previous instrument owns every queued event, including CC and PC. */
    (void)m;
    return true;
#else
    unsigned command = m->bytes[0] & 0xf0;
    return command == 0x90 || command == 0x80 || (command == 0xb0 && m->bytes[1] == 64);
#endif
}

static void post_marker(void) {
    InterlockedExchange(&retry_marker, !PostThreadMessage(worker_id, WM_MIDI_FENCE, fence, 0));
}

void win_midi_fence_notes(void (*request)(void), bool (*pending)(void)) {
    AcquireSRWLockExclusive(&rx.lock);
    request();
    held = pending;
    // PANIC subsumes a previous overflow release. Discard its invalid
    // backlog here so the later loss pop cannot eat a post-marker note.
    if (rx.input_lost && (read_counter(&running) & INPUT_ACTIVE)) {
        rx.count = 0;
        rx.input_lost = false;
    }
    unsigned kept = 0;
    for (unsigned i = 0; i < rx.count; ++i) {
        win_midi_message m = rx.items[(rx.head + i) % QUEUE_SIZE];
        if (!musical(&m)) rx.items[(rx.head + kept++) % QUEUE_SIZE] = m;
    }
    rx.count = kept;
    if (rx_pending && !kept && !rx.input_changing && !rx.input_lost && !ResetEvent(rx_pending))
        rx_notification_failed();
    if (worker && rx_pending) {
        ++fence;
        post_marker();
    }
    ReleaseSRWLockExclusive(&rx.lock);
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
    if (receiving && active && admitted != fence && musical(message)) {
        ReleaseSRWLockExclusive(&queue->lock);
        return false;
    }
    bool notify = receiving && active && !queue->count && !queue->input_lost;
    bool accepted = active && queue->count < QUEUE_SIZE;
    if (accepted) {
        queue->items[(queue->head + queue->count) % QUEUE_SIZE] = *message;
#ifdef WIN_MIDI_BASELINE
        queue->items[(queue->head + queue->count) % QUEUE_SIZE].enqueue_ticks = baseline_now();
#endif
        ++queue->count;
        if (receiving) InterlockedIncrement(&received);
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
    if (queue == &rx && held && held()) {
        ReleaseSRWLockExclusive(&queue->lock);
        return WIN_MIDI_EMPTY;
    }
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
        name[0] && !name[bytes / sizeof(WCHAR) - 1] &&
        wcslen(name) + 1 == bytes / sizeof(WCHAR) &&
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name, -1, NULL, 0, NULL, NULL)) return true;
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
        InterlockedIncrement(&disconnects);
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

static bool unique_input(const input_scan *scan, int port);

// A scan may change availability, never the preference. Only the initial
// lookup may request an automatic switch, using the same revalidation path.
#ifdef MODULA_PRODUCT
#include "product.h"
static bool modular_restore;
static void discard_marker(void) {}
bool win_module_capture(bool enable) {
    AcquireSRWLockShared(&inputs_lock);
    bool ok=!enable || (!modular_restore && (read_counter(&running)&INPUT_ACTIVE) &&
        !read_counter(&change_pending) && !read_counter(&rx_notification_error));
    ReleaseSRWLockShared(&inputs_lock);
    win_midi_fence_notes(discard_marker,NULL);
    return ok;
}
void win_capture_poll(void) {
    if (!(read_counter(&running)&INPUT_ACTIVE) || read_counter(&change_pending) ||
        read_counter(&rx_notification_error)) {
        mx_learn_lost();
        return;
    }
    for (int i=0;i<64;i++) {
        win_midi_message m;
        win_midi_input kind=win_midi_receive(&m);
        if (kind==WIN_MIDI_EMPTY) break;
        if (kind!=WIN_MIDI_MESSAGE) {
            if (kind==WIN_MIDI_INPUT_CHANGING) {
                InterlockedExchange(&release_applied,1);
                PostThreadMessage(worker_id,WM_NULL,0,0);
            }
            mx_learn_lost();
            return;
        }
        mx_learn_input(m.bytes,m.length,true);
    }
}
void win_module_route(midi_settings *s, bool restore) {
    AcquireSRWLockExclusive(&inputs_lock);
    if (restore) {
        preferences.current=*s;
        strcpy(input_change.preferred,s->label);
        restore_once=modular_restore=discovery_enabled;
        InterlockedExchange(&refresh_requested,1);
    } else *s=preferences.current;
    ReleaseSRWLockExclusive(&inputs_lock);
    if (restore) {
        win_midi_request_channel(s->channel);
        if (worker) PostThreadMessage(worker_id,WM_NULL,0,0);
    } else s->channel=win_midi_channel();
}
#endif
static void match_preference(input_scan *scan) {
    int match = -1;
    for (unsigned i = 0; i < scan->catalog.total && i < MODULA_MIDI_INPUT_LIMIT; ++i) {
        if (!(scan->catalog.blocked & (UINT32_C(1) << i)) && preferences.current.id[0] &&
                 CompareStringOrdinal(preferences.current.id, -1, scan->interfaces[i], -1, TRUE) == CSTR_EQUAL)
            match = (int)i;
    }
    input_change.preferred_available = match >= 0;
    if (!restore_once) return;
    restore_once = false;
#ifdef MODULA_PRODUCT
    if (modular_restore) {
        modular_restore=false;
        if (!win_midi_is_ready() || input_change.result==MODULA_MIDI_CHANGE_PENDING ||
            input_change.result==MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED) return;
        if (match<0 && input_change.active_port<0) return;
    } else
#endif
    if (match < 0 || !win_midi_is_ready() || input_change.result != MODULA_MIDI_CHANGE_IDLE) return;
    requested_revision = scan->catalog.revision;
    input_change.requested_port = match;
    input_change.result = MODULA_MIDI_CHANGE_PENDING;
    InterlockedExchange(&change_pending, 1);
}

static void publish_inputs(input_scan *scan) {
    if (++inputs_revision == 0) ++inputs_revision;
    scan->catalog.revision = inputs_revision;
    if (!(read_counter(&running) & INPUT_ACTIVE) && input_change.active_port < 0)
        scan->catalog.active_name[0] = 0;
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
    if (opened_input && !scan->catalog.active_name[0] &&
        !input_name((UINT_PTR)opened_input, scan->catalog.active_name))
        scan->catalog.active_name[0] = 0;
    scan->catalog.blocked = 0;
    for (unsigned i = 0; i < scan->catalog.total && i < MODULA_MIDI_INPUT_LIMIT; ++i)
        if (!unique_input(scan, i)) scan->catalog.blocked |= UINT32_C(1) << i;
    AcquireSRWLockExclusive(&inputs_lock);
    publish_inputs(scan);
    match_preference(scan);
    InterlockedExchange(&refresh_requested, 0);
    ReleaseSRWLockExclusive(&inputs_lock);
    scan->counting_done = false;
}

typedef enum {
    CHANGE_IDLE, CHANGE_IDENTIFY, CHANGE_RELEASE, CHANGE_STOP, CHANGE_RESET,
    CHANGE_CLOSE, CHANGE_CLOSE_FENCE, CHANGE_OPEN, CHANGE_VERIFY, CHANGE_START, CHANGE_ADMIT
} change_phase;

typedef struct {
    change_phase phase;
    int port;
    unsigned identity_index;
    ULONGLONG close_started;
    modula_midi_change_result result;
} input_switch;

static WCHAR watched_interface[INPUT_INTERFACE_CHARS];

static void finish_change_locked(input_switch *change, modula_midi_change_result result) {
    if (input_change.result == MODULA_MIDI_CHANGE_PENDING) {
        if (result == MODULA_MIDI_CHANGE_APPLIED && settings_store && explicit_input) {
            const WCHAR *id = change->port < 0 ? L"" : watched_interface;
            if (CompareStringOrdinal(id, -1, preferences.current.id, -1, TRUE) != CSTR_EQUAL) {
                memset(preferences.current.id, 0, sizeof(preferences.current.id));
                wcscpy(preferences.current.id, id);
                strcpy(preferences.current.label, change->port < 0 ? "" : published_inputs.active_name);
                strcpy(input_change.preferred, preferences.current.label);
                settings_changed();
            }
            input_change.preferred_available = change->port >= 0;
        } else if (!explicit_input && result != MODULA_MIDI_CHANGE_APPLIED) {
            input_change.preferred_available = false;
        }
        input_change.result = result;
    }
    explicit_input = false;
    InterlockedExchange(&change_pending, 0);
    change->phase = CHANGE_IDLE;
}

static void finish_input_change(input_switch *change, modula_midi_change_result result) {
    AcquireSRWLockExclusive(&inputs_lock);
    finish_change_locked(change, result);
    ReleaseSRWLockExclusive(&inputs_lock);
}

static bool unique_input(const input_scan *scan, int port) {
    if (scan->catalog.total > MODULA_MIDI_INPUT_LIMIT ||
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

/* Caller holds inputs_lock. Revocation and readback describe the same cutover. */
static void revoke_input(void) {
    gate_input();
    input_change.preferred_available = false;
    input_change.active_port = -1;
    input_change.active_revision = 0;
    published_inputs.active_name[0] = 0;
}

static void begin_retirement(input_switch *change) {
    AcquireSRWLockExclusive(&inputs_lock);
    if (read_counter(&running) & INPUT_ACTIVE) revoke_input();
    change->phase = CHANGE_RELEASE;
    ReleaseSRWLockExclusive(&inputs_lock);
}

/* One immutable interface per registration. Only the worker registers and
 * unregisters. Successful unregister joins callbacks before storage reuse. */
static HCMNOTIFICATION removal_watch;
static volatile LONG removed;

static DWORD CALLBACK input_notification(HCMNOTIFICATION watch, void *context,
                                         CM_NOTIFY_ACTION action, PCM_NOTIFY_EVENT_DATA data,
                                         DWORD size) {
    (void)watch;
    (void)context;
    size_t offset = offsetof(CM_NOTIFY_EVENT_DATA, u.DeviceInterface.SymbolicLink);
    if (action != CM_NOTIFY_ACTION_DEVICEINTERFACEREMOVAL || !data || size <= offset ||
        data->FilterType != CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE) return ERROR_SUCCESS;
    const WCHAR *path = data->u.DeviceInterface.SymbolicLink;
    size_t length = wcslen(watched_interface);
    if ((size - offset) / sizeof(WCHAR) <= length || path[length] ||
        CompareStringOrdinal(path, (int)length, watched_interface, (int)length, TRUE) != CSTR_EQUAL)
        return ERROR_SUCCESS;

    /* No worker-owned scan, driver call or AMY access here. Gate before
     * waking the owner even when the worker is blocked in another call. */
    AcquireSRWLockExclusive(&inputs_lock);
    InterlockedExchange(&removed, 1);
    if (read_counter(&running) & INPUT_ACTIVE) {
        InterlockedIncrement(&disconnects);
        revoke_input();
        if (!read_counter(&change_pending)) {
            input_change.requested_port = -1;
            input_change.result = MODULA_MIDI_CHANGE_PENDING;
            InterlockedExchange(&change_pending, 1);
        }
    }
    ReleaseSRWLockExclusive(&inputs_lock);
    PostThreadMessage(worker_id, WM_NULL, 0, 0);
    return ERROR_SUCCESS;
}

static bool watch_input(const WCHAR *path) {
    CM_NOTIFY_FILTER filter = {0};
    filter.cbSize = sizeof(filter);
    filter.FilterType = CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
    filter.Flags = CM_NOTIFY_FILTER_FLAG_ALL_INTERFACE_CLASSES;
    wcscpy(watched_interface, path);
    InterlockedExchange(&removed, 0);
    HCMNOTIFICATION watch = NULL;
    CONFIGRET result = CM_Register_Notification(&filter, NULL, input_notification, &watch);
    if (result != CR_SUCCESS) {
        report_midi_error("MIDI removal registration", result);
        return false;
    }
    removal_watch = watch;
    return true;
}

static bool unwatch_input(void) {
    if (!removal_watch) return true;
    CONFIGRET result = CM_Unregister_Notification(removal_watch);
    if (result != CR_SUCCESS) {
        report_midi_error("MIDI removal unregister", result);
        return false;
    }
    removal_watch = NULL;
    InterlockedExchange(&removed, 0);
    return true;
}

static void after_retirement(input_switch *change, input_scan *scan) {
    if (!unwatch_input()) change->result = MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED;
    scan->catalog.active_name[0] = 0;
    if (change->result == MODULA_MIDI_CHANGE_APPLIED && change->port >= 0) {
        change->phase = CHANGE_OPEN;
        return;
    }
    AcquireSRWLockExclusive(&inputs_lock);
    if (!scan->counting_done && change->phase != CHANGE_OPEN) publish_inputs(scan);
    finish_change_locked(change, change->result);
    ReleaseSRWLockExclusive(&inputs_lock);
}

static void observe_input_close(input_switch *change, input_scan *scan, HMIDIIN *input, HMIDIIN closed) {
    if (!closed || closed != *input) return;
    *input = NULL;
    switch (change->phase) {
        case CHANGE_STOP:
        case CHANGE_RESET:
        case CHANGE_CLOSE:
        case CHANGE_CLOSE_FENCE:
            after_retirement(change, scan);
            return;
        case CHANGE_VERIFY:
        case CHANGE_START:
        case CHANGE_ADMIT:
            change->result = MODULA_MIDI_CHANGE_DRIVER_FAILED;
            after_retirement(change, scan);
            return;
        default:
            break;
    }
    /* An unsolicited close can race a removal or a pending selection.
     * Fence the old session before unregistering, even if the join stalls. */
    AcquireSRWLockExclusive(&inputs_lock);
    if (read_counter(&running) & INPUT_ACTIVE) {
        InterlockedIncrement(&disconnects);
        revoke_input();
    }
    if (win_midi_is_ready() && input_change.result != MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED) {
        input_change.requested_port = -1;
        input_change.result = MODULA_MIDI_CHANGE_PENDING;
        InterlockedExchange(&change_pending, 1);
        change->result = MODULA_MIDI_CHANGE_DISCONNECTED;
        change->phase = CHANGE_RELEASE;
    }
    ReleaseSRWLockExclusive(&inputs_lock);
}

/* The admission message orders activation after the new input's early traffic. */
static void admit_input(input_switch *change, input_scan *scan) {
    AcquireSRWLockExclusive(&inputs_lock);
    AcquireSRWLockExclusive(&rx.lock);
    if (read_counter(&removed)) {
        change->result = MODULA_MIDI_CHANGE_DISCONNECTED;
        change->phase = CHANGE_STOP;
    } else if ((read_counter(&running) & SESSION_READY) && !read_counter(&rx_notification_error)) {
        input_change.active_port = change->port;
        strcpy(scan->catalog.active_name, scan->catalog.names[change->port]);
        publish_inputs(scan);
        input_change.active_revision = scan->catalog.revision;
        InterlockedOr(&running, INPUT_ACTIVE);
        finish_change_locked(change, MODULA_MIDI_CHANGE_APPLIED);
    }
    ReleaseSRWLockExclusive(&rx.lock);
    ReleaseSRWLockExclusive(&inputs_lock);
}

/* A removal can race a blocked count or identity query. Keep the pending
 * retirement even when validation of the requested selection fails. */
static void reject_stale_selection(input_switch *change) {
    AcquireSRWLockExclusive(&inputs_lock);
    if (read_counter(&removed)) {
        change->result = MODULA_MIDI_CHANGE_DISCONNECTED;
        change->phase = CHANGE_RELEASE;
    } else {
        finish_change_locked(change, MODULA_MIDI_CHANGE_STALE);
    }
    ReleaseSRWLockExclusive(&inputs_lock);
}

static void switch_input_step(input_switch *change, input_scan *scan, HMIDIIN *input) {
    if (!read_counter(&change_pending)) return;
    if (read_counter(&removed)) {
        if (change->phase == CHANGE_IDLE || change->phase == CHANGE_IDENTIFY) {
            change->result = MODULA_MIDI_CHANGE_DISCONNECTED;
            change->phase = CHANGE_RELEASE;
        } else if (change->phase == CHANGE_VERIFY || change->phase == CHANGE_START) {
            change->result = MODULA_MIDI_CHANGE_DISCONNECTED;
            change->phase = CHANGE_STOP;
        }
    }
    switch (change->phase) {
        case CHANGE_IDLE: {
            AcquireSRWLockShared(&inputs_lock);
            change->port = input_change.requested_port;
            uint32_t revision = requested_revision;
            ReleaseSRWLockShared(&inputs_lock);
            change->result = MODULA_MIDI_CHANGE_APPLIED;
            if (change->port < 0) {
                begin_retirement(change);
            } else if (scan->counting_done || !revision || scan->catalog.revision != revision ||
                       !unique_input(scan, change->port) ||
                       win_midi_device_count(true) != scan->catalog.total) {
                reject_stale_selection(change);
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
            if (read_counter(&removed) || wcscmp(current, scan->interfaces[index]))
                reject_stale_selection(change);
            else if (change->identity_index == scan->catalog.total)
                begin_retirement(change);
            break;
        }
        case CHANGE_RELEASE:
            if (read_counter(&rx_notification_error)) {
                finish_input_change(change, MODULA_MIDI_CHANGE_DRIVER_FAILED);
            } else if (read_counter(&release_applied)) {
                if (*input) change->phase = CHANGE_STOP;
                else after_retirement(change, scan);
            }
            break;
        case CHANGE_STOP:
            checked("midiInStop (input change)", midiInStop(*input));
            change->phase = CHANGE_RESET;
            break;
        case CHANGE_RESET:
            checked("midiInReset (input change)", midiInReset(*input));
            change->phase = CHANGE_CLOSE;
            break;
        case CHANGE_CLOSE:
            if (checked("midiInClose (input change)", midiInClose(*input))) {
                change->close_started = GetTickCount64();
                change->phase = CHANGE_CLOSE_FENCE;
            } else {
                finish_input_change(change, MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED);
            }
            break;
        case CHANGE_CLOSE_FENCE:
            if (GetTickCount64() - change->close_started >= CLOSE_FENCE_MS) {
                report_midi_error("MIDI input close notification", ERROR_TIMEOUT);
                *input = NULL; // Close succeeded. Never use this handle again.
                finish_input_change(change, MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED);
            }
            break;
        case CHANGE_OPEN:
            if (!watch_input(scan->interfaces[change->port])) {
                finish_input_change(change, MODULA_MIDI_CHANGE_DRIVER_FAILED);
            } else if (!revalidate_input(scan, change->port) || read_counter(&removed)) {
                change->result = MODULA_MIDI_CHANGE_STALE;
                after_retirement(change, scan);
            } else if (win_midi_is_ready()) {
                HMIDIIN opened = NULL;
                if (checked("midiInOpen (input change)", midiInOpen(&opened, change->port,
                            worker_id, 0, CALLBACK_THREAD))) {
                    *input = opened;
                    change->phase = CHANGE_VERIFY;
                } else {
                    change->result = MODULA_MIDI_CHANGE_DRIVER_FAILED;
                    after_retirement(change, scan);
                }
            }
            break;
        case CHANGE_VERIFY: {
            char name[WIN_MIDI_DEVICE_NAME_BYTES];
            if (!revalidate_input(scan, change->port) ||
                !input_name((UINT_PTR)*input, name) || strcmp(name, scan->catalog.names[change->port])) {
                change->result = MODULA_MIDI_CHANGE_STALE;
                change->phase = CHANGE_STOP;
            } else {
                change->phase = CHANGE_START;
            }
            break;
        }
        case CHANGE_START:
            if (!checked("midiInStart (input change)", midiInStart(*input))) {
                change->result = MODULA_MIDI_CHANGE_DRIVER_FAILED;
            } else if (!win_midi_is_ready()) {
                break;
            } else if (!revalidate_input(scan, change->port)) {
                change->result = MODULA_MIDI_CHANGE_STALE;
            } else if (PostThreadMessage(worker_id, WM_MIDI_ADMIT_INPUT, 0, 0)) {
                change->phase = CHANGE_ADMIT;
                break;
            } else {
                report_midi_error("MIDI input admission", GetLastError());
                change->result = MODULA_MIDI_CHANGE_DRIVER_FAILED;
            }
            change->phase = CHANGE_STOP;
            break;
        case CHANGE_ADMIT:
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
    input_scan scan = {0};
    PeekMessage(&event, NULL, 0, 0, PM_NOREMOVE); /* create thread message queue */
    bool ok = read_counter(&running) == SESSION_STARTING;
    if (ok && output_id >= 0)
        ok = checked("midiOutOpen", midiOutOpen(&output, output_id, 0, 0, CALLBACK_NULL));
    if (ok && input_id >= 0 && read_counter(&running) == SESSION_STARTING) {
        WCHAR identity[INPUT_INTERFACE_CHARS];
        if (input_interface(input_id, identity))
            ok = watch_input(identity);
        else
            fprintf(stderr, "MIDI input has no interface identity for removal monitoring\n");
        ok = ok && read_counter(&running) == SESSION_STARTING &&
             checked("midiInOpen", midiInOpen(&input, input_id, GetCurrentThreadId(), 0, CALLBACK_THREAD));
        if (ok && read_counter(&running) == SESSION_STARTING)
            ok = checked("midiInStart", midiInStart(input));
        if (ok && removal_watch && read_counter(&running) == SESSION_STARTING) {
            WCHAR current[INPUT_INTERFACE_CHARS];
            ok = input_interface(input_id, current) && !wcscmp(current, watched_interface);
        }
    }
    AcquireSRWLockExclusive(&inputs_lock);
    if (read_counter(&removed)) ok = false;
    LONG active = SESSION_READY | (input_id >= 0 ? INPUT_ACTIVE : 0) |
                  (output_id >= 0 ? OUTPUT_ACTIVE : 0);
    bool started = InterlockedCompareExchange(&running, ok ? active : 0,
                                               SESSION_STARTING) == SESSION_STARTING && ok;
    ReleaseSRWLockExclusive(&inputs_lock);
    if (!SetEvent(ready)) {
        DWORD error = GetLastError();
        InterlockedExchange(&running, 0);
        report_midi_error("MIDI worker ready signal", error);
        started = false;
    }

    HANDLE events[] = { stop, output ? tx_pending : NULL };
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
        // A bounded timeout detects failed wake signals. Scans and changes
        // advance after the regular bounded RX and TX batches.
        bool switching = read_counter(&change_pending);
        bool refresh = !switching && discovery_enabled && read_counter(&refresh_requested);
        bool advance = switching && change.phase != CHANGE_CLOSE_FENCE &&
                       change.phase != CHANGE_ADMIT &&
                       (change.phase != CHANGE_RELEASE || read_counter(&release_applied) ||
                        read_counter(&rx_notification_error));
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
        if (read_counter(&retry_marker)) {
            AcquireSRWLockExclusive(&rx.lock);
            if (read_counter(&retry_marker)) post_marker();
            ReleaseSRWLockExclusive(&rx.lock);
        }
#ifdef WIN_MIDI_BASELINE
        ++worker_wakes;
        if (wait == WAIT_TIMEOUT) ++worker_timeouts;
#endif
        if ((wait == WAIT_TIMEOUT && !refresh && !switching) || read_counter(&tx_notification_error)) continue;
        for (unsigned i = 0; i < BATCH_SIZE && PeekMessage(&event, NULL, 0, 0, PM_REMOVE); ++i) {
            if (event.message == WM_MIDI_FENCE) {
                AcquireSRWLockExclusive(&rx.lock);
                admitted = (DWORD)event.wParam;
                ReleaseSRWLockExclusive(&rx.lock);
                continue;
            }
            if (event.message == MM_MIM_CLOSE) {
                observe_input_close(&change, &scan, &input, (HMIDIIN)event.wParam);
                continue;
            }
            if (change.phase == CHANGE_ADMIT && event.message == WM_MIDI_ADMIT_INPUT)
                admit_input(&change, &scan);
            if (!input || (HMIDIIN)event.wParam != input) continue;
            if (event.message == MM_MIM_ERROR && (read_counter(&running) & INPUT_ACTIVE)) {
                InterlockedIncrement(&errors);
                InterlockedIncrement(&rx_errors);
            }
            if (event.message != MM_MIM_DATA) continue;
            DWORD packed = (DWORD)event.lParam;
            win_midi_message message = {
                .timestamp_ms = event.time,
                .bytes = { packed & 255, (packed >> 8) & 255, (packed >> 16) & 255 },
                .length = modula_midi_short_length(packed & 255)
            };
            if (modula_midi_short_valid(message.bytes, message.length)) push(&rx, &message);
        }
        win_midi_message message;
        for (unsigned i = 0; i < BATCH_SIZE && output && pop(&tx, &message) == WIN_MIDI_MESSAGE; ++i) {
            DWORD packed = message.bytes[0] | ((DWORD)message.bytes[1] << 8) | ((DWORD)message.bytes[2] << 16);
#ifdef WIN_MIDI_BASELINE
            baseline_sample(&tx_baseline, message.enqueue_ticks);
#endif
            if (midiOutShortMsg(output, packed)) {
                InterlockedIncrement(&errors);
                InterlockedIncrement(&tx_errors);
            }
            else InterlockedIncrement(&output_sent);
        }
        if (switching && !read_counter(&stop_requested) && win_midi_is_ready() &&
            !read_counter(&tx_notification_error)) {
            switch_input_step(&change, &scan, &input);
        } else if (refresh && !read_counter(&stop_requested) && win_midi_is_ready() &&
            !read_counter(&tx_notification_error) &&
            (!input || !PeekMessage(&event, NULL, MM_MIM_DATA, MM_MIM_DATA, PM_NOREMOVE)) &&
                 (!output || WaitForSingleObject(tx_pending, 0) == WAIT_TIMEOUT)) {
            scan_inputs_step(&scan, (read_counter(&running) & INPUT_ACTIVE) ? input : NULL);
        }
    }
    bool input_closed = change.phase == CHANGE_CLOSE_FENCE || close_input(input);
    if (!unwatch_input()) input_closed = false;
    bool output_closed = true;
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
    settings_store = NULL;
    settings_wake = NULL;
    preferences = (midi_preferences){.current.channel = MODULA_MIDI_DEFAULT_CHANNEL};
    explicit_input = restore_once = false;
    published_inputs = (modula_midi_inputs){0};
    input_change = (modula_midi_change_status){ .requested_port = -1, .active_port = input };
    requested_revision = 0;
    ReleaseSRWLockExclusive(&inputs_lock);
    InterlockedExchange(&change_pending, 0);
    InterlockedExchange(&release_applied, 1);
    InterlockedExchange(&refresh_requested, discover);
    held = NULL;
    admitted = fence = 0;
    InterlockedExchange(&retry_marker, 0);
    InterlockedExchange(&received, 0);
    InterlockedExchange(&rx_errors, 0);
    InterlockedExchange(&tx_errors, 0);
    InterlockedExchange(&disconnects, 0);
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

bool win_midi_request_input(uint32_t revision, int port) {
    if (port < -1 || !TryAcquireSRWLockExclusive(&inputs_lock)) return false;
    bool accepted = discovery_enabled && win_midi_is_ready() &&
                    !read_counter(&refresh_requested) && !read_counter(&rx_notification_error) &&
                    input_change.result != MODULA_MIDI_CHANGE_PENDING &&
                    input_change.result != MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED;
    if (accepted) {
        explicit_input = true;
        restore_once = false;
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
    status->settings_failed = preferences.failed;
    LONG session = read_counter(&running);
    status->ready = (session & SESSION_READY) != 0;
    if (status->active_port >= 0)
        status->active_state = (session & INPUT_ACTIVE)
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
    if (!(read_counter(&running) & OUTPUT_ACTIVE) || !modula_midi_short_valid(bytes, length)) return false;
    win_midi_message message = { .length = length };
    for (size_t i = 0; i < length; ++i) message.bytes[i] = bytes[i];
    if (push(&tx, &message)) return true;
    InterlockedIncrement(&output_dropped);
    return false;
}

win_midi_input win_midi_receive(win_midi_message *message) {
    return message ? pop(&rx, message) : WIN_MIDI_EMPTY;
}

DWORD win_midi_wait_control(HANDLE shutdown, volatile LONG *shutdown_requested, HANDLE control, bool retry) {
    enum { FAILURE_CHECK_MS = 250 };
    HANDLE events[] = { shutdown, rx_pending, control };
    if (read_counter(shutdown_requested)) return WAIT_OBJECT_0;
    // The bounded timeout detects failed SetEvent calls, including shutdown.
    // Normal delivery is driven exclusively by rx_pending.
    DWORD wait = WaitForMultipleObjects(control ? 3 : 2, events, FALSE, retry ? 5 : FAILURE_CHECK_MS);
    if (wait == WAIT_OBJECT_0 || read_counter(shutdown_requested)) return WAIT_OBJECT_0;
    LONG error = read_counter(&rx_notification_error);
    if (error) {
        SetLastError((DWORD)error);
        return WAIT_FAILED;
    }
    return wait;
}

DWORD win_midi_wait_rx_or_control(HANDLE shutdown, volatile LONG *shutdown_requested, HANDLE control) {
    return win_midi_wait_control(shutdown, shutdown_requested, control, false);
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
        else {
#ifdef MODULA_PRODUCT
            AcquireSRWLockShared(&inputs_lock);
            bool blocked = modular_restore || input_change.result==MODULA_MIDI_CHANGE_PENDING ||
                           input_change.result==MODULA_MIDI_CHANGE_RELEASE_UNCONFIRMED;
            ReleaseSRWLockShared(&inputs_lock);
            if (blocked) continue;
#endif
            tulip_win_midi_route(message.bytes, message.length);
        }
    }
}

win_midi_stats win_midi_get_stats(void) {
    return (win_midi_stats){ read_counter(&input_dropped), read_counter(&output_dropped),
                             read_counter(&output_sent), read_counter(&errors),
                             read_counter(&received), read_counter(&rx_errors),
                             read_counter(&tx_errors), read_counter(&disconnects) };
}
