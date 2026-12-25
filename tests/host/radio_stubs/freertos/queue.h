// SPDX-License-Identifier: GPL-3.0-or-later
// No queue: drivers must work without one.
#pragma once
#include "FreeRTOS.h"
using QueueHandle_t = void *;
inline QueueHandle_t xQueueCreate(uint32_t, uint32_t) { return nullptr; }
inline int xQueueReceive(QueueHandle_t, void *, uint32_t) { return 0; }
inline int xQueueSend(QueueHandle_t, const void *, uint32_t) { return 0; }
inline int xQueueOverwrite(QueueHandle_t, const void *) { return 0; }
