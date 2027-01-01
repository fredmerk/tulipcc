/* SPDX-License-Identifier: MIT */

#include "native_play.h"
#ifdef MODULA_PRODUCT
#include "product.h"
#endif
#include "esp_heap_caps.h"
#include "native_midi_ingress.h"
#include "native_platform.h"
#include "native_ui.h"
#include "modula/midi_short.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "amy_voice_control.h"
#include "modula/midi_settings.h"
#include "modula_ui/midi_route.h"
#include "modula_ui/header.h"
#include "modula_ui/midi_input_view.h"
#include "modula_ui/noju_view.h"

extern const preset_store native_preset_store;
static const preset_store *settings;
static midi_preferences preferences;
static StaticSemaphore_t lock_storage;
static SemaphoreHandle_t lock;
static void mailbox_enter(void) { xSemaphoreTake(lock, portMAX_DELAY); }
static void mailbox_leave(void) { xSemaphoreGive(lock); }
static void owner_signal(void *task) { xTaskNotify((TaskHandle_t)task, 0, eNoAction); }
static uint8_t preferred_source;
#ifdef MODULA_PRODUCT
static TaskHandle_t wake;
#else
static uint32_t owner_ms(void) { return xTaskGetTickCount() * portTICK_PERIOD_MS; }
// Main is the only producer of AMY commands.
static void control_lock(void) {}
static void control_unlock(void) {}
static bool owner_midi_settings_enabled(void) { return settings != NULL; }
static bool owner_midi_stage_settings(void) {
    if (!settings) return false;
    mailbox_enter();
    uint8_t source = preferred_source;
    mailbox_leave();
    if (preferences.current.r11_source != source) {
        preferences.current.r11_source = source;
        preferences.pending = true;
    }
    return midi_preferences_stage(&preferences);
}
static void owner_midi_write_settings(void) {
    preferences.ok = midi_settings_write(settings, &preferences.snapshot);
}
static void owner_midi_finish_settings(void) { midi_preferences_complete(&preferences); }
#include "modula_ui/noju_owner.h"
#endif

/* The mailbox protects small snapshots and admission only. Never call
 * the host driver, engine, worker or LVGL with the mailbox locked. */
static play_command command;
enum { UNASSIGNED = -1, USB_PORT = 0, TRS_PORT = 1 };
static bool running, stopping, usb_failed, stop_failed, present, trs_ready, host_started, ingress;
static uint32_t trs_token; // Main task only. The USB task sees only command.token.
static uint8_t channel, desired;
static uint32_t scan = 1;
static modula_midi_change_status status = {.active_port = UNASSIGNED, .requested_port = UNASSIGNED};
static modula_midi_counters counts;
static lv_obj_t *stop_label;
static const char *mode = "RAM";

void play_init(void) {
    lock = xSemaphoreCreateMutexStatic(&lock_storage);
#ifdef MODULA_PRODUCT
    wake=xTaskGetCurrentTaskHandle();
#else
    owner_bind_wake(xTaskGetCurrentTaskHandle());
#endif
#ifdef MODULA_PLAY_WRITES
#ifndef MODULA_PRODUCT
    modula_noju_storage(&native_preset_store);
#endif
    preset_result r = midi_settings_load(&native_preset_store, &preferences.current);
    if ((r == PRESET_OK || r == PRESET_EMPTY) && !preferences.current.id[0])
        settings = &native_preset_store;
    else {
        preferences.failed = true; // Preserve foreign or damaged records.
        preferences.current.channel = MODULA_MIDI_DEFAULT_CHANNEL;
    }
    mode = "Disk";
#else
    modula_noju_storage(NULL);
    preferences.current.channel = MODULA_MIDI_DEFAULT_CHANNEL;
#endif
    channel = desired = preferences.current.channel;
    preferred_source = preferences.current.r11_source;
}

static void fence(void) {
    command.token = 0;
    command.hold = true;
}

void play_usb_wake(void) { owner_signal(wake); }

play_command play_usb_command(void) {
    mailbox_enter();
    play_command result = command;
    mailbox_leave();
    return result;
}

