// SPDX-License-Identifier: GPL-3.0-or-later
//
// Diagnostics for the wmbus_radio component: drop/stage bucket classification,
// RX-path and drop events, actionable suggestions, the health publish and the
// periodic diagnostic summaries (summary, summary_15min, summary_60min). Split
// out of component.cpp unchanged (move-only refactor); event names, field names,
// payload structure, topics and thresholds are identical.

#include "component.h"
#include "log_lang.h"
#include "wmbus_radio_internal.h"

#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "mqtt_access.h"

#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cinttypes>
#include <string>

namespace esphome {
namespace wmbus_radio {

static const char *TAG = "wmbus";

// The three periodic summaries build a ~2-3 kB JSON document. Keeping that on
// the stack cost the loop task 3 kB inside a call chain that goes on to nest
// maybe_publish_suggestion_() (another 640 B buffer) and then the logger, which
// itself writes through newlib and the VFS. That was enough to overflow the
// loop task stack and crash inside an unrelated ESP_LOGI - the symptom was a
// LoadProhibited fault in esp_vfs_write, not anything the diagnostics touched.
//
// One shared static buffer instead: the three summaries run only from
// Radio::loop(), one after another, never concurrently, so they cannot clobber
// each other. Costs 3 kB of .bss and takes 3 kB off the loop stack - strictly
// less stack than before this buffer ever grew.
static char diag_summary_payload_[3072];

void Radio::publish_lr_pipeline_diag_(Packet *packet, bool valid) {
  const uint32_t now = esphome::millis();
  if (packet != nullptr) {
    ++this->lr_pipeline_total_;
    if (valid) ++this->lr_pipeline_ok_;
    else if (packet->drop_reason() == "decode_failed" || packet->drop_stage() == "t1_decode3of6")
      ++this->lr_pipeline_decode_;
    else if (packet->drop_reason() == "dll_crc_failed" || packet->drop_reason() == "dll_crc_strip_failed")
      ++this->lr_pipeline_crc_;
    else if (packet->is_truncated() || packet->drop_reason() == "too_short" ||
             packet->drop_reason() == "l_field_invalid" || packet->drop_stage().find("length") != std::string::npos)
      ++this->lr_pipeline_length_;
    else ++this->lr_pipeline_other_;
  }
  auto *client = mqtt_client();
  // `dev` only since 2026-09-28 (was every mode from `low`): LR1121 bench
  // instrumentation. The counters above still run, they are cheap.
  if (!this->diag_verbose_ || this->diag_topic_.empty() || client == nullptr || !client->is_connected()) return;
  if (packet == nullptr) {
    char body[1024];
    snprintf(body, sizeof(body),
      "{\"schema\":1,\"boot_id\":\"%08X\",\"uptime_ms\":%u,\"converted\":%u,\"valid\":%u,"
      "\"decode_failed\":%u,\"length_failed\":%u,\"crc_failed\":%u,\"other_failed\":%u,"
      "\"rx_entered\":%u,\"rx_queued\":%u,\"rx_queue_failed\":%u,\"rx_preamble_failed\":%u,"
      "\"rx_weak_probe_aborted\":%u,\"rx_size_failed\":%u,\"rx_payload_failed\":%u,\"rx_s1_failed\":%u}",
      (unsigned) this->rx_boot_id_, (unsigned) now, (unsigned) this->lr_pipeline_total_,
      (unsigned) this->lr_pipeline_ok_, (unsigned) this->lr_pipeline_decode_,
      (unsigned) this->lr_pipeline_length_, (unsigned) this->lr_pipeline_crc_, (unsigned) this->lr_pipeline_other_,
      (unsigned) this->lr_rx_outcomes_[0].load(), (unsigned) this->lr_rx_outcomes_[1].load(),
      (unsigned) this->lr_rx_outcomes_[2].load(), (unsigned) this->lr_rx_outcomes_[3].load(),
      (unsigned) this->lr_rx_outcomes_[4].load(), (unsigned) this->lr_rx_outcomes_[5].load(),
      (unsigned) this->lr_rx_outcomes_[6].load(), (unsigned) this->lr_rx_outcomes_[7].load());
    client->publish(this->diag_topic_ + "/lr_pipeline", std::string(body), 1, false);
    return;
  }
  if (valid || packet->raw_hex().empty() || (uint32_t) (now - this->lr_drop_sample_ms_) < 5000) return;
  this->lr_drop_sample_ms_ = now;
  char body[1536];
  snprintf(body, sizeof(body),
    "{\"schema\":1,\"kind\":\"pipeline_drop\",\"boot_id\":\"%08X\",\"sample\":%u,\"uptime_ms\":%u,"
    "\"rx_task_wakeup_us\":%llu,\"stage\":\"%s\",\"reason\":\"%s\",\"rssi\":%d,"
    "\"want\":%u,\"got\":%u,\"raw_got\":%u,\"decoded_len\":%u,\"symbols_total\":%u,\"symbols_invalid\":%u,\"raw\":\"%s\"}",
    (unsigned) this->rx_boot_id_, (unsigned) ++this->lr_drop_sample_seq_, (unsigned) now,
    (unsigned long long) packet->rx_task_wakeup_us(), packet->drop_stage().c_str(), packet->drop_reason().c_str(),
    (int) packet->get_rssi(), (unsigned) packet->want_len(), (unsigned) packet->got_len(),
    (unsigned) packet->raw_got_len(), (unsigned) packet->decoded_len(),
    (unsigned) packet->t1_symbols_total(), (unsigned) packet->t1_symbols_invalid(), packet->raw_hex().c_str());
  client->publish(this->diag_topic_ + "/lr_drop/" + std::to_string((this->lr_drop_sample_seq_ - 1) % 8), std::string(body), 1, false);
}

Radio::DropBucket Radio::bucket_for_reason_(const std::string &reason) {
  // Keep this stable: these strings come from Packet::set_drop_()
  if (reason == "too_short") return DB_TOO_SHORT;
  if (reason == "decode_failed") return DB_DECODE_FAILED;
  // Backwards compatible: older builds used dll_crc_strip_failed
  if (reason == "dll_crc_failed" || reason == "dll_crc_strip_failed") return DB_DLL_CRC_FAILED;
  if (reason == "unknown_preamble") return DB_UNKNOWN_PREAMBLE;
  if (reason == "l_field_invalid") return DB_L_FIELD_INVALID;
  if (reason == "unknown_link_mode") return DB_UNKNOWN_LINK_MODE;
  return DB_OTHER;
}

Radio::StageBucket Radio::bucket_for_stage_(const std::string &stage) {
  if (stage == "precheck") return SB_PRECHECK;
  if (stage == "t1_decode3of6") return SB_T1_DECODE3OF6;
  if (stage == "t1_l_field") return SB_T1_L_FIELD;
  if (stage == "t1_length_check") return SB_T1_LENGTH_CHECK;
  if (stage == "c1_precheck") return SB_C1_PRECHECK;
  if (stage == "c1_preamble") return SB_C1_PREAMBLE;
  if (stage == "c1_suffix") return SB_C1_SUFFIX;
  if (stage == "c1_l_field") return SB_C1_L_FIELD;
  if (stage == "c1_length_check") return SB_C1_LENGTH_CHECK;
  if (stage == "s1_precheck") return SB_S1_PRECHECK;
  if (stage == "s1_manchester") return SB_S1_MANCHESTER;
  if (stage == "s1_l_field") return SB_S1_L_FIELD;
  if (stage == "s1_length_check") return SB_S1_LENGTH_CHECK;
  if (stage == "dll_crc_first") return SB_DLL_CRC_FIRST;
  if (stage == "dll_crc_mid") return SB_DLL_CRC_MID;
  if (stage == "dll_crc_final") return SB_DLL_CRC_FINAL;
  if (stage == "dll_crc_b1") return SB_DLL_CRC_B1;
  if (stage == "dll_crc_b2") return SB_DLL_CRC_B2;
  if (stage == "link_mode" || stage == "listen_mode_filter") return SB_LINK_MODE;
  return SB_OTHER;
}

bool Radio::should_publish_packet_event_(const Packet *packet) const {
  if (packet == nullptr || !this->diag_publish_drop_events_) return false;
  if (!this->diag_publish_highlight_only_ ||
      (this->highlight_meter_ids_.empty() && this->highlight_meter_raw_ids_.empty()))
    return true;

  // Both forms, so a non-BCD meter listed in highlight_meters still gets its
  // drop events published: try_get_meter_id() fails outright for those.
  uint32_t meter_id = 0;
  uint32_t meter_id_raw = 0;
  packet->try_get_meter_id(meter_id);
  packet->try_get_meter_id_raw(meter_id_raw);
  if (meter_id == 0 && meter_id_raw == 0) return false;
  return this->meter_is_highlighted_(meter_id, meter_id_raw);
}

void Radio::publish_rx_path_event_(const char *event, const char *stage, const char *detail, int rssi) {
  if (!this->diag_publish_rx_path_events_) return;
  auto *mqtt = mqtt_client();
  if (mqtt == nullptr || !mqtt->is_connected() || this->diag_topic_.empty()) return;

  const uint32_t now_ms = (uint32_t) esphome::millis();
  const char *listen_mode = (this->radio != nullptr)
                                ? listen_mode_to_string_(this->radio->get_listen_mode())
                                : "unknown";

  char payload[448];
  if (detail != nullptr && detail[0] != '\0') {
    snprintf(payload, sizeof(payload),
             "{\"event\":\"%s\",\"uptime_ms\":%lu,\"listen_mode\":\"%s\",\"stage\":\"%s\",\"rssi\":%d,\"detail\":\"%s\"}",
             event, (unsigned long) now_ms, listen_mode, stage, rssi, detail);
  } else {
    snprintf(payload, sizeof(payload),
             "{\"event\":\"%s\",\"uptime_ms\":%lu,\"listen_mode\":\"%s\",\"stage\":\"%s\",\"rssi\":%d}",
             event, (unsigned long) now_ms, listen_mode, stage, rssi);
  }
  mqtt->publish(this->diag_topic_, std::string(payload), this->diag_qos_, false);
}

// Publish a suggestion event, throttled to once per hour per code.
// Suggestions are not retained — they are one-time actionable hints.
// yaml_snippet is a ready-to-copy YAML fragment the user can paste directly.
static void publish_suggestion_(MqttClient *mqtt,
                                const std::string &topic,
                                std::unordered_map<std::string, uint32_t> &last_ms,
                                uint32_t now_ms,
                                uint32_t throttle_ms,
                                uint8_t qos,
                                const char *chip,
                                const char *code,
                                const char *yaml_key,
                                const char *suggested_value,
                                const char *yaml_snippet,
                                const char *hint_en,
                                const char *hint_pl) {
  if (topic.empty()) return;
  auto it = last_ms.find(code);
  if (it != last_ms.end() && (now_ms - it->second) < throttle_ms) return;
  last_ms[code] = now_ms;

  char payload[640];
  snprintf(payload, sizeof(payload),
           "{"
           "\"event\":\"suggestion\","
           "\"chip\":\"%s\","
           "\"code\":\"%s\","
           "\"yaml_key\":\"%s\","
           "\"suggested_value\":\"%s\","
           "\"yaml_snippet\":\"%s\","
           "\"hint_en\":\"%s\","
           "\"hint_pl\":\"%s\""
           "}",
           chip, code, yaml_key, suggested_value, yaml_snippet, hint_en, hint_pl);

  mqtt->publish(topic, std::string(payload), qos, false);
  ESP_LOGI("wmbus", LOG_TR("SUGGESTION [%s]: %s", "SUGESTIA [%s]: %s"), code, LOG_TR(hint_en, hint_pl));
}

void Radio::note_strongest_(int rssi_dbm, const char *id) {
  if (rssi_dbm <= -126) return;  // unmeasured sentinel
  for (StrongestFrame *sf : {&this->diag_strongest_, &this->diag_15m_strongest_, &this->diag_60min_strongest_}) {
    if (rssi_dbm > sf->rssi) {
      sf->rssi = (int16_t) rssi_dbm;
      strlcpy(sf->id, id != nullptr ? id : "", sizeof(sf->id));
    }
  }
}

// Two front-end failures that the CRC-based hints above cannot see, because the
// frames never get as far as a CRC check. Measured 2026-09-26/28 on the first
// Heltec V4-R8 in the field: an electricity meter at -10 dBm and, later, a
// minute with 43 triggers, 40 failed reads and zero frames were both reported
// as GOOD / RX_NO_MATCH.
//
// -20 dBm: boards with an LNA in front of the radio (Heltec V4, V4-R8) read
// about 10 dB high, so this is still a very strong signal there, not a quirk of
// the scale. It takes precedence: it names the meter to move away from.
bool Radio::front_end_hint_(const RxPathCounters &rp, const StrongestFrame &sf, uint32_t ok,
                            const char **code, char *en, size_t en_n, char *pl, size_t pl_n) const {
  if (sf.rssi > -20) {
    const char *id = sf.id[0] != '\0' ? sf.id : "?";
    *code = "SIGNAL_TOO_STRONG";
    snprintf(en, en_n,
             "a meter reaches the receiver at %d dBm (meter %s); the front end saturates and frames from this and "
             "other meters get lost. Move the board a few metres away - around -30 to -60 dBm is ideal",
             (int) sf.rssi, id);
    snprintf(pl, pl_n,
             "licznik dociera do odbiornika z %d dBm (licznik %s); tor odbiorczy się przesterowuje i giną ramki "
             "tego i innych liczników. Odsuń płytkę o kilka metrów - najlepiej około -30 do -60 dBm",
             (int) sf.rssi, id);
    return true;
  }
  // Reads that fail before the first bytes count too (irq_start.no_data). On the
  // same R8 a later window had 614 of 640 interrupts deliver nothing at all and
  // was still reported as OK, because only the payload stage was counted. Not
  // on the SX1276: its preamble detector fires on noise by design, and those
  // empty starts are normal there (SX1276_RX_NOISY covers the excess).
  const bool is_sx1276 = (this->radio != nullptr && strcmp(this->radio->get_name(), "SX1276") == 0);
  const uint32_t read_failures = rp.payload_read_failed + (is_sx1276 ? 0U : rp.irq_start_no_data);
  if (read_failures >= 5 && read_failures > ok) {
    *code = "RX_READ_FAILURES";
    snprintf(en, en_n, "%s",
             "the receiver starts frames but cannot finish reading them; likely interference near the board "
             "(power supplies, chargers, PCs, LED drivers) or a transmitter too close. With "
             "long_gfsk_packets: true, compare with false");
    snprintf(pl, pl_n, "%s",
             "odbiornik zaczyna ramki, ale nie kończy ich odczytu; prawdopodobnie zakłócenia przy płytce "
             "(zasilacze, ładowarki, komputer, sterowniki LED) albo nadajnik za blisko. Przy "
             "long_gfsk_packets: true porównaj z false");
    return true;
  }
  return false;
}

void Radio::maybe_publish_suggestion_(uint32_t now_ms) {
  if (!this->diag_publish_suggestion_) return;
  if (this->diag_topic_.empty()) return;
  auto *mqtt = mqtt_client();
  if (mqtt == nullptr || !mqtt->is_connected()) return;

  const std::string topic = this->diag_suggestion_topic_();
  // The chip comes from the driver itself. It used to be "SX1276" or else
  // "SX1262", so CC1101 and LR1121 boards were labelled SX1262 in every
  // suggestion (seen in a CC1101 user's export, 2026-11-28).
  const char *chip = (this->radio != nullptr) ? this->radio->get_name() : "unknown";
  const bool is_sx1276 = (strcmp(chip, "SX1276") == 0);

  const uint32_t fsl = this->current_false_start_like_();
  const uint32_t total = this->diag_total_;
  const uint32_t drop_pct = (total > 0) ? (((total - this->diag_ok_) * 100U) / total) : 0U;
  const uint32_t t1_sym_inv_pct = (this->diag_t1_symbols_total_ > 0)
      ? ((this->diag_t1_symbols_invalid_ * 100U) / this->diag_t1_symbols_total_) : 0U;

  // A meter whose frames cannot fit the radio's fixed capture. Checked before
  // everything else: those frames never reach `total`, so a board hearing
  // nothing but that meter would otherwise only ever be told to check wiring.
  if (this->over_capture_confirmed_) {
    publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
        chip, "ENABLE_LONG_GFSK_PACKETS",
        "long_gfsk_packets", "true",
        "long_gfsk_packets: true",
        "A meter here sends frames longer than the receive path holds (payload read short on every transmission). Set long_gfsk_packets: true; it costs some sensitivity on weak meters.",
        "Licznik w zasięgu wysyła ramki dłuższe niż mieści tor odbioru (payload read short przy każdym nadaniu). Ustaw long_gfsk_packets: true; kosztuje to trochę czułości na słabych licznikach.");
  }

