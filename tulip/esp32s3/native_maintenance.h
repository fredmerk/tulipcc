/* SPDX-License-Identifier: MIT */
#pragma once

/* Called by the startup owner once. Only normal music boots return. */
void maintenance_at_boot(void);
/* Immutable during the display task's lifetime. NULL on music boots. */
const char *maintenance_message(void);
