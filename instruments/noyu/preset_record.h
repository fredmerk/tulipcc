/* SPDX-License-Identifier: MIT */
#pragma once
#include "modula/preset.h"

/* The accepted v1 record is eight parameter bytes followed by the fixed name. */
#define NOYU_BANK_ID UINT32_C(0xbb0868c8)
enum { NOYU_PRESET_SCHEMA = 1, NOYU_NAME_OFFSET = 8,
       NOYU_PRESET_SIZE = NOYU_NAME_OFFSET + PRESET_NAME_MAX };
