/* SPDX-License-Identifier: MIT */
/* Link with the actual Windows Debug objects, replacing the product main.
 * GNU linker wrapping injects failures without changing AMY's allocators. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "amy.h"
#include "amy_midi.h"
#include "modula/module.h"
#include "modula/noju_presets.h"
#include "../tulip/windows/win_midi.h"

enum { MAX_TRACKED = 4096 };
static void *allocations[MAX_TRACKED];
static size_t live_allocations, allocation_attempts, mutex_attempts, live_mutexes;
static size_t fail_allocation, fail_mutex;
static bool tracking;
static bool capture_amy_malloc_site;
static unsigned fail_amy_malloc_countdown;
static void *amy_malloc_site;
static LPCRITICAL_SECTION mutexes[2];
extern uint16_t *voice_to_base_osc;

static bool capture_release_events;
static amy_event release_events[2];
static unsigned release_event_count;

void __real_amy_event_to_deltas_queue(amy_event *event, uint16_t base_osc,
                                     uint16_t oscs_per_voice, struct delta **queue);

void __wrap_amy_event_to_deltas_queue(amy_event *event, uint16_t base_osc,
                                     uint16_t oscs_per_voice, struct delta **queue) {
    if (capture_release_events) {
        assert(queue == &amy_global.delta_queue);
        assert(release_event_count < sizeof(release_events) / sizeof(release_events[0]));
        release_events[release_event_count++] = *event;
        return;
    }
    __real_amy_event_to_deltas_queue(event, base_osc, oscs_per_voice, queue);
}

void *__real_malloc(size_t size);
void __real_free(void *ptr);

void *__wrap_malloc(size_t size) {
    void *caller = __builtin_return_address(0);
    if (capture_amy_malloc_site) amy_malloc_site = caller;
    bool amy_allocation = tracking && caller == amy_malloc_site;
    if (amy_allocation && fail_amy_malloc_countdown && --fail_amy_malloc_countdown == 0) return NULL;
    if (amy_allocation && ++allocation_attempts == fail_allocation) return NULL;
    void *ptr = __real_malloc(size);
    if (amy_allocation && ptr) {
        assert(live_allocations < MAX_TRACKED);
        allocations[live_allocations++] = ptr;
    }
    return ptr;
}

void __wrap_free(void *ptr) {
    if (tracking && ptr) {
        size_t slot = 0;
        while (slot < live_allocations && allocations[slot] != ptr) ++slot;
        if (slot < live_allocations) {
            allocations[slot] = allocations[--live_allocations];
        }
    }
    __real_free(ptr);
}

/* MinGW directly references the imported Win32 function pointers. */
extern BOOL (WINAPI *__real___imp_InitializeCriticalSectionAndSpinCount)(LPCRITICAL_SECTION, DWORD);
extern void (WINAPI *__real___imp_DeleteCriticalSection)(LPCRITICAL_SECTION);

static BOOL WINAPI injected_mutex_init(LPCRITICAL_SECTION mutex, DWORD spin) {
    if (tracking && ++mutex_attempts == fail_mutex) return FALSE;
    BOOL result = __real___imp_InitializeCriticalSectionAndSpinCount(mutex, spin);
    if (tracking && result) {
        assert(live_mutexes < 2);
        mutexes[live_mutexes++] = mutex;
    }
    return result;
}

static void WINAPI tracked_mutex_delete(LPCRITICAL_SECTION mutex) {
    if (tracking) {
        for (size_t i = 0; i < live_mutexes; ++i) {
            if (mutexes[i] == mutex) {
                mutexes[i] = mutexes[--live_mutexes];
                break;
            }
        }
    }
    __real___imp_DeleteCriticalSection(mutex);
}

BOOL (WINAPI *__wrap___imp_InitializeCriticalSectionAndSpinCount)(LPCRITICAL_SECTION, DWORD) = injected_mutex_init;
void (WINAPI *__wrap___imp_DeleteCriticalSection)(LPCRITICAL_SECTION) = tracked_mutex_delete;

/* These entry points must never be reached by the offline core or by
 * a failed legacy core initialization. */
void __wrap_amy_platform_init(void) { assert(0); }
void __wrap_run_midi(void) { assert(0); }
void __wrap_miniaudio_start(void) { assert(0); }
void __wrap_transfer_init(void) { assert(0); }