  // ── STAGE 1: orientation ────────────────────────────────────────────────────
  // An empty window says nothing on its own: `total` is diag_total_, which is a
  // per-summary-window counter reset immediately after this call. A receiver
  // that worked all day still reports total == 0 for any quiet window, and
  // meters go quiet at night - telling that user to check their SPI wiring is
  // simply wrong.
  //
  // Only a receiver that has never seen a single frame can plausibly have a
  // wiring or radio-config fault, so gate on any_rx_, which is lifetime and
  // never reset. The uptime floor additionally suppresses the first windows
  // after boot, where silence carries no information at all.
  //
  // A receiver that used to work and went silent is a different diagnosis and
  // belongs to the health pulse (sec_since_last_rx), not to this suggestion.
  if (total == 0) {
    if (!this->any_rx_ && now_ms >= NO_METERS_MIN_UPTIME_MS_) {
      publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
          chip, "NO_METERS_DETECTED",
          "listen_mode", "t1",
          "listen_mode: t1",
          "No wM-Bus frames received since boot. Check antenna, SPI pins, listen_mode (t1/c1/s1/both) and radio_type.",
          "Brak odebranych ramek wM-Bus od startu. Sprawdź antenę, piny SPI, listen_mode (t1/c1/s1/both) i radio_type.");
    }
    return; // window counters are all zero - nothing further to analyse
  }

  // Packets arriving but highlight_meters not configured — user doesn't know
  // which meter IDs they have. They need to check wmbusmeters first.
  // NOTE: check highlight_meter_ids_ (user config), not highlight_meter_stats_ (runtime),
  // because stats may be empty simply because the listed meters haven't been seen yet.
  if (this->highlight_meter_ids_.empty() && this->highlight_meter_raw_ids_.empty()) {
    // Only claim that meters are being received once at least one frame in this
    // window actually decoded. A frame that arrived and failed CRC never reaches
    // wmbusmeters, so telling the user to look up its id there sends them
    // hunting for something that was never published.
    if (this->diag_ok_ > 0) {
      publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
          chip, "ADD_HIGHLIGHT_METERS",
          "highlight_meters", "<meter_id>",
          "highlight_meters:\n  - \"<meter_id>\"",
          "Meters are being received. Check which IDs appear in wmbusmeters, then add them to highlight_meters to track per-meter reception quality.",
          "Liczniki są odbierane. Sprawdź w wmbusmeters jakie ID pojawiają się, następnie dodaj je do highlight_meters aby śledzić skuteczność odbioru per licznik.");
    }
    return; // advanced suggestions only make sense once user knows their meters
  }

  // ── STAGE 2: diagnostic suggestions (highlight_meters configured) ───────────

  // SX1276: many false starts causing real losses — suggest rx_path_events.
  // Require drop_pct >= 10 (same threshold as adaptive trigger) to avoid false alarms
  // when high fsl is just RF background noise with no actual losses.
  // Skip if already enabled in YAML.
  if (is_sx1276 && fsl >= 80 && drop_pct >= 10 && !this->diag_publish_rx_path_events_) {
    publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
        chip, "ENABLE_RX_PATH_EVENTS",
        "diagnostic_publish_rx_path_events", "true",
        "diagnostic_publish_rx_path_events: true",
        "Many false starts with real packet losses (SX1276). Enable diagnostic_publish_rx_path_events: true to investigate the RX path.",
        "Dużo fałszywych startów z realnymi stratami (SX1276). Włącz diagnostic_publish_rx_path_events: true aby zbadać ścieżkę RX.");
  }

  // SX1276: overload actually measured -> only THEN is busy_ether worth raising.
  // The mode trades sensitivity for survival in a busy ether: measured on a
  // dense block 2026-08-23, adaptive imposed a hard floor near -85 dBm (no frame
  // weaker than -84 got through, against -97 with normal) and halved the number
  // of meters heard. That price is only worth paying once the receiver is
  // genuinely overrunning, which these counters - not RF noise - are what say so.
  if (is_sx1276 && this->sx1276_busy_ether_mode_ == SX1276BusyEtherMode::NORMAL &&
      (this->diag_rx_path_.fifo_overrun > 0 || this->diag_truncated_ > 0) && drop_pct >= 10) {
    publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
        chip, "CONSIDER_BUSY_ETHER_ADAPTIVE",
        "sx1276_busy_ether_mode", "adaptive",
        "sx1276_busy_ether_mode: adaptive",
        "Receiver overrun measured (fifo_overrun/truncated) with real losses. sx1276_busy_ether_mode: adaptive may help - it aborts weak starts to keep up, at the cost of roughly 12 dB of sensitivity. Compare per-meter counts before and after.",
        "Zmierzone przeciazenie odbiornika (fifo_overrun/truncated) z realnymi stratami. sx1276_busy_ether_mode: adaptive moze pomoc - przerywa slabe starty, kosztem okolo 12 dB czulosci. Porownaj liczby per licznik przed i po.");
  }

  // Weak signal — suggest drop_events + raw.
  // Require total >= 20 to avoid firing on a handful of packets right after boot.
  // Skip if already enabled in YAML.
  if (total >= 20 && drop_pct >= 40 && this->diag_rssi_ok_n_ > 0 && (!this->diag_publish_drop_events_ || !this->diag_publish_raw_)) {
    const int32_t avg_ok_rssi = this->diag_rssi_ok_sum_ / (int32_t) this->diag_rssi_ok_n_;
    if (avg_ok_rssi <= -85) {
      publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
          chip, "ENABLE_DROP_EVENTS_RAW",
          "diagnostic_publish_drop_events", "true",
          "diagnostic_publish_drop_events: true\ndiagnostic_publish_raw: true",
          "Many drops at weak RSSI. Enable diagnostic_publish_drop_events: true and diagnostic_publish_raw: true to analyze dropped frames.",
          "Dużo dropów przy słabym sygnale. Włącz diagnostic_publish_drop_events: true i diagnostic_publish_raw: true aby przeanalizować odrzucone ramki.");
    }
  }

  // Symbol errors — suggest checking cpu_frequency.
  // Requires: >= 10% invalid symbols (not just noise), >= 500 symbols counted (statistical
  // significance), drop_pct >= 5 (symbol errors must cause actual losses to be actionable),
  // total >= 20 (enough packets to distinguish real pattern from boot transient).
  // No YAML state to check — cpu_frequency is an ESPHome board setting, not a wmbus option.
  // Not SX1276-specific advice: 160MHz is the setting in every example, all chips.
  // The code name stays SX1262_SYMBOL_ERRORS so existing consumers keep matching.
  if (!is_sx1276
      && t1_sym_inv_pct >= 10
      && this->diag_t1_symbols_total_ >= 500
      && drop_pct >= 5
      && total >= 20) {
    publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
        chip, "SX1262_SYMBOL_ERRORS",
        "cpu_frequency", "160MHz",
        "cpu_frequency: 160MHz",
        "T1 symbol errors (>=10%) with real packet losses. Check cpu_frequency — 240MHz can cause EMI affecting reception. Use 160MHz.",
        "Błędy symboli T1 (>=10%) z realnymi stratami. Sprawdź cpu_frequency — 240MHz może powodować EMI wpływające na odbiór. Użyj 160MHz.");
  }

  // Quiet ether on SX1276 with adaptive — suggest considering normal mode.
  // Require total >= 30 to avoid firing too early after boot on sparse RF environments.
  // Skip if already set to normal in YAML.
  if (is_sx1276 &&
      this->sx1276_busy_ether_mode_ == SX1276BusyEtherMode::ADAPTIVE &&
      now_ms > this->busy_ether_active_until_ms_ &&
      fsl < 20 && total >= 30) {
    publish_suggestion_(mqtt, topic, this->last_suggestion_ms_, now_ms, SUGGESTION_THROTTLE_MS_, this->diag_qos_,
        chip, "QUIET_ETHER_ADAPTIVE_IDLE",
        "sx1276_busy_ether_mode", "normal",
        "sx1276_busy_ether_mode: normal",
        "RF environment looks quiet and adaptive has not activated. Consider sx1276_busy_ether_mode: normal if this is consistent.",
        "Eter wygląda spokojnie a adaptive nie aktywował się. Rozważ sx1276_busy_ether_mode: normal jeśli jest to konsekwentne.");
  }
}


void Radio::maybe_publish_health_(uint32_t now_ms) {
  // Always-on (independent of diagnostic_mode). Two sibling topics:
  //   {health_topic}  -> liveness + identity pulse (no quality fields)
  //   {meters_topic}  -> meters the ESP explicitly knows about (target + highlight)
  // Both retain=false: a liveness/flag signal must never replay as a stale
  // tombstone to a freshly-connected subscriber (the addon applies its own TTL).
  if (this->health_topic_.empty() && this->meters_topic_.empty()) return;
  // last_health_ms_ == 0 means "publish ASAP" so the addon sees us within one
  // loop of MQTT connect, not after a full interval.
  if (this->last_health_ms_ != 0 && (now_ms - this->last_health_ms_) < HEALTH_INTERVAL_MS_) return;

  auto *mqtt = mqtt_client();
  if (mqtt == nullptr || !mqtt->is_connected()) return;  // retry next loop; do not advance timer
  this->last_health_ms_ = now_ms;

  if (!this->health_topic_.empty()) {
    const char *chip = (this->radio != nullptr) ? this->radio->get_name() : "unknown";
    const char *listen_mode = (this->radio != nullptr)
                                  ? listen_mode_to_string_(this->radio->get_listen_mode())
                                  : "unknown";
    // -1 until the first frame is received (honest "never heard anything yet").
    const int32_t sec_since_last_rx =
        this->any_rx_ ? (int32_t) ((now_ms - this->last_rx_ms_) / 1000U) : -1;
    // Recent average RSSI of OK frames (EWMA), maintained always — even with
    // diagnostics off — because the adaptive RF logic depends on it. This is the
    // real radio RSSI (negative dBm), unlike the 0 that wmbusmeters reports from
    // the RAW-hex stream downstream. 1 = "no valid sample yet" (RSSI is always
    // negative); the consumer should treat rx_total==0 as "no signal data".
    const int32_t rssi = this->recent_ok_rssi_valid_ ? this->recent_ok_rssi_avg_ : 1;
    char payload[224];
    snprintf(payload, sizeof(payload),
             "{\"uptime_s\":%lu,\"rx_total\":%u,\"sec_since_last_rx\":%ld,"
             "\"rssi\":%ld,\"chip\":\"%s\",\"listen_mode\":\"%s\"}",
             (unsigned long) (now_ms / 1000U),
             (unsigned) this->rx_total_lifetime_,
             (long) sec_since_last_rx,
             (long) rssi,
             chip, listen_mode);
    // std::string(...) disambiguates the publish() overload set: a bare char[]
    // is ambiguous between the (const char*, size_t, ...) and (const std::string&,
    // ...) signatures; wrapping forces the string overload (as elsewhere here).
    mqtt->publish(this->health_topic_, std::string(payload), this->health_qos_, false);
  }

  if (!this->meters_topic_.empty()) {
    // highlight_meters_csv_ is a comma-separated list joined in python; emit it
    // as a JSON array of quoted ids. target is a single id ("" when unset).
    std::string arr = "[";
    bool first = true;
    const std::string &csv = this->highlight_meters_csv_;
    size_t start = 0;
    while (start <= csv.size()) {
      size_t comma = csv.find(',', start);
      std::string tok = csv.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
      // trim spaces
      while (!tok.empty() && (tok.front() == ' ' || tok.front() == '\t')) tok.erase(tok.begin());
      while (!tok.empty() && (tok.back() == ' ' || tok.back() == '\t')) tok.pop_back();
      if (!tok.empty()) {
        if (!first) arr += ',';
        arr += '"';
        arr += tok;
        arr += '"';
        first = false;
      }
      if (comma == std::string::npos) break;
      start = comma + 1;
    }
    arr += ']';
    std::string payload = "{\"target\":\"" + this->target_meter_id_str_ + "\",\"highlight\":" + arr + "}";
    mqtt->publish(this->meters_topic_, payload, this->health_qos_, false);
  }
}

