// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "esphome/core/hal.h"
inline void esp_rom_delay_us(uint32_t us) { fake_now_us += us; }
