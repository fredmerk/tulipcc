#ifndef __TOUCHSCREENH__
#define __TOUCHSCREENH__
#include "esp_lcd_touch_gt911.h"

/* In the native UI profile, param is the startup task to notify once the
 * controller initialization result is published (or NULL). Start GT911
 * after the native UI is ready. The polling task exits on UI shutdown. */
void run_gt911(void *param);

#endif
