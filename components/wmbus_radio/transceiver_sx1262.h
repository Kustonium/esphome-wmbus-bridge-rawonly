// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "transceiver.h"
#include "runtime_settings.h"
#include "esphome/core/hal.h"

#include <array>
#include <vector>

namespace esphome {
namespace wmbus_radio {

// Datasheet (SX1261/2 Rev 2.2): Rx gain control
// Reg 0x08AC: 0x94 power saving, 0x96 boosted
enum SX1262RxGain : uint8_t {
  POWER_SAVING = 0,
  BOOSTED = 1,
};

// T1 receiver bandwidth. C1 and S1 are NOT affected: their 234.3 kHz is a
// measured optimum (three-point sweep, 2026-08-01, see set_rf_params_) and
// stays pinned.
//
// T1 never got that treatment - 312.0 kHz is an inherited default, not a
// measurement. It is 25% wider than the 250 kHz the SX1276 uses for the same
// mode, which costs about 1.2 dB of noise for nothing if the signal fits in
// the narrower window. This enum exists to settle that on hardware rather
// than by argument, with two SX1262 boards running side by side.
// How many preamble bits the radio must see before it starts a reception.
// Hardcoded to 8 upstream and here until 2026-09-01. Higher values reject
// noise triggers but also refuse frames whose preamble is chewed up by it -
// the trade sits exactly where the marginal meters live, so it is a YAML
// option rather than a constant. Values are the SetPacketParams field.
enum SX1262PreambleDetector : uint8_t {
  PREAMBLE_DETECT_OFF = 0x00,  // detector disabled
  PREAMBLE_DETECT_8  = 0x04,
  PREAMBLE_DETECT_16 = 0x05,
  PREAMBLE_DETECT_24 = 0x06,
  PREAMBLE_DETECT_32 = 0x07,
};

enum SX1262T1RxBandwidth : uint8_t {
  T1_BW_312 = 0,  // the inherited value, default until 2026-11-15
  T1_BW_234 = 1,  // default: measured better for T1 and C1, roughly the SX1276 window
  T1_BW_156 = 2,  // deliberately too narrow; the losing end of the S1 sweep
};

// Datasheet (SX1261/2 Rev 2.2, section 13.3.6): SetDIO3AsTCXOCtrl tcxoVoltage
// byte. This value was hardcoded to 3.0V until 2026-08-26. Correction
// 2026-09-28: the Heltec V4.2 and V4-R8 schematics both show a 32 MHz TCXO
// powered from DIO3 (the examples run has_tcxo: true), and Heltec's own
// driver sets it to 1.8V with a 5 ms start-up - so 3.0V was applied to them
// all along, not skipped. It became visibly wrong when a board showed up whose TCXO wants 1.8V
// (LilyGO T-Beam v1.2, per Meshtastic's own variant.h and confirmed against
// this datasheet table): DIO3 is a REGULATED supply out of the SX1262 itself,
// so feeding a 1.8V-rated TCXO a 3.0V rail is a 67% overvoltage on real
// hardware, not a rounding error.
enum SX1262TcxoVoltage : uint8_t {
  SX1262_TCXO_1_6V = 0x00,
  SX1262_TCXO_1_7V = 0x01,
  SX1262_TCXO_1_8V = 0x02,
  SX1262_TCXO_2_2V = 0x03,
  SX1262_TCXO_2_4V = 0x04,
  SX1262_TCXO_2_7V = 0x05,
  SX1262_TCXO_3_0V = 0x06,  // default: matches the value every existing board used
  SX1262_TCXO_3_3V = 0x07,
};

class SX1262 : public RadioTransceiver {
 public:
  SX1262() { this->irq_edge_ = gpio::INTERRUPT_RISING_EDGE; }

  // RX gain (BOOSTED/POWER_SAVING)
  void set_rx_gain(SX1262RxGain gain) {
    this->rx_gain_ = gain;
    this->rx_gain_opt_.set_yaml(gain == POWER_SAVING ? 1 : 0);
  }

  // T1 receiver bandwidth only; C1/S1 stay at their measured 234.3 kHz.
  void set_t1_rx_bandwidth(SX1262T1RxBandwidth bw) { this->t1_rx_bandwidth_ = bw; }
  void set_preamble_detector(SX1262PreambleDetector d) { this->preamble_detector_ = d; }