void Radio::maybe_publish_diag_summary_(uint32_t now_ms) {
  if (!this->diag_publish_summary_) return;
  if (this->diag_topic_.empty()) return;
  if (this->last_diag_summary_ms_ == 0) {
    this->last_diag_summary_ms_ = now_ms;
    return;
  }
  uint32_t elapsed = now_ms - this->last_diag_summary_ms_;
  if (elapsed < this->diag_summary_interval_ms_) return;
  this->last_diag_summary_ms_ = now_ms;

  auto *mqtt = mqtt_client();
  if (mqtt == nullptr || !mqtt->is_connected()) return;

  const char *listen_mode = (this->radio != nullptr)
                                ? listen_mode_to_string_(this->radio->get_listen_mode())
                                : "unknown";
  const uint32_t interval_s = elapsed / 1000U;

  // Shared static buffer, see diag_summary_payload_ above - not on the stack.
  char (&payload)[3072] = diag_summary_payload_;
  const uint32_t crc_failed = this->diag_dropped_by_bucket_[DB_DLL_CRC_FAILED];
  const uint32_t total = this->diag_total_;
  const uint32_t ok = this->diag_ok_;
  const uint32_t crc_fail_pct = (total == 0) ? 0 : (crc_failed * 100U) / total;
  const uint32_t drop_pct = (total == 0) ? 0 : (this->diag_dropped_ * 100U) / total;
  const uint32_t trunc_pct = (total == 0) ? 0 : (this->diag_truncated_ * 100U) / total;
  // Ambient floor and how many idle samples back it. Reported even when the
  // threshold does not use it yet: without seeing real numbers from real
  // front-ends there is no honest way to choose the margin.
  int32_t noise_floor = 0;
  const bool noise_floor_ok = this->noise_floor_dbm_(&noise_floor);
  const int32_t avg_ok_rssi = (this->diag_rssi_ok_n_ == 0) ? 0 : (this->diag_rssi_ok_sum_ / (int32_t) this->diag_rssi_ok_n_);
  const int32_t avg_drop_rssi = (this->diag_rssi_drop_n_ == 0) ? 0 : (this->diag_rssi_drop_sum_ / (int32_t) this->diag_rssi_drop_n_);

  const uint8_t T1 = (uint8_t) LinkMode::T1;
  const uint8_t C1 = (uint8_t) LinkMode::C1;
  const uint32_t t1_total = this->diag_mode_total_[T1];
  const uint32_t c1_total = this->diag_mode_total_[C1];
  const uint32_t t1_ok = this->diag_mode_ok_[T1];
  const uint32_t c1_ok = this->diag_mode_ok_[C1];
  const uint32_t t1_drop = this->diag_mode_dropped_[T1];
  const uint32_t c1_drop = this->diag_mode_dropped_[C1];
  const uint32_t t1_crc = this->diag_mode_crc_failed_[T1];
  const uint32_t c1_crc = this->diag_mode_crc_failed_[C1];
  const uint32_t t1_per_pct = (t1_total == 0) ? 0 : (t1_drop * 100U) / t1_total;
  const uint32_t c1_per_pct = (c1_total == 0) ? 0 : (c1_drop * 100U) / c1_total;
  const uint32_t t1_crc_pct = (t1_total == 0) ? 0 : (t1_crc * 100U) / t1_total;
  const uint32_t c1_crc_pct = (c1_total == 0) ? 0 : (c1_crc * 100U) / c1_total;
  const int32_t t1_avg_ok_rssi = (this->diag_mode_rssi_ok_n_[T1] == 0) ? 0 : (this->diag_mode_rssi_ok_sum_[T1] / (int32_t) this->diag_mode_rssi_ok_n_[T1]);
  const int32_t c1_avg_ok_rssi = (this->diag_mode_rssi_ok_n_[C1] == 0) ? 0 : (this->diag_mode_rssi_ok_sum_[C1] / (int32_t) this->diag_mode_rssi_ok_n_[C1]);
  const int32_t t1_avg_drop_rssi = (this->diag_mode_rssi_drop_n_[T1] == 0) ? 0 : (this->diag_mode_rssi_drop_sum_[T1] / (int32_t) this->diag_mode_rssi_drop_n_[T1]);
  const int32_t c1_avg_drop_rssi = (this->diag_mode_rssi_drop_n_[C1] == 0) ? 0 : (this->diag_mode_rssi_drop_sum_[C1] / (int32_t) this->diag_mode_rssi_drop_n_[C1]);

  // S1 is collected by the same per-mode counters as T1 and C1 (the arrays are
  // indexed by LinkMode), it was simply never read here.
  const uint8_t S1 = (uint8_t) LinkMode::S1;
  const uint32_t s1_total = this->diag_mode_total_[S1];
  const uint32_t s1_ok = this->diag_mode_ok_[S1];
  const uint32_t s1_drop = this->diag_mode_dropped_[S1];
  const uint32_t s1_crc = this->diag_mode_crc_failed_[S1];
  const uint32_t s1_per_pct = (s1_total == 0) ? 0 : (s1_drop * 100U) / s1_total;
  const uint32_t s1_crc_pct = (s1_total == 0) ? 0 : (s1_crc * 100U) / s1_total;
  const int32_t s1_avg_ok_rssi = (this->diag_mode_rssi_ok_n_[S1] == 0) ? 0 : (this->diag_mode_rssi_ok_sum_[S1] / (int32_t) this->diag_mode_rssi_ok_n_[S1]);
  const int32_t s1_avg_drop_rssi = (this->diag_mode_rssi_drop_n_[S1] == 0) ? 0 : (this->diag_mode_rssi_drop_sum_[S1] / (int32_t) this->diag_mode_rssi_drop_n_[S1]);
  // S-mode is Manchester coded, so its analogue of the T1 3-of-6 symbol errors
  // is the share of frames that died at the manchester stage.
  const uint32_t s1_manch_drop = this->diag_dropped_by_stage_[SB_S1_MANCHESTER];
  const uint32_t s1_manch_pct = (s1_total == 0) ? 0 : (s1_manch_drop * 100U) / s1_total;

  const uint32_t t1_sym_total = this->diag_t1_symbols_total_;
  const uint32_t t1_sym_invalid = this->diag_t1_symbols_invalid_;
  const uint32_t t1_sym_invalid_pct = (t1_sym_total == 0) ? 0 : (t1_sym_invalid * 100U) / t1_sym_total;
  const bool is_sx1276 = (this->radio != nullptr && strcmp(this->radio->get_name(), "SX1276") == 0);
  const int32_t ok_vs_drop_rssi_gap =
      (this->diag_rssi_ok_n_ == 0 || this->diag_rssi_drop_n_ == 0) ? 0 : (avg_ok_rssi - avg_drop_rssi);
  // payload_size_unknown and raw_drain_skipped_weak fire on the SAME event on
  // the SX126x path - the drain is skipped precisely because no length could be
  // derived and the signal was weak - so adding them counted every false start
  // twice. Measured 2026-09-02/03 on ten consecutive summaries from four boards:
  // the two were equal to the unit every time and the total was exactly double.
  // That matters because the hint below triggers at >= 40, i.e. it was really
  // firing at 20.
  //
  // max() rather than dropping one of them: on the SX1276 path they are NOT the
  // same event (raw_drain_skipped_weak stays 0 while probe_start_aborted carries
  // the count), and that case was already correct - 2905 = 522 + 76 + 69 + 2238.
  // Taking the larger of the pair keeps both drivers right and survives another
  // counter later overlapping the same way.
  const uint32_t diag_rx_path_no_length = std::max(this->diag_rx_path_.payload_size_unknown,
                                          this->diag_rx_path_.raw_drain_skipped_weak);
  const uint32_t rx_false_start_like =
      this->diag_rx_path_.preamble_read_failed + diag_rx_path_no_length +
      this->diag_rx_path_.weak_start_aborted + this->diag_rx_path_.probe_start_aborted;
  const uint32_t raw_drain_recovery_pct =
      (this->diag_rx_path_.raw_drain_attempted == 0)
          ? 0
          : (this->diag_rx_path_.raw_drain_recovered * 100U) / this->diag_rx_path_.raw_drain_attempted;

  const uint32_t reasons_sum =
      this->diag_dropped_by_bucket_[DB_TOO_SHORT] +
      this->diag_dropped_by_bucket_[DB_DECODE_FAILED] +
      this->diag_dropped_by_bucket_[DB_DLL_CRC_FAILED] +
      this->diag_dropped_by_bucket_[DB_UNKNOWN_PREAMBLE] +
      this->diag_dropped_by_bucket_[DB_L_FIELD_INVALID] +
      this->diag_dropped_by_bucket_[DB_UNKNOWN_LINK_MODE] +
      this->diag_dropped_by_bucket_[DB_OTHER];
  const uint32_t reasons_sum_mismatch = (reasons_sum != this->diag_dropped_) ? 1U : 0U;

  const char *hint_code = "OK";
  const char *hint_en = "looks good";
  const char *hint_pl = "wygląda dobrze";
  if (total == 0) {
    // Split by irq_fired: the receiver either never triggered at all, or it
    // triggered and nothing survived to the listen_mode filter. Those are two
    // completely different faults and used to look identical here. The count
    // itself is on the summary line above as irq=.
    if (this->diag_rx_path_.irq_fired == 0) {
      hint_code = "NO_DATA";
      hint_en = "no packets and the receiver never triggered; check antenna, frequency and wiring";
      hint_pl = "brak ramek, a odbiornik ani razu się nie wyzwolił; sprawdź antenę, częstotliwość i połączenia";
    } else {
      hint_code = "RX_NO_MATCH";
      hint_en = "receiver triggered but nothing passed the filter - something IS transmitting; check listen_mode, min_preamble_bits and the meter's mode";
      hint_pl = "odbiornik się wyzwalał, ale nic nie przeszło filtru - coś NADAJE; sprawdź listen_mode, min_preamble_bits i tryb licznika";
    }
  } else {
    if (c1_total > 0 && c1_ok == 0 && c1_crc == c1_total) {
      if (c1_avg_drop_rssi <= -95) {
        hint_code = "C1_WEAK_SIGNAL";
        hint_en = "C1 frames fail DLL CRC at very low RSSI; improve antenna/placement";
        hint_pl = "C1: CRC DLL nie przechodzi przy bardzo niskim RSSI; popraw antenę/pozycję";
      } else {
        hint_code = "C1_INTERFERENCE_OR_RX";
        hint_en = "C1 frames fail DLL CRC despite decent RSSI; check interference/RX settings";
        hint_pl = "C1: CRC DLL nie przechodzi mimo niezłego RSSI; sprawdź zakłócenia/ustawienia RX";
      }
    } else if (c1_total > 0 && c1_crc >= 3 && c1_crc_pct >= 5 && c1_avg_ok_rssi >= -65 && c1_avg_drop_rssi >= -80) {
      // Needs a real share of failures, not one bad frame: a user's CC1101 with five strong
      // C1 meters (1 % CRC loss over 15 h) got this hint 58 times from single drops.
      hint_code = "C1_OVERLOAD_OR_MULTIPATH";
      hint_en = "C1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move antenna 0.5-2m, change polarization, or attenuate.";
      hint_pl = "C1: CRC pada mimo dobrego RSSI; możliwy przester odbiornika lub wielodrogowość. Odsuń antenę 0,5-2m, zmień polaryzację lub stłum sygnał.";
    } else if (s1_total > 0 && s1_ok == 0 && s1_crc == s1_total) {
      if (s1_avg_drop_rssi <= -95) {
        hint_code = "S1_WEAK_SIGNAL";
        hint_en = "S1 frames fail DLL CRC at very low RSSI; improve antenna/placement";
        hint_pl = "S1: CRC DLL nie przechodzi przy bardzo niskim RSSI; popraw antenę/pozycję";
      } else {
        hint_code = "S1_INTERFERENCE_OR_RX";
        hint_en = "S1 frames fail DLL CRC despite decent RSSI; check interference/RX settings";
        hint_pl = "S1: CRC DLL nie przechodzi mimo niezłego RSSI; sprawdź zakłócenia/ustawienia RX";
      }
    } else if (s1_total > 0 && s1_manch_pct >= 20) {
      // S-mode analogue of T1_SYMBOL_ERRORS: the 3-of-6 coding of T1 is
      // replaced by Manchester, so frames that die at the manchester stage are
      // the same class of symptom.
      hint_code = "S1_MANCHESTER_ERRORS";
      hint_en = "many S1 frames fail Manchester decoding; likely collisions, interference, or a receiver not locked to the 32.768 kbps S-mode timing";
      hint_pl = "wiele ramek S1 nie przechodzi dekodowania Manchester; możliwe kolizje, zakłócenia lub odbiornik niezsynchronizowany z timingiem S-mode 32,768 kbps";
    } else if (s1_total > 0 && s1_crc > 0 && s1_avg_ok_rssi >= -65 && s1_avg_drop_rssi >= -80) {
      hint_code = "S1_OVERLOAD_OR_MULTIPATH";
      hint_en = "S1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move antenna 0.5-2m, change polarization, or attenuate.";
      hint_pl = "S1: CRC pada mimo dobrego RSSI; możliwy przester odbiornika lub wielodrogowość. Odsuń antenę 0,5-2m, zmień polaryzację lub stłum sygnał.";
    } else if (t1_total > 0 && t1_crc > 0 && t1_avg_ok_rssi >= -65 && t1_avg_drop_rssi >= -80) {
      hint_code = "T1_OVERLOAD_OR_MULTIPATH";
      hint_en = "T1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move/rotate antenna or attenuate.";
      hint_pl = "T1: CRC pada mimo dobrego RSSI; możliwy przester lub wielodrogowość. Przestaw/obróć antenę lub stłum sygnał.";
    } else if (is_sx1276 &&
               drop_pct >= 40 &&
               avg_drop_rssi <= -90 &&
               avg_ok_rssi >= -82 &&
               ok_vs_drop_rssi_gap >= 10 &&
               (rx_false_start_like >= 40 || this->diag_rx_path_.raw_drain_attempted >= 20 || this->diag_rx_path_.fifo_overrun > 0)) {
      hint_code = "SX1276_BUSY_ETHER";
      hint_en = "SX1276 is picking up many very weak/partial T1 starts while valid packets are much stronger; this looks like dense ether with distant or overlapping meters, not just a bad antenna.";
      hint_pl = "SX1276 łapie dużo bardzo słabych/częściowych startów T1, podczas gdy poprawne pakiety są znacznie silniejsze; to wygląda na gęsty eter z dalekimi lub nakładającymi się licznikami, a nie tylko złą antenę.";
    } else if (drop_pct >= 40 &&
               avg_drop_rssi <= -90 &&
               avg_ok_rssi >= -82 &&
               ok_vs_drop_rssi_gap >= 10) {
      hint_code = "BUSY_ETHER_WEAK_TRASH";
      hint_en = "many dropped packets are far weaker than valid ones; the receiver likely hears lots of distant or overlapping neighbor meters.";
      hint_pl = "wiele odrzuconych ramek jest dużo słabszych niż poprawne; odbiornik prawdopodobnie słyszy dużo dalekich lub nakładających się liczników sąsiadów.";
    } else if (drop_pct >= 60 && avg_drop_rssi <= -92 && (ok == 0 || avg_ok_rssi <= -86)) {
      hint_code = "WEAK_SIGNAL";
      hint_en = "many drops at very low RSSI and weak valid packets; improve antenna/placement";
      hint_pl = "dużo dropów przy bardzo niskim RSSI i słabych poprawnych pakietach; popraw antenę/pozycję";
    } else if (t1_total > 0 && t1_sym_total >= 200 && t1_sym_invalid_pct >= 5) {
      hint_code = "T1_SYMBOL_ERRORS";
      hint_en = "T1 has many invalid 3-of-6 symbols; likely collisions, interference, or bit errors";
      hint_pl = "T1: dużo błędnych symboli 3-of-6; możliwe kolizje, zakłócenia lub błędy bitów";
    } else if (t1_total > 0 && t1_crc_pct >= 10 && t1_sym_invalid_pct < 2) {
      hint_code = "T1_BITFLIPS";
      hint_en = "T1 mostly decodes but often fails DLL CRC; likely occasional bitflips";
      hint_pl = "T1: dekoduje się, ale często pada CRC DLL; możliwe sporadyczne bitflipy";
    } else if (is_sx1276 &&
               drop_pct >= 20 &&
               (this->diag_rx_path_.preamble_read_failed >= 20 ||
                this->diag_rx_path_.payload_size_unknown >= 10)) {
      hint_code = "SX1276_RX_NOISY";
      hint_en = "SX1276 sees many false starts or undecodable starts; RX frontend likely needs tuning";
      hint_pl = "SX1276 ma dużo fałszywych startów lub nieustalonych początków ramek; ścieżka RX wymaga strojenia";
    } else if (ok > 0 && drop_pct <= 10) {
      hint_code = "GOOD";
      hint_en = "RF link looks stable";
      hint_pl = "łącze radiowe wygląda stabilnie";
    } else if (ok == 0) {
      // Nothing in this window decoded. Whatever the cause, "looks good" is the
      // one answer that is certainly wrong - and that is what the default hint
      // used to say whenever no branch above matched. It matched nothing on S1,
      // where the C1/T1 branches cannot fire at all, and the generic weak-signal
      // branches need avg_drop_rssi <= -90, so a single CRC failure at -87 dBm
      // was reported as OK.
      hint_code = "ALL_DROPPED";
      hint_en = "frames arrive but none decode; check that listen_mode matches what the meters transmit, otherwise the signal is too weak or colliding";
      hint_pl = "ramki docierają, ale żadna się nie dekoduje; sprawdź czy listen_mode pasuje do tego, co nadają liczniki, w przeciwnym razie sygnał jest za słaby lub kolidujący";
    }
  }

  char fe_en[224];
  char fe_pl[224];
  if (this->front_end_hint_(this->diag_rx_path_, this->diag_strongest_, this->diag_ok_, &hint_code,
                            fe_en, sizeof(fe_en), fe_pl, sizeof(fe_pl))) {
    hint_en = fe_en;
    hint_pl = fe_pl;
  }

  const int payload_len = snprintf(payload, sizeof(payload),
           "{"
           "\"event\":\"summary\"," 
           "\"interval_s\":%u,"
           "\"uptime_ms\":%lu,"
           "\"listen_mode\":\"%s\","
           "\"irq_fired\":%u,"
           "\"total\":%u,"
           "\"ok\":%u,"
           "\"truncated\":%u,"
           "\"dropped\":%u,"
           "\"crc_failed\":%u,"
           "\"crc_fail_pct\":%u,"
           "\"drop_pct\":%u,"
           "\"trunc_pct\":%u,"
           "\"avg_ok_rssi\":%d,"
           "\"avg_drop_rssi\":%d,"
           "\"noise_floor_dbm\":%d,"
           "\"noise_floor_n\":%u,"
           "\"t1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d,"
             "\"sym_total\":%u,\"sym_invalid\":%u,\"sym_invalid_pct\":%u"
           "},"
           "\"c1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d"
           "},"
           "\"s1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d,"
             "\"manchester_drop\":%u,\"manchester_pct\":%u"
           "},"
           "\"dropped_by_reason\":{"
             "\"too_short\":%u,"
             "\"decode_failed\":%u,"
             "\"dll_crc_failed\":%u,"
             "\"unknown_preamble\":%u,"
             "\"l_field_invalid\":%u,"
             "\"unknown_link_mode\":%u,"
             "\"other\":%u"
           "},"
           "\"dropped_by_stage\":{"
             "\"precheck\":%u,"
             "\"t1_decode3of6\":%u,"
             "\"t1_l_field\":%u,"
             "\"t1_length_check\":%u,"
             "\"c1_precheck\":%u,"
             "\"c1_preamble\":%u,"
             "\"c1_suffix\":%u,"
             "\"c1_l_field\":%u,"
             "\"c1_length_check\":%u,"
             "\"s1_precheck\":%u,"
             "\"s1_manchester\":%u,"
             "\"s1_l_field\":%u,"
             "\"s1_length_check\":%u,"
             "\"dll_crc_first\":%u,"
             "\"dll_crc_mid\":%u,"
             "\"dll_crc_final\":%u,"
             "\"dll_crc_b1\":%u,"
             "\"dll_crc_b2\":%u,"
             "\"link_mode\":%u,"
             "\"other\":%u"
           "},"
           "\"rx_path\":{"
             "\"irq_fired\":%u,"
             "\"irq_start\":{\"t1\":%u,\"c1a\":%u,\"c1b\":%u,\"c_other\":%u,\"s1\":%u,\"no_data\":%u},"
             "\"stale_wakeups_cleared\":%u,"
             "\"irq_timeout\":%u,"
             "\"preamble_read_failed\":%u,"
             "\"preamble_retry_recovered\":%u,"
             "\"t1_header_read_failed\":%u,"
             "\"payload_size_unknown\":%u,"
             "\"raw_drain_attempted\":%u,"
             "\"raw_drain_recovered\":%u,"
             "\"raw_drain_recovery_pct\":%u,"
             "\"raw_drain_bytes\":%u,"
             "\"payload_read_failed\":%u,"
             "\"queue_send_failed\":%u,"
             "\"fifo_overrun\":%u,"
             "\"weak_start_aborted\":%u,"
             "\"probe_start_aborted\":%u,"
             "\"raw_drain_skipped_weak\":%u,"
             "\"false_start_like\":%u,"
             "\"probe_abort_rssi\":{\"gt70\":%u,\"70_79\":%u,\"80_89\":%u,\"90_99\":%u,\"lt100\":%u},"
             "\"weak_abort_rssi\":{\"gt70\":%u,\"70_79\":%u,\"80_89\":%u,\"90_99\":%u,\"lt100\":%u}"
           "},"
           "\"reasons_sum\":%u,"
           "\"reasons_sum_mismatch\":%u,"
           "\"hint_code\":\"%s\","
           "\"hint_en\":\"%s\",\"hint_pl\":\"%s\","
           "\"busy_ether_state\":\"%s\""
           "}",
           (unsigned) interval_s,
           (unsigned long) now_ms,
           listen_mode,
           (unsigned) this->diag_rx_path_.irq_fired,
           (unsigned) total,
           (unsigned) this->diag_ok_,
           (unsigned) this->diag_truncated_,
           (unsigned) this->diag_dropped_,
           (unsigned) crc_failed,
           (unsigned) crc_fail_pct,
           (unsigned) drop_pct,
           (unsigned) trunc_pct,
           (int) avg_ok_rssi,
           (int) avg_drop_rssi,
           // 0 when not yet established; noise_floor_n says how many idle
           // samples stand behind it, so a reader can tell 0-because-unknown
           // from a genuine reading.
           (int) (noise_floor_ok ? noise_floor : 0),
           (unsigned) this->noise_floor_count_,
           (unsigned) t1_total,
           (unsigned) t1_ok,
           (unsigned) t1_drop,
           (unsigned) t1_per_pct,
           (unsigned) t1_crc,
           (unsigned) t1_crc_pct,
           (int) t1_avg_ok_rssi,
           (int) t1_avg_drop_rssi,
           (unsigned) t1_sym_total,
           (unsigned) t1_sym_invalid,
           (unsigned) t1_sym_invalid_pct,
           (unsigned) c1_total,
           (unsigned) c1_ok,
           (unsigned) c1_drop,
           (unsigned) c1_per_pct,
           (unsigned) c1_crc,
           (unsigned) c1_crc_pct,
           (int) c1_avg_ok_rssi,
           (int) c1_avg_drop_rssi,
           (unsigned) s1_total,
           (unsigned) s1_ok,
           (unsigned) s1_drop,
           (unsigned) s1_per_pct,
           (unsigned) s1_crc,
           (unsigned) s1_crc_pct,
           (int) s1_avg_ok_rssi,
           (int) s1_avg_drop_rssi,
           (unsigned) s1_manch_drop,
           (unsigned) s1_manch_pct,
           (unsigned) this->diag_dropped_by_bucket_[DB_TOO_SHORT],
           (unsigned) this->diag_dropped_by_bucket_[DB_DECODE_FAILED],
           (unsigned) this->diag_dropped_by_bucket_[DB_DLL_CRC_FAILED],
           (unsigned) this->diag_dropped_by_bucket_[DB_UNKNOWN_PREAMBLE],
           (unsigned) this->diag_dropped_by_bucket_[DB_L_FIELD_INVALID],
           (unsigned) this->diag_dropped_by_bucket_[DB_UNKNOWN_LINK_MODE],
           (unsigned) this->diag_dropped_by_bucket_[DB_OTHER],
           (unsigned) this->diag_dropped_by_stage_[SB_PRECHECK],
           (unsigned) this->diag_dropped_by_stage_[SB_T1_DECODE3OF6],
           (unsigned) this->diag_dropped_by_stage_[SB_T1_L_FIELD],
           (unsigned) this->diag_dropped_by_stage_[SB_T1_LENGTH_CHECK],
           (unsigned) this->diag_dropped_by_stage_[SB_C1_PRECHECK],
           (unsigned) this->diag_dropped_by_stage_[SB_C1_PREAMBLE],
           (unsigned) this->diag_dropped_by_stage_[SB_C1_SUFFIX],
           (unsigned) this->diag_dropped_by_stage_[SB_C1_L_FIELD],
           (unsigned) this->diag_dropped_by_stage_[SB_C1_LENGTH_CHECK],
           (unsigned) this->diag_dropped_by_stage_[SB_S1_PRECHECK],
           (unsigned) this->diag_dropped_by_stage_[SB_S1_MANCHESTER],
           (unsigned) this->diag_dropped_by_stage_[SB_S1_L_FIELD],
           (unsigned) this->diag_dropped_by_stage_[SB_S1_LENGTH_CHECK],
           (unsigned) this->diag_dropped_by_stage_[SB_DLL_CRC_FIRST],
           (unsigned) this->diag_dropped_by_stage_[SB_DLL_CRC_MID],
           (unsigned) this->diag_dropped_by_stage_[SB_DLL_CRC_FINAL],
           (unsigned) this->diag_dropped_by_stage_[SB_DLL_CRC_B1],
           (unsigned) this->diag_dropped_by_stage_[SB_DLL_CRC_B2],
           (unsigned) this->diag_dropped_by_stage_[SB_LINK_MODE],
           (unsigned) this->diag_dropped_by_stage_[SB_OTHER],
           (unsigned) this->diag_rx_path_.irq_fired,
           (unsigned) this->diag_rx_path_.irq_start_t1,
           (unsigned) this->diag_rx_path_.irq_start_c1a,
           (unsigned) this->diag_rx_path_.irq_start_c1b,
           (unsigned) this->diag_rx_path_.irq_start_c_other,
           (unsigned) this->diag_rx_path_.irq_start_s1,
           (unsigned) this->diag_rx_path_.irq_start_no_data,
           (unsigned) this->diag_rx_path_.stale_wakeups_cleared,
           (unsigned) this->diag_rx_path_.irq_timeout,
           (unsigned) this->diag_rx_path_.preamble_read_failed,
           (unsigned) this->diag_rx_path_.preamble_retry_recovered,
           (unsigned) this->diag_rx_path_.t1_header_read_failed,
           (unsigned) this->diag_rx_path_.payload_size_unknown,
           (unsigned) this->diag_rx_path_.raw_drain_attempted,
           (unsigned) this->diag_rx_path_.raw_drain_recovered,
           (unsigned) raw_drain_recovery_pct,
           (unsigned) this->diag_rx_path_.raw_drain_bytes,
           (unsigned) this->diag_rx_path_.payload_read_failed,
           (unsigned) this->diag_rx_path_.queue_send_failed,
           (unsigned) this->diag_rx_path_.fifo_overrun,
           (unsigned) this->diag_rx_path_.weak_start_aborted,
           (unsigned) this->diag_rx_path_.probe_start_aborted,
           (unsigned) this->diag_rx_path_.raw_drain_skipped_weak,
           (unsigned) rx_false_start_like,
           // probe_abort_rssi buckets
           (unsigned) this->diag_rx_path_.probe_abort_rssi[0],
           (unsigned) this->diag_rx_path_.probe_abort_rssi[1],
           (unsigned) this->diag_rx_path_.probe_abort_rssi[2],
           (unsigned) this->diag_rx_path_.probe_abort_rssi[3],
           (unsigned) this->diag_rx_path_.probe_abort_rssi[4],
           // weak_abort_rssi buckets
           (unsigned) this->diag_rx_path_.weak_abort_rssi[0],
           (unsigned) this->diag_rx_path_.weak_abort_rssi[1],
           (unsigned) this->diag_rx_path_.weak_abort_rssi[2],
           (unsigned) this->diag_rx_path_.weak_abort_rssi[3],
           (unsigned) this->diag_rx_path_.weak_abort_rssi[4],
           (unsigned) reasons_sum,
           (unsigned) reasons_sum_mismatch,
           hint_code,
           hint_en,
           hint_pl,
           // busy_ether_state: reflects state BEFORE evaluating this window.
           // evaluate_busy_ether_adaptive_() runs after publish to access full window counters.
           // Use busy_ether_changed event for precise transition timestamps.
           !is_sx1276 ? "n/a"
               : (this->sx1276_busy_ether_mode_ == SX1276BusyEtherMode::ADAPTIVE)
                   ? (this->busy_ether_was_active_ ? "adaptive_active" : "adaptive_passive")
                   : (this->sx1276_busy_ether_mode_ == SX1276BusyEtherMode::AGGRESSIVE ? "aggressive" : "normal"));

  if (payload_len < 0 || (size_t) payload_len >= sizeof(payload)) {
    ESP_LOGW(TAG, "DIAG summary payload truncated (%d of %u bytes); published JSON is incomplete",
             payload_len, (unsigned) sizeof(payload));
  }

  const std::string summary_topic = this->diag_summary_topic_();
  mqtt->publish(summary_topic, std::string(payload), this->diag_qos_, false);
  ESP_LOGI(TAG, LOG_TR("DIAG summary: ", "Podsumowanie diag: ") "topic=%s interval=%us uptime_ms=%lu listen_mode=%s irq=%u total=%u ok=%u truncated=%u dropped=%u crc_failed=%u",
           summary_topic.c_str(), (unsigned) interval_s, (unsigned long) now_ms, listen_mode,
           (unsigned) this->diag_rx_path_.irq_fired,
           (unsigned) total, (unsigned) this->diag_ok_,
           (unsigned) this->diag_truncated_, (unsigned) this->diag_dropped_, (unsigned) crc_failed);
  // The split of irq= by what each trigger started on: `dev` only since
  // 2026-09-28 - it made the line too long to read, and rx_path.irq_start in
  // the JSON carries the same numbers in every mode.
  if (this->diag_verbose_) {
    ESP_LOGI(TAG, "irq_start: t1=%u c1a=%u c1b=%u c_other=%u s1=%u no_data=%u",
             (unsigned) this->diag_rx_path_.irq_start_t1, (unsigned) this->diag_rx_path_.irq_start_c1a, (unsigned) this->diag_rx_path_.irq_start_c1b,
             (unsigned) this->diag_rx_path_.irq_start_c_other, (unsigned) this->diag_rx_path_.irq_start_s1, (unsigned) this->diag_rx_path_.irq_start_no_data);
  }

  if (std::strcmp(hint_code, "OK") == 0 || std::strcmp(hint_code, "GOOD") == 0) {
    ESP_LOGI(TAG, "DIAG hint: %s | %s", hint_code, LOG_TR(hint_en, hint_pl));
  } else {
    ESP_LOGW(TAG, "DIAG hint: %s | %s", hint_code, LOG_TR(hint_en, hint_pl));
  }

  // Evaluate adaptive busy-ether state BEFORE resetting windowed counters —
  // this is the only point where all current-window accumulations are visible.
  this->evaluate_busy_ether_adaptive_(now_ms);

  // Publish suggestion event based on current window data (before reset).
  this->maybe_publish_suggestion_(now_ms);

  this->diag_total_ = 0;
  this->diag_ok_ = 0;
  this->diag_truncated_ = 0;
  this->diag_dropped_ = 0;
  this->diag_dropped_by_bucket_.fill(0);
  this->diag_dropped_by_stage_.fill(0);
  this->diag_rssi_ok_sum_ = 0;
  this->diag_rssi_ok_n_ = 0;
  this->diag_rssi_drop_sum_ = 0;
  this->diag_rssi_drop_n_ = 0;
  this->diag_mode_total_.fill(0);
  this->diag_mode_ok_.fill(0);
  this->diag_mode_dropped_.fill(0);
  this->diag_mode_crc_failed_.fill(0);
  this->diag_mode_rssi_ok_sum_.fill(0);
  this->diag_mode_rssi_ok_n_.fill(0);
  this->diag_mode_rssi_drop_sum_.fill(0);
  this->diag_mode_rssi_drop_n_.fill(0);
  this->diag_t1_symbols_total_ = 0;
  this->diag_t1_symbols_invalid_ = 0;
  this->diag_rx_path_ = {};
  this->diag_strongest_ = {};
}


