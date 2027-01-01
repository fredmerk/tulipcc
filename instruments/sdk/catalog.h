/* SPDX-License-Identifier: MIT */
#pragma once
#include "product.h"
void mx_scan(const preset_store *store, mx_item *items);
bool mx_stage(mx_item *item);
bool mx_commit(unsigned bank, const mx_item *item);
bool mx_check(unsigned bank, const mx_item *item);
modula_entry_v1 mx_open(unsigned bank, const mx_item *item);
modula_entry_v1 mx_preview(void);
bool mx_close(void);
bool mx_exchange(preset_bank *bank, bool importing, unsigned slot);