  // SX1262 tuning / board helpers (set from YAML via __init__.py)
  void set_frequency_mhz(float frequency_mhz) {
    this->configured_frequency_hz_ = (uint32_t) (frequency_mhz * 1000000.0f + 0.5f);
  }
  void set_dio2_rf_switch(bool v) { this->dio2_rf_switch_ = v; }
  void set_has_tcxo(bool v) { this->has_tcxo_ = v; }
  void set_tcxo_voltage(SX1262TcxoVoltage v) { this->tcxo_voltage_ = v; }
  // Start-up time the chip waits for the TCXO after powering it through DIO3
  // (SetDIO3AsTcxoCtrl timeout). 1 ms was the fixed value until 2026-09-28;
  // Heltec's driver uses 5 ms for the V4 boards.
  void set_tcxo_startup_ms(uint8_t ms) { this->tcxo_startup_ms_ = ms; }

  // Enable Semtech AN1200.53 long GFSK RX path.
  // This bypasses the 255-byte internal data-buffer limitation by streaming
  // from the radio buffer while RX is still running (rxAddrPtr wrap + RxTxPldLen).
  // Useful for WMBus T-mode where 3-of-6 expands telegrams beyond 255 raw bytes.
  void set_long_gfsk_packets(bool v) {
    this->long_gfsk_packets_ = v;
    this->long_gfsk_opt_.set_yaml(v ? 1 : 0);
  }
  // rx_gain and long_gfsk_packets can also be switched from the add-on.
  std::vector<std::string> runtime_setting_keys() override;
  std::string runtime_settings_json() override;
  int set_runtime_setting(const std::string &key, const std::string &value) override;
  void patch_config_report(std::vector<std::string> &lines) override;
  void set_stream_poll_ms(uint8_t v) { this->stream_poll_ms_ = v; }
  void set_stream_quiet_ms(uint8_t v) { this->stream_quiet_ms_ = v; }
  void set_force_long_stream(bool v) { this->force_long_stream_ = v; }
  void set_use_dcdc(bool v) { this->use_dcdc_ = v; }
  // FIFO path: SetPacketParams fixes the payload at 255 bytes.
  size_t fixed_capture_limit() const override { return this->long_gfsk_packets_ ? 0 : 255; }

  // Optional: clear latched device errors on boot (and capture before/after).
  void set_clear_device_errors_on_boot(bool v) { this->clear_device_errors_on_boot_ = v; }
  bool get_boot_device_errors(uint16_t &before, uint16_t &after) const override {
    if (!this->boot_dev_err_valid_) return false;
    before = this->boot_dev_err_before_;
    after = this->boot_dev_err_after_;
    return true;
  }

  // Optional Heltec V4 front-end (FEM/LNA/PA). If configured, we force RX path.
  // The third pin is NOT the same FEM signal on both boards: on the V4.2
  // (GC1109) GPIO46 is CPS and CTX comes from DIO2; on the V4-R8 (KCT8103L)
  // GPIO5 is CTX and DIO2 drives CPS. Held low, both give "receive with LNA".
  void set_fem_ctrl_pin(InternalGPIOPin *pin) { this->fem_ctrl_pin_ = pin; }
  void set_fem_en_pin(InternalGPIOPin *pin) { this->fem_en_pin_ = pin; }
  void set_fem_pa_pin(InternalGPIOPin *pin) { this->fem_pa_pin_ = pin; }

  // Optional external gate of the module's internal RF switch, held high for as
  // long as the radio is in use. Distinct from dio2_rf_switch: DIO2 selects the
  // TX/RX direction, this enables the switch at all. See setup() for why a board
  // that needs it is unusable without it.
  void set_rf_sw_pin(InternalGPIOPin *pin) { this->rf_sw_pin_ = pin; }

  void setup() override;
  void restart_rx() override;
  optional<uint8_t> read() override;
  int8_t get_rssi() override;
  bool read_channel_rssi_dbm(int8_t *out) override;
  uint32_t spectrum_begin() override;
  void spectrum_tune(uint32_t freq_hz) override;
  bool spectrum_read(float *dbm) override;
  void spectrum_end() override;
  bool take_rssi_diag(RssiDiag &out) override;
  const char *get_name() override;
  // Prints the boot snapshot only. Must not touch SPI: it runs in the main task
  // in parallel with radio_recv (see capture_boot_status_()).
  void log_reg_status() override;
  void dump_debug_status(const char *reason) override;

