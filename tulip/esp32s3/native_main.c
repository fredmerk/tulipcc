/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include "display.h"
#include "tasks.h"

TaskHandle_t display_handle;

/* The compositor's pointer state is zero-initialized until the native USB
 * host integration owns it. USB input is inactive in this linkage build. */
int16_t mouse_x_pos;
int16_t mouse_y_pos;

void app_main(void) {
    puts("Modula TULIP4_R11 native linkage build; startup pending.");
}
