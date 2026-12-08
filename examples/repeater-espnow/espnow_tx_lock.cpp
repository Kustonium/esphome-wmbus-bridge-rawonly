// SPDX-License-Identifier: GPL-3.0-or-later
//
// ESP-NOW repeater bridge: esp_now_send() under g_wifi_global_lock.
//
// WHY: under repeater traffic the bridge's whole Wi-Fi data path stopped
// (no ping, no MQTT) while ESP-NOW reception went on; free heap dropped by
// about 30 kB at that moment and only a restart brought the station back.
// Seen on ESP32-C3 and ESP32-S3 alike (bench, 03.12.2026: C3 about 11 stalls
// a day, S3 3 in 2 h). It matches https://github.com/espressif/esp-idf/issues/19405:
// libnet80211 puts ESP-NOW frames into its TX cache queue without
// g_wifi_global_lock, so a send from a low-priority task can race the TCP/IP
// traffic and the TX queue is left broken. This is workaround 1 from that
// issue: call esp_now_send() while holding g_wifi_global_lock. The lock is
// recursive, esp_now_send() takes it again inside (count 1 -> 2 -> 1).
// Measured: S3 49 h and C3 25 h under the same traffic, no stall.
//
// HOW: ESPHome's espnow component makes the call, so the linker option
// -Wl,--wrap=esp_now_send (esphome: build_flags: in the bridge YAML) sends
// every call of esp_now_send to __wrap_esp_now_send below, which calls the
// original as __real_esp_now_send. Without that build flag this file does
// nothing.
//
// Remove both (this file and the build flag) once Espressif fixes libnet80211.

#include <cstddef>
#include <cstdint>
#include <atomic>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

extern "C" {
extern void *g_wifi_global_lock;
esp_err_t __real_esp_now_send(const uint8_t *peer_addr, const uint8_t *data, size_t len);

static std::atomic<uint32_t> g_espnow_tx_lock_calls{0};
static std::atomic<uint32_t> g_espnow_tx_nolock_calls{0};

// Call counters, for a template sensor if wanted.
uint32_t espnow_tx_lock_calls() { return g_espnow_tx_lock_calls.load(); }
uint32_t espnow_tx_nolock_calls() { return g_espnow_tx_nolock_calls.load(); }

esp_err_t __wrap_esp_now_send(const uint8_t *peer_addr, const uint8_t *data, size_t len) {
  static const char *TAG = "espnow_tx_lock";
  void *lock = g_wifi_global_lock;
  if (lock == nullptr) {
    if (g_espnow_tx_nolock_calls.fetch_add(1) == 0)
      ESP_LOGW(TAG, "g_wifi_global_lock is NULL: esp_now_send without the lock");
    return __real_esp_now_send(peer_addr, data, len);
  }
  if (g_espnow_tx_lock_calls.fetch_add(1) == 0)
    ESP_LOGI(TAG, "esp_now_send under g_wifi_global_lock: active");
  xSemaphoreTakeRecursive((SemaphoreHandle_t) lock, portMAX_DELAY);
  esp_err_t ret = __real_esp_now_send(peer_addr, data, len);
  xSemaphoreGiveRecursive((SemaphoreHandle_t) lock);
  return ret;
}
}