 protected:
  void wait_while_busy_();
  void cmd_write_(uint8_t cmd, std::initializer_list<uint8_t> args);
  void cmd_read_(uint8_t cmd, std::initializer_list<uint8_t> args, uint8_t *out, size_t out_len);
  void write_register_(uint16_t addr, std::initializer_list<uint8_t> data);

  // Register helpers
  uint8_t read_register8_(uint16_t addr);
  static constexpr size_t CANDIDATE_REGISTER_COUNT = 160;
  void capture_candidate_registers_(std::array<uint8_t, CANDIDATE_REGISTER_COUNT> &snapshot);
  void log_candidate_registers_(const char *stage,
                                const std::array<uint8_t, CANDIDATE_REGISTER_COUNT> &snapshot);
  uint16_t get_irq_status_();
  // Boot snapshot, read once at the end of setup() (before radio_recv exists).
  void capture_boot_status_();

  // Raw SX126x status byte (GetStatus). Chip mode lives in bits 6:4 and is the
  // SX126x answer to "is the receiver actually running": cmd_read_() discards
  // this byte as protocol overhead, so it needs its own transaction.
  uint8_t get_status_();
  void read_buffer_(uint8_t offset, uint8_t *out, size_t out_len);

  // Instantaneous RSSI. Only valid while the frame is still being transmitted;
  // after the frame it reads the noise floor.
  int8_t read_rssi_inst_dbm_();

  // Raw RssiSync / RssiAvg from GetPacketStatus (0 = never latched).
  void read_packet_status_rssi_(uint8_t &raw_sync, uint8_t &raw_avg);

  std::array<uint8_t, CANDIDATE_REGISTER_COUNT> reset_register_snapshot_{};
  bool reset_register_snapshot_valid_{false};
  std::array<uint8_t, CANDIDATE_REGISTER_COUNT> configured_register_snapshot_{};
  bool boot_status_valid_{false};
  uint8_t boot_reg_rx_gain_{0}, boot_reg_sync0_{0}, boot_reg_sync1_{0}, boot_reg_sync2_{0};
  uint8_t boot_agc_cal_h_{0}, boot_agc_cal_l_{0};
  uint8_t boot_agc_tune12_{0}, boot_agc_tune34_{0}, boot_agc_tune56_{0}, boot_agc_tune78_{0};
  uint8_t boot_agc_tune910_{0}, boot_agc_tune1112_{0}, boot_agc_tune13_{0}, boot_agc_first_{0};

  // Which of the two receive paths produced a frame. Doubles as the index into
  // rssi_diag_reported_, so the values must stay 0/1.
  enum class RxPath : uint8_t { FIFO = 0, STREAM = 1 };

  // Diagnostic: note which source the frame's RSSI came from, for Radio::loop()
  // to report. Called from the receiver task; must not log at INFO itself.
  void record_rssi_diag_(RxPath path, uint8_t raw_sync, uint8_t raw_avg, int8_t inflight,
                         uint16_t trigger_irq = 0, const char *exit_reason = "n/a");

  void set_rf_frequency_(uint32_t freq_hz);
  // SetModulationParams + SetPacketParams for frame reception. setup() works
  // the three values below out; the spectrum scanner sends them again at its end.
  void send_gfsk_params_();
  // Gain, TCXO, calibration, frequency, modulation, interrupts, sync word.
  void configure_chip_(bool boot);
  // Sets the chip up again when it was reset while running.
  void restore_config_if_reset_();
  uint32_t chip_reset_count_{0};
  void set_sync_word_(uint8_t sync2);
  void set_s1_sync_word_();

  // Diagnostic: search the captured stream for the chip offset at which a valid
  // L+C actually sits, and report how clean the frame is from there. Answers
  // whether capture_rx_stream_() starts where s1_expected_raw_len_() assumes.
  void log_s1_frame_start_(const std::vector<uint8_t> &raw);

  bool has_rx_done_();
  bool load_rx_buffer_();

  // Long GFSK reception (Semtech AN1200.53)
  bool capture_rx_stream_(uint16_t trigger_irq);

  // Adaptive long-packet mode:
  // long_gfsk_packets=false -> always use fast normal FIFO/RX_DONE path.
  // long_gfsk_packets=true  -> still use fast normal path by default; if a packet
  // reaches the SX126x FIFO edge (>=250 B), enable long-stream reception for a
  // short hold window so subsequent long frames can exceed the 255-byte FIFO limit.
  bool long_stream_active_() const;
  void configure_irq_params_();