void Radio::maybe_publish_diag_15min_summary_(uint32_t now_ms) {
  if (!this->diag_publish_summary_) return;
  if (!this->diag_publish_summary_15min_) return;
  if (this->diag_topic_.empty()) return;
  if (this->last_diag_15min_summary_ms_ == 0) {
    this->last_diag_15min_summary_ms_ = now_ms;
    return;
  }
  uint32_t elapsed = now_ms - this->last_diag_15min_summary_ms_;
  if (elapsed < this->DIAG_15MIN_INTERVAL_MS_) return;
  this->last_diag_15min_summary_ms_ = now_ms;

  auto *mqtt = mqtt_client();
  if (mqtt == nullptr || !mqtt->is_connected()) return;

  const char *listen_mode = (this->radio != nullptr)
                                ? listen_mode_to_string_(this->radio->get_listen_mode())
                                : "unknown";
  const uint32_t interval_s = elapsed / 1000U;

  // Shared static buffer, see diag_summary_payload_ above - not on the stack.
  char (&payload)[3072] = diag_summary_payload_;
  const uint32_t crc_failed = this->diag_15m_dropped_by_bucket_[DB_DLL_CRC_FAILED];
  const uint32_t total = this->diag_15m_total_;
  const uint32_t ok = this->diag_15m_ok_;
  const uint32_t crc_fail_pct = (total == 0) ? 0 : (crc_failed * 100U) / total;
  const uint32_t drop_pct = (total == 0) ? 0 : (this->diag_15m_dropped_ * 100U) / total;
  const uint32_t trunc_pct = (total == 0) ? 0 : (this->diag_15m_truncated_ * 100U) / total;
  const int32_t avg_ok_rssi = (this->diag_15m_rssi_ok_n_ == 0) ? 0 : (this->diag_15m_rssi_ok_sum_ / (int32_t) this->diag_15m_rssi_ok_n_);
  const int32_t avg_drop_rssi = (this->diag_15m_rssi_drop_n_ == 0) ? 0 : (this->diag_15m_rssi_drop_sum_ / (int32_t) this->diag_15m_rssi_drop_n_);

  const uint8_t T1 = (uint8_t) LinkMode::T1;
  const uint8_t C1 = (uint8_t) LinkMode::C1;
  const uint32_t t1_total = this->diag_15m_mode_total_[T1];
  const uint32_t c1_total = this->diag_15m_mode_total_[C1];
  const uint32_t t1_ok = this->diag_15m_mode_ok_[T1];
  const uint32_t c1_ok = this->diag_15m_mode_ok_[C1];
  const uint32_t t1_drop = this->diag_15m_mode_dropped_[T1];
  const uint32_t c1_drop = this->diag_15m_mode_dropped_[C1];
  const uint32_t t1_crc = this->diag_15m_mode_crc_failed_[T1];
  const uint32_t c1_crc = this->diag_15m_mode_crc_failed_[C1];
  const uint32_t t1_per_pct = (t1_total == 0) ? 0 : (t1_drop * 100U) / t1_total;
  const uint32_t c1_per_pct = (c1_total == 0) ? 0 : (c1_drop * 100U) / c1_total;
  const uint32_t t1_crc_pct = (t1_total == 0) ? 0 : (t1_crc * 100U) / t1_total;
  const uint32_t c1_crc_pct = (c1_total == 0) ? 0 : (c1_crc * 100U) / c1_total;
  const int32_t t1_avg_ok_rssi = (this->diag_15m_mode_rssi_ok_n_[T1] == 0) ? 0 : (this->diag_15m_mode_rssi_ok_sum_[T1] / (int32_t) this->diag_15m_mode_rssi_ok_n_[T1]);
  const int32_t c1_avg_ok_rssi = (this->diag_15m_mode_rssi_ok_n_[C1] == 0) ? 0 : (this->diag_15m_mode_rssi_ok_sum_[C1] / (int32_t) this->diag_15m_mode_rssi_ok_n_[C1]);
  const int32_t t1_avg_drop_rssi = (this->diag_15m_mode_rssi_drop_n_[T1] == 0) ? 0 : (this->diag_15m_mode_rssi_drop_sum_[T1] / (int32_t) this->diag_15m_mode_rssi_drop_n_[T1]);
  const int32_t c1_avg_drop_rssi = (this->diag_15m_mode_rssi_drop_n_[C1] == 0) ? 0 : (this->diag_15m_mode_rssi_drop_sum_[C1] / (int32_t) this->diag_15m_mode_rssi_drop_n_[C1]);

  const uint8_t S1 = (uint8_t) LinkMode::S1;
  const uint32_t s1_total = this->diag_15m_mode_total_[S1];
  const uint32_t s1_ok = this->diag_15m_mode_ok_[S1];
  const uint32_t s1_drop = this->diag_15m_mode_dropped_[S1];
  const uint32_t s1_crc = this->diag_15m_mode_crc_failed_[S1];
  const uint32_t s1_per_pct = (s1_total == 0) ? 0 : (s1_drop * 100U) / s1_total;
  const uint32_t s1_crc_pct = (s1_total == 0) ? 0 : (s1_crc * 100U) / s1_total;
  const int32_t s1_avg_ok_rssi = (this->diag_15m_mode_rssi_ok_n_[S1] == 0) ? 0 : (this->diag_15m_mode_rssi_ok_sum_[S1] / (int32_t) this->diag_15m_mode_rssi_ok_n_[S1]);
  const int32_t s1_avg_drop_rssi = (this->diag_15m_mode_rssi_drop_n_[S1] == 0) ? 0 : (this->diag_15m_mode_rssi_drop_sum_[S1] / (int32_t) this->diag_15m_mode_rssi_drop_n_[S1]);
  const uint32_t s1_manch_drop = this->diag_15m_dropped_by_stage_[SB_S1_MANCHESTER];
  const uint32_t s1_manch_pct = (s1_total == 0) ? 0 : (s1_manch_drop * 100U) / s1_total;

  const uint32_t t1_sym_total = this->diag_15m_t1_symbols_total_;
  const uint32_t t1_sym_invalid = this->diag_15m_t1_symbols_invalid_;
  const uint32_t t1_sym_invalid_pct = (t1_sym_total == 0) ? 0 : (t1_sym_invalid * 100U) / t1_sym_total;
  const bool is_sx1276 = (this->radio != nullptr && strcmp(this->radio->get_name(), "SX1276") == 0);
  const int32_t ok_vs_drop_rssi_gap =
      (this->diag_15m_rssi_ok_n_ == 0 || this->diag_15m_rssi_drop_n_ == 0) ? 0 : (avg_ok_rssi - avg_drop_rssi);
  // payload_size_unknown and raw_drain_skipped_weak fire on the SAME event on
  // the SX126x path - the drain is skipped precisely because no length could be
  // derived and the signal was weak - so adding them counted every false start
  // twice. Measured 2026-09-02/03 on ten consecutive summaries from four boards:
  // the two were equal to the unit every time and the total was exactly double.
  // That matters because the hint below triggers at >= 40, i.e. it was really
  // firing at 20.
  //
  // max() rather than dropping one of them: on the SX1276 path they are NOT the
  // same event (raw_drain_skipped_weak stays 0 while probe_start_aborted carries
  // the count), and that case was already correct - 2905 = 522 + 76 + 69 + 2238.
  // Taking the larger of the pair keeps both drivers right and survives another
  // counter later overlapping the same way.
  const uint32_t diag_15m_rx_path_no_length = std::max(this->diag_15m_rx_path_.payload_size_unknown,
                                          this->diag_15m_rx_path_.raw_drain_skipped_weak);
  const uint32_t rx_false_start_like =
      this->diag_15m_rx_path_.preamble_read_failed + diag_15m_rx_path_no_length +
      this->diag_15m_rx_path_.weak_start_aborted + this->diag_15m_rx_path_.probe_start_aborted;
  const uint32_t raw_drain_recovery_pct =
      (this->diag_15m_rx_path_.raw_drain_attempted == 0)
          ? 0
          : (this->diag_15m_rx_path_.raw_drain_recovered * 100U) / this->diag_15m_rx_path_.raw_drain_attempted;

  const uint32_t reasons_sum =
      this->diag_15m_dropped_by_bucket_[DB_TOO_SHORT] +
      this->diag_15m_dropped_by_bucket_[DB_DECODE_FAILED] +
      this->diag_15m_dropped_by_bucket_[DB_DLL_CRC_FAILED] +
      this->diag_15m_dropped_by_bucket_[DB_UNKNOWN_PREAMBLE] +
      this->diag_15m_dropped_by_bucket_[DB_L_FIELD_INVALID] +
      this->diag_15m_dropped_by_bucket_[DB_UNKNOWN_LINK_MODE] +
      this->diag_15m_dropped_by_bucket_[DB_OTHER];
  const uint32_t reasons_sum_mismatch = (reasons_sum != this->diag_15m_dropped_) ? 1U : 0U;

  const char *hint_code = "OK";
  const char *hint_en = "looks good";
  const char *hint_pl = "wygląda dobrze";
  if (total == 0) {
    // Split by irq_fired: the receiver either never triggered at all, or it
    // triggered and nothing survived to the listen_mode filter. Those are two
    // completely different faults and used to look identical here. The count
    // itself is on the summary line above as irq=.
    if (this->diag_15m_rx_path_.irq_fired == 0) {
      hint_code = "NO_DATA";
      hint_en = "no packets and the receiver never triggered; check antenna, frequency and wiring";
      hint_pl = "brak ramek, a odbiornik ani razu się nie wyzwolił; sprawdź antenę, częstotliwość i połączenia";
    } else {
      hint_code = "RX_NO_MATCH";
      hint_en = "receiver triggered but nothing passed the filter - something IS transmitting; check listen_mode, min_preamble_bits and the meter's mode";
      hint_pl = "odbiornik się wyzwalał, ale nic nie przeszło filtru - coś NADAJE; sprawdź listen_mode, min_preamble_bits i tryb licznika";
    }
  } else {
    if (c1_total > 0 && c1_ok == 0 && c1_crc == c1_total) {
      if (c1_avg_drop_rssi <= -95) {
        hint_code = "C1_WEAK_SIGNAL";
        hint_en = "C1 frames fail DLL CRC at very low RSSI; improve antenna/placement";
        hint_pl = "C1: CRC DLL nie przechodzi przy bardzo niskim RSSI; popraw antenę/pozycję";
      } else {
        hint_code = "C1_INTERFERENCE_OR_RX";
        hint_en = "C1 frames fail DLL CRC despite decent RSSI; check interference/RX settings";
        hint_pl = "C1: CRC DLL nie przechodzi mimo niezłego RSSI; sprawdź zakłócenia/ustawienia RX";
      }
    } else if (c1_total > 0 && c1_crc >= 3 && c1_crc_pct >= 5 && c1_avg_ok_rssi >= -65 && c1_avg_drop_rssi >= -80) {
      // Needs a real share of failures, not one bad frame: a user's CC1101 with five strong
      // C1 meters (1 % CRC loss over 15 h) got this hint 58 times from single drops.
      hint_code = "C1_OVERLOAD_OR_MULTIPATH";
      hint_en = "C1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move antenna 0.5-2m, change polarization, or attenuate.";
      hint_pl = "C1: CRC pada mimo dobrego RSSI; możliwy przester odbiornika lub wielodrogowość. Odsuń antenę 0,5-2m, zmień polaryzację lub stłum sygnał.";
    } else if (s1_total > 0 && s1_ok == 0 && s1_crc == s1_total) {
      if (s1_avg_drop_rssi <= -95) {
        hint_code = "S1_WEAK_SIGNAL";
        hint_en = "S1 frames fail DLL CRC at very low RSSI; improve antenna/placement";
        hint_pl = "S1: CRC DLL nie przechodzi przy bardzo niskim RSSI; popraw antenę/pozycję";
      } else {
        hint_code = "S1_INTERFERENCE_OR_RX";
        hint_en = "S1 frames fail DLL CRC despite decent RSSI; check interference/RX settings";
        hint_pl = "S1: CRC DLL nie przechodzi mimo niezłego RSSI; sprawdź zakłócenia/ustawienia RX";
      }
    } else if (s1_total > 0 && s1_manch_pct >= 20) {
      // S-mode analogue of T1_SYMBOL_ERRORS: the 3-of-6 coding of T1 is
      // replaced by Manchester, so frames that die at the manchester stage are
      // the same class of symptom.
      hint_code = "S1_MANCHESTER_ERRORS";
      hint_en = "many S1 frames fail Manchester decoding; likely collisions, interference, or a receiver not locked to the 32.768 kbps S-mode timing";
      hint_pl = "wiele ramek S1 nie przechodzi dekodowania Manchester; możliwe kolizje, zakłócenia lub odbiornik niezsynchronizowany z timingiem S-mode 32,768 kbps";
    } else if (s1_total > 0 && s1_crc > 0 && s1_avg_ok_rssi >= -65 && s1_avg_drop_rssi >= -80) {
      hint_code = "S1_OVERLOAD_OR_MULTIPATH";
      hint_en = "S1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move antenna 0.5-2m, change polarization, or attenuate.";
      hint_pl = "S1: CRC pada mimo dobrego RSSI; możliwy przester odbiornika lub wielodrogowość. Odsuń antenę 0,5-2m, zmień polaryzację lub stłum sygnał.";
    } else if (t1_total > 0 && t1_crc > 0 && t1_avg_ok_rssi >= -65 && t1_avg_drop_rssi >= -80) {
      hint_code = "T1_OVERLOAD_OR_MULTIPATH";
      hint_en = "T1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move/rotate antenna or attenuate.";
      hint_pl = "T1: CRC pada mimo dobrego RSSI; możliwy przester lub wielodrogowość. Przestaw/obróć antenę lub stłum sygnał.";
    } else if (is_sx1276 &&
               drop_pct >= 40 &&
               avg_drop_rssi <= -90 &&
               avg_ok_rssi >= -82 &&
               ok_vs_drop_rssi_gap >= 10 &&
               (rx_false_start_like >= 40 || this->diag_15m_rx_path_.raw_drain_attempted >= 20 || this->diag_15m_rx_path_.fifo_overrun > 0)) {
      hint_code = "SX1276_BUSY_ETHER";
      hint_en = "SX1276 is picking up many very weak/partial T1 starts while valid packets are much stronger; this looks like dense ether with distant or overlapping meters, not just a bad antenna.";
      hint_pl = "SX1276 łapie dużo bardzo słabych/częściowych startów T1, podczas gdy poprawne pakiety są znacznie silniejsze; to wygląda na gęsty eter z dalekimi lub nakładającymi się licznikami, a nie tylko złą antenę.";
    } else if (drop_pct >= 40 &&
               avg_drop_rssi <= -90 &&
               avg_ok_rssi >= -82 &&
               ok_vs_drop_rssi_gap >= 10) {
      hint_code = "BUSY_ETHER_WEAK_TRASH";
      hint_en = "many dropped packets are far weaker than valid ones; the receiver likely hears lots of distant or overlapping neighbor meters.";
      hint_pl = "wiele odrzuconych ramek jest dużo słabszych niż poprawne; odbiornik prawdopodobnie słyszy dużo dalekich lub nakładających się liczników sąsiadów.";
    } else if (drop_pct >= 60 && avg_drop_rssi <= -92 && (ok == 0 || avg_ok_rssi <= -86)) {
      hint_code = "WEAK_SIGNAL";
      hint_en = "many drops at very low RSSI and weak valid packets; improve antenna/placement";
      hint_pl = "dużo dropów przy bardzo niskim RSSI i słabych poprawnych pakietach; popraw antenę/pozycję";
    } else if (t1_total > 0 && t1_sym_total >= 200 && t1_sym_invalid_pct >= 5) {
      hint_code = "T1_SYMBOL_ERRORS";
      hint_en = "T1 has many invalid 3-of-6 symbols; likely collisions, interference, or bit errors";
      hint_pl = "T1: dużo błędnych symboli 3-of-6; możliwe kolizje, zakłócenia lub błędy bitów";
    } else if (t1_total > 0 && t1_crc_pct >= 10 && t1_sym_invalid_pct < 2) {
      hint_code = "T1_BITFLIPS";
      hint_en = "T1 mostly decodes but often fails DLL CRC; likely occasional bitflips";
      hint_pl = "T1: dekoduje się, ale często pada CRC DLL; możliwe sporadyczne bitflipy";
    } else if (is_sx1276 &&
               drop_pct >= 20 &&
               (this->diag_15m_rx_path_.preamble_read_failed >= 20 ||
                this->diag_15m_rx_path_.payload_size_unknown >= 10)) {
      hint_code = "SX1276_RX_NOISY";
      hint_en = "SX1276 sees many false starts or undecodable starts; RX frontend likely needs tuning";
      hint_pl = "SX1276 ma dużo fałszywych startów lub nieustalonych początków ramek; ścieżka RX wymaga strojenia";
    } else if (ok > 0 && drop_pct <= 10) {
      hint_code = "GOOD";
      hint_en = "RF link looks stable";
      hint_pl = "łącze radiowe wygląda stabilnie";
    } else if (ok == 0) {
      // Nothing in this window decoded. Whatever the cause, "looks good" is the
      // one answer that is certainly wrong - and that is what the default hint
      // used to say whenever no branch above matched. It matched nothing on S1,
      // where the C1/T1 branches cannot fire at all, and the generic weak-signal
      // branches need avg_drop_rssi <= -90, so a single CRC failure at -87 dBm
      // was reported as OK.
      hint_code = "ALL_DROPPED";
      hint_en = "frames arrive but none decode; check that listen_mode matches what the meters transmit, otherwise the signal is too weak or colliding";
      hint_pl = "ramki docierają, ale żadna się nie dekoduje; sprawdź czy listen_mode pasuje do tego, co nadają liczniki, w przeciwnym razie sygnał jest za słaby lub kolidujący";
    }
  }

  char fe_en[224];
  char fe_pl[224];
  if (this->front_end_hint_(this->diag_15m_rx_path_, this->diag_15m_strongest_, this->diag_15m_ok_, &hint_code,
                            fe_en, sizeof(fe_en), fe_pl, sizeof(fe_pl))) {
    hint_en = fe_en;
    hint_pl = fe_pl;
  }

  const int payload_len = snprintf(payload, sizeof(payload),
           "{"
           "\"event\":\"summary\"," 
           "\"interval_s\":%u,"
           "\"uptime_ms\":%lu,"
           "\"listen_mode\":\"%s\","
           "\"irq_fired\":%u,"
           "\"total\":%u,"
           "\"ok\":%u,"
           "\"truncated\":%u,"
           "\"dropped\":%u,"
           "\"crc_failed\":%u,"
           "\"crc_fail_pct\":%u,"
           "\"drop_pct\":%u,"
           "\"trunc_pct\":%u,"
           "\"avg_ok_rssi\":%d,"
           "\"avg_drop_rssi\":%d,"
           "\"t1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d,"
             "\"sym_total\":%u,\"sym_invalid\":%u,\"sym_invalid_pct\":%u"
           "},"
           "\"c1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d"
           "},"
           "\"s1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d,"
             "\"manchester_drop\":%u,\"manchester_pct\":%u"
           "},"
           "\"dropped_by_reason\":{"
             "\"too_short\":%u,"
             "\"decode_failed\":%u,"
             "\"dll_crc_failed\":%u,"
             "\"unknown_preamble\":%u,"
             "\"l_field_invalid\":%u,"
             "\"unknown_link_mode\":%u,"
             "\"other\":%u"
           "},"
           "\"dropped_by_stage\":{"
             "\"precheck\":%u,"
             "\"t1_decode3of6\":%u,"
             "\"t1_l_field\":%u,"
             "\"t1_length_check\":%u,"
             "\"c1_precheck\":%u,"
             "\"c1_preamble\":%u,"
             "\"c1_suffix\":%u,"
             "\"c1_l_field\":%u,"
             "\"c1_length_check\":%u,"
             "\"s1_precheck\":%u,"
             "\"s1_manchester\":%u,"
             "\"s1_l_field\":%u,"
             "\"s1_length_check\":%u,"
             "\"dll_crc_first\":%u,"
             "\"dll_crc_mid\":%u,"
             "\"dll_crc_final\":%u,"
             "\"dll_crc_b1\":%u,"
             "\"dll_crc_b2\":%u,"
             "\"link_mode\":%u,"
             "\"other\":%u"
           "},"
           "\"rx_path\":{"
             "\"irq_fired\":%u,"
             "\"irq_start\":{\"t1\":%u,\"c1a\":%u,\"c1b\":%u,\"c_other\":%u,\"s1\":%u,\"no_data\":%u},"
             "\"stale_wakeups_cleared\":%u,"
             "\"irq_timeout\":%u,"
             "\"preamble_read_failed\":%u,"
             "\"preamble_retry_recovered\":%u,"
             "\"t1_header_read_failed\":%u,"
             "\"payload_size_unknown\":%u,"
             "\"raw_drain_attempted\":%u,"
             "\"raw_drain_recovered\":%u,"
             "\"raw_drain_recovery_pct\":%u,"
             "\"raw_drain_bytes\":%u,"
             "\"payload_read_failed\":%u,"
             "\"queue_send_failed\":%u,"
             "\"fifo_overrun\":%u,"
             "\"weak_start_aborted\":%u,"
             "\"probe_start_aborted\":%u,"
             "\"raw_drain_skipped_weak\":%u,"
             "\"false_start_like\":%u,"
             "\"probe_abort_rssi\":{\"gt70\":%u,\"70_79\":%u,\"80_89\":%u,\"90_99\":%u,\"lt100\":%u},"
             "\"weak_abort_rssi\":{\"gt70\":%u,\"70_79\":%u,\"80_89\":%u,\"90_99\":%u,\"lt100\":%u}"
           "},"
           "\"reasons_sum\":%u,"
           "\"reasons_sum_mismatch\":%u,"
           "\"hint_code\":\"%s\","
           "\"hint_en\":\"%s\",\"hint_pl\":\"%s\""
           "}",
           (unsigned) interval_s,
           (unsigned long) now_ms,
           listen_mode,
           (unsigned) this->diag_15m_rx_path_.irq_fired,
           (unsigned) total,
           (unsigned) this->diag_15m_ok_,
           (unsigned) this->diag_15m_truncated_,
           (unsigned) this->diag_15m_dropped_,
           (unsigned) crc_failed,
           (unsigned) crc_fail_pct,
           (unsigned) drop_pct,
           (unsigned) trunc_pct,
           (int) avg_ok_rssi,
           (int) avg_drop_rssi,
           (unsigned) t1_total,
           (unsigned) t1_ok,
           (unsigned) t1_drop,
           (unsigned) t1_per_pct,
           (unsigned) t1_crc,
           (unsigned) t1_crc_pct,
           (int) t1_avg_ok_rssi,
           (int) t1_avg_drop_rssi,
           (unsigned) t1_sym_total,
           (unsigned) t1_sym_invalid,
           (unsigned) t1_sym_invalid_pct,
           (unsigned) c1_total,
           (unsigned) c1_ok,
           (unsigned) c1_drop,
           (unsigned) c1_per_pct,
           (unsigned) c1_crc,
           (unsigned) c1_crc_pct,
           (int) c1_avg_ok_rssi,
           (int) c1_avg_drop_rssi,
           (unsigned) s1_total,
           (unsigned) s1_ok,
           (unsigned) s1_drop,
           (unsigned) s1_per_pct,
           (unsigned) s1_crc,
           (unsigned) s1_crc_pct,
           (int) s1_avg_ok_rssi,
           (int) s1_avg_drop_rssi,
           (unsigned) s1_manch_drop,
           (unsigned) s1_manch_pct,
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_TOO_SHORT],
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_DECODE_FAILED],
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_DLL_CRC_FAILED],
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_UNKNOWN_PREAMBLE],
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_L_FIELD_INVALID],
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_UNKNOWN_LINK_MODE],
           (unsigned) this->diag_15m_dropped_by_bucket_[DB_OTHER],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_PRECHECK],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_T1_DECODE3OF6],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_T1_L_FIELD],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_T1_LENGTH_CHECK],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_C1_PRECHECK],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_C1_PREAMBLE],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_C1_SUFFIX],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_C1_L_FIELD],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_C1_LENGTH_CHECK],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_S1_PRECHECK],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_S1_MANCHESTER],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_S1_L_FIELD],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_S1_LENGTH_CHECK],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_DLL_CRC_FIRST],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_DLL_CRC_MID],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_DLL_CRC_FINAL],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_DLL_CRC_B1],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_DLL_CRC_B2],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_LINK_MODE],
           (unsigned) this->diag_15m_dropped_by_stage_[SB_OTHER],
           (unsigned) this->diag_15m_rx_path_.irq_fired,
           (unsigned) this->diag_15m_rx_path_.irq_start_t1,
           (unsigned) this->diag_15m_rx_path_.irq_start_c1a,
           (unsigned) this->diag_15m_rx_path_.irq_start_c1b,
           (unsigned) this->diag_15m_rx_path_.irq_start_c_other,
           (unsigned) this->diag_15m_rx_path_.irq_start_s1,
           (unsigned) this->diag_15m_rx_path_.irq_start_no_data,
           (unsigned) this->diag_15m_rx_path_.stale_wakeups_cleared,
           (unsigned) this->diag_15m_rx_path_.irq_timeout,
           (unsigned) this->diag_15m_rx_path_.preamble_read_failed,
           (unsigned) this->diag_15m_rx_path_.preamble_retry_recovered,
           (unsigned) this->diag_15m_rx_path_.t1_header_read_failed,
           (unsigned) this->diag_15m_rx_path_.payload_size_unknown,
           (unsigned) this->diag_15m_rx_path_.raw_drain_attempted,
           (unsigned) this->diag_15m_rx_path_.raw_drain_recovered,
           (unsigned) raw_drain_recovery_pct,
           (unsigned) this->diag_15m_rx_path_.raw_drain_bytes,
           (unsigned) this->diag_15m_rx_path_.payload_read_failed,
           (unsigned) this->diag_15m_rx_path_.queue_send_failed,
           (unsigned) this->diag_15m_rx_path_.fifo_overrun,
           (unsigned) this->diag_15m_rx_path_.weak_start_aborted,
           (unsigned) this->diag_15m_rx_path_.probe_start_aborted,
           (unsigned) this->diag_15m_rx_path_.raw_drain_skipped_weak,
           (unsigned) rx_false_start_like,
           // probe_abort_rssi buckets
           (unsigned) this->diag_15m_rx_path_.probe_abort_rssi[0],
           (unsigned) this->diag_15m_rx_path_.probe_abort_rssi[1],
           (unsigned) this->diag_15m_rx_path_.probe_abort_rssi[2],
           (unsigned) this->diag_15m_rx_path_.probe_abort_rssi[3],
           (unsigned) this->diag_15m_rx_path_.probe_abort_rssi[4],
           // weak_abort_rssi buckets
           (unsigned) this->diag_15m_rx_path_.weak_abort_rssi[0],
           (unsigned) this->diag_15m_rx_path_.weak_abort_rssi[1],
           (unsigned) this->diag_15m_rx_path_.weak_abort_rssi[2],
           (unsigned) this->diag_15m_rx_path_.weak_abort_rssi[3],
           (unsigned) this->diag_15m_rx_path_.weak_abort_rssi[4],
           (unsigned) reasons_sum,
           (unsigned) reasons_sum_mismatch,
           hint_code,
           hint_en,
           hint_pl);

  if (payload_len < 0 || (size_t) payload_len >= sizeof(payload)) {
    ESP_LOGW(TAG, "DIAG summary payload truncated (%d of %u bytes); published JSON is incomplete",
             payload_len, (unsigned) sizeof(payload));
  }

  const std::string summary_topic = this->diag_summary_15min_topic_();
  mqtt->publish(summary_topic, std::string(payload), this->diag_qos_, false);
  ESP_LOGI(TAG, LOG_TR("DIAG 15min summary: ", "Podsumowanie diag 15min: ") "topic=%s interval=%us uptime_ms=%lu listen_mode=%s irq=%u total=%u ok=%u truncated=%u dropped=%u crc_failed=%u",
           summary_topic.c_str(), (unsigned) interval_s, (unsigned long) now_ms, listen_mode,
           (unsigned) this->diag_15m_rx_path_.irq_fired,
           (unsigned) total, (unsigned) this->diag_15m_ok_,
           (unsigned) this->diag_15m_truncated_, (unsigned) this->diag_15m_dropped_, (unsigned) crc_failed);
  // The split of irq= by what each trigger started on: `dev` only since
  // 2026-09-28 - it made the line too long to read, and rx_path.irq_start in
  // the JSON carries the same numbers in every mode.
  if (this->diag_verbose_) {
    ESP_LOGI(TAG, "irq_start: t1=%u c1a=%u c1b=%u c_other=%u s1=%u no_data=%u",
             (unsigned) this->diag_15m_rx_path_.irq_start_t1, (unsigned) this->diag_15m_rx_path_.irq_start_c1a, (unsigned) this->diag_15m_rx_path_.irq_start_c1b,
             (unsigned) this->diag_15m_rx_path_.irq_start_c_other, (unsigned) this->diag_15m_rx_path_.irq_start_s1, (unsigned) this->diag_15m_rx_path_.irq_start_no_data);
  }

  if (std::strcmp(hint_code, "OK") == 0 || std::strcmp(hint_code, "GOOD") == 0) {
    ESP_LOGI(TAG, "DIAG hint: %s | %s", hint_code, LOG_TR(hint_en, hint_pl));
  } else {
    ESP_LOGW(TAG, "DIAG hint: %s | %s", hint_code, LOG_TR(hint_en, hint_pl));
  }

  // Publish snapshot of all highlight meters alongside this summary (read-only, no window reset).
  if (this->diag_publish_summary_highlight_meters_ && !this->highlight_meter_stats_.empty()) {
    for (auto &kv : this->highlight_meter_stats_) {
      const uint64_t key = kv.first; // (raw A-field value << 8) | link mode
      MeterStats &st = kv.second;
      const uint8_t mode_byte = key & 0xFF;
      // Only the mode is recoverable from the key. Rendering the upper bits as
      // a decimal ID yields a number belonging to no meter.
      const char *id_str = (st.id_str[0] != '\0') ? st.id_str : "????????";
      const char *mode_str = (mode_byte == (uint8_t) LinkMode::C1) ? "C1" : ((mode_byte == (uint8_t) LinkMode::S1) ? "S1" : "T1");
      const uint32_t st_elapsed_s = elapsed / 1000U;
      this->publish_meter_window_for_("summary_15min", st_elapsed_s, id_str, mode_str, st,
                                      st.count_window_time, st.rssi_sum_window_time,
                                      st.rssi_n_window_time, st.interval_sum_window_time_ms,
                                      st.interval_n_window_time,
                                      false, false);
    }
    // Publish all highlight meters as a single batch payload for easier log analysis.
    this->publish_meter_window_batch_("summary_15min", elapsed / 1000U, now_ms);
  }
  this->diag_15m_total_ = 0;
  this->diag_15m_ok_ = 0;
  this->diag_15m_truncated_ = 0;
  this->diag_15m_dropped_ = 0;
  this->diag_15m_dropped_by_bucket_.fill(0);
  this->diag_15m_dropped_by_stage_.fill(0);
  this->diag_15m_rssi_ok_sum_ = 0;
  this->diag_15m_rssi_ok_n_ = 0;
  this->diag_15m_rssi_drop_sum_ = 0;
  this->diag_15m_rssi_drop_n_ = 0;
  this->diag_15m_mode_total_.fill(0);
  this->diag_15m_mode_ok_.fill(0);
  this->diag_15m_mode_dropped_.fill(0);
  this->diag_15m_mode_crc_failed_.fill(0);
  this->diag_15m_mode_rssi_ok_sum_.fill(0);
  this->diag_15m_mode_rssi_ok_n_.fill(0);
  this->diag_15m_mode_rssi_drop_sum_.fill(0);
  this->diag_15m_mode_rssi_drop_n_.fill(0);
  this->diag_15m_t1_symbols_total_ = 0;
  this->diag_15m_t1_symbols_invalid_ = 0;
  this->diag_15m_rx_path_ = {};
  this->diag_15m_strongest_ = {};
}


