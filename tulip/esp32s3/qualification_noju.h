/* SPDX-License-Identifier: MIT */
#ifndef MODULA_QUALIFICATION_NOJU_H
#define MODULA_QUALIFICATION_NOJU_H

#include "amy.h"
#include "amy_voice_control.h"
#include "modula/noju_parameters.h"
#include "modula/noju_presets.h"

// Lab-only UART workload and linked host replay. Serialized audio owner only.
// Zero means submitted for events (AMY has no delivery acknowledgement).
static int qualification_noju(char command) {
    if (command == 'X') amy_voice_request_panic();
    if (amy_voice_panic_pending())
        return command == 'X' && amy_voice_service_panic() ? 0 : -2;

    switch (command) {
    case 'I': return modula_noju_recall(NOJU_PRESET_INIT);
    case 'C': return modula_noju_recall(NOJU_PRESET_PAD);
    case 'E': return modula_noju_set_parameter(NOJU_PARAM_TONE_A_PITCH, NOJU_PITCH_CENTER + 7);
    case 'H': case 'S': case 'U': break;
    default: return -1;
    }

    static const uint8_t keys[] = {48, 55, 60, 64, 67, 72};
    _Static_assert(sizeof(keys) == NOJU_VOICE_COUNT, "Exercise all NOJU voices");
    uint32_t now = amy_sysclock();
    if (command != 'H') {
        amy_event pedal = amy_default_event();
        pedal.synth = 1;
        pedal.time = now;
        pedal.pedal = command == 'S' ? 127 : 0;
        amy_add_event(&pedal);
        if (command == 'U') return 0;
    }
    for (unsigned i = 0; i < NOJU_VOICE_COUNT; ++i) {
        amy_event note = amy_default_event();
        note.synth = 1;
        note.time = now;
        note.midi_note = keys[i];
        note.velocity = command == 'H' ? 0.1f : 0;
        amy_add_event(&note);
    }
    return 0;
}
#endif