void play_usb_present(bool connected, bool failed) {
    mailbox_enter();
    if (failed) usb_failed = true;
    if (connected && !present && running && !stopping && preferred_source == MIDI_R11_USB &&
        status.requested_port == UNASSIGNED && status.result != MODULA_MIDI_CHANGE_PENDING) {
        status.requested_port = USB_PORT;
        status.result = MODULA_MIDI_CHANGE_IDLE;
        fence();
    }
    if (!connected && status.requested_port == USB_PORT) {
        if (present) ++counts.disconnects;
        if (running || command.token) fence();
        status.requested_port = status.active_port = UNASSIGNED;
        status.active_state = MODULA_MIDI_UNASSIGNED;
        status.result = failed ? MODULA_MIDI_CHANGE_DRIVER_FAILED : MODULA_MIDI_CHANGE_DISCONNECTED;
    }
    present = connected;
    status.active_revision = ++scan;
    mailbox_leave();
    play_usb_wake();
}

// Only a pending user request can change the preference. Boot, recovery
// and transfer resubmissions share the same activation path.
static bool applied(uint8_t source) {
    bool changed = status.result == MODULA_MIDI_CHANGE_PENDING && source != preferred_source;
    if (changed) preferred_source = source;
    status.result = MODULA_MIDI_CHANGE_APPLIED;
    return changed;
}

void play_usb_armed(uint32_t token) {
    bool changed = false;
    mailbox_enter();
    if (token && command.token == token) {
        status.active_state = MODULA_MIDI_ACTIVE;
        status.active_port = USB_PORT;
        status.active_revision = scan;
        changed = applied(MIDI_R11_USB);
    }
    mailbox_leave();
    if (changed) play_usb_wake();
}

static void input_loss(bool overflow) {
    if (overflow) ++counts.rx_dropped;
    else ++counts.rx_errors;
    fence();
}

void play_usb_loss(uint32_t token, bool overflow) {
    mailbox_enter();
    if (token && token == command.token) input_loss(overflow);
    mailbox_leave();
    play_usb_wake();
}

static bool refresh(void) {
    mailbox_enter();
    ++scan;
    status.active_revision = scan;
    mailbox_leave();
    return true;
}

static bool select_input(uint32_t revision, int port) {
    mailbox_enter();
    bool ok = running && !stopping && status.ready && revision == scan &&
              (port == UNASSIGNED || (port == USB_PORT && present) || (port == TRS_PORT && trs_ready));
    if (ok) {
        status.requested_port = port;
        status.result = MODULA_MIDI_CHANGE_PENDING;
        fence();
    }
    mailbox_leave();
    if (ok) play_usb_wake();
    return ok;
}

static void select_channel(unsigned next) {
    if (next > MODULA_MIDI_LAST_CHANNEL) return;
    mailbox_enter();
    if (running && !stopping && desired != next) {
        desired = next;
        fence();
    }
    mailbox_leave();
    play_usb_wake();
}

void play_panic(void) {
    mailbox_enter();
    if (running && !stopping) fence();
    mailbox_leave();
    play_usb_wake();
}

