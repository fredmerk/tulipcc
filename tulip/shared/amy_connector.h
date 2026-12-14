//amy_connector.h
#ifndef AMYCONNECTOR_H
#define AMYCONNECTOR_H

#include <stdint.h>


#define MAX_MIDI_BYTES_TO_PARSE 1024
#define MAX_MIDI_BYTES_PER_MESSAGE 3
#define MIDI_QUEUE_DEPTH 1024
#define MAX_SYSEX_BYTES (16384)
extern uint8_t * sysex_buffer;

#if defined(TULIP_WINDOWS_PORT) || (defined(ESP_PLATFORM) && defined(TULIP) && !defined(AMYBOARD))
#define TULIP_NATIVE_MIDI_DEFAULTS 1
enum { TULIP_JUNO_VOICES = 6 };
void tulip_start_juno(uint8_t channel);
#endif

#ifndef MODULA_NATIVE_LVGL
uint8_t tulip_midi_read_short(uint8_t bytes[MAX_MIDI_BYTES_PER_MESSAGE]);
#endif

#if defined(ESP_PLATFORM) || defined(AMYBOARD_VCV)
// CV routing. A mapping value is 0 (not mapped) or 1..TULIP_CV_CHANNELS (output channel + 1).
// AMYboard and its VCV build have two jacks; the Tulip CC DAC has four outputs.
#if defined(AMYBOARD) || defined(AMYBOARD_VCV)
enum { TULIP_CV_CHANNELS = 2 };
#else
enum { TULIP_CV_CHANNELS = 4 };
#endif
#define MAX_CV_SYNTHS 32
// Per-oscillator CV map. external_map_len is the number of entries actually allocated (0 while the map is NULL).
extern uint8_t * external_map;
extern uint16_t external_map_len;
#endif
#ifdef __EMSCRIPTEN__
void midi_out(uint8_t * bytes, uint16_t len) ;

void midi_local(uint8_t * bytes, uint16_t len);
#endif

#endif
