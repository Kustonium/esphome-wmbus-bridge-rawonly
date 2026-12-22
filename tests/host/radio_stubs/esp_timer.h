// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "esphome/core/hal.h"
inline int64_t esp_timer_get_time() { return fake_now_us; }