static amy_config_t offline_config(void) {
    amy_config_t config = amy_default_config();
    config.audio = AMY_AUDIO_IS_NONE;
    config.midi = AMY_MIDI_IS_NONE;
    config.platform.multicore = 0;
    config.platform.multithread = 0;
    config.features.default_synths = 0;
    config.features.startup_bleep = 0;
    return config;
}

static void begin(size_t fail_alloc, size_t fail_lock) {
    assert(!tracking && !live_allocations && !live_mutexes);
    allocation_attempts = mutex_attempts = 0;
    fail_allocation = fail_alloc;
    fail_mutex = fail_lock;
    tracking = true;
}

static void assert_released(void) {
    assert(!live_allocations && !live_mutexes);
    assert(!amy_global.bus && !amy_global.volume);
    assert(!synth && !msynth && !amy_in_block && !amy_external_in_block && !amy_out_block);
    assert(!osc_to_voice && !voice_to_base_osc && !amy_global.delta_queue);
    assert(amy_core_deinit() == AMY_OK);
    tracking = false;
}

static size_t successful_cycle(amy_config_t config) {
    begin(0, 0);
    assert(amy_core_init(config) == AMY_OK);
    assert(live_mutexes == 2 && mutex_attempts == 2);
    assert(amy_core_init(config) == AMY_CORE_ERR_BUSY);
    assert(!amy_global.running);
    assert(!amy_global.config.amy_external_fopen_hook);
    assert(!amy_global.config.amy_external_fread_hook);
    assert(!amy_global.config.amy_external_fwrite_hook);
    assert(!amy_global.config.amy_external_fclose_hook);
    assert(!amy_global.config.amy_external_fseek_hook);
    size_t count = allocation_attempts;
    assert(amy_simple_fill_buffer() != NULL);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    return count;
}

static void test_failures(amy_config_t config) {
    size_t allocations_per_start = successful_cycle(config);
    for (size_t failure = 1; failure <= allocations_per_start; ++failure) {
        begin(failure, 0);
        assert(amy_start_with_core_check(config) == AMY_CORE_ERR_ALLOC);
        assert(allocation_attempts >= failure);
        amy_stop();
        assert_released();
        assert(successful_cycle(config) == allocations_per_start);
    }
    for (size_t failure = 1; failure <= 2; ++failure) {
        begin(0, failure);
        assert(amy_start_with_core_check(config) == AMY_CORE_ERR_LOCK);
        assert(mutex_attempts == failure);
        amy_stop();
        assert_released();
        successful_cycle(config);
    }
    printf("Checked core: %zu allocation failures and both mutex failures, cleanup and retry passed\n",
           allocations_per_start);
}

/* Run the real Windows recovery bridge with one active instrument. */
static void assert_midi_loss_release(void) {
    const uint32_t flags = instrument_get_flags(1);
    for (unsigned inverted = 0; inverted <= 1; ++inverted) {
        uint32_t pedal_flags = flags & ~SYNTH_FLAGS_NEGATE_PEDAL;
        if (inverted) pedal_flags |= SYNTH_FLAGS_NEGATE_PEDAL;
        instrument_set_flags(1, pedal_flags);

        release_event_count = 0;
        capture_release_events = true;
        tulip_win_midi_release_notes();
        capture_release_events = false;

        assert(release_event_count == 2);
        for (unsigned i = 0; i < release_event_count; ++i) {
            assert(release_events[i].synth == 1 && release_events[i].note_source_channel == 1);
        }
        assert(release_events[0].pedal == (inverted ? 127 : 0));
        assert(!AMY_IS_SET(release_events[0].midi_note));
        assert(!AMY_IS_SET(release_events[1].pedal));
        assert(release_events[1].midi_note == 0 && release_events[1].velocity == 0);
    }
    instrument_set_flags(1, flags);
}

