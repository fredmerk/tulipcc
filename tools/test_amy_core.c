/* SPDX-License-Identifier: MIT */
/* Link with the actual Windows Debug objects, replacing the product main.
 * GNU linker wrapping injects failures without changing AMY's allocators. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <math.h>
#include <limits.h>
#include "amy_voice_control.h"
#include "amy.h"
#include "amy_midi.h"
#include "modula/module.h"
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"
#include "../tulip/windows/win_midi.h"
#include "../tulip/esp32s3/qualification_noju.h"

enum { MAX_TRACKED = 4096 };
static struct {
    void *pointer;
    size_t bytes;
} allocations[MAX_TRACKED];
static size_t live_allocations, allocation_attempts, mutex_attempts, live_mutexes;
static size_t live_bytes;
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
        allocations[live_allocations].pointer = ptr;
        allocations[live_allocations++].bytes = size;
        live_bytes += size;
    }
    return ptr;
}

void __wrap_free(void *ptr) {
    if (tracking && ptr) {
        size_t slot = 0;
        while (slot < live_allocations && allocations[slot].pointer != ptr) ++slot;
        if (slot < live_allocations) {
            live_bytes -= allocations[slot].bytes;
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
    assert(!live_allocations && !live_bytes && !live_mutexes);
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
        assert(!AMY_IS_SET(release_events[1].midi_note) && release_events[1].velocity == 0);
    }
    instrument_set_flags(1, flags);
}

static void test_user_pcm(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    int16_t *sample = pcm_load(3, 2048, 22050, 1, 60, 0, 0);
    uint32_t length = 0;
    assert(sample && pcm_get_sample_ram_for_preset(3, &length) == sample && length == 2048);
    for (int i = 0; i < 2048; ++i) sample[i] = (i & 32) ? 8000 : -8000;
    amy_event event = amy_default_event();
    event.osc = 0;
    event.wave = PCM;
    event.preset = 3;
    event.midi_note = 60;
    event.velocity = 1;
    amy_add_event(&event);
    bool audible = false;
    for (int block = 0; block < 8; ++block) {
        const int16_t *out = amy_simple_fill_buffer();
        assert(out);
        for (int i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i) audible |= out[i] != 0;
    }
    assert(audible);
    pcm_unload_preset(3);
    assert(!pcm_get_sample_ram_for_preset(3, &length) && !length);
    assert(amy_simple_fill_buffer()); // late render after removal
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    puts("PASS: user PCM at former ROM ID, release and late render");
}

static void test_noju_module(bool partial) {
    amy_config_t config = offline_config();
    if (partial) config.max_oscs = 30;
    begin(0, 0);
    assert(amy_core_init(config) == AMY_OK);
    assert(modula_module_count() == 1);
    assert(!strcmp(modula_module_at(0)->identifier, "noju"));
    assert(!strcmp(modula_module_at(0)->name, "NOJU"));
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    modula_module_result activated = modula_module_activate();
    if (partial) {
        assert(activated == MODULA_MODULE_ACTIVATE_FAILED);
    } else {
        assert(activated == MODULA_MODULE_OK);
        uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
        assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
        unsigned total = 0;
        for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
            for (unsigned prior = 0; prior < v; ++prior) assert(voices[v] != voices[prior]);
            unsigned mapped = 0;
            for (unsigned osc = 0; osc < AMY_OSCS; ++osc) {
                if (osc_to_voice[osc] == voices[v]) ++mapped;
            }
            assert(mapped == 6);
            total += mapped;
        }
        assert(total == 36);
        printf("Six NOJU voices, %u oscillator assignments\n", total);

        assert(amy_simple_fill_buffer() != NULL);
        for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
            uint16_t base = voice_to_base_osc[voices[v]];
            assert(synth[base] && synth[base]->wave == SINE);
            assert(synth[base]->amp_coefs[COEF_CONST] > 0.29f);
            assert(synth[base]->amp_coefs[COEF_CONST] < 0.31f);
            for (unsigned i = 1; i < 6; ++i) {
                assert(synth[base + i] && synth[base + i]->amp_coefs[COEF_CONST] == 0);
                assert(synth[base + i]->amp_coefs[COEF_VEL] == ((i == 1 || i == 5) ? 1.0f : 0.0f));
            }
        }
        struct delta *queue = amy_global.delta_queue;
        assert(!pcm_samples && !pcm_wavetable_samples);
        for (unsigned id = 0; id < 391; ++id) {
            if (id == 256 || id == 257) {
                assert(!modula_missing_patch(id));
                continue;
            }
            assert(modula_missing_patch(id));
            amy_event event = amy_default_event();
            event.volume = 0.125f; // excluded references reject the entire event
            event.synth = 1;
            event.num_voices = NOJU_VOICE_COUNT;
            event.patch_number = id;
            amy_add_event(&event);
            assert(amy_global.delta_queue == queue);
        }
        assert(!modula_missing_patch(391));
        for (unsigned id = 0; id < 392; ++id) {
            uint32_t length = 1;
            assert(!pcm_get_sample_ram_for_preset(id, &length) && length == 0);
            amy_event event = amy_default_event();
            event.wave = PCM;
            event.preset = id;
            event.velocity = 1;
            event.volume = 0.125f;
            amy_add_event(&event);
            assert(amy_global.delta_queue == queue && AMY_IS_UNSET(event.time));
        }
        uint16_t current[MAX_VOICES_PER_INSTRUMENT];
        assert(instrument_get_num_voices(1, current) == NOJU_VOICE_COUNT);
        assert(!memcmp(voices, current, NOJU_VOICE_COUNT * sizeof(voices[0])));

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
    printf("NOJU offline %s: all instrument and oscillator assignments released\n",
           partial ? "30-oscillator rollback" : "six-voice activation");
}

static HANDLE lock_held, lock_release;

static noju_recall_result recall(noju_preset_id id) {
    tulip_win_amy_control_lock();
    noju_recall_result result = modula_noju_recall(id);
    tulip_win_amy_control_unlock();
    return result;
}

static noju_parameter_result set_parameter(noju_parameter_id id, int64_t value) {
    tulip_win_amy_control_lock();
    noju_parameter_result result = modula_noju_set_parameter(id, value);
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
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    uint16_t bases[NOJU_VOICE_COUNT];
    for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i) bases[i] = voice_to_base_osc[voices[i]];
    uint64_t signatures[NOJU_FACTORY_COUNT] = {noju_signature()};
    const char *names[] = {"Init", "Bass", "Pluck", "Pad",
        "Low Tide", "Copper", "Drift Lead", "Hollow Lead", "Soft Keys", "Glass Keys",
        "Wood Pluck", "Bell Dust", "Velvet", "Air Choir", "Amber String", "Night Bloom"};
    for (unsigned slot = 0; slot < PRESET_COUNT; ++slot) {
        noju_entry entry;
        modula_noju_entry(slot, &entry);
        if (slot < NOJU_FACTORY_COUNT)
            assert(entry.status == PRESET_OK && !strcmp(entry.name, names[slot]));
        else
            assert(entry.status == PRESET_EMPTY);
        if (slot < PRESET_USER) {
            assert(modula_noju_save(slot) == PRESET_READ_ONLY);
            if (slot >= NOJU_FACTORY_COUNT) assert(modula_noju_program(slot) == NOJU_RECALL_INVALID);
        }
    }
    for (int id = NOJU_PRESET_INIT; id <= NOJU_FACTORY_COUNT; ++id) {
        assert(!strcmp(modula_noju_preset_name(id), names[id - 1]));
        assert(recall(id) == NOJU_RECALL_OK);
        assert(modula_noju_current_preset() == id);
        for (unsigned i = 1; i <= 4; ++i) {
            assert(synth[bases[0] + i]->amp_coefs[COEF_CONST] == 0);
            assert(synth[bases[0] + i]->amp_coefs[COEF_VEL] == (i == 1 ? 1.0f : 0.0f));
        }
        uint64_t signature = noju_signature();
        for (int prior = NOJU_PRESET_INIT; prior < id; ++prior)
            assert(signature != signatures[prior - 1]);
        signatures[id - 1] = signature;
        for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i)
            assert(voice_to_base_osc[voices[i]] == bases[i]);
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
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    noju_note(false);
    render_blocks(120);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);

    noju_note(true);
    render_blocks(12);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    noju_pedal(true);
    noju_note(false);
    render_blocks(100);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    noju_pedal(false);
    render_blocks(2);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    render_blocks(120);
    noju_pedal(true);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    noju_pedal(false);
    render_blocks(2);
    assert(modula_noju_current_preset() == NOJU_PRESET_BASS);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);

    amy_event pending = amy_default_event();
    pending.time = amy_sysclock() + 100;
    pending.osc = bases[0];
    pending.midi_note = 60;
    amy_event_to_deltas_queue(&pending, 0, 0, &amy_global.delta_queue);
    struct delta *queued = amy_global.delta_queue;
    assert(queued && recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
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
        assert(recall((noju_preset_id)(1 + i % NOJU_FACTORY_COUNT)) == NOJU_RECALL_OK);
        QueryPerformanceCounter(&stop);
        double us = (stop.QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
        if (us > max_us) max_us = us;
        total_us += us;
    }
    assert(allocation_attempts == heap_attempts);
    printf("NOJU: 16 distinct renders, reproducible Init, idle guards, allocation failure and retry; "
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

static DWORD WINAPI hold_engine_lock(LPVOID arg) {
    bool queue = arg != NULL;
    if (queue) amy_grab_lock();
    else amy_grab_render_lock();
    SetEvent(lock_held);
    assert(WaitForSingleObject(lock_release, 5000) == WAIT_OBJECT_0);
    if (queue) amy_release_lock();
    else amy_release_render_lock();
    return 0;
}

static HANDLE start_lock_holder(bool queue) {
    ResetEvent(lock_held);
    ResetEvent(lock_release);
    HANDLE holder = CreateThread(NULL, 0, hold_engine_lock, queue ? &lock_held : NULL, 0, NULL);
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

static void test_noju_lock_contention(void) {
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
    HANDLE holder = start_lock_holder(false);
    ULONGLONG started = GetTickCount64();
    assert(modula_module_activate() == MODULA_MODULE_ACTIVATE_FAILED);
    assert_bounded_wait(started);
    assert(!instrument_number_exists(1, NULL));
    stop_lock_holder(holder);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(instrument_get_num_voices(1, NULL) == NOJU_VOICE_COUNT);

    holder = start_lock_holder(false);
    started = GetTickCount64();
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_BUSY);
    assert_bounded_wait(started);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);
    started = GetTickCount64();
    assert(modula_module_deactivate() == MODULA_MODULE_DEACTIVATE_FAILED);
    assert_bounded_wait(started);
    // Still active and retryable; nothing was released under contention.
    assert(instrument_get_num_voices(1, NULL) == NOJU_VOICE_COUNT);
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
    puts("NOJU render-lock contention: bounded activation/deactivation failure and retry passed");
}

static void assert_parameter_target(noju_parameter_id id, unsigned expected) {
    unsigned value = 999;
    assert(modula_noju_get_parameter(id, &value) && value == expected);
}

static void stereo_energy(uint64_t energy[2]) {
    render_blocks(2); // Skip the parameter-change ramp.
    energy[0] = energy[1] = 0;
    for (unsigned block = 0; block < 6; ++block) {
        const int16_t *samples = amy_simple_fill_buffer();
        assert(samples);
        for (unsigned i = 0; i < AMY_BLOCK_SIZE; ++i) {
            for (unsigned channel = 0; channel < 2; ++channel) {
                int32_t sample = samples[2 * i + channel];
                energy[channel] += (uint64_t)(sample * sample);
            }
        }
    }
}

static void play_pan_chord(bool on) {
    const uint8_t pitches[] = {45, 52, 57, 60, 64, 69};
    _Static_assert(sizeof(pitches) == NOJU_VOICE_COUNT, "Exercise every NOJU voice");
    for (unsigned i = 0; i < sizeof(pitches); ++i) {
        uint8_t message[] = {on ? 0x90 : 0x80, pitches[i], on ? 88 : 0};
        tulip_win_midi_route(message, sizeof(message));
    }
}

static void test_noju_pan(void) {
    enum { VOICES = NOJU_VOICE_COUNT, TONE_B_OFFSET = 5 };
    const noju_parameter_id a = NOJU_PARAM_TONE_A_PAN, b = NOJU_PARAM_TONE_B_PAN;
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    unsigned inactive = 999;
    assert(!modula_noju_get_parameter(a, &inactive) && inactive == 999);
    assert(set_parameter(a, 0) == NOJU_PARAM_INACTIVE && !modula_noju_is_edited());
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert_parameter_target(a, 50);
    assert_parameter_target(b, 50);
    assert(set_parameter(a, -1) == NOJU_PARAM_INVALID && set_parameter(b, 101) == NOJU_PARAM_INVALID);
    assert(set_parameter((noju_parameter_id)0, 33) == NOJU_PARAM_INVALID);
    assert(!modula_noju_get_parameter((noju_parameter_id)99, &inactive));
    assert(!modula_noju_get_parameter(a, NULL));
    assert(!modula_noju_is_edited() && amy_global.delta_queue == NULL);

    uint16_t voices[MAX_VOICES_PER_INSTRUMENT], bases[VOICES];
    assert(instrument_get_num_voices(1, voices) == VOICES);
    for (unsigned v = 0; v < VOICES; ++v) bases[v] = voice_to_base_osc[voices[v]];
    uint16_t bad_osc = bases[VOICES - 1] + TONE_B_OFFSET;
    AMY_UNSET(osc_to_voice[bad_osc]);
    assert(set_parameter(a, 0) == NOJU_PARAM_FAILED);
    osc_to_voice[bad_osc] = voices[VOICES - 1];
    assert(amy_global.delta_queue == NULL && !modula_noju_is_edited());

    noju_note(true);
    render_blocks(40);
    uint64_t energy[2];
    const int positions[] = {0, 50, 100};
    for (unsigned i = 0; i < 3; ++i) {
        assert(amy_global.delta_queue == NULL);
        const uint16_t depth = amy_global.delta_qsize;
        const uint32_t now = amy_sysclock();
        assert(set_parameter(a, positions[i]) == NOJU_PARAM_OK);
        assert_parameter_target(a, positions[i]);
        assert_parameter_target(b, 50);
        assert(modula_noju_is_edited() == (positions[i] != 50));
        assert(amy_global.delta_qsize == depth + VOICES);
        const struct delta *entry = amy_global.delta_queue;
        for (unsigned v = 0; v < VOICES; ++v) {
            assert(entry && entry->param == PAN + COEF_CONST && entry->osc == bases[v]);
            assert(entry->time == now && entry->data.f == positions[i] / 100.0f);
            entry = entry->next;
        }
        assert(!entry);
        stereo_energy(energy);
        if (positions[i] == 0) assert(energy[0] > 0 && energy[1] == 0);
        if (positions[i] == 50) assert(energy[0] > 0 && energy[0] == energy[1]);
        if (positions[i] == 100) assert(energy[1] > 0 && energy[0] == 0);
    }
    noju_note(false);
    render_blocks(120);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    assert_parameter_target(a, 19);
    assert_parameter_target(b, 81);
    assert(!modula_noju_is_edited());

    noju_pedal(true);
    play_pan_chord(true);
    render_blocks(120);
    play_pan_chord(false);
    render_blocks(1);
    uint32_t onsets[VOICES];
    for (unsigned v = 0; v < VOICES; ++v) {
        assert(synth[bases[v]]->status == SYNTH_AUDIBLE);
        onsets[v] = synth[bases[v]]->note_on_clock;
    }
    assert(set_parameter(a, 0) == NOJU_PARAM_OK && set_parameter(b, 100) == NOJU_PARAM_OK);
    stereo_energy(energy);
    assert(energy[0] > 0 && energy[1] > 0);
    assert(set_parameter(b, 0) == NOJU_PARAM_OK);
    stereo_energy(energy);
    assert(energy[0] > 0 && energy[1] == 0);
    assert(set_parameter(a, 100) == NOJU_PARAM_OK);
    stereo_energy(energy);
    assert(energy[0] > 0 && energy[1] > 0);
    assert_parameter_target(a, 100);
    assert_parameter_target(b, 0);
    for (unsigned v = 0; v < VOICES; ++v) {
        assert(voice_to_base_osc[voices[v]] == bases[v]);
        assert(osc_to_voice[bases[v]] == voices[v]);
        assert(synth[bases[v]]->note_on_clock == onsets[v]);
        assert(!AMY_IS_SET(synth[bases[v]]->note_off_clock));
        assert(synth[bases[v]]->status == SYNTH_AUDIBLE);
        assert(synth[bases[v]]->pan_coefs[COEF_CONST] == 1.0f);
        assert(synth[bases[v] + TONE_B_OFFSET]->pan_coefs[COEF_CONST] == 0.0f);
    }
    noju_pedal(false);
    render_blocks(300);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    assert_parameter_target(a, 50);
    assert_parameter_target(b, 50);
    assert(!modula_noju_is_edited());

    uint32_t now = amy_sysclock();
    struct delta earlier = {.osc = bases[0] + TONE_B_OFFSET,
                            .param = PAN + COEF_CONST, .time = now, .data.f = 0.25f};
    struct delta later = {.osc = bases[0] + 1,
                          .param = PAN + COEF_CONST, .time = now + 50, .data.f = 0.75f};
    add_delta_to_queue(&earlier, &amy_global.delta_queue);
    add_delta_to_queue(&later, &amy_global.delta_queue);
    const struct delta *before = amy_global.delta_queue;
    const struct delta *after = before->next;
    assert(set_parameter(b, 75) == NOJU_PARAM_OK);
    assert(amy_global.delta_queue == before && before->next != after);
    render_blocks(1);
    assert(amy_global.delta_queue == after && after->next == NULL);
    for (unsigned v = 0; v < VOICES; ++v)
        assert(synth[bases[v] + TONE_B_OFFSET]->pan_coefs[COEF_CONST] == 0.75f);
    render_blocks(16);
    assert(!amy_global.delta_queue);
    assert(set_parameter(b, 50) == NOJU_PARAM_OK);
    render_blocks(1);
    assert(!modula_noju_is_edited());

    lock_held = CreateEvent(NULL, TRUE, FALSE, NULL);
    lock_release = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(lock_held && lock_release);
    for (unsigned queue = 0; queue < 2; ++queue) {
        HANDLE holder = start_lock_holder(queue != 0);
        assert(set_parameter(a, 0) == NOJU_PARAM_BUSY);
        if (!queue) {
            assert(set_parameter(NOJU_PARAM_TONE_A_PITCH, 0) == NOJU_PARAM_BUSY);
            assert(set_parameter(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_PULSE) == NOJU_PARAM_BUSY);
            assert(set_parameter(NOJU_PARAM_TONE_A_ATTACK_MS, 200) == NOJU_PARAM_BUSY);
            assert_parameter_target(NOJU_PARAM_TONE_A_PITCH, NOJU_PITCH_CENTER);
            assert_parameter_target(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_SINE);
            assert_parameter_target(NOJU_PARAM_TONE_A_ATTACK_MS, 12);
        }
        assert_parameter_target(a, 50);
        assert(!modula_noju_is_edited() && amy_global.delta_queue == NULL);
        stop_lock_holder(holder);
    }
    CloseHandle(lock_held);
    CloseHandle(lock_release);

    const size_t alloc_before = allocation_attempts;
    LARGE_INTEGER frequency, start, stop;
    assert(QueryPerformanceFrequency(&frequency));
    double fast_total = 0, fast_max = 0, backlog_max = 0;
    for (int i = 0; i < 200; ++i) {
        QueryPerformanceCounter(&start);
        assert(set_parameter(a, i % 101) == NOJU_PARAM_OK);
        QueryPerformanceCounter(&stop);
        double us = (stop.QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
        fast_total += us;
        if (us > fast_max) fast_max = us;
        render_blocks(1);
    }
    assert(amy_global.delta_queue == NULL);
    const int capacity = delta_num_free();
    const int batches = capacity / VOICES;
    unsigned latest = 0;
    for (int i = 0; i < batches; ++i) {
        latest = i % 101;
        QueryPerformanceCounter(&start);
        assert(set_parameter(b, latest) == NOJU_PARAM_OK);
        QueryPerformanceCounter(&stop);
        double us = (stop.QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
        if (us > backlog_max) backlog_max = us;
    }
    const unsigned depth = amy_global.delta_qsize;
    assert(depth == (unsigned)batches * VOICES && delta_num_free() == capacity % VOICES);
    assert(depth != 0 && amy_global.delta_queue);
    struct delta *queued = amy_global.delta_queue;
    bool edited = modula_noju_is_edited();
    assert(set_parameter(b, (latest + 1) % 101) == NOJU_PARAM_QUEUE_FULL);
    assert(amy_global.delta_queue == queued && amy_global.delta_qsize == depth);
    assert(delta_num_free() == capacity % VOICES && modula_noju_is_edited() == edited);
    assert_parameter_target(b, latest);
    assert(set_parameter(NOJU_PARAM_TONE_B_PITCH, 14) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_ATTACK_MS, 55) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_TRIANGLE) == NOJU_PARAM_OK);
    assert(amy_global.delta_queue == queued && amy_global.delta_qsize == depth);
    unsigned nodes = 0;
    for (const struct delta *d = queued; d; d = d->next) ++nodes;
    assert(nodes == depth && allocation_attempts == alloc_before);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    assert(amy_global.delta_queue == queued && amy_global.delta_qsize == depth);
    for (const struct delta *d = queued; d; d = d->next)
        assert(d->param == PAN + COEF_CONST && fabs(d->data.f - .81f) < .00001f);
    render_blocks(1);
    assert(amy_global.delta_queue == NULL && delta_num_free() == capacity);
    assert(allocation_attempts == alloc_before);

    assert(set_parameter(b, 100) == NOJU_PARAM_OK); // Pending during stop.
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(!modula_noju_get_parameter(b, &inactive) && !modula_noju_is_edited());
    render_blocks(1);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert_parameter_target(a, 50);
    assert_parameter_target(b, 50);
    assert(!modula_noju_is_edited());
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    printf("NOJU pan: stereo, six sustained voices, atomic rejection, restart; "
           "200 edits mean %.1f us max %.1f us, filled %u/%d deltas, backlog max %.1f us\n",
           fast_total / 200, fast_max, depth, capacity, backlog_max);
}

static unsigned noju_peak(unsigned blocks) {
    unsigned peak = 0;
    for (unsigned block = 0; block < blocks; ++block) {
        const int16_t *samples = amy_simple_fill_buffer();
        assert(samples);
        for (unsigned s = 0; s < AMY_BLOCK_SIZE * AMY_NCHANS; ++s) {
            unsigned magnitude = (unsigned)abs((int)samples[s]);
            if (magnitude > peak) peak = magnitude;
        }
    }
    assert(peak < 29491);  // AMY's output limiter begins above this linear region.
    return peak;
}

static void strong_chord(bool on) {
    const uint8_t pitches[] = {42, 45, 50, 54, 57, 62};
    for (unsigned i = 0; i < sizeof(pitches); ++i) {
        uint8_t message[] = {on ? 0x90 : 0x80, pitches[i], on ? 127 : 0};
        tulip_win_midi_route(message, sizeof(message));
    }
}

static void test_noju_live_tone_controls(void) {
    const noju_parameter_id a = NOJU_PARAM_TONE_A_LEVEL, b = NOJU_PARAM_TONE_B_LEVEL;
    const noju_parameter_id f = NOJU_PARAM_TONE_A_CUTOFF_HZ, q = NOJU_PARAM_TONE_A_RESONANCE_Q100;
    const noju_parameter_id fb = NOJU_PARAM_TONE_B_CUTOFF_HZ, qb = NOJU_PARAM_TONE_B_RESONANCE_Q100;
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert_parameter_target(a, 30);
    assert_parameter_target(b, 0);
    assert_parameter_target(f, 1000);
    assert_parameter_target(q, 70);
    assert(set_parameter(f, 400) == NOJU_PARAM_OK);
    assert(set_parameter(q, 100) == NOJU_PARAM_OK && modula_noju_is_edited());
    assert(!modula_noju_filters());
    assert(set_parameter(f, 1000) == NOJU_PARAM_OK && set_parameter(q, 70) == NOJU_PARAM_OK);
    assert(set_parameter(a, -1) == NOJU_PARAM_INVALID && set_parameter(a, 41) == NOJU_PARAM_INVALID);
    assert(set_parameter(f, 99) == NOJU_PARAM_INVALID && set_parameter(f, 8001) == NOJU_PARAM_INVALID);
    assert(set_parameter(q, 49) == NOJU_PARAM_INVALID && set_parameter(q, 121) == NOJU_PARAM_INVALID);

    uint16_t voices[MAX_VOICES_PER_INSTRUMENT], bases[NOJU_VOICE_COUNT];
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) bases[v] = voice_to_base_osc[voices[v]];

    assert(set_parameter(NOJU_PARAM_TONE_A_PAN, 0) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_PAN, 100) == NOJU_PARAM_OK);
    noju_note(true);
    render_blocks(40);
    uint64_t energy[2];
    stereo_energy(energy);
    assert(energy[0] > 0 && energy[1] == 0);
    assert(set_parameter(b, 40) == NOJU_PARAM_OK);
    assert_parameter_target(b, 40);
    assert(set_parameter(b, 20) == NOJU_PARAM_OK);
    assert_parameter_target(b, 20);
    assert(synth[bases[0] + 5]->amp_coefs[COEF_CONST] == 0.0f);
    unsigned peak = noju_peak(25);
    stereo_energy(energy);
    assert(energy[0] > 0 && energy[1] > 0);
    assert(set_parameter(a, 0) == NOJU_PARAM_OK);
    assert(set_parameter(b, 20) == NOJU_PARAM_OK);
    noju_peak(25);
    stereo_energy(energy);
    assert(energy[0] == 0 && energy[1] > 0);
    assert(set_parameter(a, 20) == NOJU_PARAM_OK);
    assert(set_parameter(b, 0) == NOJU_PARAM_OK);
    noju_peak(25);
    stereo_energy(energy);
    assert(energy[0] > 0 && energy[1] == 0);
    noju_note(false);
    render_blocks(200);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    assert(!modula_noju_is_edited());
    assert_parameter_target(a, 21);
    assert_parameter_target(b, 19);
    assert_parameter_target(f, 1900);
    assert_parameter_target(fb, 2300);
    assert_parameter_target(qb, 70);

    assert(set_parameter(f, 8000) == NOJU_PARAM_OK);
    render_blocks(2);
    float applied = synth[bases[0]]->filter_logfreq_coefs[COEF_CONST];
    assert(applied > logfreq_of_freq(1900) && applied < logfreq_of_freq(8000));
    assert(set_parameter(f, 100) == NOJU_PARAM_OK);
    assert_parameter_target(f, 100);
    amy_settle_deltas(); // Control-side settlement is not a render boundary.
    assert(synth[bases[0]]->filter_logfreq_coefs[COEF_CONST] == applied);
    render_blocks(1);
    assert(synth[bases[0]]->filter_logfreq_coefs[COEF_CONST] < applied);
    assert(synth[bases[0]]->filter_logfreq_coefs[COEF_CONST] > logfreq_of_freq(100));
    assert(amy_global.delta_queue == NULL);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK); // Idle recall clears the ramp.
    render_blocks(25);
    assert(synth[bases[0]]->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(980));
    assert_parameter_target(f, 980);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);

    // The filter settles in the last block of its rounded-up 20 ms ramp.
    unsigned blocks = (20u * AMY_SAMPLE_RATE + 1000u * AMY_BLOCK_SIZE - 1) /
                      (1000u * AMY_BLOCK_SIZE);
    float endpoint = logfreq_of_freq(8000);
    assert(set_parameter(f, 8000) == NOJU_PARAM_OK);
    render_blocks(blocks - 1);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        assert(synth[bases[v]]->filter_logfreq_coefs[COEF_CONST] < endpoint);
    render_blocks(1);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        assert(synth[bases[v]]->filter_logfreq_coefs[COEF_CONST] == endpoint);
    assert(amy_global.delta_queue == NULL);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);

    noju_pedal(true);
    strong_chord(true);
    render_blocks(140);
    strong_chord(false);
    render_blocks(1);
    uint32_t onset[NOJU_VOICE_COUNT];
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        onset[v] = synth[bases[v]]->note_on_clock;

    assert(set_parameter(a, 40) == NOJU_PARAM_OK && set_parameter(b, 40) == NOJU_PARAM_OK);
    assert(recall(31) == NOJU_RECALL_INVALID); // Held by sustain.
    assert_parameter_target(a, 40);
    render_blocks(25);
    size_t allocs = allocation_attempts;
    LARGE_INTEGER frequency, start, stop;
    assert(QueryPerformanceFrequency(&frequency));
    double total_us = 0, max_us = 0;
    const int cutoffs[] = {100, 850, 3100, 8000, 4800, 1200};
    const int resonances[] = {50, 64, 82, 120, 94, 70};
    unsigned max_depth = 0;
    for (unsigned pass = 0; pass < 4; ++pass) {
        for (unsigned i = 0; i < 6; ++i) {
            QueryPerformanceCounter(&start);
            assert(set_parameter(f, cutoffs[i]) == NOJU_PARAM_OK);
            assert(set_parameter(q, resonances[i]) == NOJU_PARAM_OK);
            QueryPerformanceCounter(&stop);
            double elapsed = (stop.QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
            total_us += elapsed;
            if (elapsed > max_us) max_us = elapsed;
            if (amy_global.delta_qsize > max_depth) max_depth = amy_global.delta_qsize;
            unsigned current_peak = noju_peak(22);
            if (current_peak > peak) peak = current_peak;
            assert_parameter_target(f, cutoffs[i]);
            assert_parameter_target(q, resonances[i]);
            for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
                struct synthinfo *osc = synth[bases[v]];
                assert(voice_to_base_osc[voices[v]] == bases[v] && osc->note_on_clock == onset[v]);
                assert(!AMY_IS_SET(osc->note_off_clock) && osc->status == SYNTH_AUDIBLE);
                assert(osc->filter_type == FILTER_LPF24);
                assert(osc->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(cutoffs[i]));
                assert(osc->resonance == resonances[i] / 100.0f);
            }
        }
    }
    assert(set_parameter(fb, 100) == NOJU_PARAM_OK && set_parameter(qb, 120) == NOJU_PARAM_OK);
    noju_peak(25);
    assert(synth[bases[0] + 5]->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(100));
    assert(synth[bases[0] + 5]->resonance == 1.20f);
    assert_parameter_target(f, 1200);
    assert_parameter_target(q, 70);
    assert(allocation_attempts == allocs);

    lock_held = CreateEvent(NULL, TRUE, FALSE, NULL);
    lock_release = CreateEvent(NULL, TRUE, FALSE, NULL);
    assert(lock_held && lock_release);
    HANDLE holder = start_lock_holder(false);
    assert(set_parameter(f, 3500) == NOJU_PARAM_BUSY);
    assert_parameter_target(f, 1200);
    stop_lock_holder(holder);
    holder = start_lock_holder(true);
    assert(set_parameter(f, 3500) == NOJU_PARAM_OK);
    assert_parameter_target(f, 3500);
    stop_lock_holder(holder);
    CloseHandle(lock_held);
    CloseHandle(lock_release);

    int n = 0;
    while (set_parameter(NOJU_PARAM_TONE_A_PAN, (n++) % 101) == NOJU_PARAM_OK) {}
    const struct delta *head = amy_global.delta_queue;
    const unsigned saturated = amy_global.delta_qsize;
    assert(set_parameter(f, 4000) == NOJU_PARAM_OK);
    assert(amy_global.delta_queue == head && amy_global.delta_qsize == saturated);
    assert_parameter_target(f, 4000);
    render_blocks(1);
    noju_pedal(false);
    assert(set_parameter(a, 0) == NOJU_PARAM_OK);
    assert(set_parameter(f, 8000) == NOJU_PARAM_OK && set_parameter(q, 120) == NOJU_PARAM_OK);
    assert(modula_module_deactivate() == MODULA_MODULE_OK); // Clear active ramps under the render lock.
    assert(amy_global.config.amy_external_pre_render_hook == NULL);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(amy_global.delta_queue == NULL);
    render_blocks(30);
    assert_parameter_target(a, 30);
    assert_parameter_target(f, 1000);
    assert(synth[bases[0]]->amp_coefs[COEF_CONST] == 0.30f);
    assert(synth[bases[0]]->filter_type == FILTER_NONE);
    assert(synth[bases[0]]->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(1000));
    assert(synth[bases[0]]->resonance == 0.70f);
    assert(amy_global.delta_queue == NULL && !modula_noju_is_edited());
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    assert(max_depth == 0);
    printf("NOJU tone/filter: 24 two-control edits mean %.1f us max %.1f us, "
           "%u queued per pair, %u saturated deltas, peak %u PCM counts\n",
           total_us / 24, max_us, max_depth, saturated, peak);
}

static void test_noju_oscillators_and_envelopes(void) {
    const noju_parameter_id wave = NOJU_PARAM_TONE_B_WAVEFORM;
    const noju_parameter_id pitch = NOJU_PARAM_TONE_A_PITCH;
    const noju_parameter_id fine = NOJU_PARAM_TONE_A_DETUNE;
    const noju_parameter_id width = NOJU_PARAM_TONE_B_PULSE_WIDTH;
    const noju_parameter_id attack = NOJU_PARAM_TONE_A_ATTACK_MS;
    const noju_parameter_id decay = NOJU_PARAM_TONE_A_DECAY_MS;
    const noju_parameter_id sustain = NOJU_PARAM_TONE_A_SUSTAIN;
    const noju_parameter_id release = NOJU_PARAM_TONE_A_RELEASE_MS;
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert_parameter_target(wave, NOJU_WAVE_SINE);
    assert_parameter_target(pitch, NOJU_PITCH_CENTER);
    assert_parameter_target(fine, NOJU_DETUNE_CENTER);
    assert_parameter_target(width, 50);
    assert_parameter_target(attack, 12);
    assert_parameter_target(decay, 90);
    assert_parameter_target(sustain, 78);
    assert_parameter_target(release, 110);
    assert(set_parameter(wave, 3) == NOJU_PARAM_INVALID);
    assert(set_parameter(pitch, 25) == NOJU_PARAM_INVALID);
    assert(set_parameter(fine, 101) == NOJU_PARAM_INVALID);
    assert(set_parameter(width, 9) == NOJU_PARAM_INVALID);
    assert(set_parameter(width, 91) == NOJU_PARAM_INVALID);
    assert(set_parameter(width, 20) == NOJU_PARAM_OK);
    assert_parameter_target(width, 20);
    assert(set_parameter(width, 50) == NOJU_PARAM_OK);
    assert(set_parameter(attack, 0) == NOJU_PARAM_INVALID);
    assert(set_parameter(decay, 5001) == NOJU_PARAM_INVALID);
    assert(set_parameter(sustain, 101) == NOJU_PARAM_INVALID);
    assert(set_parameter(release, -1) == NOJU_PARAM_INVALID);
    assert(!modula_noju_is_edited());

    uint16_t voices[MAX_VOICES_PER_INSTRUMENT], bases[NOJU_VOICE_COUNT];
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) bases[v] = voice_to_base_osc[voices[v]];
    assert(set_parameter(wave, NOJU_WAVE_TRIANGLE) == NOJU_PARAM_OK);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) assert(synth[bases[v]+5]->wave == TRIANGLE);
    assert(set_parameter(NOJU_PARAM_TONE_B_DETUNE, 0) == NOJU_PARAM_OK);
    assert(synth[bases[0]+5]->logfreq_coefs[COEF_CONST] == logfreq_of_freq(440) - 50.0f / 1200.0f);
    assert(set_parameter(wave, NOJU_WAVE_PULSE) == NOJU_PARAM_OK);
    assert(set_parameter(pitch, 0) == NOJU_PARAM_OK);
    assert(synth[bases[0]]->logfreq_coefs[COEF_CONST] == logfreq_of_freq(440) - 1.0f);
    assert(set_parameter(pitch, 24) == NOJU_PARAM_OK);
    assert(set_parameter(attack, 120) == NOJU_PARAM_OK);
    assert(set_parameter(decay, 200) == NOJU_PARAM_OK);
    assert(set_parameter(sustain, 55) == NOJU_PARAM_OK);
    assert(set_parameter(release, 900) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_LEVEL, 18) == NOJU_PARAM_OK);
    render_blocks(25);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *a = synth[bases[v]], *b = synth[bases[v]+5];
        assert(a->wave == SINE && b->wave == PULSE);
        assert(a->amp_coefs[COEF_CONST] == .30f && b->amp_coefs[COEF_CONST] == .18f);
        assert(a->logfreq_coefs[COEF_CONST] == logfreq_of_freq(440) + 1.0f);
        assert(a->breakpoint_times[0][0] == ms_to_samples(120));
        assert(a->breakpoint_times[0][1] == ms_to_samples(200));
        assert(a->breakpoint_values[0][1] == .55f);
        assert(a->breakpoint_times[0][2] == ms_to_samples(900));
        assert(b->breakpoint_times[0][2] == ms_to_samples(110));
    }
    assert(modula_noju_is_edited());

    strong_chord(true);
    assert(set_parameter(attack, 5000) == NOJU_PARAM_OK); // Note On is queued.
    assert(set_parameter(attack, 120) == NOJU_PARAM_OK);
    render_blocks(60);
    uint32_t onsets[NOJU_VOICE_COUNT];
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        onsets[v] = synth[bases[v]]->note_on_clock;
        assert(AMY_IS_SET(onsets[v]) && synth[bases[v]]->status == SYNTH_AUDIBLE);
    }
    assert(set_parameter(wave, NOJU_WAVE_SINE) == NOJU_PARAM_OK);
    assert(set_parameter(pitch, 12) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_DETUNE, 50) == NOJU_PARAM_OK);
    assert(set_parameter(attack, 1) == NOJU_PARAM_OK);
    assert(set_parameter(decay, 1) == NOJU_PARAM_OK);
    assert(set_parameter(sustain, 0) == NOJU_PARAM_OK);
    assert(set_parameter(release, 1) == NOJU_PARAM_OK);
    assert(set_parameter(wave, NOJU_WAVE_PULSE) == NOJU_PARAM_OK);
    assert(set_parameter(pitch, 24) == NOJU_PARAM_OK);
    assert(set_parameter(attack, 120) == NOJU_PARAM_OK);
    assert(set_parameter(decay, 200) == NOJU_PARAM_OK);
    assert(set_parameter(sustain, 55) == NOJU_PARAM_OK);
    assert(set_parameter(release, 900) == NOJU_PARAM_OK);
    assert_parameter_target(attack, 120);
    assert_parameter_target(decay, 200);
    assert_parameter_target(sustain, 55);
    assert_parameter_target(release, 900);
    assert_parameter_target(wave, NOJU_WAVE_PULSE);
    unsigned note = synth[bases[0]]->midi_note;
    float velocity = synth[bases[0]]->velocity;
    size_t allocs = allocation_attempts;
    LARGE_INTEGER clock, start, finish;
    assert(QueryPerformanceFrequency(&clock));
    double elapsed = 0;
    for (unsigned edit = 0; edit < 48; ++edit) {
        QueryPerformanceCounter(&start);
        assert(set_parameter(fine, edit % 2 ? 100 : 0) == NOJU_PARAM_OK);
        assert(set_parameter(width, edit % 2 ? 90 : 10) == NOJU_PARAM_OK);
        QueryPerformanceCounter(&finish);
        elapsed += (finish.QuadPart - start.QuadPart) * 1000000.0 / clock.QuadPart;
        assert(amy_global.delta_queue == NULL);
        render_blocks(2);
    }
    unsigned peak = noju_peak(25);
    assert(peak > 0 && peak < 29491);
    assert(allocation_attempts == allocs);
    assert_parameter_target(fine, 100);
    assert_parameter_target(width, 90);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *a = synth[bases[v]], *b = synth[bases[v]+5];
        assert(voice_to_base_osc[voices[v]] == bases[v]);
        assert(a->note_on_clock == onsets[v] && b->note_on_clock == onsets[v]);
        assert(a->logfreq_coefs[COEF_CONST] == logfreq_of_freq(440) + 1250.0f / 1200.0f);
        assert(b->duty_coefs[COEF_CONST] == .90f && msynth[bases[v]+5]->last_duty == .90f);
    }
    assert(synth[bases[0]]->midi_note == note && synth[bases[0]]->velocity == velocity);
    noju_pedal(true);
    strong_chord(false);
    render_blocks(1);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        assert(synth[bases[v]]->note_on_clock == onsets[v]);
    assert(set_parameter(release, 750) == NOJU_PARAM_OK);
    noju_pedal(false);
    render_blocks(1);
    assert(set_parameter(release, 180) == NOJU_PARAM_OK); // Audible tail.
    render_blocks(200);
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    assert_parameter_target(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_TRIANGLE);
    assert_parameter_target(release, 85);
    assert_parameter_target(fine, NOJU_DETUNE_CENTER);
    assert_parameter_target(width, 50);
    assert(!modula_noju_is_edited());
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert_parameter_target(pitch, NOJU_PITCH_CENTER);
    assert_parameter_target(attack, 12);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    printf("NOJU oscillator/envelope: live edit pair mean %.2f us, 0 queued nodes, peak %u PCM\n",
           elapsed / 48, peak);
}

static void assert_noju_defaults(noju_preset_id preset) {
    static const struct {
        noju_parameter_id first_id;
        int min, max;
        unsigned values[4][2]; // Init, Bass, Pluck, Pad, in Tone A / Tone B order.
    } contract[] = {
        {NOJU_PARAM_TONE_A_PAN, 0, 100, {{50, 50}, {50, 50}, {42, 58}, {19, 81}}},
        {NOJU_PARAM_TONE_A_LEVEL, 0, 40, {{30, 0}, {28, 21}, {23, 10}, {21, 19}}},
        {NOJU_PARAM_TONE_A_CUTOFF_HZ, 100, 8000, {{1000, 1000}, {980, 1000}, {3400, 1000}, {1900, 2300}}},
        {NOJU_PARAM_TONE_A_RESONANCE_Q100, 50, 120, {{70, 70}, {70, 70}, {70, 70}, {70, 70}}},
        {NOJU_PARAM_TONE_A_DETUNE, 0, 100, {{50, 50}, {50, 50}, {50, 50}, {50, 50}}},
        {NOJU_PARAM_TONE_A_PULSE_WIDTH, 10, 90, {{50, 50}, {50, 50}, {50, 50}, {50, 50}}},
        {NOJU_PARAM_TONE_A_PITCH, 0, 24, {{12, 12}, {12, 12}, {12, 12}, {12, 12}}},
        {NOJU_PARAM_TONE_A_WAVEFORM, 0, 2, {{0, 0}, {1, 0}, {2, 1}, {1, 1}}},
        {NOJU_PARAM_TONE_A_ATTACK_MS, 1, 5000, {{12, 12}, {7, 7}, {3, 3}, {480, 480}}},
        {NOJU_PARAM_TONE_A_DECAY_MS, 1, 5000, {{90, 90}, {140, 140}, {155, 155}, {730, 730}}},
        {NOJU_PARAM_TONE_A_SUSTAIN, 0, 100, {{78, 78}, {66, 66}, {0, 0}, {73, 73}}},
        {NOJU_PARAM_TONE_A_RELEASE_MS, 1, 5000, {{110, 110}, {85, 85}, {75, 75}, {820, 820}}},
    };
    assert(modula_noju_current_preset() == preset);
    for (unsigned row = 0; row < sizeof(contract) / sizeof(contract[0]); ++row) {
        for (unsigned tone = 0; tone < 2; ++tone) {
            noju_parameter_id id = contract[row].first_id + tone;
            const noju_range *range = modula_noju_range(id);
            assert(range && range->min == contract[row].min && range->max == contract[row].max);
            assert(modula_noju_initial(id) == contract[row].values[0][tone]);
            assert(set_parameter(id, contract[row].min - 1) == NOJU_PARAM_INVALID);
            assert(set_parameter(id, contract[row].max + 1) == NOJU_PARAM_INVALID);
            assert_parameter_target(id, contract[row].values[preset - NOJU_PRESET_INIT][tone]);
        }
    }
    assert(!modula_noju_is_edited());
}

static void queue_combined_edits(unsigned high) {
    const struct {
        noju_parameter_id id;
        int low, high;
    } edits[] = {
        {NOJU_PARAM_TONE_A_PAN, 30, 65}, {NOJU_PARAM_TONE_B_PAN, 65, 30},
        {NOJU_PARAM_TONE_A_LEVEL, 16, 30}, {NOJU_PARAM_TONE_B_LEVEL, 15, 25},
        {NOJU_PARAM_TONE_A_CUTOFF_HZ, 650, 3400}, {NOJU_PARAM_TONE_B_CUTOFF_HZ, 720, 4100},
        {NOJU_PARAM_TONE_A_RESONANCE_Q100, 55, 91}, {NOJU_PARAM_TONE_B_RESONANCE_Q100, 56, 85},
        {NOJU_PARAM_TONE_A_DETUNE, 24, 78}, {NOJU_PARAM_TONE_B_PULSE_WIDTH, 32, 68},
    };
    for (unsigned i = 0; i < sizeof(edits) / sizeof(edits[0]); ++i)
        assert(set_parameter(edits[i].id, high ? edits[i].high : edits[i].low) == NOJU_PARAM_OK);
}

static double elapsed_us(LARGE_INTEGER start, LARGE_INTEGER frequency) {
    LARGE_INTEGER finish;
    assert(QueryPerformanceCounter(&finish));
    return (finish.QuadPart - start.QuadPart) * 1000000.0 / frequency.QuadPart;
}

static void test_noju_combined(void) {
    enum { SAMPLE_BLOCKS = 192, EDIT_INTERVAL = 4, PAN_DELTAS = 2 * NOJU_VOICE_COUNT };
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    const size_t core_bytes = live_bytes;
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(!modula_noju_range(0) && !modula_noju_range(NOJU_PARAM_NOISE + 1));
    assert(modula_noju_mode(NOJU_PARAM_TONE_A_DETUNE, NOJU_WAVE_SINE, 0) == NOJU_LIVE);
    assert(modula_noju_mode(NOJU_PARAM_TONE_B_DETUNE, NOJU_WAVE_TRIANGLE, 0) == NOJU_LIVE);
    assert(modula_noju_mode(NOJU_PARAM_TONE_A_RESONANCE_Q100, NOJU_WAVE_PULSE, 0) == NOJU_LIVE);
    assert(modula_noju_mode(NOJU_PARAM_TONE_B_PULSE_WIDTH, NOJU_WAVE_SINE, 0) == NOJU_LIVE);
    assert_noju_defaults(NOJU_PRESET_INIT);
    for (noju_preset_id preset = NOJU_PRESET_BASS; preset <= NOJU_PRESET_PAD; ++preset) {
        assert(recall(preset) == NOJU_RECALL_OK);
        assert_noju_defaults(preset);
    }
    assert(set_parameter(NOJU_PARAM_TONE_A_CUTOFF_HZ, 2500) == NOJU_PARAM_OK);
    render_blocks(1);
    assert(modula_noju_is_edited());
    assert(set_parameter(NOJU_PARAM_TONE_A_CUTOFF_HZ, 1900) == NOJU_PARAM_OK);
    assert(!modula_noju_is_edited()); // The accepted target matches while the ramp is active.

    assert(set_parameter(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_SINE) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_PULSE) == NOJU_PARAM_OK);
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT], bases[NOJU_VOICE_COUNT];
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) bases[v] = voice_to_base_osc[voices[v]];

    noju_pedal(true);
    strong_chord(true);
    unsigned midi_peak = amy_global.delta_qsize;
    assert(midi_peak > 0);
    render_blocks(140);
    LARGE_INTEGER frequency, start;
    assert(QueryPerformanceFrequency(&frequency));
    double baseline_us = 0, combined_us = 0, combined_max = 0, setter_us = 0, setter_max = 0;
    for (unsigned block = 0; block < SAMPLE_BLOCKS; ++block) {
        assert(QueryPerformanceCounter(&start));
        render_blocks(1);
        baseline_us += elapsed_us(start, frequency);
    }
    strong_chord(false);
    noju_pedal(false);
    render_blocks(AMY_SAMPLE_RATE / AMY_BLOCK_SIZE + 1);
    assert(noju_peak(1) == 0);

    noju_pedal(true);
    strong_chord(true);
    unsigned mixed_peak = amy_global.delta_qsize;
    assert(mixed_peak > 0);
    size_t before_edits = allocation_attempts;
    queue_combined_edits(0);
    assert(allocation_attempts == before_edits);
    assert(amy_global.delta_qsize == mixed_peak + PAN_DELTAS);
    mixed_peak = amy_global.delta_qsize;
    render_blocks(140);
    strong_chord(false);
    const size_t steady_bytes = live_bytes, allocs = allocation_attempts;
    const uint32_t oom = amy_get_oom_count();

    uint32_t onset[NOJU_VOICE_COUNT];
    uint8_t notes[NOJU_VOICE_COUNT];
    float velocities[NOJU_VOICE_COUNT];
    const uint8_t pitches[] = {42, 45, 50, 54, 57, 62};
    unsigned seen = 0;
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *osc = synth[bases[v]];
        onset[v] = osc->note_on_clock;
        notes[v] = osc->midi_note;
        velocities[v] = osc->velocity;
        assert(AMY_IS_SET(onset[v]) && velocities[v] > 0);
        for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i)
            if (notes[v] == pitches[i]) seen |= 1u << i;
    }
    assert(seen == (1u << NOJU_VOICE_COUNT) - 1);

    for (unsigned block = 0; block < SAMPLE_BLOCKS; ++block) {
        unsigned queued = amy_global.delta_qsize;
        if (block % EDIT_INTERVAL == 0) {
            assert(QueryPerformanceCounter(&start));
            queue_combined_edits((block / EDIT_INTERVAL) % 2);
            double us = elapsed_us(start, frequency);
            setter_us += us;
            if (us > setter_max) setter_max = us;
            assert(amy_global.delta_qsize == queued + PAN_DELTAS);
            if (amy_global.delta_qsize > mixed_peak) mixed_peak = amy_global.delta_qsize;
        }
        assert(QueryPerformanceCounter(&start));
        render_blocks(1);
        double us = elapsed_us(start, frequency);
        combined_us += us;
        if (us > combined_max) combined_max = us;
        assert(amy_global.delta_queue == NULL);
    }
    assert(recall(31) == NOJU_RECALL_INVALID);
    assert(modula_noju_current_preset() == NOJU_PRESET_PAD && modula_noju_is_edited());
    assert_parameter_target(NOJU_PARAM_TONE_A_PAN, 65);
    assert_parameter_target(NOJU_PARAM_TONE_B_PAN, 30);
    assert_parameter_target(NOJU_PARAM_TONE_A_LEVEL, 30);
    assert_parameter_target(NOJU_PARAM_TONE_B_LEVEL, 25);
    assert_parameter_target(NOJU_PARAM_TONE_A_CUTOFF_HZ, 3400);
    assert_parameter_target(NOJU_PARAM_TONE_B_CUTOFF_HZ, 4100);
    assert_parameter_target(NOJU_PARAM_TONE_A_RESONANCE_Q100, 91);
    assert_parameter_target(NOJU_PARAM_TONE_B_RESONANCE_Q100, 85);
    assert_parameter_target(NOJU_PARAM_TONE_A_DETUNE, 78);
    assert_parameter_target(NOJU_PARAM_TONE_B_PULSE_WIDTH, 68);
    const unsigned ramp_blocks = (100u * AMY_SAMPLE_RATE + 1000u * AMY_BLOCK_SIZE - 1) /
                                 (1000u * AMY_BLOCK_SIZE);
    render_blocks(ramp_blocks - EDIT_INTERVAL);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *a = synth[bases[v]], *b = synth[bases[v] + 5];
        assert(voice_to_base_osc[voices[v]] == bases[v]);
        assert(a->note_on_clock == onset[v] && b->note_on_clock == onset[v]);
        assert(!AMY_IS_SET(a->note_off_clock) && !AMY_IS_SET(b->note_off_clock));
        assert(a->status == SYNTH_AUDIBLE && b->status == SYNTH_AUDIBLE);
        assert(a->midi_note == notes[v] && b->midi_note == notes[v]);
        assert(a->velocity == velocities[v] && b->velocity == velocities[v]);
        assert(a->pan_coefs[COEF_CONST] == .65f && b->pan_coefs[COEF_CONST] == .30f);
        assert(a->amp_coefs[COEF_CONST] == .30f && b->amp_coefs[COEF_CONST] == .25f);
        assert(a->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(3400));
        assert(b->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(4100));
        assert(a->resonance == .91f && b->resonance == .85f);
        assert(a->logfreq_coefs[COEF_CONST] == logfreq_of_freq(439) + 28.0f / 1200.0f);
        assert(b->duty_coefs[COEF_CONST] == .68f && msynth[bases[v] + 5]->last_duty == .68f);
    }
    assert(allocation_attempts == allocs && live_bytes == steady_bytes && amy_get_oom_count() == oom);

    queue_combined_edits(0);
    noju_pedal(false);
    render_blocks(1);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        assert(AMY_IS_SET(synth[bases[v]]->note_off_clock));
        assert(AMY_IS_SET(synth[bases[v] + 5]->note_off_clock));
    }
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    render_blocks(AMY_SAMPLE_RATE / AMY_BLOCK_SIZE + 1);
    assert(noju_peak(2) == 0);
    queue_combined_edits(1);
    render_blocks(1); // Consume pan while the eight ramps are still in progress.
    assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
    render_blocks(ramp_blocks);
    assert_noju_defaults(NOJU_PRESET_BASS);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        assert(synth[bases[v]]->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(980));

    assert(set_parameter(NOJU_PARAM_TONE_A_CUTOFF_HZ, 3000) == NOJU_PARAM_OK);
    render_blocks(1);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    render_blocks(ramp_blocks);
    assert_noju_defaults(NOJU_PRESET_INIT);
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *osc = synth[voice_to_base_osc[voices[v]]];
        assert(osc->filter_type == FILTER_NONE);
        assert(osc->filter_logfreq_coefs[COEF_CONST] == logfreq_of_freq(1000));
    }
    assert(noju_peak(1) == 0 && amy_global.delta_queue == NULL);
    assert(set_parameter(NOJU_PARAM_TONE_A_LEVEL, 10) == NOJU_PARAM_OK);
    render_blocks(1);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(!amy_global.config.amy_external_pre_render_hook);
    unsigned value;
    assert(!modula_noju_get_parameter(NOJU_PARAM_TONE_A_LEVEL, &value));
    assert(modula_noju_current_preset() == NOJU_PRESET_NONE && !modula_noju_is_edited());
    render_blocks(1);
    assert(!instrument_number_exists(1, NULL) && amy_global.delta_queue == NULL);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();

    printf("NOJU combined: %u blocks at %u Hz / %u samples, baseline render mean %.2f us, "
           "combined render mean %.2f us max %.2f us, ten-control batch mean %.2f us max %.2f us\n",
           SAMPLE_BLOCKS, AMY_SAMPLE_RATE, AMY_BLOCK_SIZE, baseline_us / SAMPLE_BLOCKS,
           combined_us / SAMPLE_BLOCKS, combined_max, setter_us / (SAMPLE_BLOCKS / EDIT_INTERVAL), setter_max);
    printf("NOJU combined: AMY heap %zu B core / %zu B steady, 0 allocations during edits, "
           "delta high-water %u MIDI-only / %u mixed, %u pan deltas per batch\n",
           core_bytes, steady_bytes, midi_peak, mixed_peak, PAN_DELTAS);
}

// Rendered pitch, measured between the first and last upward crossings.
// Ignore small edge ripple with hysteresis. The opposite tone is muted.
static double live_hz(void) {
    int first = -1, last = -1, periods = 0;
    bool armed = false;
    for (int block = 0; block < 36; ++block) {
        const int16_t *pcm = amy_simple_fill_buffer();
        assert(pcm);
        for (int i = 0; i < AMY_BLOCK_SIZE; ++i) {
            int x = pcm[AMY_NCHANS * i];
            if (x < -100) armed = true;
            if (armed && x > 100) {
                last = block * AMY_BLOCK_SIZE + i;
                if (first < 0) first = last;
                else ++periods;
                armed = false;
            }
        }
    }
    assert(periods > 10 && last > first);
    return (double)periods * AMY_SAMPLE_RATE / (last - first);
}

static void live_set(unsigned id, int value) {
    assert(set_parameter(id, value) == NOJU_PARAM_OK);
    assert_parameter_target(id, value);
}

static void continuous_edit(uint16_t osc, unsigned id, int value) {
    SAMPLE applied = compute_breakpoint_scale(osc, 0, 0);
    uint32_t on = synth[osc]->note_on_clock, off = synth[osc]->note_off_clock;
    live_set(id, value);
    assert(synth[osc]->note_on_clock == on && synth[osc]->note_off_clock == off);
    assert(fabsf(S2F(compute_breakpoint_scale(osc, 0, 0)) - S2F(applied)) < .0001f);
}

static void test_live_note(unsigned tone) {
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    unsigned attack = NOJU_PARAM_TONE_A_ATTACK_MS + tone;
    unsigned decay = NOJU_PARAM_TONE_A_DECAY_MS + tone;
    unsigned sustain = NOJU_PARAM_TONE_A_SUSTAIN + tone;
    unsigned release = NOJU_PARAM_TONE_A_RELEASE_MS + tone;
    unsigned pitch = NOJU_PARAM_TONE_A_PITCH + tone;
    unsigned fine = NOJU_PARAM_TONE_A_DETUNE + tone;
    unsigned wave = NOJU_PARAM_TONE_A_WAVEFORM + tone;
    live_set(NOJU_PARAM_TONE_A_LEVEL + 1 - tone, 0);
    live_set(NOJU_PARAM_TONE_A_LEVEL + tone, 30);
    live_set(attack, 800);
    live_set(decay, 500);
    live_set(sustain, 40);
    live_set(release, 900);
    render_blocks(24);
    noju_note(true);
    render_blocks(10);
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT], id = UINT16_MAX;
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        unsigned osc = voice_to_base_osc[voices[v]] + tone * 5;
        if (AMY_IS_SET(synth[osc]->note_on_clock)) id = osc;
    }
    assert(id != UINT16_MAX);
    const struct synthinfo *s = synth[id];
    uint32_t onset = s->note_on_clock;
    float velocity = s->velocity;
    unsigned early = noju_peak(1);
    continuous_edit(id, attack, 120);
    continuous_edit(id, decay, 600);
    render_blocks(18);
    assert(early > 0 && noju_peak(1) > early * 2);
    render_blocks(10); // decay
    continuous_edit(id, attack, 5000);
    continuous_edit(id, decay, 180);
    continuous_edit(id, sustain, 60);
    render_blocks(38);
    assert(fabsf(S2F(s->last_scale[0]) - .60f) < .0001f);
    unsigned held = noju_peak(2);
    continuous_edit(id, decay, 5000);
    continuous_edit(id, attack, 1);
    render_blocks(3);
    assert(fabsf(S2F(s->last_scale[0]) - .60f) < .0001f);
    continuous_edit(id, sustain, 0);
    render_blocks(12);
    assert(noju_peak(2) == 0);
    continuous_edit(id, sustain, 100);
    render_blocks(12);
    assert(noju_peak(2) > held);
    double base = live_hz();
    assert(fabs(base - 261.63) < 2);
    unsigned worst_edge = 0;
    double crest[3] = {0};
    // Six directed changes including reversals, with no phase or clock reset.
    const int shapes[] = {1, 2, 0, 2, 1, 0};
    for (unsigned k = 0; k < sizeof(shapes)/sizeof(shapes[0]); ++k) {
        const int16_t *prior = amy_simple_fill_buffer();
        assert(prior);
        int x = prior[(AMY_BLOCK_SIZE - 1) * AMY_NCHANS];
        PHASOR phase = s->phase;
        live_set(wave, shapes[k]);
        assert(s->phase == phase);
        const int16_t *pcm = amy_simple_fill_buffer();
        assert(pcm && !s->fade_wave);
        unsigned edge = abs(pcm[0] - x);
        if (edge > worst_edge) worst_edge = edge;
        assert(edge < 1024 && noju_peak(1) > 100);
        // Different shapes must reach the output, not just a changed wave ID.
        uint64_t sum = 0;
        unsigned peak = 0;
        for (int block = 0; block < 8; ++block) {
            pcm = amy_simple_fill_buffer();
            assert(pcm);
            for (unsigned j = 0; j < AMY_BLOCK_SIZE; ++j) {
                unsigned mag = abs(pcm[j * AMY_NCHANS]);
                sum += mag * mag;
                if (mag > peak) peak = mag;
            }
        }
        assert(sum);
        crest[shapes[k]] = (double)peak * peak * (8 * AMY_BLOCK_SIZE) / sum;
        live_set(fine, k % 2 ? 0 : 100);
        render_blocks(24);
        double hz = live_hz();
        assert(fabs(hz / base - (k % 2 ? .971532 : 1.029302)) < .006);
        assert(s->note_on_clock == onset && s->velocity == velocity);
    }
    printf("NOJU live crest squared: %.3f %.3f %.3f\n", crest[0], crest[1], crest[2]);
    assert(crest[1] > crest[0] + .2 && crest[2] < crest[0] - .2);
    live_set(fine, 50);
    live_set(pitch, 0);
    render_blocks(7);
    float mid = s->logfreq_coefs[COEF_CONST];
    live_set(pitch, 24);
    assert(s->logfreq_coefs[COEF_CONST] == mid);
    render_blocks(1);
    assert(s->logfreq_coefs[COEF_CONST] > mid && s->logfreq_coefs[COEF_CONST] - mid < .12f);
    render_blocks(24);
    double high = live_hz();
    assert(fabs(high / base - 2) < .01);
    noju_pedal(true);
    noju_note(false);
    render_blocks(2);
    continuous_edit(id, release, 800);
    continuous_edit(id, sustain, 70);
    render_blocks(6);
    assert(s->note_on_clock == onset);
    noju_pedal(false);
    render_blocks(10);
    assert(AMY_IS_SET(s->note_off_clock));
    continuous_edit(id, release, 1500);
    continuous_edit(id, sustain, 50);
    continuous_edit(id, attack, 30);
    continuous_edit(id, decay, 40);
    render_blocks(10);
    assert(noju_peak(1) > 0);
    continuous_edit(id, release, 90);
    render_blocks(40);
    assert(noju_peak(2) == 0);
    noju_note(true);
    render_blocks(22);
    assert(noju_peak(2) > 0);
    noju_note(false);
    render_blocks(2);
    noju_note(true); // retrigger in the release tail
    render_blocks(20);
    assert(noju_peak(2) > 0);
    noju_note(false);
    render_blocks(50);
    assert(noju_peak(2) == 0);
    printf("NOJU live tone %u: %.2f -> %.2f Hz, max wave boundary step %u\n",
           tone, base, high, worst_edge);
}

static void lab_command(char command) {
    tulip_win_amy_control_lock();
    int result = qualification_noju(command);
    tulip_win_amy_control_unlock();
    assert(result == 0);
}

static void test_qualification_noju(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    modula_noju_storage(NULL);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    lab_command('I');
    lab_command('H');
    assert(noju_peak(12));
    lab_command('E');
    assert_parameter_target(NOJU_PARAM_TONE_A_PITCH, NOJU_PITCH_CENTER + 7);
    lab_command('S');
    render_blocks(200);
    assert(noju_peak(8));
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    uint32_t onset[NOJU_VOICE_COUNT];
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        onset[v] = synth[voice_to_base_osc[voices[v]]]->note_on_clock;
        assert(AMY_IS_SET(onset[v]));
    }
    lab_command('C');
    assert(modula_noju_current_preset() == NOJU_PRESET_PAD && noju_peak(12));
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v)
        assert(synth[voice_to_base_osc[voices[v]]]->note_on_clock == onset[v]);
    lab_command('E');
    amy_voice_request_panic();
    assert(qualification_noju('H') == -2);
    lab_command('X');
    assert(!noju_peak(12) && modula_noju_is_edited());
    lab_command('H');
    assert(noju_peak(20));
    lab_command('S');
    lab_command('U');
    render_blocks(600);
    assert(!noju_peak(2));
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    puts("PASS: R11 NOJU lab commands, offline PCM");
}

static void test_panic(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    lock_held = CreateEvent(NULL, TRUE, FALSE, NULL);
    lock_release = CreateEvent(NULL, TRUE, FALSE, NULL);
    LARGE_INTEGER freq, start;
    QueryPerformanceFrequency(&freq);
    for (int i = 0; i < 4; ++i) {
        assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
        live_set(NOJU_PARAM_NOISE, 5);
        strong_chord(true);
        render_blocks(12);
        if (i == 1) noju_pedal(true);
        if (i == 1 || i == 2) strong_chord(false);
        assert(noju_peak(1));
        if (i == 3) {
            assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
            assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
        }
        live_set(NOJU_PARAM_TONE_A_LEVEL, 34);
        noju_note(true); // Attack pending in AMY, including on the saturated path.
        if (i == 3) {
            int n = 0;
            while (set_parameter(NOJU_PARAM_TONE_A_PAN, n++ % 101) == NOJU_PARAM_OK) {}
            assert(delta_num_free() < 6);
        }
        unsigned depth = amy_global.delta_qsize;
        HANDLE holder = i < 2 ? start_lock_holder(i == 1) : NULL;
        size_t before = allocation_attempts;
        QueryPerformanceCounter(&start);
        win_midi_request_panic();
        win_midi_request_panic();
        if (holder) {
            assert(!amy_voice_service_panic());
            stop_lock_holder(holder);
        }
        if (i != 3) win_midi_service_channel();
        assert(!noju_peak(1));
        printf("PANIC case %d depth %u first silent block %d samples in %.2f us\n",
               i, depth, AMY_BLOCK_SIZE, elapsed_us(start, freq));
        win_midi_service_channel();
        assert(!amy_voice_panic_pending() && before == allocation_attempts);
        assert(!noju_peak(12) && modula_noju_is_edited());
        assert_parameter_target(NOJU_PARAM_TONE_A_LEVEL, 34);
        noju_note(true);
        assert(noju_peak(8));
        noju_note(false);
        render_blocks(220);
        assert(!noju_peak(2));
    }
    CloseHandle(lock_held);
    CloseHandle(lock_release);
    win_midi_request_panic();
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(!amy_voice_panic_pending());
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    puts("PASS: PANIC PCM, contention, saturation, tails and fresh notes");
}

static void test_live_recall(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT], bases[6];
    assert(instrument_get_num_voices(1, voices) == 6);
    for (unsigned v = 0; v < 6; ++v) bases[v] = voice_to_base_osc[voices[v]];
    struct target { float pitch, gain, pan, cutoff, q, duty; unsigned wave, filter; } ref[NOJU_FACTORY_COUNT + 1][2];
    unsigned values[NOJU_FACTORY_COUNT + 1][NOJU_PARAM_TONE_B_RELEASE_MS];
    for (unsigned id = 1; id <= NOJU_FACTORY_COUNT; ++id) {
        assert(recall(id) == NOJU_RECALL_OK);
        for (unsigned p = 1; p <= NOJU_PARAM_TONE_B_RELEASE_MS; ++p)
            assert(modula_noju_get_parameter(p, &values[id][p-1]));
        live_set(NOJU_PARAM_TONE_A_PAN, 11);
        assert(modula_noju_is_edited());
        assert(modula_noju_reset() == NOJU_RECALL_OK && !modula_noju_is_edited());
        for (unsigned p = 1; p <= NOJU_PARAM_TONE_B_RELEASE_MS; ++p)
            assert_parameter_target(p, values[id][p-1]);
        render_blocks(18);
        for (unsigned t = 0; t < 2; ++t) {
            struct synthinfo *s = synth[bases[0] + 5*t];
            ref[id][t] = (struct target){s->logfreq_coefs[0], s->amp_coefs[0], s->pan_coefs[0],
                s->filter_logfreq_coefs[0], s->resonance, s->duty_coefs[0], s->wave, s->filter_type};
        }
        noju_note(true);
        assert(noju_peak(32));
        win_midi_request_panic();
        win_midi_service_channel();
        assert(!noju_peak(2));
        noju_note(false);
        render_blocks(2);
    }
    unsigned edge = 0;
    LARGE_INTEGER freq, start;
    assert(QueryPerformanceFrequency(&freq));
    double worst = 0, owner = 0;
    for (unsigned from = 1; from <= NOJU_FACTORY_COUNT; ++from) {
        for (unsigned to = 1; to <= NOJU_FACTORY_COUNT; ++to) {
            assert(recall(from) == NOJU_RECALL_OK);
            noju_pedal(true);
            strong_chord(true);
            render_blocks(9);
            strong_chord(false);
            render_blocks(1);
            uint32_t onset[6];
            for (unsigned v = 0; v < 6; ++v) {
                onset[v] = synth[bases[v]]->note_on_clock;
                assert(AMY_IS_SET(onset[v]));
            }
            live_set(NOJU_PARAM_TONE_B_PITCH, 17);
            live_set(NOJU_PARAM_TONE_A_PAN, 11);
            const int16_t *pcm = amy_simple_fill_buffer();
            int last = pcm[(AMY_BLOCK_SIZE - 1)*2];
            live_set(NOJU_PARAM_TONE_A_PAN, 91);
            size_t allocations = allocation_attempts;
            assert(QueryPerformanceCounter(&start));
            assert(recall(to) == NOJU_RECALL_OK);
            double cost = elapsed_us(start, freq);
            if (cost > owner) owner = cost;
            assert(modula_noju_current_preset() == to && !modula_noju_is_edited());
            if (to <= NOJU_PRESET_PAD) assert_noju_defaults(to);
            for (unsigned p = 1; p <= NOJU_PARAM_TONE_B_RELEASE_MS; ++p)
                assert_parameter_target(p, values[to][p-1]);
            bool audible = false;
            for (unsigned b = 0; b < 18; ++b) {
                assert(QueryPerformanceCounter(&start));
                pcm = amy_simple_fill_buffer();
                cost = elapsed_us(start, freq);
                if (cost > worst) worst = cost;
                for (unsigned i = 0; i < AMY_BLOCK_SIZE * AMY_NCHANS; ++i)
                    if (pcm[i]) audible = true;
                unsigned step = abs(pcm[0] - last);
                if (step > edge) edge = step;
                last = pcm[(AMY_BLOCK_SIZE - 1)*2];
            }
            assert(audible && allocation_attempts == allocations && !amy_global.delta_queue);
            for (unsigned v = 0; v < 6; ++v) {
                assert(voice_to_base_osc[voices[v]] == bases[v]);
                for (unsigned k = 0; k < 6; ++k) assert(osc_to_voice[bases[v]+k] == voices[v]);
                for (unsigned t = 0; t < 2; ++t) {
                    struct synthinfo *s = synth[bases[v] + 5*t];
                    struct target r = ref[to][t];
                    assert(s->note_on_clock == onset[v] && !AMY_IS_SET(s->note_off_clock));
                    assert(s->wave == r.wave && !s->fade_wave && s->filter_type == r.filter && !s->filter_fade);
                    assert(fabs(s->logfreq_coefs[0] - r.pitch) < 0.00001f);
                    assert(fabs(s->amp_coefs[0] - r.gain) < 0.00001f);
                    assert(fabs(s->pan_coefs[0] - r.pan) < 0.00001f);
                    assert(fabs(s->filter_logfreq_coefs[0] - r.cutoff) < 0.00001f);
                    assert(fabs(s->resonance - r.q) < 0.00001f);
                    assert(fabs(s->duty_coefs[0] - r.duty) < 0.00001f);
                }
            }
            noju_pedal(false);
            render_blocks(2);
            uint32_t off = synth[bases[0]]->note_off_clock;
            assert(recall(NOJU_PRESET_BASS) == NOJU_RECALL_OK);
            assert(synth[bases[0]]->note_off_clock == off);
            render_blocks(190);
            assert(noju_peak(2) == 0);
        }
    }
    assert(edge < 1024);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    noju_note(true);
    render_blocks(44);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    render_blocks(1);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    assert(recall(NOJU_PRESET_PLUCK) == NOJU_RECALL_OK);
    render_blocks(1);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    render_blocks(20);
    double pitch = live_hz();
    assert(fabs(pitch - 261.63) < 2);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    uint8_t overlap[] = {0x90,67,90};
    tulip_win_midi_route(overlap, 3);
    render_blocks(3);
    noju_note(false);
    noju_note(true);
    render_blocks(5);
    assert(noju_peak(2));
    tulip_win_midi_release_notes();
    render_blocks(195);
    assert(!noju_peak(2));
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    printf("Live recall: edge %u, owner max %.2f us, render max %.2f us, pitch %.2f Hz\n",
           edge, owner, worst, pitch);
    puts("PASS: 256 live factory pairs, pedal, tails and rapid recall");
}

static void test_live_edits(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    test_live_note(0);
    test_live_note(1);
    // A second onset lands while the first key is settled. Edit both, then
    // release in the opposite order and confirm independent phase histories.
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    live_set(NOJU_PARAM_TONE_A_ATTACK_MS, 240);
    noju_note(true);
    render_blocks(90);
    uint8_t second[] = {0x90, 67, 83};
    tulip_win_midi_route(second, sizeof(second));
    render_blocks(8);
    live_set(NOJU_PARAM_TONE_A_ATTACK_MS, 600);
    live_set(NOJU_PARAM_TONE_A_SUSTAIN, 90);
    render_blocks(5);
    uint16_t ids[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, ids) == NOJU_VOICE_COUNT);
    unsigned stages = 0;
    for (unsigned v = 0; v < NOJU_VOICE_COUNT; ++v) {
        const struct synthinfo *s = synth[voice_to_base_osc[ids[v]]];
        if (!AMY_IS_SET(s->note_on_clock)) continue;
        if (s->midi_note == 60 && s->live_stage == LIVE_HOLD) stages |= 1;
        if (s->midi_note == 67 && s->live_stage == LIVE_ATTACK) stages |= 2;
    }
    assert(stages == 3);
    second[0] = 0x80;
    tulip_win_midi_route(second, sizeof(second));
    render_blocks(50);
    assert(noju_peak(2) > 0);
    noju_note(false);
    render_blocks(50);
    assert(noju_peak(2) == 0);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    noju_pedal(true);
    strong_chord(true);
    render_blocks(10);
    size_t allocs = allocation_attempts;
    LARGE_INTEGER frequency, start;
    assert(QueryPerformanceFrequency(&frequency));
    double total = 0, worst = 0, control = 0, slowest = 0;
    unsigned peak = 0;
    for (unsigned i = 0; i < 96; ++i) {
        if (i == 48) {
            size_t bytes = live_bytes;
            strong_chord(false);
            printf("NOJU Note Off dispatch: %zu allocations outside edits/render\n", allocation_attempts - allocs);
            assert(live_bytes == bytes);
            allocs = allocation_attempts;
            render_blocks(1);
        }
        const unsigned values[] = {10,90,20,25,600,1100,80,75,20,80,30,70,7,17,2,2,
                                   100,150,160,210,55,65,70,120};
        assert(QueryPerformanceCounter(&start));
        for (unsigned t = 0; t < 2; ++t) {
            live_set(NOJU_PARAM_TONE_A_WAVEFORM + t, i % 2 ? NOJU_WAVE_TRIANGLE : NOJU_WAVE_PULSE);
            for (unsigned j = t; j < 24; j += 2) {
                if (j == 14 + t) continue;
                live_set(j + 1, values[j] + (i / 2) % 2);
            }
        }
        double us = elapsed_us(start, frequency);
        control += us;
        if (us > slowest) slowest = us;
        assert(amy_global.delta_qsize == 12);
        assert(QueryPerformanceCounter(&start));
        unsigned level = noju_peak(1);
        us = elapsed_us(start, frequency);
        total += us;
        if (us > worst) worst = us;
        assert(level > 0 && !amy_global.delta_queue);
        if (level > peak) peak = level;
        assert(allocation_attempts == allocs);
    }
    assert(allocation_attempts == allocs);
    noju_pedal(false);
    render_blocks(100);
    assert(noju_peak(2) == 0);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    render_blocks(24);
    assert_noju_defaults(NOJU_PRESET_INIT);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    printf("NOJU live edits: 96 batches, render %.2f/%.2f us, controls %.2f/%.2f us, peak %u\n",
           total / 96, worst, control / 96, slowest, peak);
    puts("PASS: NOJU live edits on both tones, held and sustained");
}

static uint8_t user_record[81], catalog_record[80];
static size_t user_length, catalog_length;
static unsigned storage_calls;
static bool reject_commit;

static preset_result bank_read(const char *name, uint8_t *data, size_t cap, size_t *n) {
    ++storage_calls;
    bool catalog = !strcmp(name, "p4e4f4a55-128");
    assert(catalog || !strcmp(name, "p4e4f4a55-127"));
    *n = catalog ? catalog_length : user_length;
    if (!*n) return PRESET_EMPTY;
    assert(cap >= *n);
    memcpy(data, catalog ? catalog_record : user_record, *n);
    return PRESET_OK;
}

static bool bank_replace(const char *name, const uint8_t *data, size_t n) {
    ++storage_calls;
    if (reject_commit) return false;
    bool catalog = !strcmp(name, "p4e4f4a55-128");
    assert(catalog || !strcmp(name, "p4e4f4a55-127"));
    assert(n <= sizeof(user_record));
    memcpy(catalog ? catalog_record : user_record, data, n);
    if (catalog) catalog_length = n;
    else user_length = n;
    return true;
}

static void test_saved_sound(void) {
    static const preset_store store = {bank_read, bank_replace};
    static const unsigned targets[] = {
        0,100, 40,20, 100,8000, 120,50, 0,100, 10,90, 0,24,
        NOJU_WAVE_PULSE,NOJU_WAVE_PULSE, 1,25, 2,80, 100,35, 40,180
    };
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    modula_noju_storage(&store);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    for (int i = 23; i >= 0; --i)
        assert(set_parameter(i + 1, targets[i]) == NOJU_PARAM_OK);
    render_blocks(40);
    noju_note(true);
    render_blocks(5);
    live_set(NOJU_PARAM_TONE_A_PITCH, 12);
    render_blocks(5);
    live_set(NOJU_PARAM_TONE_A_PITCH, 0); // save mid-glide, before convergence
    reject_commit = true;
    tulip_win_amy_control_lock();
    assert(modula_noju_save(127) == PRESET_IO && modula_noju_is_edited());
    assert(modula_noju_current_preset() == NOJU_PRESET_PAD);
    reject_commit = false;
    assert(modula_noju_save_named(127, "123456789012") == PRESET_OK && !modula_noju_is_edited());
    tulip_win_amy_control_unlock();
    unsigned offset = 16 + 2 * (NOJU_PARAM_TONE_A_PITCH - 1);
    assert(!user_record[offset] && !user_record[offset+1]);
    noju_note(false);
    render_blocks(100);
    assert(user_length == 81 && (user_record[12] | user_record[13] << 8) == 439);
    assert((user_record[14] | user_record[15] << 8) == 442);
    unsigned calls = storage_calls;
    uint64_t signature = noju_signature();
    assert(calls == storage_calls);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    noju_note(true);
    render_blocks(4);
    assert(recall(127) == NOJU_RECALL_OK && modula_noju_current_preset() == 127);
    noju_note(false);
    render_blocks(100);
    assert(recall(127) == NOJU_RECALL_OK);
    assert(noju_signature() == signature);
    assert(set_parameter(NOJU_PARAM_TONE_A_ATTACK_MS, 5000) == NOJU_PARAM_OK);
    assert(modula_noju_is_edited());
    tulip_win_amy_control_lock();
    assert(modula_noju_reset() == NOJU_RECALL_OK && !modula_noju_is_edited());
    tulip_win_amy_control_unlock();
    assert(set_parameter(NOJU_PARAM_TONE_B_RELEASE_MS, 5000) == NOJU_PARAM_OK);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_noju_current_preset() == 127 && !modula_noju_is_edited());
    assert(!strcmp(modula_noju_name(), "123456789012"));
    for (unsigned i = 0; i < 24; ++i) assert_parameter_target(i + 1, targets[i]);
    assert(noju_signature() == signature);
    assert(set_parameter(NOJU_PARAM_NOISE, 3) == NOJU_PARAM_OK && modula_noju_is_edited());
    // Replace our in-memory fixture with a checksummed v3 record with noise.
    user_record[76] = 3;
    uint32_t v3_sum = 2166136261u;
    for (unsigned i = 0; i < 77; ++i) v3_sum = (v3_sum ^ user_record[i]) * 16777619u;
    for (unsigned i = 0; i < 4; ++i) user_record[77+i] = v3_sum >> (8*i);
    assert(set_parameter(NOJU_PARAM_NOISE, 0) == NOJU_PARAM_OK);
    noju_note(true);
    render_blocks(4);
    assert(recall(127) == NOJU_RECALL_OK);
    render_blocks(24);
    assert_parameter_target(NOJU_PARAM_NOISE, 3);
    assert(set_parameter(NOJU_PARAM_NOISE, 0) == NOJU_PARAM_OK && modula_noju_is_edited());
    assert(modula_noju_reset() == NOJU_RECALL_OK && !modula_noju_is_edited());
    assert_parameter_target(NOJU_PARAM_NOISE, 3);
    noju_note(false);
    render_blocks(100);
    // Named v2 is an exact prefix. Its full name survives, with noise off.
    user_length = 80;
    user_record[8] = 2;
    user_record[10] = user_record[11] = 64;
    uint32_t v2_sum = 2166136261u;
    for (unsigned i = 0; i < 76; ++i) v2_sum = (v2_sum ^ user_record[i]) * 16777619u;
    for (unsigned i = 0; i < 4; ++i) user_record[76+i] = v2_sum >> (8*i);
    assert(set_parameter(NOJU_PARAM_NOISE, 5) == NOJU_PARAM_OK);
    render_blocks(25);
    assert(recall(127) == NOJU_RECALL_OK && !strcmp(modula_noju_name(), "123456789012"));
    assert_parameter_target(NOJU_PARAM_NOISE, 0);
    assert(!modula_noju_is_edited());
    // Rebuild the exact v1 representation for strict compatibility/recovery probes.
    user_length = 68;
    user_record[8] = 1;
    user_record[10] = user_record[11] = 52;
    uint32_t legacy_sum = 2166136261u;
    for (unsigned i = 0; i < 64; ++i) legacy_sum = (legacy_sum ^ user_record[i]) * 16777619u;
    for (unsigned i = 0; i < 4; ++i) user_record[64+i] = legacy_sum >> (8*i);
    assert(recall(127) == NOJU_RECALL_OK);
    assert(!strcmp(modula_noju_name(), "User 127"));
    assert_parameter_target(NOJU_PARAM_NOISE, 0);
    uint8_t original[68], damaged[68];
    memcpy(original, user_record, sizeof(original));
    user_record[24] = user_record[25] = 0;
    legacy_sum = 2166136261u;
    for (unsigned i = 0; i < 64; ++i) legacy_sum = (legacy_sum ^ user_record[i]) * 16777619u;
    for (unsigned i = 0; i < 4; ++i) user_record[64+i] = legacy_sum >> (8*i);
    assert(recall(127) == NOJU_RECALL_OK && modula_noju_filters() == 2 && !modula_noju_is_edited());
    assert_parameter_target(NOJU_PARAM_TONE_A_CUTOFF_HZ, 1000);
    memcpy(user_record, original, sizeof(original));
    assert(recall(127) == NOJU_RECALL_OK);
    const unsigned offsets[] = {16, 12, 44, 24, 18};
    for (unsigned k = 0; k < 5; ++k) {
        memcpy(user_record, original, sizeof(original));
        user_record[offsets[k] + 1] = 255;
        if (k == 4) user_record[17] = 255;
        // Keep the existing v1 record checksum valid to exercise musical validation.
        uint32_t sum = 2166136261u;
        for (unsigned i = 0; i < 64; ++i) sum = (sum ^ user_record[i]) * 16777619u;
        for (unsigned i = 0; i < 4; ++i) user_record[64 + i] = (uint8_t)(sum >> (8 * i));
        memcpy(damaged, user_record, sizeof(damaged));
        assert(recall(127) == NOJU_RECALL_STORAGE && modula_noju_current_preset() == 127);
        for (int i = 0; i < 24; ++i) assert_parameter_target(i + 1, targets[i]);
        assert(modula_module_deactivate() == MODULA_MODULE_OK);
        render_blocks(1);
        assert(modula_module_activate() == MODULA_MODULE_OK);
        if (!k) {
            assert(modula_noju_restore_status() == PRESET_RECOVERED && modula_noju_is_edited());
            assert(modula_noju_reset() == NOJU_RECALL_STORAGE && modula_noju_is_edited());
            assert(modula_noju_current_preset() == 127);
            assert_parameter_target(1, modula_noju_initial(1));
            for (int i = 1; i < 24; ++i) assert_parameter_target(i + 1, targets[i]);
        } else {
            assert(modula_noju_restore_status() == PRESET_CORRUPT);
            assert_noju_defaults(NOJU_PRESET_INIT);
        }
        assert(!memcmp(user_record, damaged, sizeof(damaged)));
        memcpy(user_record, original, sizeof(original));
        assert(recall(127) == NOJU_RECALL_OK);
    }
    user_record[16] ^= 1;
    assert(recall(127) == NOJU_RECALL_STORAGE && modula_noju_current_preset() == 127);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(modula_noju_restore_status() == PRESET_CORRUPT);
    assert_noju_defaults(NOJU_PRESET_INIT);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    modula_noju_storage(NULL);
    assert_released();
    puts("PASS: NOJU complete saved sound, PCM, rejection, reset and restart");
}

static void test_runtime_reset(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    noju_pedal(true);
    play_pan_chord(true);
    render_blocks(40);
    LARGE_INTEGER freq, a, b, c;
    QueryPerformanceFrequency(&freq);
    long long control = 0, render = 0, peak = 0;
    unsigned depth = 0;
    size_t attempts = allocation_attempts;
    for (unsigned i = 0; i < 256; ++i) {
        QueryPerformanceCounter(&a);
        assert(set_parameter(NOJU_PARAM_TONE_A_PAN, 21 + i % 40) == NOJU_PARAM_OK);
        QueryPerformanceCounter(&b);
        if (amy_global.delta_qsize > depth) depth = amy_global.delta_qsize;
        render_blocks(1);
        QueryPerformanceCounter(&c);
        control += b.QuadPart - a.QuadPart;
        render += c.QuadPart - b.QuadPart;
        if (peak < c.QuadPart - b.QuadPart) peak = c.QuadPart - b.QuadPart;
    }
    double us = 1e6 / freq.QuadPart;
    printf("Runtime healthy 256 render mean %.2f peak %.2f control %.2f us depth %u heap %zu allocations %zu\n",
           render*us/256, peak*us, control*us/256, depth, live_bytes, allocation_attempts-attempts);
    assert(attempts == allocation_attempts);
    amy_event pending = amy_default_event();
    pending.synth = 1;
    pending.midi_note = 80;
    pending.velocity = 0.7f;
    pending.time = amy_sysclock() + 100;
    amy_add_event(&pending);
    assert(set_parameter(NOJU_PARAM_TONE_A_PAN, 17) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_PULSE_WIDTH, 37) == NOJU_PARAM_OK);
    assert(amy_global.delta_queue);
    QueryPerformanceCounter(&a);
    amy_overload_failsafe();
    render_blocks(2);
    QueryPerformanceCounter(&b);
    printf("Runtime legacy reset %.2f us instrument=%d preset=%d dirty=%d\n",
           (b.QuadPart-a.QuadPart)*us, instrument_number_exists(1, NULL),
           modula_noju_current_preset(), modula_noju_is_edited());
    assert(!instrument_number_exists(1, NULL));
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT);
    unsigned calls = storage_calls;
    QueryPerformanceCounter(&a);
    modula_noju_resume_on_activation(true);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    fail_amy_malloc_countdown = 4;
    assert(modula_module_activate() == MODULA_MODULE_ACTIVATE_FAILED);
    assert(!instrument_number_exists(1, NULL) && !modula_noju_current_preset());
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_INACTIVE);
    assert(set_parameter(NOJU_PARAM_TONE_A_PAN, 90) == NOJU_PARAM_INACTIVE);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    QueryPerformanceCounter(&b);
    assert(modula_noju_current_preset() == NOJU_PRESET_INIT && modula_noju_is_edited());
    assert_parameter_target(NOJU_PARAM_TONE_A_PAN, 17);
    assert_parameter_target(NOJU_PARAM_TONE_B_PULSE_WIDTH, 37);
    assert(storage_calls == calls);

    // Mirror the owner's second fault after successful activation consumed
    // the slot. A fallback to ordinary activation would read this store.
    static const preset_store store = {bank_read, bank_replace};
    modula_noju_storage(&store);
    modula_noju_resume_on_activation(true);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(storage_calls == calls && modula_noju_current_preset() == NOJU_PRESET_INIT);
    assert(modula_noju_is_edited());
    assert_parameter_target(NOJU_PARAM_TONE_A_PAN, 17);
    assert_parameter_target(NOJU_PARAM_TONE_B_PULSE_WIDTH, 37);
    modula_noju_storage(NULL);
    uint16_t voices[MAX_VOICES_PER_INSTRUMENT];
    assert(instrument_get_num_voices(1, voices) == NOJU_VOICE_COUNT);
    for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i)
        for (unsigned j = 0; j < 6; ++j)
            assert(osc_to_voice[voice_to_base_osc[voices[i]] + j] == voices[i]);
    for (unsigned i = 0; i < 128; ++i) {
        const int16_t *pcm = amy_simple_fill_buffer();
        for (unsigned j = 0; j < AMY_BLOCK_SIZE * AMY_NCHANS; ++j) assert(!pcm[j]);
    }
    assert(!amy_global.delta_queue);
    uint64_t hash = noju_signature();
    const int16_t *tail = amy_simple_fill_buffer();
    for (unsigned j = 0; j < AMY_BLOCK_SIZE * AMY_NCHANS; ++j) assert(!tail[j]);
    // Restoring just the two edits must match the original saved reference.
    assert(set_parameter(NOJU_PARAM_TONE_A_PAN, modula_noju_initial(NOJU_PARAM_TONE_A_PAN)) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_PULSE_WIDTH, modula_noju_initial(NOJU_PARAM_TONE_B_PULSE_WIDTH)) == NOJU_PARAM_OK);
    assert(!modula_noju_is_edited() && storage_calls == calls);
    puts("PASS: second RAM activation, latent edit and saved reference");
    printf("PASS: overload cold recovery %.2f us with failed activation, heap %zu, fresh PCM %llu\n",
           (b.QuadPart-a.QuadPart)*us, live_bytes, (unsigned long long)hash);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
}

static void test_input_bounds(void) {
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    assert(recall(NOJU_PRESET_PAD) == NOJU_RECALL_OK);
    assert(set_parameter(NOJU_PARAM_TONE_A_WAVEFORM, NOJU_WAVE_PULSE) == NOJU_PARAM_OK);
    assert(set_parameter(NOJU_PARAM_TONE_B_WAVEFORM, NOJU_WAVE_PULSE) == NOJU_PARAM_OK);
    render_blocks(24); // Warm AMY before counting control allocations.
    size_t attempts = allocation_attempts;
    const noju_parameter_id ids[] = {0, NOJU_PARAM_NOISE + 1, -1, INT_MIN, INT_MAX, UINT_MAX};
    for (unsigned j = 0; j < sizeof(ids)/sizeof(ids[0]); ++j) {
        unsigned out;
        assert(!modula_noju_range(ids[j]) && !modula_noju_get_parameter(ids[j], &out));
        assert(set_parameter(ids[j], 1) == NOJU_PARAM_INVALID);
    }
    for (unsigned id = 1; id <= NOJU_PARAM_NOISE; ++id) {
        render_blocks(24);
        const noju_range *r = modula_noju_range(id);
        int64_t lo = r->min, hi = r->max;
        const int64_t cases[] = {lo-1, lo, lo+1, hi-1, hi, hi+1, 0, -1, INT_MIN,
            INT_MAX, UINT_MAX, INT64_MIN, INT64_MAX, 256, 65536+lo, (INT64_C(1)<<32)+lo};
        for (unsigned j = 0; j < sizeof(cases)/sizeof(cases[0]); ++j) {
            unsigned prior;
            assert(modula_noju_get_parameter(id, &prior));
            unsigned queued = amy_global.delta_qsize;
            int64_t x = cases[j];
            bool valid = x >= lo && x <= hi;
            assert(set_parameter(id, x) == (valid ? NOJU_PARAM_OK : NOJU_PARAM_INVALID));
            assert_parameter_target(id, valid ? (unsigned)x : prior);
            if (!valid) {
                assert(amy_global.delta_qsize == queued);
                assert(set_parameter(id, lo) == NOJU_PARAM_OK);
                assert_parameter_target(id, (unsigned)lo);
            }
        }
    }
    render_blocks(24);
    tulip_win_amy_control_lock();
    amy_voice_edit edit = {.field = AMY_RELEASE_MS, .expected_wave = AMY_WIRE_SINE};
    const float bad[] = {NAN, INFINITY, -INFINITY, -1, 0x1p32f};
    for (unsigned i = 0; i < sizeof(bad)/sizeof(bad[0]); ++i) {
        edit.value = bad[i];
        assert(amy_voice_apply(&edit) == AMY_EDIT_FAILED);
    }
    edit.value = 50;
    edit.slot = UINT_MAX;
    assert(amy_voice_apply(&edit) == AMY_EDIT_FAILED);
    edit.slot = 0;
    edit.field = (amy_voice_field)UINT_MAX;
    assert(amy_voice_apply(&edit) == AMY_EDIT_FAILED);
    tulip_win_amy_control_unlock();
    assert(attempts == allocation_attempts);
    assert(recall(NOJU_PRESET_INIT) == NOJU_RECALL_OK);
    uint8_t channel = win_midi_channel();
    win_midi_request_channel(256);
    win_midi_service_channel();
    assert(win_midi_channel() == channel);
    uint8_t note[] = {0x90, 60, 100};
    unsigned queued = amy_global.delta_qsize;
    tulip_win_midi_route(NULL, 3);
    const size_t lengths[] = {0, 1, 2, 4, 259, SIZE_MAX};
    for (unsigned i = 0; i < sizeof(lengths)/sizeof(lengths[0]); ++i)
        tulip_win_midi_route(note, lengths[i]);
    assert(amy_global.delta_qsize == queued);
    uint32_t seed = 0x11c0ffeeu;
    for (unsigned i = 0; i < 256; ++i) {
        seed = seed * 1664525u + 1013904223u;
        uint8_t malformed[] = {0x90, 60, 100};
        malformed[1 + (i & 1)] = 128 | (seed >> 24);
        tulip_win_midi_route(malformed, sizeof(malformed));
        assert(amy_global.delta_qsize == queued);
        noju_note(true);
        assert(amy_global.delta_qsize > queued);
        noju_note(false);
        render_blocks(2);
        queued = amy_global.delta_qsize;
    }
    render_blocks(420);
    noju_signature();
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    assert_released();
    puts("PASS: ROBUSTNESS-001 boundaries and recovery");
}

// Optional deterministic PCM witness. One fresh process per Noise setting.
static int render_bank(const char *path) {
    FILE *out = fopen(path, "wb");
    assert(out);
    srand(1);
    begin(0, 0);
    assert(amy_core_init(offline_config()) == AMY_OK);
    assert(modula_module_load(0) == MODULA_MODULE_OK);
    assert(modula_module_activate() == MODULA_MODULE_OK);
    int noise = atoi(getenv("MODULA_TEST_NOISE"));
    for (int id = NOJU_PRESET_INIT; id <= NOJU_FACTORY_COUNT; ++id) {
        assert(recall(id) == NOJU_RECALL_OK);
        render_blocks(4);
        if (noise) assert(set_parameter(NOJU_PARAM_NOISE, noise) == NOJU_PARAM_OK);
        render_blocks(24);
        noju_note(true);
        for (unsigned block = 0; block < 144; ++block) {
            if (block == 96) noju_note(false);
            const int16_t *samples = amy_simple_fill_buffer();
            size_t count = AMY_BLOCK_SIZE * AMY_NCHANS;
            assert(samples && fwrite(samples, sizeof(*samples), count, out) == count);
        }
        render_blocks(420);
    }
    assert(fclose(out) == 0);
    printf("PCM %d sounds, noise %d, block %d, channels %d\n",
           NOJU_FACTORY_COUNT, noise, AMY_BLOCK_SIZE, AMY_NCHANS);
    assert(modula_module_deactivate() == MODULA_MODULE_OK);
    render_blocks(1);
    assert(modula_module_unload() == MODULA_MODULE_OK);
    assert(amy_core_deinit() == AMY_OK);
    return 0;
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
    if (getenv("MODULA_TEST_PCM") && getenv("MODULA_TEST_NOISE"))
        return render_bank(getenv("MODULA_TEST_PCM"));
    amy_config_t config = offline_config();
    test_failures(config);
    config.max_buses = 2;
    config.platform.multicore = 1;
    test_failures(config);
    test_user_pcm();
    test_noju_module(false);
    test_noju_module(true);
    test_noju_presets();
    test_noju_lock_contention();
    test_noju_pan();
    test_noju_live_tone_controls();
    test_noju_oscillators_and_envelopes();
    test_noju_combined();
    test_runtime_reset();
    test_saved_sound();
    test_input_bounds();
    test_live_edits();
    test_panic();
    test_qualification_noju();
    test_live_recall();
    return 0;
}