// Keep draining the native touch queue. The existing clickable label
// intercepts new presses above the menus and the top-layer PANIC button.
static void show_stop(const char *text) {
#ifdef MODULA_PRODUCT
    if (lv_obj_get_width(stop_label)<1000) {
#else
    if (lv_obj_get_parent(stop_label) != lv_layer_top()) {
#endif
        lv_obj_set_parent(stop_label, lv_layer_top());
        lv_obj_set_pos(stop_label, 0, 0);
        lv_obj_set_size(stop_label, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(stop_label, lv_color_hex(BACKGROUND), 0);
        lv_obj_set_style_bg_opa(stop_label, LV_OPA_COVER, 0);
        lv_obj_set_style_text_align(stop_label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_pad_top(stop_label, lv_display_get_vertical_resolution(NULL) / 2 - 10, 0);
    }
    lv_label_set_text_static(stop_label, text);
}

static void stop(lv_event_t *event) {
    (void)event;
    lv_area_t area;
    lv_obj_get_click_area(stop_label, &area);
    if (!native_ui_hold_inside(area.x1, area.y1, area.x2, area.y2)) return;
    mailbox_enter();
    if (stopping) {
        mailbox_leave();
        return;
    }
    stopping = true;
    fence();
    mailbox_leave();
    play_usb_wake();
    show_stop("Stopping...");
}

void play_stop_failed(void) {
    mailbox_enter();
    stopping = stop_failed = true;
    mailbox_leave();
}

bool play_stopping(void) {
    mailbox_enter();
    bool result = stopping;
    mailbox_leave();
    return result;
}

static void exchange(lv_timer_t *timer) {
    (void)timer;
    static modula_midi_inputs inputs;
#ifndef MODULA_PRODUCT
    static noju_control_snapshot state;
#endif
    mailbox_enter();
    bool enabled = running && !stopping;
    bool show_failure = stop_failed;
    stop_failed = false;
    uint8_t selected = channel;
    modula_midi_change_status change = status;
    if (change.active_port == UNASSIGNED && preferred_source == MIDI_R11_USB && !present) {
        change.active_state = MODULA_MIDI_UNAVAILABLE;
        strcpy(change.preferred, "USB MIDI");
        if (change.result == MODULA_MIDI_CHANGE_DISCONNECTED) change.result = MODULA_MIDI_CHANGE_IDLE;
    }
    modula_midi_counters stats = counts;
    bool refresh_names = inputs.revision != scan;
    inputs.revision = scan;
    inputs.total = 2;
    inputs.blocked = (present ? 0u : 1u << USB_PORT) | (trs_ready ? 0u : 1u << TRS_PORT);
    const char *label = mode;
    mailbox_leave();
    if (show_failure) show_stop("STOP failed");
    if (!enabled) {
#ifndef MODULA_PRODUCT
        modula_noju_view_sync(NULL);
#endif
        return;
    }
    if (refresh_names) {
        strcpy(inputs.names[USB_PORT], inputs.blocked & (1u << USB_PORT) ? "USB MIDI (unavailable)" : "USB MIDI");
        strcpy(inputs.names[TRS_PORT], inputs.blocked & (1u << TRS_PORT) ? "MIDI TRS (unavailable)" : "MIDI TRS");
    }
    if (change.active_port >= 0) strcpy(inputs.active_name, inputs.names[change.active_port]);
    modula_midi_input_view_sync(&inputs, &change);
    modula_midi_channel_view_sync(selected);
    modula_header_midi(change.active_state, stats, lv_tick_get());
#ifndef MODULA_PRODUCT
    if (owner_read(state.revision, &state)) modula_noju_view_sync(&state);
#endif
    static const char *shown;
    if (shown != label) {
        shown = label;
#ifdef MODULA_PRODUCT
        lv_label_set_text_static(stop_label,"Hold STOP");
#else
        lv_label_set_text_fmt(stop_label, "%s | Hold STOP", label);
#endif
    }
#ifndef MODULA_PRODUCT
    noju_control_request request;
    if (modula_noju_view_take_request(&request)) owner_submit(&request);
#endif
}

static modula_heap_stats read_heap(void) {
    const uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const uint32_t psram = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    return (modula_heap_stats){
        .internal_free = heap_caps_get_free_size(internal),
        .internal_total = heap_caps_get_total_size(internal),
        .internal_min = heap_caps_get_minimum_free_size(internal),
        .psram_free = heap_caps_get_free_size(psram),
        .psram_total = heap_caps_get_total_size(psram),
    };
}

bool play_create_ui(void) {
    lv_obj_t *screen = lv_screen_active(), *button, *selector;
#ifdef MODULA_PRODUCT
    if (!mx_screen(&button,&selector,play_panic) ||
#else
    if (!modula_noju_view_create(screen, &button, &selector, play_panic, native_ui_set_loading) ||
#endif
        !modula_midi_input_view_create(screen, button, selector, refresh, select_input, select_channel))
        return false;
    modula_header_set_heap_reader(read_heap);
    stop_label = header_label(screen, "Starting...", 654, 570, &lv_font_montserrat_18, AMBER);
    if (!stop_label) return false;
#ifdef MODULA_PRODUCT
    lv_obj_set_style_text_font(stop_label,&lv_font_montserrat_12,0);
    lv_obj_set_pos(stop_label,795,574);
    lv_obj_set_parent(stop_label,lv_layer_top());
    lv_obj_move_background(stop_label);
    lv_label_set_text_static(stop_label,"Hold STOP");
#endif
    lv_obj_add_flag(stop_label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(stop_label, 8);
    lv_obj_add_event_cb(stop_label, stop, LV_EVENT_LONG_PRESSED, NULL);
    return lv_timer_create(exchange, 16, NULL) != NULL;
}

#ifdef NOJU_SOUND_TRIAL
#include "../../tools/noju_sound_001/gesture.h"
bool play_trial_active(void) { return trial_phase != WAIT_KEY && trial_phase != FINISHED; }
unsigned play_trial_steps(void) { return trial_step; }
#endif

#ifndef MODULA_PRODUCT
bool play_control_pending(void) { return noise_pending; }
#else
bool play_control_pending(void) { return false; }
#endif

static void play_route(const uint8_t *data, size_t length) {
#ifdef MODULA_PRODUCT
    if (!mx_input(data,length,channel)) route_voice_message(data,length,channel,NULL);
#else
    if ((data[0] & 0xf0) == 0xb0 && data[1] == 2) {
        if (channel == MODULA_MIDI_OMNI || channel == (data[0] & 15) + 1)
            owner_noise_cc(data[2]);
    } else route_voice_message(data, length, channel, owner_program);
#endif
}

static void message(void *ctx, modula_midi_source src, const uint8_t *data, size_t length) {
    (void)ctx;
    if (!modula_midi_short_valid(data, length) || !play_voice_length(data)) return;
    mailbox_enter();
    bool accept = !command.hold && ((src == MODULA_MIDI_UART && trs_token) ||
                                    (src == MODULA_MIDI_USB && command.token));
    if (accept) ++counts.received;
    mailbox_leave();
#ifdef NOJU_SOUND_TRIAL
    // Count USB traffic separately. Never mix the trigger or aftertouch into the test chord.
    if (accept && src == MODULA_MIDI_USB && channel == 1) {
#ifdef MODULA_LIVE_TRIAL
        if (trial_phase == FINISHED && native_ui_fault() == ESP_OK) {
            play_route(data, length);
            return;
        }
#endif
        if (trial_phase == WAIT_KEY && length == 3 && data[0] == 0x90 && data[2])
            trial_phase = PREPARE;
        return;
    }
#endif
#ifdef MODULA_PRODUCT
    if (mx_learning()) {
        mx_learn_input(data,length,accept);
        return;
    }
    if (!mx_playing()) return;
#endif
    if (accept && native_ui_fault() == ESP_OK)
        play_route(data, length);
}

static void notice(void *ctx, modula_midi_source src, unsigned flags) {
    (void)ctx;
    if (!(flags & MODULA_MIDI_RX_LOST)) return; // Unsupported SysEx is not transport loss.
    mailbox_enter();
    if (!command.hold && ((src == MODULA_MIDI_UART && trs_token) ||
                          (src == MODULA_MIDI_USB && command.token)))
        input_loss(flags & MODULA_MIDI_RX_FULL);
    mailbox_leave();
}

static bool open_ingress(void) {
    ingress = modula_midi_ingress_start(message, notice, NULL);
    return ingress;
}

static bool discard_input(void) {
    if (ingress) {
        modula_midi_ingress_request_stop();
        if (modula_midi_ingress_process(0) != MODULA_MIDI_STOPPED) return false;
        ingress = false;
    }
#ifdef MODULA_PRODUCT
    mx_clear_input();
#else
    owner_cancel_noise();
#endif
    clear_sources();
    return true;
}

#ifdef MODULA_PLAY_WRITES
// Startup owner only, before the first service pass. A missing external
// keyboard or a preserved unreadable preference is not a service failure.
bool play_services_ready(void) {
    mailbox_enter();
    bool ready = running && !stopping && trs_ready && host_started && !usb_failed;
    mailbox_leave();
#ifdef MODULA_PRODUCT
    return ready && mx_storage_ready();
#else
    return ready && attached && worker_active;
#endif
}
#endif

bool play_start(void) {
#ifndef MODULA_PRODUCT
    if (!owner_started(host_started)) {
        // No worker. Never fall back to synchronous writes.
        settings = NULL;
        modula_noju_storage(NULL);
        mailbox_enter();
        mode = "RAM";
        mailbox_leave();
        if (!owner_started(host_started)) return false;
    }
#endif
    if (!open_ingress()) return false;
    bool boot = !host_started;
    if (boot) {
        host_started = true;
        bool serial = trs_midi_start();
        mailbox_enter();
        trs_ready = serial;
        status.ready = true;
        ++scan;
        mailbox_leave();
        bool ready = usb_midi_start();
        if (!ready) play_usb_present(false, true);
        modula_platform_report_startup(MODULA_STARTUP_USB_HOST, ready ? ESP_OK : ESP_FAIL);
        modula_platform_report_startup(MODULA_STARTUP_MIDI, serial || ready ? ESP_OK : ESP_FAIL);
        modula_platform_report_startup(MODULA_STARTUP_APPLICATION, ESP_OK);
    }
    mailbox_enter();
    running = true;
#ifndef MODULA_PRODUCT
    if (boot)
#endif
    {
        if (preferred_source == MIDI_R11_USB)
            status.requested_port = present ? USB_PORT : UNASSIGNED;
        else if (preferred_source != MIDI_R11_UNASSIGNED && trs_ready)
            status.requested_port = TRS_PORT;
    }
    command.hold = true;
    mailbox_leave();
    return true;
}

/* A sticky fence outranks normal work. Return true to revisit a full
 * ingress budget or a contended panic without relying on another wake. */
bool play_service(void) {
    if (play_usb_command().hold) {
#ifdef NOJU_SOUND_TRIAL
        if (play_trial_active()) trial_phase = FINISHED; // PANIC or disconnect cancels the run.
#endif
        amy_voice_request_panic();
        if (!amy_voice_service_panic()) {
            vTaskDelay(1);
            return true;
        }
        if (!discard_input() || !open_ingress()) return true;
        trs_token = 0;
        bool flushed = !trs_ready || trs_midi_flush();
        mailbox_enter();
        if (!flushed) {
            trs_ready = false;
            ++counts.rx_errors;
            ++scan;
            if (status.requested_port == TRS_PORT) {
                status.requested_port = UNASSIGNED;
                status.result = MODULA_MIDI_CHANGE_DRIVER_FAILED;
            }
        }
        if (stopping) {
            mailbox_leave();
            return true;
        }
        if (channel != desired) {
            channel = desired;
            preferences.current.channel = channel;
            preferences.pending = settings != NULL;
        }
        status.active_state = MODULA_MIDI_UNASSIGNED;
        status.active_port = UNASSIGNED;
        if (status.requested_port == TRS_PORT) {
            trs_token = modula_midi_ingress_open(MODULA_MIDI_UART);
            if (trs_token) {
                status.active_port = TRS_PORT;
                status.active_revision = scan;
                status.active_state = MODULA_MIDI_ACTIVE;
                applied(MIDI_R11_TRS);
            }
        } else if (status.requested_port == USB_PORT) {
            command.token = modula_midi_ingress_open(MODULA_MIDI_USB);
        } else if (status.result == MODULA_MIDI_CHANGE_PENDING) {
            applied(MIDI_R11_UNASSIGNED);
        }
        if (status.requested_port != UNASSIGNED && !trs_token && !command.token) {
            status.requested_port = UNASSIGNED;
            status.result = MODULA_MIDI_CHANGE_DRIVER_FAILED;
        }
        command.hold = false;
        mailbox_leave();
    }
    bool more_trs = false;
    if (trs_token) {
        modula_midi_rx_result result = trs_midi_read(trs_token, &more_trs);
        if (result != MODULA_MIDI_RX_ACCEPTED) {
            mailbox_enter();
            input_loss(result == MODULA_MIDI_RX_OVERFLOW);
            mailbox_leave();
            return true;
        }
    }
    bool more = modula_midi_ingress_process(0) == MODULA_MIDI_MORE;
    if (play_usb_command().hold || native_ui_fault() != ESP_OK) return true;
#ifndef MODULA_PRODUCT
    owner_service();
#endif
#ifdef NOJU_SOUND_TRIAL
    if (play_trial_active()) trial_service(owner_ms());
#endif
    mailbox_enter();
    status.settings_failed = preferences.failed;
    mailbox_leave();
    return more || more_trs;
}

bool play_quiesce(bool terminal) {
    trs_token = 0;
    mailbox_enter();
#ifdef MODULA_PRODUCT
    bool silent = !running && !ingress;
#else
    bool silent = !running && !ingress && !worker_active;
#endif
    running = false;
    status.requested_port = status.active_port = UNASSIGNED;
    status.active_state = MODULA_MIDI_UNASSIGNED;
    status.result = MODULA_MIDI_CHANGE_CANCELLED;
    fence();
    mailbox_leave();
    if (!silent) amy_voice_request_panic();
    if (!discard_input()) return false;
    for (unsigned i = 0; !silent && !amy_voice_service_panic(); ++i) {
        if (i == 500) return false;
        vTaskDelay(1);
    }
    mailbox_enter();
    command.stop = terminal;
    command.hold = false;
    mailbox_leave();
    return true;
}

bool play_drain(void) {
#ifndef MODULA_PRODUCT
    if (!owner_stop(500)) return false;
#endif
    mailbox_enter();
    modula_midi_counters stats = counts;
    mailbox_leave();
    printf("Play MIDI messages=%u overflows=%u errors=%u disconnects=%u\n",
           (unsigned)stats.received, (unsigned)stats.rx_dropped,
           (unsigned)stats.rx_errors, (unsigned)stats.disconnects);
    return true;
}

#ifdef MODULA_PRODUCT
/* The PLAY consumer is stopped. Arm only the selected physical input
 * with a fresh ingress token. USB supervision remains on its owner. */
bool play_capture(bool enabled) {
    trs_token=0;
    mailbox_enter();
    fence();
    status.active_port=status.requested_port=UNASSIGNED;
    status.active_state=MODULA_MIDI_UNASSIGNED;
    bool usb=preferred_source==MIDI_R11_USB;
    bool available=host_started && !running && !stopping &&
        preferred_source!=MIDI_R11_UNASSIGNED && (usb ? present && !usb_failed : trs_ready);
    mailbox_leave();
    if (!discard_input()) return false;
    if (!enabled) return true;
    if (!available || (!usb && !trs_midi_flush()) || !open_ingress()) return false;
    uint32_t fresh=modula_midi_ingress_open(usb ? MODULA_MIDI_USB : MODULA_MIDI_UART);
    if (!fresh) { discard_input(); return false; }
    mailbox_enter();
    if (usb) {
        status.requested_port=USB_PORT;
        command.token=fresh;
    } else trs_token=fresh;
    command.hold=false;
    mailbox_leave();
    return true;
}
void play_capture_poll(void) {
    bool more=false;
    if (play_usb_command().hold ||
        (trs_token && trs_midi_read(trs_token,&more)!=MODULA_MIDI_RX_ACCEPTED)) {
        mx_learn_lost();
        return;
    }
    modula_midi_ingress_process(0);
    mailbox_enter();
    bool lost=command.hold || (!trs_token && (!command.token || !present || usb_failed));
    mailbox_leave();
    if (lost) mx_learn_lost();
}
void play_module_route(midi_settings *s,bool restore) {
    mailbox_enter();
    if (restore) {
        desired=s->channel;
        preferred_source=s->r11_source;
        status.requested_port=preferred_source==MIDI_R11_USB ?
            (present ? USB_PORT : UNASSIGNED) :
            (preferred_source==MIDI_R11_UNASSIGNED ? UNASSIGNED : TRS_PORT);
        fence();
    } else {
        s->channel=channel;
        s->r11_source=preferred_source;
    }
    mailbox_leave();
}
#endif
