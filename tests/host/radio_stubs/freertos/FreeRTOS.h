// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
inline uint32_t ulTaskNotifyTake(int, uint32_t) { return 0; }
