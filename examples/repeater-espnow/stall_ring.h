// SPDX-License-Identifier: GPL-3.0-or-later
//
// Stall ring: a measuring instrument for the ESP-NOW bridge (repeater_bridge.h).
// NOT part of the bridge's behaviour - it only counts, it never changes a decision.
//
// Question it answers: while the bridge's Wi-Fi link is "up" but passes no data
// (the log goes over the network, so it is lost exactly then), does the bridge
// still RECEIVE ESP-NOW from the node, does it SEND the confirmations (and does
// the send complete), and what happens to the MQTT publishes?
//
// How: 20 slots of 30 s (the last 10 min) of counters, kept in RTC memory that
// survives a software restart (not a power loss). After a restart the previous
// ring is copied to ordinary RAM (frozen, ready for one publication) and the new
// run writes to a fresh ring.
//
// Use: add the file to esphome: includes: (next to repeater_bridge.h - the bridge
// then picks it up by itself via __has_include), call setup() from on_boot, tick()
// every 1 s from interval:, publish json() once after each MQTT connect, from the same
// interval (see bridge_esp32c3.yaml; a publish from mqtt: on_connect did not reach
// the broker on the test bridge).
// Without this file in the build the bridge is unchanged (the hooks compile to nothing).
//
// Threads: the counters are bumped from whichever task runs on_packet / the MQTT
// code / the ESP-NOW send callback, tick() runs in the main loop. Counters use
// __atomic builtins (relaxed); a slot switch racing an increment can move one
// count to the neighbouring slot, nothing worse. No allocation, no logging on
// the hot path; json() allocates, but only runs once per MQTT connect.
#pragma once

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#include "esp_attr.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"

namespace stall_ring {

static constexpr int SLOTS = 20;                 // 20 x 30 s = 10 min
static constexpr uint32_t SLOT_S = 30;
static constexpr uint32_t MAGIC = 0x53544C31;    // "STL1": bump when Slot/State change

struct Slot {
  uint32_t id;         // uptime_s / 30 of this slot (a gap in ids = the loop did not tick)
  uint32_t t_s;        // uptime (s) at the last tick inside the slot (= slot end if complete)
  uint32_t heap;       // free heap (B) at the last tick
  uint16_t espnow_rx;       // every packet that reached on_packet
  uint16_t espnow_rx_data;  // ... of which a data frame (0x01/0x02)
  uint16_t ack_tx_ok;       // data-ack send call returned ESP_OK (queued)
  uint16_t ack_tx_fail;     // data-ack send call returned an error
  uint16_t ack_deliv_ok;    // ESP-NOW send callback: delivered (MAC-level ACK from the node)
  uint16_t ack_deliv_fail;  // ESP-NOW send callback: not delivered / error
  uint16_t mqtt_pub_ok;     // frame publish (telegram + rx) succeeded
  uint16_t mqtt_pub_fail;   // frame publish failed (incl. client not connected)
  uint16_t no_mqtt;         // data frame arrived while MQTT was not ready (not confirmed)
  int8_t rssi;         // Wi-Fi RSSI to the router at the last tick, 0 = unknown / not associated
  uint8_t mqtt_up;     // MQTT connected at the last tick
};

struct State {
  uint32_t magic;
  uint32_t boots;      // starts since power-up that kept RTC data
  uint32_t idx;        // position of the current slot
  uint32_t count;      // slots in use (1..SLOTS)
  int64_t last_wall;   // unix time at the last tick (0 = clock not set)
  uint32_t last_up_s;  // uptime at the last tick
  Slot slots[SLOTS];
};

RTC_NOINIT_ATTR static State st;

// Frozen copy of the previous run (ordinary RAM).
static Slot prev_slots[SLOTS];
static uint32_t prev_idx = 0, prev_count = 0, prev_boots = 0, prev_last_up_s = 0;
static int64_t prev_last_wall = 0;
static bool prev_valid = false;
static int reset_reason_now = 0;  // why THIS run started = how the previous one ended
static bool ready = false;

inline const char *reset_name(int r) {
  switch (r) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXT";
    case ESP_RST_SW: return "SW";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WDT";
    case ESP_RST_TASK_WDT: return "TASK_WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_SDIO: return "SDIO";
    default: return "UNKNOWN";
  }
}

inline uint32_t uptime_s() { return (uint32_t) (esp_timer_get_time() / 1000000); }

inline void open_slot(uint32_t pos, uint32_t id) {
  Slot &s = st.slots[pos];
  memset(&s, 0, sizeof(s));
  s.id = id;
}

// Call once from on_boot (any priority; the earlier the fewer events are missed).
inline void setup() {
  reset_reason_now = (int) esp_reset_reason();
  uint32_t boots = 1;
  prev_valid = false;
  if (reset_reason_now != ESP_RST_POWERON && st.magic == MAGIC && st.idx < SLOTS && st.count >= 1 &&
      st.count <= SLOTS) {
    memcpy(prev_slots, st.slots, sizeof(prev_slots));
    prev_idx = st.idx;
    prev_count = st.count;
    prev_last_wall = st.last_wall;
    prev_last_up_s = st.last_up_s;
    prev_boots = st.boots;
    prev_valid = true;
    boots = st.boots + 1;
  }
  memset(&st, 0, sizeof(st));
  st.magic = MAGIC;
  st.boots = boots;
  st.idx = 0;
  st.count = 1;
  open_slot(0, uptime_s() / SLOT_S);
  ready = true;
}

