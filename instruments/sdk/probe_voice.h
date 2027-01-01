/* SPDX-License-Identifier: MIT */
/* Serialized diagnostic only, AMY core with no physical audio driver. */
#include "amy.h"
#include "amy_midi.h"
static uint32_t wave, level, key, velocity;
static bool voice, block_close;

static int32_t open_voice(void *context, uint32_t shape, uint32_t initial)
{
    (void)context;
    if (voice || shape != MODULA_WAVE_SINE) return -1;
    voice = true;
    wave = SINE;
    level = initial;
    return 0;
}

static void render_target(void)
{
    amy_event event = amy_default_event();
    event.osc = 0;
    event.wave = wave;
    event.midi_note = key;
    event.amp_coefs[0] = level / 1000.f;
    event.velocity = velocity / 127.f;
    amy_add_event(&event);
}

static int32_t set_level(void *context, uint32_t value)
{
    (void)context;
    if (!voice || value > 1000) return -1;
    level = value;
    return 0;
}

static int32_t note(void *context, uint32_t next, uint32_t strength)
{
    (void)context;
    if (next > 127 || strength > 127) return -1;
    if (!voice) {
        uint8_t message[] = {strength ? 0x90 : 0x80, next, strength};
        amy_event_midi_message_received(message, 3, 0);
        key = next;
        return 0;
    }
    key = next;
    velocity = strength;
    render_target();
    return 0;
}

static int32_t close_voice(void *context)
{
    (void)context;
    if (block_close || !amy_reset_oscs()) return -1;
    voice = false;
    return 0;
}
