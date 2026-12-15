

#include <stdio.h>
#include <string.h>
#include "polyfills.h"
#include "tulip_helpers.h"

#include "py/runtime.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "extmod/vfs.h"
#include "py/stream.h"
#ifndef __EMSCRIPTEN__
#include "amy.h"
#endif
#ifndef __EMSCRIPTEN__
#include "amy_midi.h"
#endif
#include "amy_connector.h"
#ifndef MODULA_NATIVE_LVGL
#include "tsequencer.h"
#endif
#include "vm_callbacks.h"
#if !defined(AMYBOARD) && !defined(AMYBOARD_WEB) && !defined(AMYBOARD_VCV)
#ifndef MODULA_NATIVE_LVGL
#include "ui.h"
#endif
#include "lodepng.h"
#include "keyscan.h"
#include "display.h"
#include "bresenham.h"
#endif
#include "genhdr/mpversion.h"

#ifdef TULIP_WINDOWS_PORT
#include "win_midi.h"

// Keep argument conversion and Python allocation outside the control lock.
static void win_amy_send(char *message, bool sysex) {
    tulip_win_amy_control_lock();
    if (sysex) amy_send_wire_from_sysex(message);
    else amy_add_message(message);
    tulip_win_amy_control_unlock();
}

static void win_amy_process_byte(uint8_t byte, uint8_t source) {
    tulip_win_amy_control_lock();
    amy_process_single_midi_byte(byte, source);
    tulip_win_amy_control_unlock();
}

static void *win_amy_yield_synth(uint8_t synth, char *text, size_t len, bool fx, void *state) {
    tulip_win_amy_control_lock();
    void *next = yield_synth_commands(synth, text, len, fx, state);
    tulip_win_amy_control_unlock();
    return next;
}

static char *win_amy_dump_state(int *len) {
    tulip_win_amy_control_lock();
    char *state = amy_dump_state_to_string(len);
    tulip_win_amy_control_unlock();
    return state;
}

#define amy_add_message(message) win_amy_send(message, false)
#define amy_send_wire_from_sysex(message) win_amy_send(message, true)
#define amy_process_single_midi_byte win_amy_process_byte
#define yield_synth_commands win_amy_yield_synth
#define amy_dump_state_to_string win_amy_dump_state
#endif

#if (defined(TULIP_WINDOWS_PORT) && !defined(MODULA_NATIVE_LVGL)) || (defined(ESP_PLATFORM) && defined(TULIP))
atomic_uint tulip_vm_callbacks_enabled;
#endif

#ifdef ESP_PLATFORM
#include "tasks.h"
#include "driver/rtc_io.h"
#endif



#ifndef __EMSCRIPTEN__
// Generated MicroPython wrappers for AMY's table-driven C API (tulip.amy_send,
// tulip.amy_ticks_ms, tulip.amy_get_synth_commands, ...). On web these are
// compiled out; the JS passthrough (amy/src/amy_c_api.generated.js) installs
// the same names at runtime. Regenerate in amy/ with `make c-api`.
#include "amy_c_api_mp.inc"
#endif
#ifdef TULIP_WINDOWS_PORT
#undef amy_process_single_midi_byte
#undef yield_synth_commands
#undef amy_dump_state_to_string
#endif

STATIC mp_obj_t tulip_ticks_ms(size_t n_args, const mp_obj_t *args) {
    // 64-bit, so this never rolls over -- user code can compare and subtract
    // these directly. The 32-bit get_ticks_ms() went negative after 24.9 days
    // and wrapped to zero at 49.7, silently breaking every
    // `ticks_ms() > deadline` in Python.
    return mp_obj_new_int_from_ll(get_time_ms());
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_ticks_ms_obj, 0, 0, tulip_ticks_ms);

STATIC mp_obj_t tulip_stderr_write(size_t n_args, const mp_obj_t *args) {
    const char *msg = mp_obj_str_get_str(args[0]);
    fprintf(stderr, "%s\n", msg);
    fflush(stderr);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_stderr_write_obj, 1, 1, tulip_stderr_write);




STATIC mp_obj_t tulip_board(size_t n_args, const mp_obj_t *args) {
#ifdef TULIP4_R11
    return mp_obj_new_str("TULIP4_R11", strlen("TULIP4_R11"));
#elif defined MATOUCH7
    return mp_obj_new_str("MATOUCH7", strlen("MATOUCH7"));
#elif defined TDECK
    return mp_obj_new_str("TDECK", strlen("TDECK"));
#elif defined N16R8
    return mp_obj_new_str("N16R8", strlen("N16R8"));
#elif defined N32R8
    return mp_obj_new_str("N32R8", strlen("N32R8"));
#elif defined TULIP_DESKTOP
    return mp_obj_new_str("DESKTOP", strlen("DESKTOP"));    
#elif defined TULIP_WEB
    return mp_obj_new_str("WEB", strlen("WEB"));    
#elif defined AMYBOARD_WEB
    return mp_obj_new_str("AMYBOARD_WEB", strlen("AMYBOARD_WEB"));    
#elif defined AMYBOARD_VCV
    return mp_obj_new_str("AMYBOARD_VCV", strlen("AMYBOARD_VCV"));    
#elif defined AMYBOARD
    return mp_obj_new_str("AMYBOARD", strlen("AMYBOARD"));    
#else    
    return mp_obj_new_str("OTHER", strlen("OTHER"));
#endif
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_board_obj, 0, 0, tulip_board);

#ifdef TULIP_WINDOWS_PORT
// Windows desktop port only (NOT every _WIN32 build â€” the VCV Windows plugin
// compiles this file too but links neither win_mphal.c nor win_http.c).
// Open a debug console window at runtime (the Windows desktop build is a
// GUI-subsystem app with no console by default). Returns True on success.
extern int tulip_win_console_open(void);
STATIC mp_obj_t tulip_win_console(void) {
    return mp_obj_new_bool(tulip_win_console_open());
}
STATIC MP_DEFINE_CONST_FUN_OBJ_0(tulip_win_console_obj, tulip_win_console);

// WinHTTP fetch backing tuliprequests on the socket-less MinGW build.
extern mp_obj_t tulip_win_http_fetch(size_t n_args, const mp_obj_t *args);
extern const mp_obj_fun_builtin_var_t tulip_win_http_fetch_obj;
#endif

#ifndef MODULA_NATIVE_LVGL
MP_DECLARE_CONST_FUN_OBJ_KW(tulip_amy_message_obj);
MP_REGISTER_ROOT_POINTER(mp_obj_t midi_callback);

STATIC mp_obj_t tulip_midi_callback(size_t n_args, const mp_obj_t *args) {
    MP_STATE_PORT(midi_callback) = args[0];
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_midi_callback_obj, 1, 1, tulip_midi_callback);

// Called (via mp_sched_schedule from the AMY render task) when AMY's CPU
// overload failsafe trips, with the render load percent as a small int.
MP_REGISTER_ROOT_POINTER(mp_obj_t amy_overload_callback);

STATIC mp_obj_t tulip_amy_overload_callback(size_t n_args, const mp_obj_t *args) {
    MP_STATE_PORT(amy_overload_callback) = (args[0] == mp_const_none) ? NULL : args[0];
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amy_overload_callback_obj, 1, 1, tulip_amy_overload_callback);
#endif

// tulip.external_midi_sync() is defined in tulip.py: it sends the AMY wire
// command (external_midi_sync / zC) so it also works on the web builds, where
// AMY is a separate WASM module reachable only via the wire protocol.

#ifndef __EMSCRIPTEN__
// amy_get_output_buffer / amy_get_input_buffer / amy_get_synth_commands are
// generated (amy_c_api_mp.inc above). Only the retained-pointer input-buffer
// setter stays hand-written: it holds on to the caller's buffer, which the
// table-driven kinds don't model.
STATIC mp_obj_t tulip_amy_set_external_input_buffer(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t bufinfo;
    mp_get_buffer(args[0], &bufinfo, MP_BUFFER_READ);
    if(bufinfo.len!=1024) {  mp_raise_ValueError(MP_ERROR_TEXT("bytes len must be 1024")); }
    amy_set_external_input_buffer((int16_t*)bufinfo.buf);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amy_set_external_input_buffer_obj, 1, 1, tulip_amy_set_external_input_buffer);

// tulip.amy_pcm_buffer(preset) -> (samples, channels, samplerate, midinote) for
// an in-memory PCM preset (load_sample / start_sample), or None otherwise.
// samples is an int16 memoryview straight over AMY's sample RAM (no copy),
// frames * channels interleaved. It dangles once the preset is unloaded or
// reloaded -- use it and drop it.
STATIC mp_obj_t tulip_amy_pcm_buffer(size_t n_args, const mp_obj_t *args) {
    uint32_t frames = 0, samplerate = 0;
    uint8_t channels = 0;
    float midinote = 0;
    const int16_t *ram = pcm_get_memory_preset(mp_obj_get_int(args[0]), &frames, &channels, &samplerate, &midinote);
    if (ram == NULL || frames == 0) { return mp_const_none; }
    mp_obj_t items[4] = {
        mp_obj_new_memoryview('h', frames * channels, (void *)ram),
        mp_obj_new_int(channels),
        mp_obj_new_int(samplerate),
        mp_obj_new_float(midinote),
    };
    return mp_obj_new_tuple(4, items);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amy_pcm_buffer_obj, 1, 1, tulip_amy_pcm_buffer);

STATIC mp_obj_t tulip_sequencer_start(void) {
    extern void sequencer_midi_start(void);
    sequencer_midi_start();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_0(tulip_sequencer_start_obj, tulip_sequencer_start);

#endif

#if defined(ESP_PLATFORM) || defined(AMYBOARD_VCV)
STATIC mp_obj_t tulip_amy_set_external_channel(size_t n_args, const mp_obj_t *args) {
    // Validate in the wide type: narrowing first would let 65536 + n or 256 + n select a valid entry.
    mp_int_t osc = mp_obj_get_int(args[0]);
    mp_int_t ch = mp_obj_get_int(args[1]);  // 0 = clear, 1..TULIP_CV_CHANNELS = output channel + 1
    uint16_t map_len = __atomic_load_n(&external_map_len, __ATOMIC_ACQUIRE);
    if (map_len == 0) mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("external map unavailable"));
    if (osc < 0 || osc >= map_len) mp_raise_ValueError(MP_ERROR_TEXT("osc"));
    if (ch < 0 || ch > TULIP_CV_CHANNELS) mp_raise_ValueError(MP_ERROR_TEXT("channel"));
    uint8_t *map = __atomic_load_n(&external_map, __ATOMIC_RELAXED);
    __atomic_store_n(&map[osc], (uint8_t)ch, __ATOMIC_RELAXED);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amy_set_external_channel_obj, 2, 2, tulip_amy_set_external_channel);

// Map a synth number to a CV output channel (1-based, 0 = clear)
extern uint8_t cv_synth_map[MAX_CV_SYNTHS];
STATIC mp_obj_t tulip_set_cv_synth(size_t n_args, const mp_obj_t *args) {
    mp_int_t synth = mp_obj_get_int(args[0]);
    mp_int_t cv_channel = mp_obj_get_int(args[1]);  // 1 = CV1, 2 = CV2, 0 = clear
    if (synth < 0 || synth >= MAX_CV_SYNTHS) mp_raise_ValueError(MP_ERROR_TEXT("synth"));
    if (cv_channel < 0 || cv_channel > TULIP_CV_CHANNELS) mp_raise_ValueError(MP_ERROR_TEXT("channel"));
    __atomic_store_n(&cv_synth_map[synth], (uint8_t)cv_channel, __ATOMIC_RELAXED);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_set_cv_synth_obj, 2, 2, tulip_set_cv_synth);
#endif

#ifndef MODULA_NATIVE_LVGL
STATIC mp_obj_t tulip_defer(size_t n_args, const mp_obj_t *args) {
    int64_t due_ms = get_time_ms() + mp_obj_get_int(args[2]);
    for (uint8_t slot = 0; slot < DEFER_SLOTS; slot++) {
        if (__atomic_load_n(&MP_STATE_PORT(defer_callbacks)[slot], __ATOMIC_ACQUIRE) == MP_OBJ_NULL) {
            MP_STATE_PORT(defer_args)[slot] = args[1];
            defer_sysclock[slot] = due_ms;
            __atomic_store_n(&MP_STATE_PORT(defer_callbacks)[slot], args[0], __ATOMIC_RELEASE);
            return mp_const_none;
        }
    }
    mp_raise_ValueError(MP_ERROR_TEXT("No more defer slots available"));
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_defer_obj, 3, 3, tulip_defer);