static void test_juno(bool partial) {
    amy_config_t config = offline_config();
    if (partial) config.max_oscs = 30;
    begin(0, 0);
    assert(amy_core_init(config) == AMY_OK);
    assert(modula_module_count() == 1);
    assert(!strcmp(modula_module_at(0)->identifier, "juno"));
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    modula_module_result activated = modula_module_activate();
    if (partial) {
        assert(activated == MODULA_MODULE_ACTIVATE_FAILED);
    } else {
        assert(activated == MODULA_MODULE_OK);
        uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
        assert(instrument_get_num_voices(1, voices) == 6);
        unsigned total = 0;
        for (unsigned v = 0; v < 6; ++v) {
            for (unsigned prior = 0; prior < v; ++prior) assert(voices[v] != voices[prior]);
            unsigned mapped = 0;
            for (unsigned osc = 0; osc < AMY_OSCS; ++osc) {
                if (osc_to_voice[osc] == voices[v]) ++mapped;
            }
            assert(mapped == 6);
            total += mapped;
        }
        assert(total == 36);
        printf("Six Juno voices, %u oscillator assignments\n", total);

        assert(amy_simple_fill_buffer() != NULL);
        for (unsigned v = 0; v < 6; ++v) {
            uint16_t base = voice_to_base_osc[voices[v]];
            assert(synth[base] && synth[base]->wave == SINE);
            assert(synth[base]->amp_coefs[COEF_CONST] > 0.29f);
            assert(synth[base]->amp_coefs[COEF_CONST] < 0.31f);
            for (unsigned i = 1; i < 6; ++i) {
                assert(synth[base + i] && synth[base + i]->amp_coefs[COEF_CONST] == 0);
                assert(synth[base + i]->amp_coefs[COEF_VEL] == 0);
            }
        }
        struct delta *queue = amy_global.delta_queue;
        for (unsigned id = 0; id < 128; ++id) {
            amy_event event = amy_default_event();
            event.synth = 1;
            event.num_voices = 6;
            event.patch_number = id;
            amy_add_event(&event);
            assert(amy_global.delta_queue == queue);
        }
        uint16_t current[MAX_VOICES_PER_INSTRUMENT];
        assert(instrument_get_num_voices(1, current) == 6);
        assert(!memcmp(voices, current, 6 * sizeof(voices[0])));

        midi_active_channel_set(1, true);
        uint8_t msb[] = {0xb0, 0, 1}, lsb[] = {0xb0, 32, 1}, program[] = {0xc0, 0};
        int bank = instrument_bank_number(1);
        tulip_win_midi_route(msb, sizeof(msb));
        tulip_win_midi_route(lsb, sizeof(lsb));
        tulip_win_midi_route(program, sizeof(program));
        assert(instrument_bank_number(1) == bank);
        assert(amy_global.delta_queue == queue);
        uint8_t note[] = {0x90, 69, 100};
        tulip_win_midi_route(note, sizeof(note));
        bool audible = false;
        for (unsigned block = 0; block < 8; ++block) {
            const int16_t *samples = amy_simple_fill_buffer();
            assert(samples);
            for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i) {
                if (samples[i] != 0) audible = true;
            }
        }
        assert(audible);
        uint8_t pedal[] = {0xb0, 64, 127};
        release_event_count = 0;
        capture_release_events = true;
        tulip_win_midi_route(pedal, sizeof(pedal));
        capture_release_events = false;
        assert(release_event_count == 1 && release_events[0].synth == 1);
        assert(release_events[0].pedal == 127);
        assert_midi_loss_release();
        assert(modula_module_deactivate() == MODULA_MODULE_OK);
    }
    assert(!instrument_number_exists(1, NULL));
    for (unsigned osc = 0; osc < AMY_OSCS; ++osc) {
        assert(!AMY_IS_SET(osc_to_voice[osc]));
    }
    for (unsigned voice = 0; voice < config.max_voices; ++voice) {
        assert(!AMY_IS_SET(voice_to_base_osc[voice]));
    }
    // Process queued oscillator frees on the single test owner.
    assert(amy_simple_fill_buffer() != NULL);
    for (unsigned osc = 0; osc < AMY_OSCS; ++osc) assert(!synth[osc]);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    printf("Juno offline %s: all instrument and oscillator assignments released\n",
           partial ? "30-oscillator rollback" : "six-voice activation");
}

static HANDLE lock_held, lock_release;

static noju_recall_result recall(noju_preset_id id) {
    tulip_win_amy_control_lock();
    noju_recall_result result = modula_noju_recall(id);
    tulip_win_amy_control_unlock();
    return result;
}

static void render_blocks(unsigned count) {
    for (unsigned block = 0; block < count; ++block)
        assert(amy_simple_fill_buffer() != NULL);
}

static void noju_note(bool on) {
    uint8_t message[] = {on ? 0x90 : 0x80, 60, on ? 100 : 0};
    tulip_win_midi_route(message, sizeof(message));
}