// Call every 1 s from the main loop. mqtt_up: is the MQTT client connected now.
// Moves to the next slot when 30 s of uptime have passed; also refreshes the
// "state at the end of the slot" fields, so a restart loses at most ~1 s.
inline void tick(bool mqtt_up) {
  if (!ready) return;
  const uint32_t up = uptime_s();
  const uint32_t id = up / SLOT_S;
  if (id != st.slots[st.idx].id) {
    st.idx = (st.idx + 1) % SLOTS;
    if (st.count < SLOTS) st.count++;
    open_slot(st.idx, id);
  }
  Slot &s = st.slots[st.idx];
  s.t_s = up;
  s.mqtt_up = mqtt_up ? 1 : 0;
  s.heap = (uint32_t) esp_get_free_heap_size();
  wifi_ap_record_t ap;
  s.rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? (int8_t) ap.rssi : 0;
  st.last_up_s = up;
  const time_t t = ::time(nullptr);
  st.last_wall = t > 1700000000 ? (int64_t) t : 0;
}

#define STALL_RING_BUMP_(field)                                       \
  do {                                                                \
    if (ready) __atomic_fetch_add(&st.slots[st.idx].field, (uint16_t) 1, __ATOMIC_RELAXED); \
  } while (0)

inline void inc_rx() { STALL_RING_BUMP_(espnow_rx); }
inline void inc_rx_data() { STALL_RING_BUMP_(espnow_rx_data); }
inline void inc_no_mqtt() { STALL_RING_BUMP_(no_mqtt); }
inline void inc_ack_tx(esp_err_t err) {
  if (err == ESP_OK) STALL_RING_BUMP_(ack_tx_ok);
  else STALL_RING_BUMP_(ack_tx_fail);
}
inline void inc_mqtt_pub(bool ok) {
  if (ok) STALL_RING_BUMP_(mqtt_pub_ok);
  else STALL_RING_BUMP_(mqtt_pub_fail);
}
// Passed as the send callback of the ESP-NOW component (a plain function: no
// capture, so no allocation inside std::function).
inline void on_ack_delivery(esp_err_t status) {
  if (status == ESP_OK) STALL_RING_BUMP_(ack_deliv_ok);
  else STALL_RING_BUMP_(ack_deliv_fail);
}

#undef STALL_RING_BUMP_

// True when a ring from the previous run is waiting (a software restart, not power-up).
inline bool has_prev() { return prev_valid; }

static void append_ring(std::string &out, const Slot *slots, uint32_t idx, uint32_t count) {
  char buf[300];
  out += "[";
  for (uint32_t k = 0; k < count; k++) {
    const Slot &s = slots[(idx + SLOTS - (count - 1) + k) % SLOTS];  // oldest first
    snprintf(buf, sizeof(buf),
             "%s{\"id\":%u,\"t_s\":%u,\"espnow_rx\":%u,\"espnow_rx_data\":%u,\"ack_tx_ok\":%u,\"ack_tx_fail\":%u,"
             "\"ack_deliv_ok\":%u,\"ack_deliv_fail\":%u,\"mqtt_pub_ok\":%u,\"mqtt_pub_fail\":%u,\"no_mqtt\":%u,"
             "\"mqtt_up\":%u,\"rssi\":%d,\"heap\":%u}",
             k ? "," : "", (unsigned) s.id, (unsigned) s.t_s, s.espnow_rx, s.espnow_rx_data, s.ack_tx_ok, s.ack_tx_fail,
             s.ack_deliv_ok, s.ack_deliv_fail, s.mqtt_pub_ok, s.mqtt_pub_fail, s.no_mqtt, s.mqtt_up, (int) s.rssi,
             (unsigned) s.heap);
    out += buf;
  }
  out += "]";
}

// The ring of the PREVIOUS run (frozen at restart), oldest slot first. Empty string
// when there is none (power-up / first start) - then publish nothing, so an older
// retained document is not overwritten with an empty one.
inline std::string json() {
  if (!prev_valid) return "";
  char head[300];
  snprintf(head, sizeof(head),
           "{\"from_previous_boot\":true,\"ended_by\":\"%s\",\"ended_by_code\":%d,\"boots\":%u,"
           "\"prev_boots\":%u,\"prev_last_up_s\":%u,\"prev_last_wall\":%" PRId64 ",\"slot_s\":%u,\"slots\":",
           reset_name(reset_reason_now), reset_reason_now, (unsigned) st.boots, (unsigned) prev_boots,
           (unsigned) prev_last_up_s, prev_last_wall, (unsigned) SLOT_S);
  std::string out(head);
  append_ring(out, prev_slots, prev_idx, prev_count);
  out += "}";
  return out;
}

// The ring of the CURRENT run (for a live look, e.g. from a button / debug).
inline std::string json_current() {
  char head[240];
  snprintf(head, sizeof(head),
           "{\"from_previous_boot\":false,\"reset_reason\":\"%s\",\"reset_reason_code\":%d,\"boots\":%u,"
           "\"up_s\":%u,\"slot_s\":%u,\"slots\":",
           reset_name(reset_reason_now), reset_reason_now, (unsigned) st.boots, (unsigned) uptime_s(),
           (unsigned) SLOT_S);
  std::string out(head);
  append_ring(out, st.slots, st.idx, st.count);
  out += "}";
  return out;
}

}  // namespace stall_ring