STATIC mp_obj_t tulip_seq_add_callback(size_t n_args, const mp_obj_t *args) {
    int8_t index = -1;
    for(uint8_t slot=0;slot<SEQUENCER_SLOTS;slot++) {
        if(MP_STATE_PORT(sequencer_callbacks)[slot]==NULL) {
            index = slot; slot = SEQUENCER_SLOTS+1;
        }
    }
    if(index>=0) {
        MP_STATE_PORT(sequencer_callbacks)[index] = args[0];
        sequencer_tick[index] = mp_obj_get_int(args[1]);
        sequencer_period[index] = mp_obj_get_int(args[2]);
    } else {
        index = -1;
    }
    return mp_obj_new_int(index);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_seq_add_callback_obj, 3, 3, tulip_seq_add_callback);

STATIC mp_obj_t tulip_seq_remove_callback(size_t n_args, const mp_obj_t *args) {
    int8_t index = mp_obj_get_int(args[0]);
    if(index>=0 && index <SEQUENCER_SLOTS) {
        MP_STATE_PORT(sequencer_callbacks)[index] = NULL;
        sequencer_period[index] = 0;
        sequencer_tick[index] = 0;
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_seq_remove_callback_obj, 1, 1, tulip_seq_remove_callback);

STATIC mp_obj_t tulip_seq_remove_callbacks(size_t n_args, const mp_obj_t *args) {
    for(uint8_t i=0;i<SEQUENCER_SLOTS;i++) {
        MP_STATE_PORT(sequencer_callbacks)[i] = NULL;
        sequencer_period[i] = 0;
        sequencer_tick[i] = 0;
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_seq_remove_callbacks_obj, 0, 0, tulip_seq_remove_callbacks);



STATIC mp_obj_t tulip_seq_ticks(size_t n_args, const mp_obj_t *args) {
#ifdef AMY_IS_EXTERNAL
    return mp_obj_new_int(sequencer_tick_count);
#else
    return mp_obj_new_int(amy_global.sequencer_tick_count);
#endif
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_seq_ticks_obj, 0, 0, tulip_seq_ticks);

STATIC mp_obj_t tulip_midi_in(size_t n_args, const mp_obj_t *args) {
    uint8_t bytes[MAX_MIDI_BYTES_PER_MESSAGE];
    uint8_t len = tulip_midi_read_short(bytes);
    return len ? mp_obj_new_bytes(bytes, len) : mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_midi_in_obj, 0, 0, tulip_midi_in);

extern uint8_t * tulip_sysex_buffer;
extern volatile uint16_t tulip_sysex_len;
STATIC mp_obj_t tulip_sysex_in(size_t n_args, const mp_obj_t *args) {
    if(tulip_sysex_len) {
        mp_obj_t sysex_bytes = mp_obj_new_bytes(tulip_sysex_buffer, tulip_sysex_len);
        tulip_sysex_len = 0; // consumed, move on
        return sysex_bytes;
    } 
    return mp_const_none;
}


STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sysex_in_obj, 0, 0, tulip_sysex_in);

extern void tulip_send_midi_out(uint8_t *, uint16_t);

// Downstream tulip_send_midi_out and midi_local take a uint16_t length. Reject anything larger
// before it can be truncated into a shorter, different message.
static uint16_t midi_length_checked(size_t len) {
    if (len > UINT16_MAX) mp_raise_ValueError(MP_ERROR_TEXT("midi too long"));
    return (uint16_t)len;
}

// Converts a Python list of ints (each a byte, 0-255) to a malloc'd byte buffer. mp_obj_get_int can
// raise, as does the range check, so the buffer is released on those paths before the exception continues.
static uint8_t *midi_list_to_buffer(mp_obj_t seq, size_t *out_len) {
    mp_obj_t *items;
    size_t len;
    mp_obj_get_array(seq, &len, &items);
    midi_length_checked(len);
    uint8_t *b = malloc_caps(len ? len : 1, MALLOC_CAP_INTERNAL);
    if (b == NULL) mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("midi buffer"));
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        for(size_t i=0;i<len;i++) {
            mp_int_t value = mp_obj_get_int(items[i]);
            if (value < 0 || value > 255) mp_raise_ValueError(MP_ERROR_TEXT("midi byte"));
            b[i] = (uint8_t)value;
        }
        nlr_pop();
    } else {
        free_caps(b);
        nlr_jump(nlr.ret_val);
    }
    *out_len = len;
    return b;
}

STATIC mp_obj_t tulip_midi_out(size_t n_args, const mp_obj_t *args) {
    if(mp_obj_get_type(args[0]) == &mp_type_bytes) {
        mp_buffer_info_t bufinfo;
        mp_get_buffer(args[0], &bufinfo, MP_BUFFER_READ);
        tulip_send_midi_out((uint8_t*)bufinfo.buf, midi_length_checked(bufinfo.len));
    } else {
        size_t len;
        uint8_t *b = midi_list_to_buffer(args[0], &len);
        tulip_send_midi_out(b, (uint16_t)len);
        free_caps(b);
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_midi_out_obj, 1, 1, tulip_midi_out);


// Send a message on the "local bus", as if it was received from physical midi in
STATIC mp_obj_t tulip_midi_local(size_t n_args, const mp_obj_t *args) {
    if(mp_obj_get_type(args[0]) == &mp_type_bytes) {
        mp_buffer_info_t bufinfo;
        mp_get_buffer(args[0], &bufinfo, MP_BUFFER_READ);
        midi_local((uint8_t*)bufinfo.buf, midi_length_checked(bufinfo.len));
    } else {
        size_t len;
        uint8_t *b = midi_list_to_buffer(args[0], &len);
        midi_local(b, (uint16_t)len);
        free_caps(b);
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_midi_local_obj, 1, 1, tulip_midi_local);
#endif


#ifndef __EMSCRIPTEN__
// tulip.amy_send is generated (amy_capi_mp_send_wire in amy_c_api_mp.inc).

STATIC mp_obj_t tulip_amy_send_sysex(size_t n_args, const mp_obj_t *args) {
#if SYSEX_COPY_SLOTS > 0
    // Read from the next slot in the sysex ring buffer. parse_sysex() writes
    // to sequential slots so that a fast-arriving next sysex doesn't overwrite
    // an unprocessed message (which happens when loop() is CPU-heavy and the
    // mp_sched callback is delayed).
    char *slot = sysex_message_copies[sysex_copy_read_idx];
    sysex_copy_read_idx = (sysex_copy_read_idx + 1) % SYSEX_COPY_SLOTS;
#else
    // No sysex copy ring on this platform: amy (parse_sysex) gates the ring to
    // TULIP/AMYBOARD and dispatches sysex synchronously otherwise, so this
    // scheduled callback is never armed here. Guard avoids a `% 0` (desktop build).
    char *slot = NULL;
#endif
    if (slot) {
        // Use _from_sysex variant so that during a file transfer,
        // this data is routed to parse_transfer_message. Internal
        // amy.send() calls (from sketch loop) use amy_add_message
        // directly and bypass the transfer routing.
        amy_send_wire_from_sysex(slot);
    }
    // ACK the message AFTER processing. The sender (web) waits for this
    // ACK before sending the next message, ensuring only one message is
    // in flight at a time and the ring buffer can't overflow.
    {
        extern void midi_out(uint8_t *bytes, uint16_t len);
        uint8_t ack[] = { 0xF0, 0x00, 0x03, 0x45, 'A', 'K', 0xF7 };
        midi_out(ack, sizeof(ack));
    }
    return mp_const_none;
}
MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amy_send_sysex_obj, 0, 1, tulip_amy_send_sysex);

STATIC mp_obj_t tulip_pcm_load_file(size_t n_args, const mp_obj_t *args) {
    int result = pcm_load_file();
    return mp_obj_new_int(result);
}
MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_pcm_load_file_obj, 0, 1, tulip_pcm_load_file);
#endif




/*

#if !defined(AMYBOARD) && !defined(__EMSCRIPTEN__)
extern char * alles_local_ip;
STATIC mp_obj_t tulip_multicast_start(size_t n_args, const mp_obj_t *args) {
    const char * local_ip = mp_obj_str_get_str(args[0]);
    if(strlen(local_ip)>2) {
        strcpy(alles_local_ip, local_ip);
    }
    alles_init_multicast();
    return mp_const_none;

}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_multicast_start_obj, 1, 1, tulip_multicast_start);

extern uint8_t alive;
extern int16_t client_id;
extern int32_t clocks[255];
extern int32_t ping_times[255];

STATIC mp_obj_t tulip_alles_map(size_t n_args, const mp_obj_t *args) {
    mp_obj_t list = mp_obj_new_list(0, NULL);
    for(uint8_t i=0;i<255;i++) {
        mp_obj_t tuple[3];
        if(clocks[i]>0) {
            tuple[0] = mp_obj_new_int(i);
            tuple[1] = mp_obj_new_int(clocks[i]);
            tuple[2] = mp_obj_new_int(ping_times[i]);
            mp_obj_list_append(list, mp_obj_new_tuple(3, tuple));
        }
    }
    // TODO - sort this so that client 0 is the earliest, etc. Maybe do the sort in python 
    return list;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_alles_map_obj, 0, 0, tulip_alles_map);


#endif

#ifndef AMYBOARD_WEB
extern uint8_t ipv4_quartet;
STATIC mp_obj_t tulip_set_quartet(size_t n_args, const mp_obj_t *args) {
    ipv4_quartet = mp_obj_get_int(args[0]);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_set_quartet_obj, 1, 1, tulip_set_quartet);
#endif
*/
extern float compute_cpu_usage(uint8_t debug);
STATIC mp_obj_t tulip_cpu(size_t n_args, const mp_obj_t *args) {
    // for now just printf to uart
    float idle;
    if(n_args > 0) {
        idle = compute_cpu_usage(1);
    } else {
        idle = compute_cpu_usage(0);
    }
    return mp_obj_new_float_from_f(idle);
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_cpu_obj, 0, 1, tulip_cpu);

#ifndef ESP_PLATFORM
#ifndef __linux__
#ifndef __EMSCRIPTEN__
#ifndef AMYBOARD_VCV
extern char* get_tulip_home_path();
STATIC mp_obj_t tulip_app_path(size_t n_args, const mp_obj_t *args) {
    char * path = get_tulip_home_path();
    return mp_obj_new_str(path, strlen(path));
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_app_path_obj, 0, 0, tulip_app_path);
#endif
#endif
#endif
#endif





STATIC mp_obj_t tulip_build_strings(size_t n_args, const mp_obj_t *args) {
    mp_obj_t tuple[3];
    tuple[0] = mp_obj_new_str(MICROPY_GIT_TAG, strlen(MICROPY_GIT_TAG));
    tuple[1] = mp_obj_new_str(MICROPY_GIT_HASH, strlen(MICROPY_GIT_HASH));
    tuple[2] = mp_obj_new_str(MICROPY_BUILD_DATE, strlen(MICROPY_BUILD_DATE));
    return mp_obj_new_tuple(3, tuple);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_build_strings_obj, 0,0, tulip_build_strings);


#if defined(AMYBOARD)
extern float cv_local_value[2];
extern uint8_t cv_local_override[2];
extern float cv_input_hook(uint16_t channel);
#endif

#if defined(AMYBOARD_WEB)
float cv_local_value[2] = {0, 0};
uint8_t cv_local_override[2] = {0, 0};
// Called by AMY's coef hook with the channel a cv_trigger names, so an out-of-range channel reads as 0
// (as the VCV and AMYboard hooks do) instead of indexing past the array.
float cv_input_hook(uint16_t channel) {
    if (channel >= MP_ARRAY_SIZE(cv_local_value)) return 0;
    return cv_local_value[channel];
}
#endif

#if defined(AMYBOARD_VCV)
// CV jacks: the Rack module writes the input-jack volts each block;
// tulip.cv_local() can override them like on web.
float cv_local_value[2] = {0, 0};
uint8_t cv_local_override[2] = {0, 0};
float amyboard_vcv_cv_in[2] = {0, 0};
float cv_input_hook(uint16_t channel) {
    if (channel > 1) return 0;
    if (cv_local_override[channel]) return cv_local_value[channel];
    return amyboard_vcv_cv_in[channel];
}
#endif