static void noju_pedal(bool down) {
    uint8_t message[] = {0xb0, 64, down ? 127 : 0};
    tulip_win_midi_route(message, sizeof(message));
}

static uint64_t noju_signature(void) {
    uint64_t signature = UINT64_C(14695981039346656037);
    bool audible = false;
    noju_note(true);
    for (unsigned block = 0; block < 96; ++block) {
        const int16_t *samples = amy_simple_fill_buffer();
        assert(samples);
        for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i) {
            audible |= samples[i] != 0;
            signature = (signature ^ (uint16_t)samples[i]) * UINT64_C(1099511628211);
        }
    }
    assert(audible);
    noju_note(false);
    render_blocks(420);
    return signature;
}

static void test_noju_presets(void) {
    amy_config_t config = offline_config();
    config.max_memory_patches = 1;
    begin(0, 0);
    assert(amy_core_init(config) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_INACTIVE);

    /* Fail registration, then the first oscillator allocation after the
     * instrument and its two voice FIFOs were successfully allocated. */
    const unsigned allocation_failures[] = {1, 4};
    for (unsigned trial = 0; trial < 2; ++trial) {
        fail_amy_malloc_countdown = allocation_failures[trial];
        assert(modula_module_activate() == MODULA_MODULE_ACTIVATE_FAILED);
        assert(!fail_amy_malloc_countdown && !instrument_number_exists(1, NULL));
        for (unsigned i = 0; i < AMY_OSCS; ++i) assert(!AMY_IS_SET(osc_to_voice[i]) && !synth[i]);
        assert(modula_noju_current_preset() == NOJU_PRESET_NONE);
    }
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);

    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, voices) == 6);
    uint16_t bases[6];
    for (unsigned i = 0; i < 6; ++i) bases[i] = voice_to_base_osc[voices[i]];
    uint64_t signatures[4] = {noju_signature()};
    const char *names[] = {"Init", "Bass", "Pluck", "Pad"};
    for (int id = NOJU_PRESET_INIT; id <= NOJU_PRESET_PAD; ++id) {
        assert(!strcmp(modula_noju_preset_name(id), names[id - 1]));
        assert(recall(id) == NOJU_RECALL_OK);
        assert(modula_noju_current_preset() == id);
        for (unsigned i = 1; i <= 4; ++i) {
            assert(synth[bases[0] + i]->amp_coefs[COEF_CONST] == 0);
            assert(synth[bases[0] + i]->amp_coefs[COEF_VEL] == 0);
        }
        uint64_t signature = noju_signature();
        for (int prior = NOJU_PRESET_INIT; prior < id; ++prior)
            assert(signature != signatures[prior - 1]);
        signatures[id - 1] = signature;
        for (unsigned i = 0; i < 6; ++i) assert(voice_to_base_osc[voices[i]] == bases[i]);
    }
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    assert(noju_signature() == signatures[0]);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    assert(noju_signature() == signatures[0]);
    assert(recall((noju_preset_id)-1) == NOJU_RECALL_INVALID);
    assert(recall((noju_preset_id)128) == NOJU_RECALL_INVALID);
    assert(modula_noju_preset_name(NOJU_PRESET_NONE) == NULL);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);

    assert(recall(NOJU_PRESET_PLUCK) == NOJU_RECALL_OK);
    noju_note(true);
    render_blocks(160);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_BUSY);
    noju_note(false);
    render_blocks(120);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);

    noju_note(true);
    render_blocks(12);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_BUSY);
    noju_pedal(true);
    noju_note(false);
    render_blocks(100);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_BUSY);
    noju_pedal(false);
    render_blocks(2);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_BUSY);
    render_blocks(120);
    noju_pedal(true);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_BUSY);
    noju_pedal(false);
    render_blocks(2);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);

    amy_event pending = amy_default_event();
    pending.time = amy_sysclock() + 100;
    pending.osc = bases[0];
    pending.midi_note = 60;
    amy_event_to_deltas_queue(&pending, 0, 0, &amy_global.delta_queue);
    struct delta *queued = amy_global.delta_queue;
    assert(queued && recall(NOJU_PRESET_BASS) == NOJU_RECALL_BUSY);
    assert(amy_global.delta_queue == queued);
    render_blocks(80);
    assert(amy_global.delta_queue == NULL);

    amy_event reserved = amy_default_event();
    char scratch[] = "v0w0Z";
    patches_store_patch(&reserved, scratch);
    assert(AMY_IS_SET(reserved.patch_number));
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_FAILED);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);
    patches_reset_patch(reserved.patch_number);
    assert(noju_signature() == signatures[0]);

    LARGE_INTEGER frequency, start, stop;
    assert(QueryPerformanceFrequency(&frequency));
    size_t heap_attempts = allocation_attempts;
    double max_us = 0, total_us = 0;
    for (int i = 0; i < 100; ++i) {
        QueryPerformanceCounter(&start);
        assert(recall((noju_preset_id)(1 + i % 4)) == NOJU_RECALL_OK);
        QueryPerformanceCounter(&stop);
        double us = (stop.QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
        if (us > max_us) max_us = us;
        total_us += us;
    }
    assert(allocation_attempts == heap_attempts);
    printf("NOJU: four distinct renders, reproducible Init, idle guards, allocation failure and retry; "
           "100 recalls mean %.1f us, max %.1f us\n", total_us / 100, max_us);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_noju_current_preset() == NOJU_PRESET_NONE);
    render_blocks(1);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);
    assert(noju_signature() == signatures[0]);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
}

