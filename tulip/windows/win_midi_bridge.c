/* SPDX-License-Identifier: MIT */
#include "win_midi.h"
#include "amy.h"
#include "amy_midi.h"
#include "vm_callbacks.h"

extern void midi_clock_received(void);

void tulip_win_midi_output(uint8_t *bytes, uint16_t length) {
    win_midi_send(bytes, length);
}

/* The VM owns delivery, alongside the existing local MIDI path. The WinMM
 * worker never enters AMY or the VM. Bound each poll to preserve responsiveness. */
void tulip_win_midi_poll(void) {
    if (!tulip_vm_callbacks_ready()) return;
    win_midi_message message;
    for (unsigned i = 0; i < 16 && win_midi_receive(&message); ++i) {
        if (message.bytes[0] == 0xf8) midi_clock_received();
        amy_event_midi_message_received(message.bytes, message.length, 0);
    }
}