void Radio::maybe_publish_diag_60min_summary_(uint32_t now_ms) {
  if (!this->diag_publish_summary_) return;
  if (!this->diag_publish_summary_60min_) return;
  if (this->diag_topic_.empty()) return;
  if (this->last_diag_60min_summary_ms_ == 0) {
    this->last_diag_60min_summary_ms_ = now_ms;
    return;
  }
  uint32_t elapsed = now_ms - this->last_diag_60min_summary_ms_;
  if (elapsed < this->DIAG_60MIN_INTERVAL_MS_) return;
  this->last_diag_60min_summary_ms_ = now_ms;

  auto *mqtt = mqtt_client();
  if (mqtt == nullptr || !mqtt->is_connected()) return;

  const char *listen_mode = (this->radio != nullptr)
                                ? listen_mode_to_string_(this->radio->get_listen_mode())
                                : "unknown";
  const uint32_t interval_s = elapsed / 1000U;

  // Shared static buffer, see diag_summary_payload_ above - not on the stack.
  char (&payload)[3072] = diag_summary_payload_;
  const uint32_t crc_failed = this->diag_60min_dropped_by_bucket_[DB_DLL_CRC_FAILED];
  const uint32_t total = this->diag_60min_total_;
  const uint32_t ok = this->diag_60min_ok_;
  const uint32_t crc_fail_pct = (total == 0) ? 0 : (crc_failed * 100U) / total;
  const uint32_t drop_pct = (total == 0) ? 0 : (this->diag_60min_dropped_ * 100U) / total;
  const uint32_t trunc_pct = (total == 0) ? 0 : (this->diag_60min_truncated_ * 100U) / total;
  const int32_t avg_ok_rssi = (this->diag_60min_rssi_ok_n_ == 0) ? 0 : (this->diag_60min_rssi_ok_sum_ / (int32_t) this->diag_60min_rssi_ok_n_);
  const int32_t avg_drop_rssi = (this->diag_60min_rssi_drop_n_ == 0) ? 0 : (this->diag_60min_rssi_drop_sum_ / (int32_t) this->diag_60min_rssi_drop_n_);

  const uint8_t T1 = (uint8_t) LinkMode::T1;
  const uint8_t C1 = (uint8_t) LinkMode::C1;
  const uint32_t t1_total = this->diag_60min_mode_total_[T1];
  const uint32_t c1_total = this->diag_60min_mode_total_[C1];
  const uint32_t t1_ok = this->diag_60min_mode_ok_[T1];
  const uint32_t c1_ok = this->diag_60min_mode_ok_[C1];
  const uint32_t t1_drop = this->diag_60min_mode_dropped_[T1];
  const uint32_t c1_drop = this->diag_60min_mode_dropped_[C1];
  const uint32_t t1_crc = this->diag_60min_mode_crc_failed_[T1];
  const uint32_t c1_crc = this->diag_60min_mode_crc_failed_[C1];
  const uint32_t t1_per_pct = (t1_total == 0) ? 0 : (t1_drop * 100U) / t1_total;
  const uint32_t c1_per_pct = (c1_total == 0) ? 0 : (c1_drop * 100U) / c1_total;
  const uint32_t t1_crc_pct = (t1_total == 0) ? 0 : (t1_crc * 100U) / t1_total;
  const uint32_t c1_crc_pct = (c1_total == 0) ? 0 : (c1_crc * 100U) / c1_total;
  const int32_t t1_avg_ok_rssi = (this->diag_60min_mode_rssi_ok_n_[T1] == 0) ? 0 : (this->diag_60min_mode_rssi_ok_sum_[T1] / (int32_t) this->diag_60min_mode_rssi_ok_n_[T1]);
  const int32_t c1_avg_ok_rssi = (this->diag_60min_mode_rssi_ok_n_[C1] == 0) ? 0 : (this->diag_60min_mode_rssi_ok_sum_[C1] / (int32_t) this->diag_60min_mode_rssi_ok_n_[C1]);
  const int32_t t1_avg_drop_rssi = (this->diag_60min_mode_rssi_drop_n_[T1] == 0) ? 0 : (this->diag_60min_mode_rssi_drop_sum_[T1] / (int32_t) this->diag_60min_mode_rssi_drop_n_[T1]);
  const int32_t c1_avg_drop_rssi = (this->diag_60min_mode_rssi_drop_n_[C1] == 0) ? 0 : (this->diag_60min_mode_rssi_drop_sum_[C1] / (int32_t) this->diag_60min_mode_rssi_drop_n_[C1]);

  const uint8_t S1 = (uint8_t) LinkMode::S1;
  const uint32_t s1_total = this->diag_60min_mode_total_[S1];
  const uint32_t s1_ok = this->diag_60min_mode_ok_[S1];
  const uint32_t s1_drop = this->diag_60min_mode_dropped_[S1];
  const uint32_t s1_crc = this->diag_60min_mode_crc_failed_[S1];
  const uint32_t s1_per_pct = (s1_total == 0) ? 0 : (s1_drop * 100U) / s1_total;
  const uint32_t s1_crc_pct = (s1_total == 0) ? 0 : (s1_crc * 100U) / s1_total;
  const int32_t s1_avg_ok_rssi = (this->diag_60min_mode_rssi_ok_n_[S1] == 0) ? 0 : (this->diag_60min_mode_rssi_ok_sum_[S1] / (int32_t) this->diag_60min_mode_rssi_ok_n_[S1]);
  const int32_t s1_avg_drop_rssi = (this->diag_60min_mode_rssi_drop_n_[S1] == 0) ? 0 : (this->diag_60min_mode_rssi_drop_sum_[S1] / (int32_t) this->diag_60min_mode_rssi_drop_n_[S1]);
  const uint32_t s1_manch_drop = this->diag_60min_dropped_by_stage_[SB_S1_MANCHESTER];
  const uint32_t s1_manch_pct = (s1_total == 0) ? 0 : (s1_manch_drop * 100U) / s1_total;

  const uint32_t t1_sym_total = this->diag_60min_t1_symbols_total_;
  const uint32_t t1_sym_invalid = this->diag_60min_t1_symbols_invalid_;
  const uint32_t t1_sym_invalid_pct = (t1_sym_total == 0) ? 0 : (t1_sym_invalid * 100U) / t1_sym_total;
  const bool is_sx1276 = (this->radio != nullptr && strcmp(this->radio->get_name(), "SX1276") == 0);
  const int32_t ok_vs_drop_rssi_gap =
      (this->diag_60min_rssi_ok_n_ == 0 || this->diag_60min_rssi_drop_n_ == 0) ? 0 : (avg_ok_rssi - avg_drop_rssi);
  // payload_size_unknown and raw_drain_skipped_weak fire on the SAME event on
  // the SX126x path - the drain is skipped precisely because no length could be
  // derived and the signal was weak - so adding them counted every false start
  // twice. Measured 2026-09-02/03 on ten consecutive summaries from four boards:
  // the two were equal to the unit every time and the total was exactly double.
  // That matters because the hint below triggers at >= 40, i.e. it was really
  // firing at 20.
  //
  // max() rather than dropping one of them: on the SX1276 path they are NOT the
  // same event (raw_drain_skipped_weak stays 0 while probe_start_aborted carries
  // the count), and that case was already correct - 2905 = 522 + 76 + 69 + 2238.
  // Taking the larger of the pair keeps both drivers right and survives another
  // counter later overlapping the same way.
  const uint32_t diag_60min_rx_path_no_length = std::max(this->diag_60min_rx_path_.payload_size_unknown,
                                          this->diag_60min_rx_path_.raw_drain_skipped_weak);
  const uint32_t rx_false_start_like =
      this->diag_60min_rx_path_.preamble_read_failed + diag_60min_rx_path_no_length +
      this->diag_60min_rx_path_.weak_start_aborted + this->diag_60min_rx_path_.probe_start_aborted;
  const uint32_t raw_drain_recovery_pct =
      (this->diag_60min_rx_path_.raw_drain_attempted == 0)
          ? 0
          : (this->diag_60min_rx_path_.raw_drain_recovered * 100U) / this->diag_60min_rx_path_.raw_drain_attempted;

  const uint32_t reasons_sum =
      this->diag_60min_dropped_by_bucket_[DB_TOO_SHORT] +
      this->diag_60min_dropped_by_bucket_[DB_DECODE_FAILED] +
      this->diag_60min_dropped_by_bucket_[DB_DLL_CRC_FAILED] +
      this->diag_60min_dropped_by_bucket_[DB_UNKNOWN_PREAMBLE] +
      this->diag_60min_dropped_by_bucket_[DB_L_FIELD_INVALID] +
      this->diag_60min_dropped_by_bucket_[DB_UNKNOWN_LINK_MODE] +
      this->diag_60min_dropped_by_bucket_[DB_OTHER];
  const uint32_t reasons_sum_mismatch = (reasons_sum != this->diag_60min_dropped_) ? 1U : 0U;

  const char *hint_code = "OK";
  const char *hint_en = "looks good";
  const char *hint_pl = "wygląda dobrze";
  if (total == 0) {
    // Split by irq_fired: the receiver either never triggered at all, or it
    // triggered and nothing survived to the listen_mode filter. Those are two
    // completely different faults and used to look identical here. The count
    // itself is on the summary line above as irq=.
    if (this->diag_60min_rx_path_.irq_fired == 0) {
      hint_code = "NO_DATA";
      hint_en = "no packets and the receiver never triggered; check antenna, frequency and wiring";
      hint_pl = "brak ramek, a odbiornik ani razu się nie wyzwolił; sprawdź antenę, częstotliwość i połączenia";
    } else {
      hint_code = "RX_NO_MATCH";
      hint_en = "receiver triggered but nothing passed the filter - something IS transmitting; check listen_mode, min_preamble_bits and the meter's mode";
      hint_pl = "odbiornik się wyzwalał, ale nic nie przeszło filtru - coś NADAJE; sprawdź listen_mode, min_preamble_bits i tryb licznika";
    }
  } else {
    if (c1_total > 0 && c1_ok == 0 && c1_crc == c1_total) {
      if (c1_avg_drop_rssi <= -95) {
        hint_code = "C1_WEAK_SIGNAL";
        hint_en = "C1 frames fail DLL CRC at very low RSSI; improve antenna/placement";
        hint_pl = "C1: CRC DLL nie przechodzi przy bardzo niskim RSSI; popraw antenę/pozycję";
      } else {
        hint_code = "C1_INTERFERENCE_OR_RX";
        hint_en = "C1 frames fail DLL CRC despite decent RSSI; check interference/RX settings";
        hint_pl = "C1: CRC DLL nie przechodzi mimo niezłego RSSI; sprawdź zakłócenia/ustawienia RX";
      }
    } else if (c1_total > 0 && c1_crc >= 3 && c1_crc_pct >= 5 && c1_avg_ok_rssi >= -65 && c1_avg_drop_rssi >= -80) {
      // Needs a real share of failures, not one bad frame: a user's CC1101 with five strong
      // C1 meters (1 % CRC loss over 15 h) got this hint 58 times from single drops.
      hint_code = "C1_OVERLOAD_OR_MULTIPATH";
      hint_en = "C1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move antenna 0.5-2m, change polarization, or attenuate.";
      hint_pl = "C1: CRC pada mimo dobrego RSSI; możliwy przester odbiornika lub wielodrogowość. Odsuń antenę 0,5-2m, zmień polaryzację lub stłum sygnał.";
    } else if (s1_total > 0 && s1_ok == 0 && s1_crc == s1_total) {
      if (s1_avg_drop_rssi <= -95) {
        hint_code = "S1_WEAK_SIGNAL";
        hint_en = "S1 frames fail DLL CRC at very low RSSI; improve antenna/placement";
        hint_pl = "S1: CRC DLL nie przechodzi przy bardzo niskim RSSI; popraw antenę/pozycję";
      } else {
        hint_code = "S1_INTERFERENCE_OR_RX";
        hint_en = "S1 frames fail DLL CRC despite decent RSSI; check interference/RX settings";
        hint_pl = "S1: CRC DLL nie przechodzi mimo niezłego RSSI; sprawdź zakłócenia/ustawienia RX";
      }
    } else if (s1_total > 0 && s1_manch_pct >= 20) {
      // S-mode analogue of T1_SYMBOL_ERRORS: the 3-of-6 coding of T1 is
      // replaced by Manchester, so frames that die at the manchester stage are
      // the same class of symptom.
      hint_code = "S1_MANCHESTER_ERRORS";
      hint_en = "many S1 frames fail Manchester decoding; likely collisions, interference, or a receiver not locked to the 32.768 kbps S-mode timing";
      hint_pl = "wiele ramek S1 nie przechodzi dekodowania Manchester; możliwe kolizje, zakłócenia lub odbiornik niezsynchronizowany z timingiem S-mode 32,768 kbps";
    } else if (s1_total > 0 && s1_crc > 0 && s1_avg_ok_rssi >= -65 && s1_avg_drop_rssi >= -80) {
      hint_code = "S1_OVERLOAD_OR_MULTIPATH";
      hint_en = "S1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move antenna 0.5-2m, change polarization, or attenuate.";
      hint_pl = "S1: CRC pada mimo dobrego RSSI; możliwy przester odbiornika lub wielodrogowość. Odsuń antenę 0,5-2m, zmień polaryzację lub stłum sygnał.";
    } else if (t1_total > 0 && t1_crc > 0 && t1_avg_ok_rssi >= -65 && t1_avg_drop_rssi >= -80) {
      hint_code = "T1_OVERLOAD_OR_MULTIPATH";
      hint_en = "T1 CRC fails despite strong RSSI; possible receiver overload or multipath. Move/rotate antenna or attenuate.";
      hint_pl = "T1: CRC pada mimo dobrego RSSI; możliwy przester lub wielodrogowość. Przestaw/obróć antenę lub stłum sygnał.";
    } else if (is_sx1276 &&
               drop_pct >= 40 &&
               avg_drop_rssi <= -90 &&
               avg_ok_rssi >= -82 &&
               ok_vs_drop_rssi_gap >= 10 &&
               (rx_false_start_like >= 40 || this->diag_60min_rx_path_.raw_drain_attempted >= 20 || this->diag_60min_rx_path_.fifo_overrun > 0)) {
      hint_code = "SX1276_BUSY_ETHER";
      hint_en = "SX1276 is picking up many very weak/partial T1 starts while valid packets are much stronger; this looks like dense ether with distant or overlapping meters, not just a bad antenna.";
      hint_pl = "SX1276 łapie dużo bardzo słabych/częściowych startów T1, podczas gdy poprawne pakiety są znacznie silniejsze; to wygląda na gęsty eter z dalekimi lub nakładającymi się licznikami, a nie tylko złą antenę.";
    } else if (drop_pct >= 40 &&
               avg_drop_rssi <= -90 &&
               avg_ok_rssi >= -82 &&
               ok_vs_drop_rssi_gap >= 10) {
      hint_code = "BUSY_ETHER_WEAK_TRASH";
      hint_en = "many dropped packets are far weaker than valid ones; the receiver likely hears lots of distant or overlapping neighbor meters.";
      hint_pl = "wiele odrzuconych ramek jest dużo słabszych niż poprawne; odbiornik prawdopodobnie słyszy dużo dalekich lub nakładających się liczników sąsiadów.";
    } else if (drop_pct >= 60 && avg_drop_rssi <= -92 && (ok == 0 || avg_ok_rssi <= -86)) {
      hint_code = "WEAK_SIGNAL";
      hint_en = "many drops at very low RSSI and weak valid packets; improve antenna/placement";
      hint_pl = "dużo dropów przy bardzo niskim RSSI i słabych poprawnych pakietach; popraw antenę/pozycję";
    } else if (t1_total > 0 && t1_sym_total >= 200 && t1_sym_invalid_pct >= 5) {
      hint_code = "T1_SYMBOL_ERRORS";
      hint_en = "T1 has many invalid 3-of-6 symbols; likely collisions, interference, or bit errors";
      hint_pl = "T1: dużo błędnych symboli 3-of-6; możliwe kolizje, zakłócenia lub błędy bitów";
    } else if (t1_total > 0 && t1_crc_pct >= 10 && t1_sym_invalid_pct < 2) {
      hint_code = "T1_BITFLIPS";
      hint_en = "T1 mostly decodes but often fails DLL CRC; likely occasional bitflips";
      hint_pl = "T1: dekoduje się, ale często pada CRC DLL; możliwe sporadyczne bitflipy";
    } else if (is_sx1276 &&
               drop_pct >= 20 &&
               (this->diag_60min_rx_path_.preamble_read_failed >= 20 ||
                this->diag_60min_rx_path_.payload_size_unknown >= 10)) {
      hint_code = "SX1276_RX_NOISY";
      hint_en = "SX1276 sees many false starts or undecodable starts; RX frontend likely needs tuning";
      hint_pl = "SX1276 ma dużo fałszywych startów lub nieustalonych początków ramek; ścieżka RX wymaga strojenia";
    } else if (ok > 0 && drop_pct <= 10) {
      hint_code = "GOOD";
      hint_en = "RF link looks stable";
      hint_pl = "łącze radiowe wygląda stabilnie";
    } else if (ok == 0) {
      // Nothing in this window decoded. Whatever the cause, "looks good" is the
      // one answer that is certainly wrong - and that is what the default hint
      // used to say whenever no branch above matched. It matched nothing on S1,
      // where the C1/T1 branches cannot fire at all, and the generic weak-signal
      // branches need avg_drop_rssi <= -90, so a single CRC failure at -87 dBm
      // was reported as OK.
      hint_code = "ALL_DROPPED";
      hint_en = "frames arrive but none decode; check that listen_mode matches what the meters transmit, otherwise the signal is too weak or colliding";
      hint_pl = "ramki docierają, ale żadna się nie dekoduje; sprawdź czy listen_mode pasuje do tego, co nadają liczniki, w przeciwnym razie sygnał jest za słaby lub kolidujący";
    }
  }

  char fe_en[224];
  char fe_pl[224];
  if (this->front_end_hint_(this->diag_60min_rx_path_, this->diag_60min_strongest_, this->diag_60min_ok_, &hint_code,
                            fe_en, sizeof(fe_en), fe_pl, sizeof(fe_pl))) {
    hint_en = fe_en;
    hint_pl = fe_pl;
  }

  const int payload_len = snprintf(payload, sizeof(payload),
           "{"
           "\"event\":\"summary\"," 
           "\"interval_s\":%u,"
           "\"uptime_ms\":%lu,"
           "\"listen_mode\":\"%s\","
           "\"irq_fired\":%u,"
           "\"total\":%u,"
           "\"ok\":%u,"
           "\"truncated\":%u,"
           "\"dropped\":%u,"
           "\"crc_failed\":%u,"
           "\"crc_fail_pct\":%u,"
           "\"drop_pct\":%u,"
           "\"trunc_pct\":%u,"
           "\"avg_ok_rssi\":%d,"
           "\"avg_drop_rssi\":%d,"
           "\"t1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d,"
             "\"sym_total\":%u,\"sym_invalid\":%u,\"sym_invalid_pct\":%u"
           "},"
           "\"c1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d"
           "},"
           "\"s1\":{"
             "\"total\":%u,\"ok\":%u,\"dropped\":%u,\"per_pct\":%u,"
             "\"crc_failed\":%u,\"crc_pct\":%u,\"avg_ok_rssi\":%d,\"avg_drop_rssi\":%d,"
             "\"manchester_drop\":%u,\"manchester_pct\":%u"
           "},"
           "\"dropped_by_reason\":{"
             "\"too_short\":%u,"
             "\"decode_failed\":%u,"
             "\"dll_crc_failed\":%u,"
             "\"unknown_preamble\":%u,"
             "\"l_field_invalid\":%u,"
             "\"unknown_link_mode\":%u,"
             "\"other\":%u"
           "},"
           "\"dropped_by_stage\":{"
             "\"precheck\":%u,"
             "\"t1_decode3of6\":%u,"
             "\"t1_l_field\":%u,"
             "\"t1_length_check\":%u,"
             "\"c1_precheck\":%u,"
             "\"c1_preamble\":%u,"
             "\"c1_suffix\":%u,"
             "\"c1_l_field\":%u,"
             "\"c1_length_check\":%u,"
             "\"s1_precheck\":%u,"
             "\"s1_manchester\":%u,"
             "\"s1_l_field\":%u,"
             "\"s1_length_check\":%u,"
             "\"dll_crc_first\":%u,"
             "\"dll_crc_mid\":%u,"
             "\"dll_crc_final\":%u,"
             "\"dll_crc_b1\":%u,"
             "\"dll_crc_b2\":%u,"
             "\"link_mode\":%u,"
             "\"other\":%u"
           "},"
           "\"rx_path\":{"
             "\"irq_fired\":%u,"
             "\"irq_start\":{\"t1\":%u,\"c1a\":%u,\"c1b\":%u,\"c_other\":%u,\"s1\":%u,\"no_data\":%u},"
             "\"stale_wakeups_cleared\":%u,"
             "\"irq_timeout\":%u,"
             "\"preamble_read_failed\":%u,"
             "\"preamble_retry_recovered\":%u,"
             "\"t1_header_read_failed\":%u,"
             "\"payload_size_unknown\":%u,"
             "\"raw_drain_attempted\":%u,"
             "\"raw_drain_recovered\":%u,"
             "\"raw_drain_recovery_pct\":%u,"
             "\"raw_drain_bytes\":%u,"
             "\"payload_read_failed\":%u,"
             "\"queue_send_failed\":%u,"
             "\"fifo_overrun\":%u,"
             "\"weak_start_aborted\":%u,"
             "\"probe_start_aborted\":%u,"
             "\"raw_drain_skipped_weak\":%u,"
             "\"false_start_like\":%u,"
             "\"probe_abort_rssi\":{\"gt70\":%u,\"70_79\":%u,\"80_89\":%u,\"90_99\":%u,\"lt100\":%u},"
             "\"weak_abort_rssi\":{\"gt70\":%u,\"70_79\":%u,\"80_89\":%u,\"90_99\":%u,\"lt100\":%u}"
           "},"
           "\"reasons_sum\":%u,"
           "\"reasons_sum_mismatch\":%u,"
           "\"hint_code\":\"%s\","
           "\"hint_en\":\"%s\",\"hint_pl\":\"%s\""
           "}",
           (unsigned) interval_s,
           (unsigned long) now_ms,
           listen_mode,
           (unsigned) this->diag_60min_rx_path_.irq_fired,
           (unsigned) total,
           (unsigned) this->diag_60min_ok_,
           (unsigned) this->diag_60min_truncated_,
           (unsigned) this->diag_60min_dropped_,
           (unsigned) crc_failed,
           (unsigned) crc_fail_pct,
           (unsigned) drop_pct,
           (unsigned) trunc_pct,
           (int) avg_ok_rssi,
           (int) avg_drop_rssi,
           (unsigned) t1_total,
           (unsigned) t1_ok,
           (unsigned) t1_drop,
           (unsigned) t1_per_pct,
           (unsigned) t1_crc,
           (unsigned) t1_crc_pct,
           (int) t1_avg_ok_rssi,
           (int) t1_avg_drop_rssi,
           (unsigned) t1_sym_total,
           (unsigned) t1_sym_invalid,
           (unsigned) t1_sym_invalid_pct,
           (unsigned) c1_total,
           (unsigned) c1_ok,
           (unsigned) c1_drop,
           (unsigned) c1_per_pct,
           (unsigned) c1_crc,
           (unsigned) c1_crc_pct,
           (int) c1_avg_ok_rssi,
           (int) c1_avg_drop_rssi,
           (unsigned) s1_total,
           (unsigned) s1_ok,
           (unsigned) s1_drop,
           (unsigned) s1_per_pct,
           (unsigned) s1_crc,
           (unsigned) s1_crc_pct,
           (int) s1_avg_ok_rssi,
           (int) s1_avg_drop_rssi,
           (unsigned) s1_manch_drop,
           (unsigned) s1_manch_pct,
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_TOO_SHORT],
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_DECODE_FAILED],
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_DLL_CRC_FAILED],
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_UNKNOWN_PREAMBLE],
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_L_FIELD_INVALID],
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_UNKNOWN_LINK_MODE],
           (unsigned) this->diag_60min_dropped_by_bucket_[DB_OTHER],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_PRECHECK],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_T1_DECODE3OF6],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_T1_L_FIELD],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_T1_LENGTH_CHECK],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_C1_PRECHECK],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_C1_PREAMBLE],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_C1_SUFFIX],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_C1_L_FIELD],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_C1_LENGTH_CHECK],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_S1_PRECHECK],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_S1_MANCHESTER],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_S1_L_FIELD],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_S1_LENGTH_CHECK],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_DLL_CRC_FIRST],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_DLL_CRC_MID],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_DLL_CRC_FINAL],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_DLL_CRC_B1],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_DLL_CRC_B2],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_LINK_MODE],
           (unsigned) this->diag_60min_dropped_by_stage_[SB_OTHER],
           (unsigned) this->diag_60min_rx_path_.irq_fired,
           (unsigned) this->diag_60min_rx_path_.irq_start_t1,
           (unsigned) this->diag_60min_rx_path_.irq_start_c1a,
           (unsigned) this->diag_60min_rx_path_.irq_start_c1b,
           (unsigned) this->diag_60min_rx_path_.irq_start_c_other,
           (unsigned) this->diag_60min_rx_path_.irq_start_s1,
           (unsigned) this->diag_60min_rx_path_.irq_start_no_data,
           (unsigned) this->diag_60min_rx_path_.stale_wakeups_cleared,
           (unsigned) this->diag_60min_rx_path_.irq_timeout,
           (unsigned) this->diag_60min_rx_path_.preamble_read_failed,
           (unsigned) this->diag_60min_rx_path_.preamble_retry_recovered,
           (unsigned) this->diag_60min_rx_path_.t1_header_read_failed,
           (unsigned) this->diag_60min_rx_path_.payload_size_unknown,
           (unsigned) this->diag_60min_rx_path_.raw_drain_attempted,
           (unsigned) this->diag_60min_rx_path_.raw_drain_recovered,
           (unsigned) raw_drain_recovery_pct,
           (unsigned) this->diag_60min_rx_path_.raw_drain_bytes,
           (unsigned) this->diag_60min_rx_path_.payload_read_failed,
           (unsigned) this->diag_60min_rx_path_.queue_send_failed,
           (unsigned) this->diag_60min_rx_path_.fifo_overrun,
           (unsigned) this->diag_60min_rx_path_.weak_start_aborted,
           (unsigned) this->diag_60min_rx_path_.probe_start_aborted,
           (unsigned) this->diag_60min_rx_path_.raw_drain_skipped_weak,
           (unsigned) rx_false_start_like,
           // probe_abort_rssi buckets
           (unsigned) this->diag_60min_rx_path_.probe_abort_rssi[0],
           (unsigned) this->diag_60min_rx_path_.probe_abort_rssi[1],
           (unsigned) this->diag_60min_rx_path_.probe_abort_rssi[2],
           (unsigned) this->diag_60min_rx_path_.probe_abort_rssi[3],
           (unsigned) this->diag_60min_rx_path_.probe_abort_rssi[4],
           // weak_abort_rssi buckets
           (unsigned) this->diag_60min_rx_path_.weak_abort_rssi[0],
           (unsigned) this->diag_60min_rx_path_.weak_abort_rssi[1],
           (unsigned) this->diag_60min_rx_path_.weak_abort_rssi[2],
           (unsigned) this->diag_60min_rx_path_.weak_abort_rssi[3],
           (unsigned) this->diag_60min_rx_path_.weak_abort_rssi[4],
           (unsigned) reasons_sum,
           (unsigned) reasons_sum_mismatch,
           hint_code,
           hint_en,
           hint_pl);

  if (payload_len < 0 || (size_t) payload_len >= sizeof(payload)) {
    ESP_LOGW(TAG, "DIAG summary payload truncated (%d of %u bytes); published JSON is incomplete",
             payload_len, (unsigned) sizeof(payload));
  }

  const std::string summary_topic = this->diag_summary_60min_topic_();
  mqtt->publish(summary_topic, std::string(payload), this->diag_qos_, false);
  ESP_LOGI(TAG, LOG_TR("DIAG 60min summary: ", "Podsumowanie diag 60min: ") "topic=%s interval=%us uptime_ms=%lu listen_mode=%s irq=%u total=%u ok=%u truncated=%u dropped=%u crc_failed=%u",
           summary_topic.c_str(), (unsigned) interval_s, (unsigned long) now_ms, listen_mode,
           (unsigned) this->diag_60min_rx_path_.irq_fired,
           (unsigned) total, (unsigned) this->diag_60min_ok_,
           (unsigned) this->diag_60min_truncated_, (unsigned) this->diag_60min_dropped_, (unsigned) crc_failed);
  // The split of irq= by what each trigger started on: `dev` only since
  // 2026-09-28 - it made the line too long to read, and rx_path.irq_start in
  // the JSON carries the same numbers in every mode.
  if (this->diag_verbose_) {
    ESP_LOGI(TAG, "irq_start: t1=%u c1a=%u c1b=%u c_other=%u s1=%u no_data=%u",
             (unsigned) this->diag_60min_rx_path_.irq_start_t1, (unsigned) this->diag_60min_rx_path_.irq_start_c1a, (unsigned) this->diag_60min_rx_path_.irq_start_c1b,
             (unsigned) this->diag_60min_rx_path_.irq_start_c_other, (unsigned) this->diag_60min_rx_path_.irq_start_s1, (unsigned) this->diag_60min_rx_path_.irq_start_no_data);
  }

  if (std::strcmp(hint_code, "OK") == 0 || std::strcmp(hint_code, "GOOD") == 0) {
    ESP_LOGI(TAG, "DIAG hint: %s | %s", hint_code, LOG_TR(hint_en, hint_pl));
  } else {
    ESP_LOGW(TAG, "DIAG hint: %s | %s", hint_code, LOG_TR(hint_en, hint_pl));
  }

  // Publish snapshot of all highlight meters alongside this summary (read-only, no window reset).
  if (this->diag_publish_summary_highlight_meters_ && !this->highlight_meter_stats_.empty()) {
    for (auto &kv : this->highlight_meter_stats_) {
      const uint64_t key = kv.first; // (raw A-field value << 8) | link mode
      MeterStats &st = kv.second;
      const uint8_t mode_byte = key & 0xFF;
      // Only the mode is recoverable from the key. Rendering the upper bits as
      // a decimal ID yields a number belonging to no meter.
      const char *id_str = (st.id_str[0] != '\0') ? st.id_str : "????????";
      const char *mode_str = (mode_byte == (uint8_t) LinkMode::C1) ? "C1" : ((mode_byte == (uint8_t) LinkMode::S1) ? "S1" : "T1");
      const uint32_t st_elapsed_s = elapsed / 1000U;
      this->publish_meter_window_for_("summary_60min", st_elapsed_s, id_str, mode_str, st,
                                      st.count_window_60min, st.rssi_sum_window_60min,
                                      st.rssi_n_window_60min, st.interval_sum_window_60min_ms,
                                      st.interval_n_window_60min,
                                      false, false);
    }
    // Publish batch BEFORE resetting 60min counters — batch reads the same fields.
    this->publish_meter_window_batch_("summary_60min", elapsed / 1000U, now_ms);
    // Reset 60min window after publish — only here, never in 15min summary.
    for (auto &kv2 : this->highlight_meter_stats_) {
      MeterStats &st2 = kv2.second;
      st2.count_window_60min = 0;
      st2.rssi_sum_window_60min = 0;
      st2.rssi_n_window_60min = 0;
      st2.interval_sum_window_60min_ms = 0;
      st2.interval_n_window_60min = 0;
    }
  }

  this->diag_60min_total_ = 0;
  this->diag_60min_ok_ = 0;
  this->diag_60min_truncated_ = 0;
  this->diag_60min_dropped_ = 0;
  this->diag_60min_dropped_by_bucket_.fill(0);
  this->diag_60min_dropped_by_stage_.fill(0);
  this->diag_60min_rssi_ok_sum_ = 0;
  this->diag_60min_rssi_ok_n_ = 0;
  this->diag_60min_rssi_drop_sum_ = 0;
  this->diag_60min_rssi_drop_n_ = 0;
  this->diag_60min_mode_total_.fill(0);
  this->diag_60min_mode_ok_.fill(0);
  this->diag_60min_mode_dropped_.fill(0);
  this->diag_60min_mode_crc_failed_.fill(0);
  this->diag_60min_mode_rssi_ok_sum_.fill(0);
  this->diag_60min_mode_rssi_ok_n_.fill(0);
  this->diag_60min_mode_rssi_drop_sum_.fill(0);
  this->diag_60min_mode_rssi_drop_n_.fill(0);
  this->diag_60min_t1_symbols_total_ = 0;
  this->diag_60min_t1_symbols_invalid_ = 0;
  this->diag_60min_rx_path_ = {};
  this->diag_60min_strongest_ = {};
}

}  // namespace wmbus_radio
}  // namespace esphome