  // Config
  uint32_t configured_frequency_hz_{868950000UL};
  bool dio2_rf_switch_{true};
  bool has_tcxo_{false};
  SX1262RxGain rx_gain_{BOOSTED};
  runtime_settings::Option rx_gain_opt_{"rx_gain", "wmbus_radio.sx1262_rx_gain", {"boosted", "power_saving"}};
  runtime_settings::Option long_gfsk_opt_{"long_gfsk_packets", "wmbus_radio.sx1262_long_gfsk", {"false", "true"}};
  SX1262T1RxBandwidth t1_rx_bandwidth_{T1_BW_234};
  SX1262PreambleDetector preamble_detector_{PREAMBLE_DETECT_16};
  SX1262TcxoVoltage tcxo_voltage_{SX1262_TCXO_3_0V};
  uint8_t tcxo_startup_ms_{1};
  // Set when capture_rx_stream_() ends RX itself (it always sends SetStandby),
  // cleared when restart_rx() arms again. Lets the failed-read dump tell a
  // standby the driver chose from a receiver that dropped out on its own.
  bool rx_stopped_by_capture_{false};
  const char *last_capture_exit_{"none"};
  bool long_gfsk_packets_{false};
  // Stream path options, see sx1262_stream_poll_ms in __init__.py.
  uint8_t stream_poll_ms_{15};
  uint8_t stream_quiet_ms_{0};
  bool force_long_stream_{false};
  // Bench option, see sx1262_regulator in __init__.py. false = LDO (reset default).
  bool use_dcdc_{false};
  bool clear_device_errors_on_boot_{false};

  // Adaptive long-stream hold. Only meaningful when long_gfsk_packets_ is true.
  uint32_t long_stream_hold_until_ms_{0};

  // Captured SX126x device errors (best-effort)
  bool boot_dev_err_valid_{false};
  uint16_t boot_dev_err_before_{0};
  uint16_t boot_dev_err_after_{0};

  // Optional FEM pins
  InternalGPIOPin *fem_ctrl_pin_{nullptr};
  InternalGPIOPin *fem_en_pin_{nullptr};
  InternalGPIOPin *fem_pa_pin_{nullptr};

  // Optional external RF switch gate (Wio-SX1262 pin 1, RF_SW).
  InternalGPIOPin *rf_sw_pin_{nullptr};

  // SetModulationParams of frame reception: bitrate and deviation in chip units,
  // bandwidth code. Set in setup(), sent by send_gfsk_params_().
  uint32_t rx_br_{0};
  uint32_t rx_fdev_{0};
  uint8_t rx_bw_{0};

  // wait_while_busy_() looks at BUSY every 5 us first instead of sleeping 1 ms:
  // while scanning, and between the end of a frame and the next SetRx (the
  // receiver is deaf there). Never while a frame is being streamed.
  bool busy_fast_{false};
  struct FastBusy {
    explicit FastBusy(bool &flag) : flag(flag), before(flag) { flag = true; }
    ~FastBusy() { this->flag = this->before; }
    bool &flag;
    bool before;
  };
  int64_t spectrum_rx_us_{0};    // when the receiver was started at this point

  std::vector<uint8_t> rx_buffer_{};
  size_t rx_idx_{0};
  size_t rx_len_{0};
  bool rx_loaded_{false};

  // Packet RSSI captured while the frame was on air (or latched at sync-word
  // detection). In long-GFSK mode we stop RX (standby) after capture, so
  // GetPacketStatus may return zeros later. Cache it here.
  // -127 = not measured for this frame; rf_runtime.cpp ignores anything <= -126.
  int8_t last_rssi_dbm_{-127};

  // Mailbox handing the RSSI provenance of the first frame on each receive path
  // to the main task, which is the only one that can log it. Written by the
  // receiver task, drained by take_rssi_diag() from Radio::loop().
  //
  // One slot per path, indexed by RxPath. A single shared slot loses reports:
  // the receiver task can take both paths within one Radio::loop() iteration,
  // and the second snapshot then overwrites the first before anything reads it.
  RssiDiag rssi_diag_[2]{};
  bool rssi_diag_pending_[2]{};
  bool rssi_diag_reported_[2]{};
};

}  // namespace wmbus_radio
}  // namespace esphome
