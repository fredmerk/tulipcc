// ui.h
#ifndef UI_H
#define UI_H
#include <stdint.h>

void mp_schedule_lv(void);
void tulip_frame_isr(void);
void tulip_touch_isr(uint8_t up);
void tulip_touch_hold_isr(void);

void send_touch_to_micropython(int16_t touch_x, int16_t touch_y, uint8_t up);


#endif