#if defined(AMYBOARD) || defined(AMYBOARD_WEB) || defined(AMYBOARD_VCV)
STATIC mp_obj_t tulip_cv_local(size_t n_args, const mp_obj_t *args) {
    // cv_local_value and cv_local_override have two entries. Validate in the wide type, before narrowing:
    // a uint8_t conversion would wrap 256 onto channel 0 and let 2..255 index past the arrays.
    mp_int_t index = mp_obj_get_int(args[0]);
    if (index < 0 || index >= (mp_int_t)MP_ARRAY_SIZE(cv_local_value)) mp_raise_ValueError(MP_ERROR_TEXT("channel"));
    uint8_t channel = (uint8_t)index;
    if(n_args>1) {
        // Convert first (it can raise), and publish the value before the flag the audio thread tests.
        float value = mp_obj_get_float(args[1]);
        cv_local_value[channel] = value;
        cv_local_override[channel] = 1;
    } else {
        cv_local_override[channel] = 0;
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_cv_local_obj, 1, 2, tulip_cv_local);

STATIC mp_obj_t tulip_cv_in(size_t n_args, const mp_obj_t *args) {
    // Validate in the wide type: a uint8_t conversion would read channel 256 as channel 0. A channel outside
    // the inputs reads as 0, which is what cv_input_hook returns for it on every build.
    mp_int_t channel = (n_args > 0) ? mp_obj_get_int(args[0]) : 0;
    if (channel < 0 || channel >= (mp_int_t)MP_ARRAY_SIZE(cv_local_value)) return mp_obj_new_float(0);
    return mp_obj_new_float(cv_input_hook((uint16_t)channel));
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_cv_in_obj, 0, 1, tulip_cv_in);
#endif


#ifdef AMYBOARD_WEB

uint32_t expand_4bit_oled(uint8_t fourbit) {
    if(fourbit==1)  return 0xff111111;
    if(fourbit==2)  return 0xff222222;
    if(fourbit==3)  return 0xff333333;
    if(fourbit==4)  return 0xff444444;
    if(fourbit==5)  return 0xff555555;
    if(fourbit==6)  return 0xff666666;
    if(fourbit==7)  return 0xff777777;
    if(fourbit==8)  return 0xff888888;
    if(fourbit==9)  return 0xff999999;
    if(fourbit==10) return 0xffAAAAAA;
    if(fourbit==11) return 0xffBBBBBB;
    if(fourbit==12) return 0xffCCCCCC;
    if(fourbit==13) return 0xffDDDDDD;
    if(fourbit==14) return 0xffEEEEEE;
    if(fourbit==15) return 0xffFFFFFF;
    return 0xff000000;
}

// Update the web framebuffer if there is one
STATIC mp_obj_t tulip_framebuf_web_update(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t bufinfo;
    mp_get_buffer(args[0], &bufinfo, MP_BUFFER_READ);
    uint8_t * p = (uint8_t*)bufinfo.buf;
    uint32_t canvas_pixels[256*256];
    uint16_t i = 0;
    for(uint16_t y=0;y<256;y++) {
        for(uint16_t x=0;x<64;x++) {
            uint8_t two_pixels = p[(y/2)*64 + x];
            uint32_t px0 = expand_4bit_oled((two_pixels >> 4) & 0x000F);
            uint32_t px1 = expand_4bit_oled(two_pixels & 0x000F);
            canvas_pixels[i++] = px0;
            canvas_pixels[i++] = px0;
            canvas_pixels[i++] = px1;
            canvas_pixels[i++] = px1;
        }
    }
    EM_ASM_({
      let canvas = document.getElementById("canvas");
      if (!canvas) return;
      let context = canvas.getContext('2d');
      let imageData = context.createImageData($1, $2);
      // .slice() to copy from SharedArrayBuffer into a regular ArrayBuffer
      let src = Module.HEAPU8.slice($0, $0 + $1 * $2 * 4);
      imageData.data.set(src);
      context.putImageData(imageData, 0, 0);
    }, canvas_pixels, 256, 256);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_framebuf_web_update_obj, 1, 1, tulip_framebuf_web_update);

#endif

#ifdef AMYBOARD_VCV
// Same python-facing name as web so amyboard.py's Display can share the push
// path: snapshot the 128x128 4-bit OLED framebuffer for the Rack panel widget.
uint8_t amyboard_vcv_framebuf[128 * 64];
volatile uint32_t amyboard_vcv_framebuf_gen = 0;

STATIC mp_obj_t tulip_framebuf_web_update(size_t n_args, const mp_obj_t *args) {
    mp_buffer_info_t bufinfo;
    mp_get_buffer(args[0], &bufinfo, MP_BUFFER_READ);
    size_t n = bufinfo.len < sizeof(amyboard_vcv_framebuf) ? bufinfo.len : sizeof(amyboard_vcv_framebuf);
    memcpy(amyboard_vcv_framebuf, bufinfo.buf, n);
    amyboard_vcv_framebuf_gen++;
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_framebuf_web_update_obj, 1, 1, tulip_framebuf_web_update);

// Encoders/buttons: the Rack module writes these; amyboard.py polls them.
int32_t amyboard_vcv_encoder_pos[4] = {0, 0, 0, 0};
uint8_t amyboard_vcv_encoder_btn[4] = {0, 0, 0, 0};

STATIC mp_obj_t tulip_vcv_encoder(size_t n_args, const mp_obj_t *args) {
    uint8_t i = mp_obj_get_int(args[0]);
    if (i > 3) return mp_obj_new_int(0);
    return mp_obj_new_int(amyboard_vcv_encoder_pos[i]);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_vcv_encoder_obj, 1, 1, tulip_vcv_encoder);

STATIC mp_obj_t tulip_vcv_encoder_button(size_t n_args, const mp_obj_t *args) {
    uint8_t i = mp_obj_get_int(args[0]);
    if (i > 3) return mp_obj_new_bool(0);
    return mp_obj_new_bool(amyboard_vcv_encoder_btn[i]);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_vcv_encoder_button_obj, 1, 1, tulip_vcv_encoder_button);

// Static CV out (amyboard.cv_out): write volts straight to the CV jack.
// (When a synth is mapped via set_cv_synth, the render hook overwrites this
// every block, same as the hardware DAC.)
extern float amyboard_vcv_cv_out[2];
STATIC mp_obj_t tulip_vcv_cv_out(size_t n_args, const mp_obj_t *args) {
    uint8_t channel = mp_obj_get_int(args[0]);
    if (channel > 1) return mp_const_none;
    amyboard_vcv_cv_out[channel] = mp_obj_get_float(args[1]);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_vcv_cv_out_obj, 2, 2, tulip_vcv_cv_out);
#endif

// Just AMYBOARD c code
#ifdef AMYBOARD

extern int run_amy(uint8_t);

STATIC mp_obj_t tulip_amyboard_start(size_t n_args, const mp_obj_t *args) {
    uint8_t midi_out_pin = mp_obj_get_int(args[0]);
    if (run_amy(midi_out_pin) != 0) {
        mp_raise_OSError(MP_ENOMEM);
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amyboard_start_obj, 1, 1, tulip_amyboard_start);

#if defined(AMYBOARD)
// Switch the MIDI OUT TRS standard live (Type A = pin 14, Type B = pin 15). See
// amyboard.set_midi_type() â€” AMY keeps running; only the UART TX line moves.
extern void amyboard_set_midi_out(uint8_t);
STATIC mp_obj_t tulip_amyboard_set_midi_out(mp_obj_t pin_obj) {
    amyboard_set_midi_out((uint8_t)mp_obj_get_int(pin_obj));
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_1(tulip_amyboard_set_midi_out_obj, tulip_amyboard_set_midi_out);
#endif


STATIC mp_obj_t tulip_bootloader_mode(void) {
#if defined(AMYBOARD) && defined(ESP_PLATFORM)
    extern uint32_t amyboard_bootloader_flag;
    #define AMYBOARD_BOOTLOADER_MAGIC 0xABCD0001
    if (amyboard_bootloader_flag == AMYBOARD_BOOTLOADER_MAGIC) {
        amyboard_bootloader_flag = 0;  // clear for next boot
        return mp_const_true;
    }
#endif
    return mp_const_false;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_0(tulip_bootloader_mode_obj, tulip_bootloader_mode);

STATIC mp_obj_t tulip_amyboard_send(size_t n_args, const mp_obj_t *args) {
    amy_add_message((char*)mp_obj_str_get_str(args[0]));
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_amyboard_send_obj, 1, 1, tulip_amyboard_send);

#ifdef ESP_PLATFORM
// Background I2C write queue (amyboard_support.c): the OLED drivers enqueue
// their transactions here so display refreshes don't block Python while the
// bytes clock out at 400kHz.
extern uint8_t amyboard_i2c_bg_write(uint8_t addr, const uint8_t *buf, uint32_t len);
extern uint32_t amyboard_i2c_bg_pending(void);
extern uint32_t amyboard_i2c_bg_errors(void);

STATIC mp_obj_t tulip_i2c_bg_write(mp_obj_t addr_obj, mp_obj_t buf_obj) {
    mp_buffer_info_t bufinfo;
    mp_get_buffer_raise(buf_obj, &bufinfo, MP_BUFFER_READ);
    amyboard_i2c_bg_write((uint8_t)mp_obj_get_int(addr_obj), (const uint8_t *)bufinfo.buf, (uint32_t)bufinfo.len);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_2(tulip_i2c_bg_write_obj, tulip_i2c_bg_write);

STATIC mp_obj_t tulip_i2c_bg_pending(void) {
    return mp_obj_new_int(amyboard_i2c_bg_pending());
}
STATIC MP_DEFINE_CONST_FUN_OBJ_0(tulip_i2c_bg_pending_obj, tulip_i2c_bg_pending);

STATIC mp_obj_t tulip_i2c_bg_errors(void) {
    return mp_obj_new_int(amyboard_i2c_bg_errors());
}
STATIC MP_DEFINE_CONST_FUN_OBJ_0(tulip_i2c_bg_errors_obj, tulip_i2c_bg_errors);

// CV input diagnostics (amyboard_support.c). tulip.cv_stats() -> (errors,
// last_skew_us, max_skew_us): count of failed ADS1015 pair reads since boot,
// and the measured interval between the two channels' conversion starts. Pass
// any argument to reset the count and the max. Use this to tell a genuinely
// misbehaving ADC (errors climbing) from scheduling jitter (skew outliers).
extern uint32_t amyboard_cv_errors(void);
extern uint32_t amyboard_cv_skew_us(void);
extern uint32_t amyboard_cv_skew_max_us(void);
extern void amyboard_cv_stats_reset(void);

STATIC mp_obj_t tulip_cv_stats(size_t n_args, const mp_obj_t *args) {
    mp_obj_t tuple[3];
    tuple[0] = mp_obj_new_int(amyboard_cv_errors());
    tuple[1] = mp_obj_new_int(amyboard_cv_skew_us());
    tuple[2] = mp_obj_new_int(amyboard_cv_skew_max_us());
    if(n_args > 0) amyboard_cv_stats_reset();
    return mp_obj_new_tuple(3, tuple);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_cv_stats_obj, 0, 1, tulip_cv_stats);
#endif // ESP_PLATFORM




#else

#if !defined(AMYBOARD_WEB) && !defined(AMYBOARD_VCV)

/// Tulip-with-screen stuff only below
extern void unix_display_set_clock(uint8_t);
extern void display_start();
extern void display_stop();
extern void save_tfb();
extern void restore_tfb();
extern uint8_t tfb_active;
extern uint8_t tfb_font;

STATIC mp_obj_t tulip_display_clock(size_t n_args, const mp_obj_t *args) {
    if(n_args==1) {
        uint16_t mhz = mp_obj_get_int(args[0]);
        display_set_clock(mhz);
        return mp_const_none;
    }
    return mp_obj_new_int(PIXEL_CLOCK_MHZ);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_display_clock_obj, 0, 1, tulip_display_clock);

extern void esp32s3_display_restart();
STATIC mp_obj_t tulip_display_restart(size_t n_args, const mp_obj_t *args) {
    #ifdef ESP_PLATFORM
    esp32s3_display_restart();
    #endif
    //display_set_clock(PIXEL_CLOCK_MHZ);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_display_restart_obj, 0, 0, tulip_display_restart);

STATIC mp_obj_t tulip_display_stop(size_t n_args, const mp_obj_t *args) {
    display_stop();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_display_stop_obj, 0, 0, tulip_display_stop);


STATIC mp_obj_t tulip_display_start(size_t n_args, const mp_obj_t *args) {
    display_start();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_display_start_obj, 0, 0, tulip_display_start);


STATIC mp_obj_t tulip_tfb_stop(size_t n_args, const mp_obj_t *args) {
    tfb_active = 0;
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_stop_obj, 0, 0, tulip_tfb_stop);


STATIC mp_obj_t tulip_tfb_start(size_t n_args, const mp_obj_t *args) {
    tfb_active = 1;
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_start_obj, 0, 0, tulip_tfb_start);


STATIC mp_obj_t tulip_gpu_log(size_t n_args, const mp_obj_t *args) {
    gpu_log = 1;
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_gpu_log_obj, 0, 0, tulip_gpu_log);



STATIC mp_obj_t tulip_tfb_save(size_t n_args, const mp_obj_t *args) {
    save_tfb();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_save_obj, 0, 0, tulip_tfb_save);

STATIC mp_obj_t tulip_tfb_restore(size_t n_args, const mp_obj_t *args) {
    restore_tfb();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_restore_obj, 0, 0, tulip_tfb_restore);


STATIC mp_obj_t tulip_tfb_update(size_t n_args, const mp_obj_t *args) {
    display_tfb_update(-1); 
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_update_obj, 0, 0, tulip_tfb_update);

// tulip.tfb_font() -> current font number
// tulip.tfb_font(x) -> set font number (0=8x12, 1=portfolio, 2=12x16)
STATIC mp_obj_t tulip_tfb_font(size_t n_args, const mp_obj_t *args) {
    if(n_args == 0) {
        return mp_obj_new_int(tfb_font);
    }
    int font_no = mp_obj_get_int(args[0]);
    if(font_no < TFB_FONT_8X12 || font_no > TFB_FONT_12X16) {
        mp_raise_ValueError(MP_ERROR_TEXT("tfb_font must be 0, 1, or 2"));
    }
    tfb_font = (uint8_t)font_no;
    uint8_t visible_cols = display_tfb_visible_cols();
    uint8_t visible_rows = display_tfb_visible_rows();
    if(visible_cols == 0) visible_cols = 1;
    if(visible_rows == 0) visible_rows = 1;
    if(tfb_x_col >= visible_cols) tfb_x_col = visible_cols - 1;
    if(tfb_y_row >= visible_rows) tfb_y_row = visible_rows - 1;
    display_tfb_update(-1);
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_font_obj, 0, 1, tulip_tfb_font);

// fps = tulip.fps()
STATIC mp_obj_t tulip_fps(size_t n_args, const mp_obj_t *args) {
    return mp_obj_new_float_from_f(reported_fps);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_fps_obj, 0, 0, tulip_fps);

// usage = tulip.gpu()
STATIC mp_obj_t tulip_gpu(size_t n_args, const mp_obj_t *args) {
    return mp_obj_new_float_from_f(reported_gpu_usage);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_gpu_obj, 0, 0, tulip_gpu);


//tulip.bg_swap()
STATIC mp_obj_t tulip_bg_swap(size_t n_args, const mp_obj_t *args) {
    display_swap();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_swap_obj, 0, 0, tulip_bg_swap);

// tulip.bg_pixel(x,y, pal_idx)
// (r,g,b) = tulip.bg_pixel(x,y)
STATIC mp_obj_t tulip_bg_pixel(size_t n_args, const mp_obj_t *args) {
    uint16_t x = mp_obj_get_int(args[0]);
    uint16_t y = mp_obj_get_int(args[1]);
    if(n_args == 3) { // set
        // Set the pixel
        uint8_t pal_idx = mp_obj_get_int(args[2]);
        display_set_bg_pixel_pal(x,y,pal_idx);
        return mp_const_none; 
    } else { // get the pixel
        return mp_obj_new_int( display_get_bg_pixel_pal(x,y)); 
    }
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_pixel_obj, 2, 3, tulip_bg_pixel);



// This version of bg_clear is 2.5x as fast as the old one, as it's just copying within SPIRAM.
// tulip.bg_clear(pal_idx)
// tulip.bg_clear() # uses default
STATIC mp_obj_t tulip_bg_clear(size_t n_args, const mp_obj_t *args) {
    uint8_t pal_idx = bg_pal_color;
    if(n_args == 1) {
        pal_idx = mp_obj_get_int(args[0]);
    }
    // Set a single pixel
    display_set_bg_pixel_pal(0,0,pal_idx);
    // Copy that pixel
    for (uint16_t j = 0; j < V_RES+OFFSCREEN_Y_PX; j++) {
        for (uint16_t i = 0; i < H_RES+OFFSCREEN_X_PX; i++) {
            (bg)[(((j*(H_RES+OFFSCREEN_X_PX) + i)*BYTES_PER_PIXEL) + 0)] = (bg)[0];
        }
    }    
    return mp_const_none; 
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_clear_obj, 0, 1, tulip_bg_clear);


// Converts a Python int to a uint16_t, rejecting values that a plain narrowing would wrap into range.
static uint16_t arg_to_u16(mp_obj_t arg) {
    mp_int_t value = mp_obj_get_int(arg);
    if (value < 0 || value > UINT16_MAX) mp_raise_ValueError(MP_ERROR_TEXT("value out of range"));
    return (uint16_t)value;
}

// Reads a whole file into a SPIRAM buffer for the PNG decoder. file_size returns -1 for a missing file,
// and read_file can raise (via VFS) or return fewer bytes than requested, so every failure raises here and
// the buffer is released first. The caller frees the returned buffer.
static uint8_t *read_png_file(const char *filename, size_t *out_len) {
    int32_t fs = file_size(filename);
    if (fs < 0) mp_raise_OSError(MP_ENOENT);
    if (fs == 0) mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("PNG decode failed"));
    uint8_t *buf = malloc_caps(fs, MALLOC_CAP_SPIRAM);
    if (buf == NULL) mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("png file buffer"));
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        if (read_file(filename, buf, fs, 1) != (uint32_t)fs) mp_raise_OSError(MP_EIO);
        nlr_pop();
    } else {
        free_caps(buf);
        nlr_jump(nlr.ret_val);
    }
    *out_len = (size_t)fs;
    return buf;
}

// Decodes PNG data (a bytes object or a filename) to a malloc'd RGBA buffer, which the caller frees.
// The header is inspected first, so an image wider or taller than the drawing API can express (UINT16_MAX)
// or with more than max_pixels pixels is rejected before the decoder allocates for it. The decoded size is
// checked again, because a decoded image is not assumed to fit its destination. Every failure frees the
// input and output buffers and raises.
static uint8_t *png_decode_checked(mp_obj_t source, uint32_t max_pixels, unsigned *width, unsigned *height) {
    mp_buffer_info_t bufinfo;
    bool from_file = mp_obj_get_type(source) != &mp_type_bytes;
    if (from_file) {
        bufinfo.buf = read_png_file(mp_obj_str_get_str(source), &bufinfo.len);
    } else {
        mp_get_buffer(source, &bufinfo, MP_BUFFER_READ);
    }
    unsigned char *image = NULL;
    unsigned w = 0, h = 0;
    LodePNGState state;
    lodepng_state_init(&state);
    unsigned error = lodepng_inspect(&w, &h, &state, (uint8_t *)bufinfo.buf, bufinfo.len);
    lodepng_state_cleanup(&state);
    bool fits = !error && w <= UINT16_MAX && h <= UINT16_MAX && (uint64_t)w * h <= max_pixels;
    if (fits) {
        error = lodepng_decode_memory(&image, width, height, (uint8_t *)bufinfo.buf, bufinfo.len, LCT_RGBA, 8);
        fits = !error && *width == w && *height == h;
    }
    if (from_file) free_caps(bufinfo.buf);
    if (!fits) {
        // On error lodepng can still hand back an output buffer, and the dimensions are not trustworthy.
        free_caps(image);
        if (error) {
            printf("error %u: %s\n", error, lodepng_error_text(error));
            mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("PNG decode failed"));
        }
        mp_raise_ValueError(MP_ERROR_TEXT("image size"));
    }
    return image;
}

// tulip.bg_bitmap(x, y, w, h, bitmap)  --> sets or gets bitmap to fb ram
STATIC mp_obj_t tulip_bg_bitmap(size_t n_args, const mp_obj_t *args) {
    uint16_t x = arg_to_u16(args[0]);
    uint16_t y = arg_to_u16(args[1]);
    uint16_t w = arg_to_u16(args[2]);
    uint16_t h = arg_to_u16(args[3]);
    // The rectangle must lie inside the background; the display functions would otherwise skip it silently.
    if(!check_dim_xywh(x,y,w,h)) mp_raise_ValueError(MP_ERROR_TEXT("rectangle"));
    size_t bitmap_len = (size_t)w * h * BYTES_PER_PIXEL;
    if(n_args == 5) {
        // Set the rect with bitmap pixels
        mp_buffer_info_t bufinfo;
        if (mp_obj_get_type(args[4]) == &mp_type_bytes) {
            mp_get_buffer(args[4], &bufinfo, MP_BUFFER_READ);
            // display_set_bg_bitmap_raw reads one byte per pixel from the buffer
            if (bufinfo.len < bitmap_len) mp_raise_ValueError(MP_ERROR_TEXT("bitmap too short"));
            display_set_bg_bitmap_raw(x, y, w, h, (uint8_t*)bufinfo.buf);
        }
        return mp_const_none; 
    } else {
        // return a bitmap. It is built on the heap: w*h can be far larger than the stack.
        vstr_t vstr;
        vstr_init_len(&vstr, bitmap_len);
        display_get_bg_bitmap_raw(x,y,w,h, (uint8_t*)vstr.buf);
        return mp_obj_new_bytes_from_vstr(&vstr);
    }
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_bitmap_obj, 4, 5, tulip_bg_bitmap);


// tulip.bg_blit(x, y, w, h, x1, y1)  --> copies bitmap ram
STATIC mp_obj_t tulip_bg_blit(size_t n_args, const mp_obj_t *args) {
    uint16_t x = arg_to_u16(args[0]);
    uint16_t y = arg_to_u16(args[1]);
    uint16_t w = arg_to_u16(args[2]);
    uint16_t h = arg_to_u16(args[3]);
    uint16_t x1 = arg_to_u16(args[4]);
    uint16_t y1 = arg_to_u16(args[5]);
    // The display functions validate the source and clip the destination, but their uint16_t loop
    // counters wrap, and never end, when y1+h or x1+w exceeds 65535.
    if((uint32_t)x1 + w > UINT16_MAX || (uint32_t)y1 + h > UINT16_MAX) mp_raise_ValueError(MP_ERROR_TEXT("rectangle"));
    if(n_args > 6) {
        display_bg_bitmap_blit_alpha(x,y,w,h,x1,y1);
    } else {
        display_bg_bitmap_blit(x,y,w,h,x1,y1);
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_blit_obj, 6, 7, tulip_bg_blit);



// tulip.bg_png(bytes, x,y)
// tulip.bg_png(filename, x,y)
STATIC mp_obj_t tulip_bg_png(size_t n_args, const mp_obj_t *args) {
    unsigned width, height;
    uint16_t x = arg_to_u16(args[1]);
    uint16_t y = arg_to_u16(args[2]);
    if (!check_dim_xy(x, y)) mp_raise_ValueError(MP_ERROR_TEXT("position"));
    // An image with more pixels than the whole background cannot be useful and is not decoded.
    uint8_t *image = png_decode_checked(args[0], (uint32_t)(H_RES + OFFSCREEN_X_PX) * (V_RES + OFFSCREEN_Y_PX), &width, &height);
    display_set_bg_bitmap_rgba(x,y,width,height,image);
    free_caps(image);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_png_obj, 3, 3, tulip_bg_png);

static uint16_t bg_scroll_line(mp_obj_t arg) {
    mp_int_t line = mp_obj_get_int(arg);
    if (line < 0 || line >= V_RES) mp_raise_ValueError(MP_ERROR_TEXT("line"));
    return (uint16_t)line;
}

//tulip.bg_scroll(line, x_offset, y_offset, x_speed, y_speed)
//tulip.bg_scroll() # resets
STATIC mp_obj_t tulip_bg_scroll(size_t n_args, const mp_obj_t *args) {
    if(n_args<5) {
        // Reset
        for(uint16_t line_no=0;line_no<V_RES;line_no++) {
            x_offsets[line_no] = 0;
            y_offsets[line_no] = line_no;
            x_speeds[line_no] = 0;
            y_speeds[line_no] = 0;
        }
    } else {
        uint16_t line_no = bg_scroll_line(args[0]);
        uint16_t x_offset = mp_obj_get_int(args[1]);
        uint16_t y_offset = mp_obj_get_int(args[2]);
        int16_t x_speed = mp_obj_get_int(args[3]);
        int16_t y_speed = mp_obj_get_int(args[4]);
        x_offsets[line_no] = x_offset;
        y_offsets[line_no] = y_offset;
        x_speeds[line_no] = x_speed;
        y_speeds[line_no] = y_speed;
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_scroll_obj, 0, 5, tulip_bg_scroll);

STATIC mp_obj_t tulip_bg_scroll_x_speed(size_t n_args, const mp_obj_t *args) {
    uint16_t line_no = bg_scroll_line(args[0]);
    int16_t x_speed = mp_obj_get_int(args[1]);
    x_speeds[line_no] = x_speed;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_scroll_x_speed_obj, 2, 2, tulip_bg_scroll_x_speed);


STATIC mp_obj_t tulip_bg_scroll_y_speed(size_t n_args, const mp_obj_t *args) {
    uint16_t line_no = bg_scroll_line(args[0]);
    int16_t y_speed = mp_obj_get_int(args[1]);
    y_speeds[line_no] = y_speed;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_scroll_y_speed_obj, 2, 2, tulip_bg_scroll_y_speed);


STATIC mp_obj_t tulip_bg_scroll_x_offset(size_t n_args, const mp_obj_t *args) {
    uint16_t line_no = bg_scroll_line(args[0]);
    int16_t x_offset = mp_obj_get_int(args[1]);
    x_offsets[line_no] = x_offset;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_scroll_x_offset_obj, 2, 2, tulip_bg_scroll_x_offset);


STATIC mp_obj_t tulip_bg_scroll_y_offset(size_t n_args, const mp_obj_t *args) {
    uint16_t line_no = bg_scroll_line(args[0]);
    int16_t y_offset = mp_obj_get_int(args[1]);
    y_offsets[line_no] = y_offset;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_scroll_y_offset_obj, 2, 2, tulip_bg_scroll_y_offset);



// tulip.tfb_str(x,y, str, [format], [fg_color], [bg_color])
// (str, format, fg, bg) = tulip.tfb_str(x,y)
STATIC mp_obj_t tulip_tfb_str(size_t n_args, const mp_obj_t *args) {
    // TFB, TFBf, TFBfg and TFBbg each hold TFB_ROWS x TFB_COLS bytes. Validate in the wide type, before
    // narrowing, and check the whole write against the table: a string that runs past the end of a row
    // continues into the next row's cells (as before), but not past the end of the table.
    mp_int_t x = mp_obj_get_int(args[0]);
    mp_int_t y = mp_obj_get_int(args[1]);
    if(x < 0 || x >= TFB_COLS || y < 0 || y >= TFB_ROWS) mp_raise_ValueError(MP_ERROR_TEXT("tfb position"));
    size_t cell = (size_t)y*TFB_COLS + (size_t)x;
    uint8_t set = 0;
    if(n_args > 2) set = 1;
    if(set) {
        const char * str = mp_obj_str_get_str(args[2]);
        size_t len = strlen(str);
        if(len > (size_t)TFB_ROWS*TFB_COLS - cell) mp_raise_ValueError(MP_ERROR_TEXT("tfb string"));
        if(x>0) {
            // Clear the front so the redraw works
            for(mp_int_t i=0;i<x;i++) {
                if(TFB[y*TFB_COLS+i]==0) TFB[y*TFB_COLS+i] = 32;
            }
        }
        for(size_t i=0;i<len;i++) {
            TFB[cell+i] = str[i];
        }
        if(n_args > 3) {
            if(mp_obj_get_int(args[3])>=0) {
                for(size_t i=0;i<len;i++) {
                    TFBf[cell+i] = mp_obj_get_int(args[3]);
                }
            }
        }
        if(n_args > 4 ) {
            if(mp_obj_get_int(args[4])>=0) {
                for(size_t i=0;i<len;i++) {
                    TFBfg[cell+i] = mp_obj_get_int(args[4]);
                }
            }
        }
        if(n_args > 5 ) {
            if(mp_obj_get_int(args[5])>=0) {
                for(size_t i=0;i<len;i++) {
                    TFBbg[cell+i] = mp_obj_get_int(args[5]);
                }
            }
        }
        display_tfb_update(y);
        return mp_const_none; 
    } else {
        mp_obj_t tuple[5];
        tuple[0] = mp_obj_new_str((const char*)(TFB + cell), 1);
        tuple[1] = mp_obj_new_int(TFBf[cell]);
        tuple[2] = mp_obj_new_int(TFBfg[cell]);
        tuple[3] = mp_obj_new_int(TFBbg[cell]);
        tuple[4] = mp_obj_new_int(TFB[cell]);
        return mp_obj_new_tuple(5,tuple);
    }
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_tfb_str_obj, 2, 6, tulip_tfb_str);





STATIC mp_obj_t tulip_screen_size(size_t n_args, const mp_obj_t *args) {
    mp_obj_t tuple[2];
    tuple[0] = mp_obj_new_int(H_RES);
    tuple[1] = mp_obj_new_int(V_RES);
    return mp_obj_new_tuple(2,tuple);
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_screen_size_obj, 0, 0, tulip_screen_size);


#ifndef MODULA_NATIVE_LVGL
MP_REGISTER_ROOT_POINTER(mp_obj_t frame_callback);
MP_REGISTER_ROOT_POINTER(mp_obj_t frame_arg);
MP_REGISTER_ROOT_POINTER(mp_obj_t touch_callback);
MP_REGISTER_ROOT_POINTER(mp_obj_t keyboard_callback);
MP_REGISTER_ROOT_POINTER(mp_obj_t ui_quit_callback);
MP_REGISTER_ROOT_POINTER(mp_obj_t ui_switch_callback);


// The display ISR asks for an LVGL pass and the frame callback every frame, and the
// touch task reports held-finger samples ~100x/sec. When the MicroPython task is slower
// than that (a busy LVGL screen can take longer than a frame to render) those requests
// used to pile up until MicroPython's scheduler queue was full, and then everything --
// including touch down/up events -- was silently dropped. So each of these keeps at
// most one request in the queue at a time; a pending one already covers the next.
//
// Each "pending" is the get_ticks_ms() it was queued at (0 = none). A request
// pending too long is assumed lost and queued again.
#define SCHED_PENDING_STALE_MS 500
static uint32_t lv_sched_pending;
static uint32_t frame_sched_pending;
static uint32_t touch_hold_sched_pending;

// The producer and handler can run on different cores. ESP-IDF uses a hardware compare-exchange
// for these aligned 32-bit words in internal DRAM.
//
// sched_claim returns the stamp it stored (never 0), or 0 if the request is already pending.
static uint32_t sched_claim(volatile uint32_t *pending) {
    uint32_t now = get_ticks_ms() | 1;
    uint32_t p = __atomic_load_n(pending, __ATOMIC_ACQUIRE);
    if(p != 0 && (now - p) < SCHED_PENDING_STALE_MS) return 0;
    // One atomic claim: the display ISR and the touch task run on different cores, and a plain
    // check-then-store lets both queue the same request. Losing the exchange means another caller
    // just claimed it, so this one must not schedule.
    return __atomic_compare_exchange_n(pending, &p, now, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) ? now : 0;
}

// The handler clears the word when it starts, so a request made while it runs is queued again.
static void sched_release(volatile uint32_t *pending) {
    __atomic_store_n(pending, 0, __ATOMIC_RELEASE);
}

// Undo a claim after mp_sched_schedule refused the request. Only this caller's own stamp is cleared: a
// stale-claim by another caller, or a newer claim, is left alone.
static void sched_unclaim(volatile uint32_t *pending, uint32_t stamp) {
    __atomic_compare_exchange_n(pending, &stamp, 0, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
}

STATIC mp_obj_t mp_lv_task_handler(mp_obj_t arg)
{  
    sched_release(&lv_sched_pending);
    lv_task_handler();
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_1(mp_lv_task_handler_obj, mp_lv_task_handler);

STATIC mp_obj_t mp_frame_callback_trampoline(mp_obj_t arg)
{
    sched_release(&frame_sched_pending);
    if(MP_STATE_PORT(frame_callback) != NULL) {
        mp_call_function_1(MP_STATE_PORT(frame_callback), MP_STATE_PORT(frame_arg));
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_1(mp_frame_callback_trampoline_obj, mp_frame_callback_trampoline);

STATIC mp_obj_t mp_touch_hold_trampoline(mp_obj_t arg)
{
    sched_release(&touch_hold_sched_pending);
    if(MP_STATE_PORT(touch_callback) != NULL) {
        mp_call_function_1(MP_STATE_PORT(touch_callback), MP_OBJ_NEW_SMALL_INT(0));
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_1(mp_touch_hold_trampoline_obj, mp_touch_hold_trampoline);

void mp_schedule_lv() {
    // schedule lvgl task
    if (!tulip_vm_callbacks_ready()) return;
    uint32_t stamp = sched_claim(&lv_sched_pending);
    if(stamp == 0) return;
    if(!mp_sched_schedule((mp_obj_t)&mp_lv_task_handler_obj, mp_const_none)) sched_unclaim(&lv_sched_pending, stamp);
}

void tulip_frame_isr() {
    if (!tulip_vm_callbacks_ready()) return;
    mp_schedule_lv();
    if(MP_STATE_PORT(frame_callback) != NULL) {
        uint32_t stamp = sched_claim(&frame_sched_pending);
        if(stamp != 0) {
            // Schedule the python callback given to run asap
            if(!mp_sched_schedule((mp_obj_t)&mp_frame_callback_trampoline_obj, mp_const_none)) sched_unclaim(&frame_sched_pending, stamp);
        }
    }
}

// Finger down (up=0) or up (up=1): submit each edge to the VM scheduler.
void tulip_touch_isr(uint8_t up) {
    if (!tulip_vm_callbacks_ready()) return;
    // One read: the VM can clear the callback between a test and its use
    mp_obj_t callback = MP_STATE_PORT(touch_callback);
    if(callback != NULL) {
        mp_sched_schedule(callback, MP_OBJ_NEW_SMALL_INT(up));
    }
}

// Finger still down (calls the callback with 0, like a down): only one in the queue at a time
void tulip_touch_hold_isr() {
    if (!tulip_vm_callbacks_ready()) return;
    if(MP_STATE_PORT(touch_callback) != NULL) {
        uint32_t stamp = sched_claim(&touch_hold_sched_pending);
        if(stamp != 0 && !mp_sched_schedule((mp_obj_t)&mp_touch_hold_trampoline_obj, mp_const_none)) sched_unclaim(&touch_hold_sched_pending, stamp);
    }
}


// tulip.frame_callback(cb, arg)
// tulip.frame_callback() -- stops 
STATIC mp_obj_t tulip_frame_callback(size_t n_args, const mp_obj_t *args) {
    if(n_args == 0) {
        MP_STATE_PORT(frame_callback) = NULL;
    } else {
        MP_STATE_PORT(frame_callback) = args[0];
    }
    if(n_args > 1) {
        MP_STATE_PORT(frame_arg) = args[1];
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_frame_callback_obj, 0, 2, tulip_frame_callback);



STATIC mp_obj_t tulip_touch_callback(size_t n_args, const mp_obj_t *args) {
    if(n_args == 0) {
        MP_STATE_PORT(touch_callback) = NULL;
    } else {
        MP_STATE_PORT(touch_callback) = args[0];
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_touch_callback_obj, 0, 1, tulip_touch_callback);

STATIC mp_obj_t tulip_keyboard_callback(size_t n_args, const mp_obj_t *args) {
    if(n_args == 0) {
        MP_STATE_PORT(keyboard_callback) = NULL;
    } else {
        MP_STATE_PORT(keyboard_callback) = args[0];
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_keyboard_callback_obj, 0, 1, tulip_keyboard_callback);



STATIC mp_obj_t tulip_ui_quit_callback(size_t n_args, const mp_obj_t *args) {
    if(n_args == 0) {
        MP_STATE_PORT(ui_quit_callback) = NULL;
    } else {
        MP_STATE_PORT(ui_quit_callback) = args[0];
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_ui_quit_callback_obj, 0, 1, tulip_ui_quit_callback);

STATIC mp_obj_t tulip_ui_switch_callback(size_t n_args, const mp_obj_t *args) {
    if(n_args == 0) {
        MP_STATE_PORT(ui_switch_callback) = NULL;
    } else {
        MP_STATE_PORT(ui_switch_callback) = args[0];
    }
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_ui_switch_callback_obj, 0, 1, tulip_ui_switch_callback);
#endif




//(w,h,bytes) = sprite_png(pngdata, mem_pos)
//(w,h,bytes) = sprite_png("filename.png", mem_pos)
STATIC mp_obj_t tulip_sprite_png(size_t n_args, const mp_obj_t *args) {
    unsigned width, height;
    // Validate in the wide type: a uint16_t conversion would let negative or oversized offsets wrap into range.
    mp_int_t mem_pos = mp_obj_get_int(args[1]);
    if (mem_pos < 0 || mem_pos >= SPRITE_RAM_BYTES) mp_raise_ValueError(MP_ERROR_TEXT("sprite range"));
    uint8_t *image = png_decode_checked(args[0], (SPRITE_RAM_BYTES - mem_pos) / BYTES_PER_PIXEL, &width, &height);
    display_load_sprite_rgba(mem_pos, width*height*BYTES_PER_PIXEL, image);
    free_caps(image);
    mp_obj_t tuple[3];
    tuple[0] = mp_obj_new_int(width);
    tuple[1] = mp_obj_new_int(height);
    tuple[2] = mp_obj_new_int(width*height*BYTES_PER_PIXEL);
    return mp_obj_new_tuple(3, tuple);
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_png_obj, 2, 2, tulip_sprite_png);


//bytes = sprite_bitmap(bitmap, mem_pos)
//buffer_of_bytes = sprite_bitmap(mem_pos, length)
STATIC mp_obj_t tulip_sprite_bitmap(size_t n_args, const mp_obj_t *args) {
    if (mp_obj_get_type(args[0]) == &mp_type_bytes) {
        mp_int_t mem_pos = mp_obj_get_int(args[1]);
        mp_buffer_info_t bufinfo;
        mp_get_buffer(args[0], &bufinfo, MP_BUFFER_READ);
        // display_load_sprite_raw ignores a load that does not fit, which would report success for nothing
        if (mem_pos < 0 || mem_pos > SPRITE_RAM_BYTES || bufinfo.len > (size_t)(SPRITE_RAM_BYTES - mem_pos))
            mp_raise_ValueError(MP_ERROR_TEXT("sprite range"));
        display_load_sprite_raw(mem_pos, bufinfo.len, bufinfo.buf);
        return mp_obj_new_int(bufinfo.len);
    }
    mp_int_t mem_pos = mp_obj_get_int(args[0]);
    mp_int_t length = mp_obj_get_int(args[1]);
    if (mem_pos < 0 || length < 0 || mem_pos > SPRITE_RAM_BYTES || length > SPRITE_RAM_BYTES - mem_pos)
        mp_raise_ValueError(MP_ERROR_TEXT("sprite range"));
    return mp_obj_new_bytes(sprite_ram+mem_pos, length);
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_bitmap_obj, 2, 2, tulip_sprite_bitmap);

extern uint8_t spriteno_activated; // tells the drawing loop to look at sprites
//sprite_register(34, mem_pos, w,h, type) # 34 = sprite number, can be up to ...
STATIC mp_obj_t tulip_sprite_register(size_t n_args, const mp_obj_t *args) {
    mp_int_t spriteno = mp_obj_get_int(args[0]);
    mp_int_t mem_pos = mp_obj_get_int(args[1]);
    if (spriteno < 0 || spriteno >= SPRITES) mp_raise_ValueError(MP_ERROR_TEXT("sprite"));
    if (n_args == 3) mp_raise_TypeError(MP_ERROR_TEXT("width and height go together"));
    uint16_t width = sprite_w_px[spriteno];
    uint16_t height = sprite_h_px[spriteno];
    if(n_args > 2) {
        width = arg_to_u16(args[2]);
        height = arg_to_u16(args[3]);
    }
    // The sprite's pixels (width*height from mem_pos) must lie inside sprite RAM.
    if (mem_pos < 0 || mem_pos > SPRITE_RAM_BYTES || (uint32_t)width * height > (uint32_t)(SPRITE_RAM_BYTES - mem_pos))
        mp_raise_ValueError(MP_ERROR_TEXT("sprite range"));
    sprite_mem[spriteno] = mem_pos;
    if(n_args > 2) {
        sprite_w_px[spriteno] = width;
        sprite_h_px[spriteno] = height;
    }
    if (spriteno_activated < spriteno + 1)
        spriteno_activated = spriteno + 1;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_register_obj, 2, 4, tulip_sprite_register);


//sprite_move(34, x,y)
STATIC mp_obj_t tulip_sprite_move(size_t n_args, const mp_obj_t *args) {
    // Positions and sprite numbers outside the screen or table are ignored as before; they are compared in
    // the wide type so that 65536+n cannot wrap onto a valid sprite or position.
    mp_int_t spriteno = mp_obj_get_int(args[0]);
    mp_int_t x = mp_obj_get_int(args[1]);
    mp_int_t y = mp_obj_get_int(args[2]);
    if(spriteno >= 0 && spriteno < SPRITES) {
        if(x >= 0 && y >= 0 && x <= UINT16_MAX && y <= UINT16_MAX && check_dim_xy(x,y)) {
            sprite_x_px[spriteno] = x;
            sprite_y_px[spriteno] = y;
        } else {
            //fprintf(stderr, "bad sprite xy %d %d\n", x,y);
        }
    } else {
        //fprintf(stderr, "move bad spriteno %d\n", spriteno);
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_move_obj, 3, 3, tulip_sprite_move);

STATIC mp_obj_t tulip_sprite_on(size_t n_args, const mp_obj_t *args) {
    mp_int_t spriteno = mp_obj_get_int(args[0]);
    if(spriteno >= 0 && spriteno < SPRITES) sprite_vis[spriteno] = SPRITE_IS_SPRITE;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_on_obj, 1, 1, tulip_sprite_on);


STATIC mp_obj_t tulip_sprite_off(size_t n_args, const mp_obj_t *args) {
    mp_int_t spriteno = mp_obj_get_int(args[0]);
    if(spriteno >= 0 && spriteno < SPRITES) sprite_vis[spriteno] = 0;
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_off_obj, 1, 1, tulip_sprite_off);


STATIC mp_obj_t tulip_sprite_clear(size_t n_args, const mp_obj_t *args) {
    display_reset_sprites();
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_sprite_clear_obj, 0, 0, tulip_sprite_clear);


STATIC mp_obj_t tulip_collisions(size_t n_args, const mp_obj_t *args) {
    mp_obj_t list = mp_obj_new_list(0, NULL);
    // iterate through all fields
    for(uint8_t a=0;a<32;a++) {
        for(uint8_t b=a+1;b<32;b++) {
            if(collide_mask_get(a,b)) {
                mp_obj_t tuple[2];
                tuple[0] = mp_obj_new_int(a);
                tuple[1] = mp_obj_new_int(b);
                mp_obj_list_append(list, mp_obj_new_tuple(2, tuple));
            }
        }
    }
    // clear collision
    // TODO -- divine 62 a better way 
    for(uint8_t i=0;i<62;i++) collision_bitfield[i] = 0;
    return list;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_collisions_obj, 0, 0, tulip_collisions);



extern void editor_start(const char * filename);
extern void editor_activate();
extern void editor_key(int c); 
extern void editor_deinit();


STATIC mp_obj_t tulip_run_editor(size_t n_args, const mp_obj_t *args) {
    if(n_args) {
        editor_start(mp_obj_str_get_str(args[0]));
    } else {
        editor_start(NULL);
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_run_editor_obj, 0, 1, tulip_run_editor);


STATIC mp_obj_t tulip_key_editor(size_t n_args, const mp_obj_t *args) {
    editor_key(mp_obj_get_int(args[0]));
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_editor_obj, 1, 1, tulip_key_editor);



STATIC mp_obj_t tulip_deinit_editor(size_t n_args, const mp_obj_t *args) {
    editor_deinit();
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_deinit_editor_obj, 0, 0, tulip_deinit_editor);


STATIC mp_obj_t tulip_activate_editor(size_t n_args, const mp_obj_t *args) {
    editor_activate();
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_activate_editor_obj, 0, 1, tulip_activate_editor);


extern void unix_display_timings(uint16_t, uint16_t, uint16_t, uint16_t);
STATIC mp_obj_t tulip_gpu_reset(size_t n_args, const mp_obj_t *args) {
    display_reset_bg();
    display_reset_sprites();
    display_reset_tfb();
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_gpu_reset_obj, 0, 0, tulip_gpu_reset);



#ifndef MODULA_NATIVE_LVGL
// Palettized screenshot for RGB332.
static void display_screenshot(const char * screenshot_fn, int16_t x, int16_t y, int16_t w, int16_t h) {
    if(x<0 || x>=H_RES) x = 0;
    if(y<0 || y>=V_RES) y = 0;
    if(w<=0 || w>H_RES-x) w = H_RES-x;
    if(h<=0 || h>V_RES-y) h = V_RES-y;
    // Blank the display
    display_stop();

    uint8_t * screenshot_bb = (uint8_t *) malloc_caps(FONT_HEIGHT*H_RES*BYTES_PER_PIXEL,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (screenshot_bb == NULL) {
        display_start();
        mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("screenshot buffer"));
    }
    uint8_t r,g,b,a;

    LodePNGState state;
    lodepng_state_init(&state);
    a = 255; // todo, we could use BG alpha colors? but it doesn't matter
    int err;
    for(uint16_t i=0;i<256;i++) {
        unpack_pal_idx(i, &r, &g, &b);
        // You make the same entry in both the input image and the output image
        err = lodepng_palette_add(&state.info_png.color, r,g,b,a);
        if (!err) err = lodepng_palette_add(&state.info_raw, r,g,b,a);
        if (err) {
            lodepng_state_cleanup(&state);
            free_caps(screenshot_bb);
            display_start();
            mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("screenshot palette"));
        }
    }

    (void)err;
    state.info_png.color.colortype = LCT_PALETTE;
    state.info_png.color.bitdepth = 8;
    state.info_raw.colortype = LCT_PALETTE;
    state.info_raw.bitdepth = 8;
    state.encoder.auto_convert = 0;

    uint16_t y_counter = 0;
    for(uint16_t scan_y=y;scan_y<y+h;scan_y=scan_y+FONT_HEIGHT) {
        uint16_t rows = V_RES - scan_y;
        if (rows > FONT_HEIGHT) rows = FONT_HEIGHT;
        display_bounce_empty(screenshot_bb, scan_y*H_RES, H_RES*rows*BYTES_PER_PIXEL, NULL);
        for(uint8_t ly=0;ly<rows;ly++) {
            uint16_t x_counter = 0;
            for(uint16_t scan_x=x;scan_x<x+w;scan_x++) {
                if(y_counter<h) {
                    bg_tfb[y_counter*w + x_counter++] = screenshot_bb[ly*H_RES + scan_x];
                }
            }
            y_counter++;
        }
    }
    // now bg_tfb has rendered sprites/tfb/etc on screen

    // encode png
    size_t outsize = 0;
    uint8_t *out = NULL;
    err = lodepng_encode(&out, &outsize, bg_tfb, w, h, &state);
    lodepng_state_cleanup(&state);
    free_caps(screenshot_bb);

    // redraw the tfb
    display_tfb_update(-1);
    // Restart the display
    display_start();
    if (err || out == NULL || outsize > UINT32_MAX) {
        free_caps(out);
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("PNG encoding failed"));
    }
    // VFS operations can raise through NLR; always release the encoded buffer.
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        uint32_t written = write_file(screenshot_fn, out, (uint32_t)outsize, 1);
        if (written != outsize) mp_raise_OSError(MP_EIO);
        nlr_pop();
        free_caps(out);
    } else {
        free_caps(out);
        nlr_jump(nlr.ret_val);
    }
}

STATIC mp_obj_t tulip_int_screenshot(size_t n_args, const mp_obj_t *args) {
    if (n_args != 1 && n_args != 5) {
        mp_raise_TypeError(MP_ERROR_TEXT("expected filename or filename,x,y,w,h"));
    }
    const char *fn = mp_obj_str_get_str(args[0]);
    if(n_args>1) {
        int16_t x = mp_obj_get_int(args[1]);
        int16_t y = mp_obj_get_int(args[2]);
        int16_t w = mp_obj_get_int(args[3]);
        int16_t h = mp_obj_get_int(args[4]);
        display_screenshot(fn, x,y,w,h);
    } else {
        display_screenshot(fn, -1, -1, -1, -1);
    }
    return mp_const_none;

}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_int_screenshot_obj, 1, 5, tulip_int_screenshot);
#endif




STATIC mp_obj_t tulip_brightness(size_t n_args, const mp_obj_t *args) {
    if(n_args > 0) {
        display_brightness(mp_obj_get_int(args[0]));
        return mp_const_none;
    } else {
        return mp_obj_new_int(brightness);
    }

}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_brightness_obj, 0, 1, tulip_brightness);


extern const uint16_t rgb332_rgb565_i[256];

STATIC mp_obj_t tulip_rgb332_565(size_t n_args, const mp_obj_t *args) {
    return mp_obj_new_int(rgb332_rgb565_i[mp_obj_get_int(args[0])]);
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_rgb332_565_obj, 1, 1, tulip_rgb332_565);



extern uint8_t last_scan[8];
STATIC mp_obj_t tulip_keys(size_t n_args, const mp_obj_t *args) {
    mp_obj_t tuple[7];
    tuple[0] = mp_obj_new_int(last_scan[0]);
    for(uint8_t i=0;i<6;i++) tuple[i+1] = mp_obj_new_int(last_scan[i+2]);
    return mp_obj_new_tuple(7, tuple);

}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_keys_obj, 0, 0, tulip_keys);

extern int16_t last_touch_x[3];
extern int16_t last_touch_y[3];
STATIC mp_obj_t tulip_touch(size_t n_args, const mp_obj_t *args) {
    mp_obj_t tuple[6];
    for(uint8_t i=0;i<3;i++) {
        tuple[i*2] = mp_obj_new_int(last_touch_x[i]);
        tuple[i*2+1] = mp_obj_new_int(last_touch_y[i]);
    }
    return mp_obj_new_tuple(6, tuple);

}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_touch_obj, 0, 0, tulip_touch);

#ifdef TULIP_DIY
#include "ft5x06_touchscreen.h"
#elif defined MAKERFABS
#include "gt911_touchscreen.h"
#endif

#ifdef ESP_PLATFORM
extern int16_t touch_x_delta;
extern int16_t touch_y_delta;
extern float touch_y_scale;
#else
int16_t touch_x_delta = 0;
int16_t touch_y_delta = 0;
float touch_y_scale = 1.0;
#endif

STATIC mp_obj_t tulip_touch_delta(size_t n_args, const mp_obj_t *args) {
    if(n_args > 0) {
        touch_x_delta = mp_obj_get_int(args[0]);
        touch_y_delta = mp_obj_get_int(args[1]);
        // Allow people to still set x,y delta without scale
        if(n_args > 2) touch_y_scale = mp_obj_get_float(args[2]);
    } else {
        mp_obj_t tuple[3];
        tuple[0] = mp_obj_new_int(touch_x_delta);
        tuple[1] = mp_obj_new_int(touch_y_delta);
        tuple[2] = mp_obj_new_float(touch_y_scale);
        return mp_obj_new_tuple(3, tuple);
    }
    return mp_const_none;

}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_touch_delta_obj, 0, 3, tulip_touch_delta);


STATIC mp_obj_t tulip_key_remap(size_t n_args, const mp_obj_t *args) {
    for(uint8_t i=0;i<MAX_KEY_REMAPS;i++) {
        if(key_remaps[i].scan==0) {
            key_remaps[i].scan = mp_obj_get_int(args[0]);
            key_remaps[i].mod = mp_obj_get_int(args[1]);
            key_remaps[i].code = mp_obj_get_int(args[2]);
            i = MAX_KEY_REMAPS + 1;
        }
    }
    return mp_const_none;

}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_remap_obj, 3, 3, tulip_key_remap);

STATIC mp_obj_t tulip_key_remaps_clear(size_t n_args, const mp_obj_t *args) {
    for(uint8_t i=0;i<MAX_KEY_REMAPS;i++) {
        key_remaps[i].scan =0 ;
        key_remaps[i].mod =0 ;
        key_remaps[i].code =0 ;
    }
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_remaps_clear_obj, 0, 0, tulip_key_remaps_clear);


STATIC mp_obj_t tulip_key_wait(size_t n_args, const mp_obj_t *args) {
    mp_obj_t tuple[3];
    tuple[0] = mp_obj_new_int(mp_hal_stdin_rx_chr());
    tuple[1] = mp_obj_new_int(last_held_code);
    tuple[2] = mp_obj_new_int(last_held_modifier);
    return mp_obj_new_tuple(3, tuple);
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_wait_obj, 0, 0, tulip_key_wait);


STATIC mp_obj_t tulip_key(size_t n_args, const mp_obj_t *args) {
    return mp_obj_new_int(check_rx_char());
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_obj, 0, 0, tulip_key);

extern uint8_t keyboard_send_keys_to_micropython;
STATIC mp_obj_t tulip_key_scan(size_t n_args, const mp_obj_t *args) {
    keyboard_send_keys_to_micropython = !(mp_obj_get_int(args[0]));
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_scan_obj, 1, 1, tulip_key_scan);

#ifndef MODULA_NATIVE_LVGL
STATIC mp_obj_t tulip_key_send(size_t n_args, const mp_obj_t *args) {
    send_key_to_micropython(mp_obj_get_int(args[0]));
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_key_send_obj, 1, 1, tulip_key_send);
#endif


STATIC mp_obj_t tulip_bg_bezier(size_t n_args, const mp_obj_t *args) {
    uint16_t x0 = mp_obj_get_int(args[0]);
    uint16_t y0 = mp_obj_get_int(args[1]);
    uint16_t x1 = mp_obj_get_int(args[2]);
    uint16_t y1 = mp_obj_get_int(args[3]);
    uint16_t x2 = mp_obj_get_int(args[4]);
    uint16_t y2 = mp_obj_get_int(args[5]);
    uint16_t pal_idx = mp_obj_get_int(args[6]);
    plotQuadBezier(x0,y0,x1,y1,x2,y2,pal_idx);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_bezier_obj, 7, 7, tulip_bg_bezier);



STATIC mp_obj_t tulip_bg_line(size_t n_args, const mp_obj_t *args) {
    int16_t x0 = mp_obj_get_int(args[0]);
    int16_t y0 = mp_obj_get_int(args[1]);
    int16_t x1 = mp_obj_get_int(args[2]);
    int16_t y1 = mp_obj_get_int(args[3]);
    uint8_t pal_idx = mp_obj_get_int(args[4]);
    uint16_t width = 1;
    if(n_args>5) width = mp_obj_get_int(args[5]);
    drawLine_scanline(x0,y0,x1,y1,pal_idx, width);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_line_obj, 5, 6, tulip_bg_line);

STATIC mp_obj_t tulip_bg_roundrect(size_t n_args, const mp_obj_t *args) {
    uint16_t x = mp_obj_get_int(args[0]);
    uint16_t y = mp_obj_get_int(args[1]);
    uint16_t w = mp_obj_get_int(args[2]);
    uint16_t h = mp_obj_get_int(args[3]);
    uint16_t r = mp_obj_get_int(args[4]);
    uint16_t pal_idx = mp_obj_get_int(args[5]);
    if(n_args > 6) {
        if(mp_obj_get_int(args[6])>0) {
            fillRoundRect(x,y,w,h,r,pal_idx);
            return mp_const_none;
        }
    }
    drawRoundRect(x,y,w,h,r,pal_idx);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_roundrect_obj, 6, 7, tulip_bg_roundrect);


STATIC mp_obj_t tulip_bg_rect(size_t n_args, const mp_obj_t *args) {
    uint16_t x = mp_obj_get_int(args[0]);
    uint16_t y = mp_obj_get_int(args[1]);
    uint16_t w = mp_obj_get_int(args[2]);
    uint16_t h = mp_obj_get_int(args[3]);
    uint16_t pal_idx = mp_obj_get_int(args[4]);
    if(n_args > 5) {
        if(mp_obj_get_int(args[5])>0) {
            fillRect(x,y,w,h,pal_idx);
            return mp_const_none;
        } 
    }
    drawRect(x,y,w,h,pal_idx);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_rect_obj, 5, 6, tulip_bg_rect);

STATIC mp_obj_t tulip_bg_circle(size_t n_args, const mp_obj_t *args) {
    uint16_t x = mp_obj_get_int(args[0]);
    uint16_t y = mp_obj_get_int(args[1]);
    uint16_t r = mp_obj_get_int(args[2]);
    uint16_t pal_idx = mp_obj_get_int(args[3]);
    if(n_args > 4) {
        if(mp_obj_get_int(args[4])>0) {
            fillCircle(x,y,r,pal_idx);
            return mp_const_none;
        } 
    }
    drawCircle(x,y,r,pal_idx);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_circle_obj, 4, 5, tulip_bg_circle);


STATIC mp_obj_t tulip_bg_triangle(size_t n_args, const mp_obj_t *args) {
    uint16_t x0 = mp_obj_get_int(args[0]);
    uint16_t y0 = mp_obj_get_int(args[1]);
    uint16_t x1 = mp_obj_get_int(args[2]);
    uint16_t y1 = mp_obj_get_int(args[3]);
    uint16_t x2 = mp_obj_get_int(args[4]);
    uint16_t y2 = mp_obj_get_int(args[5]);
    uint16_t pal_idx = mp_obj_get_int(args[6]);
    if(n_args > 7) {
        if(mp_obj_get_int(args[7])>0) {
            fillTriangle(x0, y0, x1, y1, x2, y2, pal_idx);
            return mp_const_none;
        }
    }
    drawTriangle(x0, y0, x1, y1, x2, y2, pal_idx);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_triangle_obj, 7, 8, tulip_bg_triangle);

STATIC mp_obj_t tulip_bg_fill(size_t n_args, const mp_obj_t *args) {
    uint16_t x0 = mp_obj_get_int(args[0]);
    uint16_t y0 = mp_obj_get_int(args[1]);
    uint16_t pal_idx = mp_obj_get_int(args[2]);
    fill(x0,y0,pal_idx);
    return mp_const_none;
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_fill_obj, 3, 3, tulip_bg_fill);

STATIC mp_obj_t tulip_bg_char(size_t n_args, const mp_obj_t *args) {
    uint16_t c = mp_obj_get_int(args[0]);
    uint16_t x = mp_obj_get_int(args[1]);
    uint16_t y = mp_obj_get_int(args[2]);
    uint16_t pal_idx = mp_obj_get_int(args[3]);
    uint16_t font_no = mp_obj_get_int(args[4]);
    return mp_obj_new_int(draw_new_char(c, x, y, pal_idx, font_no));
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_char_obj, 5, 5, tulip_bg_char);

STATIC mp_obj_t tulip_bg_str(size_t n_args, const mp_obj_t *args) {
    const char *str =  mp_obj_str_get_str(args[0]);
    uint16_t x = mp_obj_get_int(args[1]);
    uint16_t y = mp_obj_get_int(args[2]);
    uint16_t pal_idx = mp_obj_get_int(args[3]);
    uint16_t font_no = mp_obj_get_int(args[4]);
    if(n_args>5) {
        uint16_t w = mp_obj_get_int(args[5]);
        uint16_t h = mp_obj_get_int(args[6]);        
        return mp_obj_new_int(draw_new_str(str, x, y, pal_idx, font_no, w, h, 1));
    }
    return mp_obj_new_int(draw_new_str(str, x, y, pal_idx, font_no, 0, 0, 0));
}

STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_bg_str_obj, 5, 7, tulip_bg_str);



extern int16_t lvgl_is_repl;
STATIC mp_obj_t tulip_set_screen_as_repl(size_t n_args, const mp_obj_t *args) {
    // set a glob var of the current lvgl screen to test in C for the repl screen later
    // called by boot ui.py 
    int16_t x = mp_obj_get_int(args[0]);
    lvgl_is_repl = x;
    return mp_const_none;
}
STATIC MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(tulip_set_screen_as_repl_obj, 1,1, tulip_set_screen_as_repl);

#endif // #ifndef AMYBOARD_WEB
#endif // #ifndef AMYBOARD

STATIC const mp_rom_map_elem_t tulip_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__tulip) },
    { MP_ROM_QSTR(MP_QSTR_ticks_ms), MP_ROM_PTR(&tulip_ticks_ms_obj) },
    { MP_ROM_QSTR(MP_QSTR_stderr_write), MP_ROM_PTR(&tulip_stderr_write_obj) },
#ifndef MODULA_NATIVE_LVGL
    { MP_ROM_QSTR(MP_QSTR_defer), MP_ROM_PTR(&tulip_defer_obj) },
    { MP_ROM_QSTR(MP_QSTR_seq_add_callback), MP_ROM_PTR(&tulip_seq_add_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_seq_remove_callback), MP_ROM_PTR(&tulip_seq_remove_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_seq_remove_callbacks), MP_ROM_PTR(&tulip_seq_remove_callbacks_obj) },
    { MP_ROM_QSTR(MP_QSTR_midi_callback), MP_ROM_PTR(&tulip_midi_callback_obj) },
#endif
#ifdef TULIP_NATIVE_MIDI_DEFAULTS
    { MP_ROM_QSTR(MP_QSTR_native_midi_defaults), MP_ROM_TRUE },
#endif
#ifndef MODULA_NATIVE_LVGL
    { MP_ROM_QSTR(MP_QSTR_amy_overload_callback), MP_ROM_PTR(&tulip_amy_overload_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_amy_message), MP_ROM_PTR(&tulip_amy_message_obj) },
#endif
#ifndef __EMSCRIPTEN__
    // Generated table-driven AMY C API entries (amy_send, amy_ticks_ms,
    // amy_get_synth_commands, amy_dump_state, ...). Regenerate in amy/ with
    // `make c-api`.
#include "amy_c_api_mp_table.inc"
    { MP_ROM_QSTR(MP_QSTR_amy_set_external_input_buffer), MP_ROM_PTR(&tulip_amy_set_external_input_buffer_obj) },
    { MP_ROM_QSTR(MP_QSTR_amy_pcm_buffer), MP_ROM_PTR(&tulip_amy_pcm_buffer_obj) },
    { MP_ROM_QSTR(MP_QSTR_sequencer_start), MP_ROM_PTR(&tulip_sequencer_start_obj) },
#endif
#ifndef MODULA_NATIVE_LVGL
    { MP_ROM_QSTR(MP_QSTR_sysex_in), MP_ROM_PTR(&tulip_sysex_in_obj) },
    { MP_ROM_QSTR(MP_QSTR_seq_ticks), MP_ROM_PTR(&tulip_seq_ticks_obj) },
    { MP_ROM_QSTR(MP_QSTR_midi_in), MP_ROM_PTR(&tulip_midi_in_obj) },
    { MP_ROM_QSTR(MP_QSTR_midi_out), MP_ROM_PTR(&tulip_midi_out_obj) },
    { MP_ROM_QSTR(MP_QSTR_midi_local), MP_ROM_PTR(&tulip_midi_local_obj) },
#endif
    { MP_ROM_QSTR(MP_QSTR_cpu), MP_ROM_PTR(&tulip_cpu_obj) },
    { MP_ROM_QSTR(MP_QSTR_board), MP_ROM_PTR(&tulip_board_obj) },
    { MP_ROM_QSTR(MP_QSTR_build_strings), MP_ROM_PTR(&tulip_build_strings_obj) },
#ifdef TULIP_WINDOWS_PORT
    { MP_ROM_QSTR(MP_QSTR_win_console), MP_ROM_PTR(&tulip_win_console_obj) },
    { MP_ROM_QSTR(MP_QSTR_win_http_fetch), MP_ROM_PTR(&tulip_win_http_fetch_obj) },
#endif
#if !defined(__EMSCRIPTEN__) && !defined(AMYBOARD)
    //{ MP_ROM_QSTR(MP_QSTR_multicast_start), MP_ROM_PTR(&tulip_multicast_start_obj) },
    //{ MP_ROM_QSTR(MP_QSTR_alles_map), MP_ROM_PTR(&tulip_alles_map_obj) },
#endif

#ifndef __EMSCRIPTEN__
    { MP_ROM_QSTR(MP_QSTR_amy_send_sysex), MP_ROM_PTR(&tulip_amy_send_sysex_obj) },
    { MP_ROM_QSTR(MP_QSTR_pcm_load_file), MP_ROM_PTR(&tulip_pcm_load_file_obj) },
#endif


#if defined(AMYBOARD) || defined(AMYBOARD_WEB) || defined(AMYBOARD_VCV)
    { MP_ROM_QSTR(MP_QSTR_cv_local), MP_ROM_PTR(&tulip_cv_local_obj) },
    { MP_ROM_QSTR(MP_QSTR_cv_in), MP_ROM_PTR(&tulip_cv_in_obj) },
#endif

#ifdef AMYBOARD_WEB
    { MP_ROM_QSTR(MP_QSTR_framebuf_web_update), MP_ROM_PTR(&tulip_framebuf_web_update_obj) },
#endif

#ifdef AMYBOARD_VCV
    { MP_ROM_QSTR(MP_QSTR_framebuf_web_update), MP_ROM_PTR(&tulip_framebuf_web_update_obj) },
    { MP_ROM_QSTR(MP_QSTR_vcv_encoder), MP_ROM_PTR(&tulip_vcv_encoder_obj) },
    { MP_ROM_QSTR(MP_QSTR_vcv_encoder_button), MP_ROM_PTR(&tulip_vcv_encoder_button_obj) },
    { MP_ROM_QSTR(MP_QSTR_vcv_cv_out), MP_ROM_PTR(&tulip_vcv_cv_out_obj) },
#endif

#if defined(ESP_PLATFORM) || defined(AMYBOARD_VCV)
    { MP_ROM_QSTR(MP_QSTR_amy_set_external_channel), MP_ROM_PTR(&tulip_amy_set_external_channel_obj)},
    { MP_ROM_QSTR(MP_QSTR_set_cv_synth), MP_ROM_PTR(&tulip_set_cv_synth_obj)},
#endif

#ifdef AMYBOARD
    { MP_ROM_QSTR(MP_QSTR_amyboard_send), MP_ROM_PTR(&tulip_amyboard_send_obj) },
    { MP_ROM_QSTR(MP_QSTR_amyboard_start), MP_ROM_PTR(&tulip_amyboard_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_amyboard_set_midi_out), MP_ROM_PTR(&tulip_amyboard_set_midi_out_obj) },
    { MP_ROM_QSTR(MP_QSTR_bootloader_mode), MP_ROM_PTR(&tulip_bootloader_mode_obj) },
#ifdef ESP_PLATFORM
    { MP_ROM_QSTR(MP_QSTR_i2c_bg_write), MP_ROM_PTR(&tulip_i2c_bg_write_obj) },
    { MP_ROM_QSTR(MP_QSTR_i2c_bg_pending), MP_ROM_PTR(&tulip_i2c_bg_pending_obj) },
    { MP_ROM_QSTR(MP_QSTR_i2c_bg_errors), MP_ROM_PTR(&tulip_i2c_bg_errors_obj) },
    { MP_ROM_QSTR(MP_QSTR_cv_stats), MP_ROM_PTR(&tulip_cv_stats_obj) },
#endif
#else
    #if !defined(AMYBOARD_WEB) && !defined(AMYBOARD_VCV)
    { MP_ROM_QSTR(MP_QSTR_display_clock), MP_ROM_PTR(&tulip_display_clock_obj) },
    { MP_ROM_QSTR(MP_QSTR_display_restart), MP_ROM_PTR(&tulip_display_restart_obj) },
    { MP_ROM_QSTR(MP_QSTR_display_stop), MP_ROM_PTR(&tulip_display_stop_obj) },
    { MP_ROM_QSTR(MP_QSTR_display_start), MP_ROM_PTR(&tulip_display_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_swap), MP_ROM_PTR(&tulip_bg_swap_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_stop), MP_ROM_PTR(&tulip_tfb_stop_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_start), MP_ROM_PTR(&tulip_tfb_start_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_save), MP_ROM_PTR(&tulip_tfb_save_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_restore), MP_ROM_PTR(&tulip_tfb_restore_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_update), MP_ROM_PTR(&tulip_tfb_update_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_font), MP_ROM_PTR(&tulip_tfb_font_obj) },
    { MP_ROM_QSTR(MP_QSTR_fps), MP_ROM_PTR(&tulip_fps_obj) },
    { MP_ROM_QSTR(MP_QSTR_gpu), MP_ROM_PTR(&tulip_gpu_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_pixel), MP_ROM_PTR(&tulip_bg_pixel_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_png), MP_ROM_PTR(&tulip_bg_png_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_clear), MP_ROM_PTR(&tulip_bg_clear_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_scroll), MP_ROM_PTR(&tulip_bg_scroll_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_scroll_x_speed), MP_ROM_PTR(&tulip_bg_scroll_x_speed_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_scroll_y_speed), MP_ROM_PTR(&tulip_bg_scroll_y_speed_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_scroll_x_offset), MP_ROM_PTR(&tulip_bg_scroll_x_offset_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_scroll_y_offset), MP_ROM_PTR(&tulip_bg_scroll_y_offset_obj) },
    { MP_ROM_QSTR(MP_QSTR_tfb_str), MP_ROM_PTR(&tulip_tfb_str_obj) },
#ifndef MODULA_NATIVE_LVGL
    { MP_ROM_QSTR(MP_QSTR_frame_callback), MP_ROM_PTR(&tulip_frame_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_touch_callback), MP_ROM_PTR(&tulip_touch_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_keyboard_callback), MP_ROM_PTR(&tulip_keyboard_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_ui_quit_callback), MP_ROM_PTR(&tulip_ui_quit_callback_obj) },
    { MP_ROM_QSTR(MP_QSTR_ui_switch_callback), MP_ROM_PTR(&tulip_ui_switch_callback_obj) },
#endif
    { MP_ROM_QSTR(MP_QSTR_bg_bitmap), MP_ROM_PTR(&tulip_bg_bitmap_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_blit), MP_ROM_PTR(&tulip_bg_blit_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_png), MP_ROM_PTR(&tulip_sprite_png_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_bitmap), MP_ROM_PTR(&tulip_sprite_bitmap_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_register), MP_ROM_PTR(&tulip_sprite_register_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_move), MP_ROM_PTR(&tulip_sprite_move_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_on), MP_ROM_PTR(&tulip_sprite_on_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_off), MP_ROM_PTR(&tulip_sprite_off_obj) },
    { MP_ROM_QSTR(MP_QSTR_sprite_clear), MP_ROM_PTR(&tulip_sprite_clear_obj) },
    { MP_ROM_QSTR(MP_QSTR_collisions), MP_ROM_PTR(&tulip_collisions_obj) },
    { MP_ROM_QSTR(MP_QSTR_run_editor), MP_ROM_PTR(&tulip_run_editor_obj) },
    { MP_ROM_QSTR(MP_QSTR_deinit_editor), MP_ROM_PTR(&tulip_deinit_editor_obj) },
    { MP_ROM_QSTR(MP_QSTR_key_editor), MP_ROM_PTR(&tulip_key_editor_obj) },
    { MP_ROM_QSTR(MP_QSTR_activate_editor), MP_ROM_PTR(&tulip_activate_editor_obj) },
#ifndef MODULA_NATIVE_LVGL
    { MP_ROM_QSTR(MP_QSTR_int_screenshot), MP_ROM_PTR(&tulip_int_screenshot_obj) },
#endif
    { MP_ROM_QSTR(MP_QSTR_brightness), MP_ROM_PTR(&tulip_brightness_obj) },
    { MP_ROM_QSTR(MP_QSTR_rgb332_565), MP_ROM_PTR(&tulip_rgb332_565_obj) },
    { MP_ROM_QSTR(MP_QSTR_keys), MP_ROM_PTR(&tulip_keys_obj) },
    { MP_ROM_QSTR(MP_QSTR_touch), MP_ROM_PTR(&tulip_touch_obj) },
    { MP_ROM_QSTR(MP_QSTR_touch_delta), MP_ROM_PTR(&tulip_touch_delta_obj) },
    { MP_ROM_QSTR(MP_QSTR_key_remap), MP_ROM_PTR(&tulip_key_remap_obj) },
    { MP_ROM_QSTR(MP_QSTR_key_remaps_clear), MP_ROM_PTR(&tulip_key_remaps_clear_obj) },
    { MP_ROM_QSTR(MP_QSTR_key_wait), MP_ROM_PTR(&tulip_key_wait_obj) },
    { MP_ROM_QSTR(MP_QSTR_key), MP_ROM_PTR(&tulip_key_obj) },
    { MP_ROM_QSTR(MP_QSTR_key_scan), MP_ROM_PTR(&tulip_key_scan_obj) },
#ifndef MODULA_NATIVE_LVGL
    { MP_ROM_QSTR(MP_QSTR_key_send), MP_ROM_PTR(&tulip_key_send_obj) },
#endif
    { MP_ROM_QSTR(MP_QSTR_gpu_reset), MP_ROM_PTR(&tulip_gpu_reset_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_circle), MP_ROM_PTR(&tulip_bg_circle_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_bezier), MP_ROM_PTR(&tulip_bg_bezier_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_line), MP_ROM_PTR(&tulip_bg_line_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_roundrect), MP_ROM_PTR(&tulip_bg_roundrect_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_triangle), MP_ROM_PTR(&tulip_bg_triangle_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_fill), MP_ROM_PTR(&tulip_bg_fill_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_rect), MP_ROM_PTR(&tulip_bg_rect_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_char), MP_ROM_PTR(&tulip_bg_char_obj) },
    { MP_ROM_QSTR(MP_QSTR_bg_str), MP_ROM_PTR(&tulip_bg_str_obj) },
    { MP_ROM_QSTR(MP_QSTR_gpu_log), MP_ROM_PTR(&tulip_gpu_log_obj) },
    { MP_ROM_QSTR(MP_QSTR_screen_size), MP_ROM_PTR(&tulip_screen_size_obj) },
    { MP_ROM_QSTR(MP_QSTR_set_screen_as_repl), MP_ROM_PTR(&tulip_set_screen_as_repl_obj) },
    #endif
#endif


// Special platform specific things
#ifndef ESP_PLATFORM
#ifndef __linux__
#ifndef __EMSCRIPTEN__
#ifndef AMYBOARD_VCV
    { MP_ROM_QSTR(MP_QSTR_app_path), MP_ROM_PTR(&tulip_app_path_obj) },
#endif
#endif
#endif
#endif

};

STATIC MP_DEFINE_CONST_DICT(tulip_module_globals, tulip_module_globals_table);

const mp_obj_module_t tulip_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&tulip_module_globals,
};


MP_REGISTER_MODULE(MP_QSTR__tulip, tulip_module); // MICROPY_PY_TULIP);