static DWORD WINAPI hold_render_lock(LPVOID arg) {
    (void)arg;
    amy_grab_render_lock();
    SetEvent(lock_held);
    assert(WaitForSingleObject(lock_release, 5000) == WAIT_OBJECT_0);
    amy_release_render_lock();
    return 0;
}

// Another thread holds the render lock, as a stalled render block would.
static HANDLE start_lock_holder(void) {
    ResetEvent(lock_held);
    ResetEvent(lock_release);
    HANDLE holder = CreateThread(NULL, 0, hold_render_lock, NULL, 0, NULL);
    assert(holder && WaitForSingleObject(lock_held, 5000) == WAIT_OBJECT_0);
    return holder;
}

static void stop_lock_holder(HANDLE holder) {
    SetEvent(lock_release);
    assert(WaitForSingleObject(holder, 5000) == WAIT_OBJECT_0);
    CloseHandle(holder);
}

static void assert_bounded_wait(ULONGLONG started) {
    ULONGLONG elapsed = GetTickCount64() - started;
    assert(elapsed >= 85 && elapsed < 1000);
}

static void test_juno_lock_contention(void) {
    lock_held = CreateEvent(NULL, TRUE, FALSE, NULL);
    lock_release = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(lock_held && lock_release);
    // Without a core there is no render lock: activation fails before using it.
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_ACTIVATE_FAILED);
    assert(modula_module_unload() == MODULA_MODULE_OK);

    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    HANDLE holder = start_lock_holder();
    ULONGLONG started = GetTickCount64();
    assert(modula_module_activate() == MODULA_MODULE_ACTIVATE_FAILED);
    assert_bounded_wait(started);
    assert(!instrument_number_exists(1, NULL));
    stop_lock_holder(holder);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(instrument_get_num_voices(1, NULL) == 6);

    holder = start_lock_holder();
    started = GetTickCount64();
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_BUSY);
    assert_bounded_wait(started);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);
    started = GetTickCount64();
    assert(modula_module_deactivate() == MODULA_MODULE_DEACTIVATE_FAILED);
    assert_bounded_wait(started);
    // Still active and retryable; nothing was released under contention.
    assert(instrument_get_num_voices(1, NULL) == 6);
    assert(modula_module_unload() == MODULA_MODULE_BAD_STATE);
    stop_lock_holder(holder);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(!instrument_number_exists(1, NULL));
    assert(amy_simple_fill_buffer() != NULL);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    CloseHandle(lock_held);
    CloseHandle(lock_release);
    puts("Juno render-lock contention: bounded activation/deactivation failure and retry passed");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    // Distinguish the production malloc_caps call site from MinGW TLS/CRT
    // bookkeeping allocations. All core heap acquisitions use this allocator.
    capture_amy_malloc_site = true;
    void *probe = malloc_caps(1, 0);
    capture_amy_malloc_site = false;
    assert(probe && amy_malloc_site);
    free(probe);
    amy_config_t config = offline_config();
    test_failures(config);
    config.max_buses = 2;
    config.platform.multicore = 1;
    test_failures(config);
    test_juno(false);
    test_juno(true);
    test_noju_presets();
    test_juno_lock_contention();
    return 0;
}
