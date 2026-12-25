// SPDX-License-Identifier: GPL-3.0-or-later
#include "transceiver_cc1101.h"
#include "runtime_settings.h"
#include "cc1101_rx_control.h"
#include "log_lang.h"

#include "esphome/core/log.h"
#include "esphome/core/helpers.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>

namespace esphome {
namespace wmbus_radio {
static const char *TAG = "CC1101";

// CC1101 command strobes
static constexpr uint8_t CC1101_SRES  = 0x30;
static constexpr uint8_t CC1101_SCAL  = 0x33;
static constexpr uint8_t CC1101_SRX   = 0x34;
static constexpr uint8_t CC1101_SIDLE = 0x36;
static constexpr uint8_t CC1101_SFRX  = 0x3A;
static constexpr uint8_t CC1101_SNOP  = 0x3D;

// CHIP_RDYn is bit 7 of the status byte the CC1101 returns on SO in response to
// every header byte. TI SWRS061I section 10.1: it stays high until power and the
// crystal have stabilised, and "must go low before the first positive edge of
// SCLK". We cannot inspect it before sending the header - that would need the
// MISO pin, which the ESPHome SPI bus does not expose - but it comes back in a
// byte we already receive and used to discard. A header answered with
// CHIP_RDYn=1 means the chip was not listening, so the write did not land.
static constexpr uint8_t CC1101_CHIP_RDYN = 0x80;
// Writes are idempotent, so repeating one is free. Reads are NOT repeated:
// re-reading the RX FIFO would consume bytes that are gone for good.
static constexpr uint8_t CC1101_WRITE_RETRIES = 5;
static constexpr uint32_t CC1101_RETRY_GAP_US = 200;
static constexpr uint32_t CC1101_CHIP_READY_TIMEOUT_US = 10000;
// Read-back verification of the boot profile. Runs once per boot, so the extra
// transaction per register costs nothing that matters.
static constexpr uint8_t CC1101_VERIFY_RETRIES = 3;

static inline bool chip_ready_(uint8_t status) { return (status & CC1101_CHIP_RDYN) == 0; }

// CC1101 configuration registers
static constexpr uint8_t REG_IOCFG2   = 0x00;
static constexpr uint8_t REG_IOCFG1   = 0x01;
static constexpr uint8_t REG_IOCFG0   = 0x02;
static constexpr uint8_t REG_FIFOTHR  = 0x03;
static constexpr uint8_t REG_SYNC1    = 0x04;
static constexpr uint8_t REG_SYNC0    = 0x05;
static constexpr uint8_t REG_PKTLEN   = 0x06;
static constexpr uint8_t REG_PKTCTRL1 = 0x07;
static constexpr uint8_t REG_PKTCTRL0 = 0x08;
static constexpr uint8_t REG_ADDR     = 0x09;
static constexpr uint8_t REG_CHANNR   = 0x0A;
static constexpr uint8_t REG_FSCTRL1  = 0x0B;
static constexpr uint8_t REG_FSCTRL0  = 0x0C;
static constexpr uint8_t REG_FREQ2    = 0x0D;
static constexpr uint8_t REG_FREQ1    = 0x0E;
static constexpr uint8_t REG_FREQ0    = 0x0F;
static constexpr uint8_t REG_MDMCFG4  = 0x10;
static constexpr uint8_t REG_MDMCFG3  = 0x11;
static constexpr uint8_t REG_MDMCFG2  = 0x12;
static constexpr uint8_t REG_MDMCFG1  = 0x13;
static constexpr uint8_t REG_MDMCFG0  = 0x14;
static constexpr uint8_t REG_DEVIATN  = 0x15;
static constexpr uint8_t REG_MCSM2    = 0x16;
static constexpr uint8_t REG_MCSM1    = 0x17;
static constexpr uint8_t REG_MCSM0    = 0x18;
static constexpr uint8_t REG_FOCCFG   = 0x19;
static constexpr uint8_t REG_BSCFG    = 0x1A;
static constexpr uint8_t REG_AGCCTRL2 = 0x1B;
static constexpr uint8_t REG_AGCCTRL1 = 0x1C;
static constexpr uint8_t REG_AGCCTRL0 = 0x1D;
static constexpr uint8_t REG_WOREVT1  = 0x1E;
static constexpr uint8_t REG_WOREVT0  = 0x1F;
static constexpr uint8_t REG_WORCTRL  = 0x20;
static constexpr uint8_t REG_FREND1   = 0x21;
static constexpr uint8_t REG_FREND0   = 0x22;
static constexpr uint8_t REG_FSCAL3   = 0x23;
static constexpr uint8_t REG_FSCAL2   = 0x24;
static constexpr uint8_t REG_FSCAL1   = 0x25;
static constexpr uint8_t REG_FSCAL0   = 0x26;
static constexpr uint8_t REG_RCCTRL1  = 0x27;
static constexpr uint8_t REG_RCCTRL0  = 0x28;
static constexpr uint8_t REG_FSTEST   = 0x29;
static constexpr uint8_t REG_PTEST    = 0x2A;
static constexpr uint8_t REG_AGCTEST  = 0x2B;
static constexpr uint8_t REG_TEST2    = 0x2C;
static constexpr uint8_t REG_TEST1    = 0x2D;
static constexpr uint8_t REG_TEST0    = 0x2E;

// CC1101 status registers
static constexpr uint8_t REG_PARTNUM  = 0x30;
static constexpr uint8_t REG_VERSION  = 0x31;
static constexpr uint8_t REG_FREQEST  = 0x32;
static constexpr uint8_t REG_RSSI     = 0x34;
static constexpr uint8_t REG_MARCSTATE= 0x35;
static constexpr uint8_t REG_RXBYTES  = 0x3B;
static constexpr uint8_t REG_FIFO     = 0x3F;

// SPI access bits
static constexpr uint8_t CC1101_READ  = 0x80;
static constexpr uint8_t CC1101_BURST = 0x40;

// GDO function selectors
static constexpr uint8_t GDO_RXFIFO_THR = 0x00;  // RX FIFO above threshold
static constexpr uint8_t GDO_SYNC_WORD  = 0x06;  // sync detected / packet context

// Known-good CC1101 T1 compatibility profile.
// These are treated as expected values by the self-check. If one of the
// critical registers differs, the user gets a clear verdict instead of a
// cryptic hexadecimal dump.
static constexpr uint8_t EXP_PARTNUM   = 0x00;
// The VERSION status register differs between CC1101 silicon revisions: 0x14 is
// what the modules this component was developed against report, 0x04 is what
// older dies - and a large part of the module market built around them - report.
// Both are the same register map and the same radio, so the revision byte is
// read and reported but never gates the receiver. What actually proves the chip
// is a CC1101 is the register readback in validate_startup_config_(): no other
// transceiver echoes the whole wM-Bus profile back from those addresses.
static constexpr uint8_t KNOWN_VERSIONS[] = {0x04, 0x14};
static constexpr uint8_t EXP_IOCFG2    = GDO_SYNC_WORD;
static constexpr uint8_t EXP_IOCFG0    = GDO_RXFIFO_THR;
static constexpr uint8_t EXP_FIFOTHR   = 0x07;
static constexpr uint8_t EXP_PKTCTRL1  = 0x00;
static constexpr uint8_t EXP_PKTCTRL0  = 0x02;  // infinite packet mode
static constexpr uint8_t EXP_SYNC1     = 0x54;
static constexpr uint8_t EXP_SYNC_T1   = 0x3D;
static constexpr uint8_t EXP_SYNC_C1   = 0xCD;
static constexpr uint8_t EXP_FSCTRL1   = 0x08;
static constexpr uint8_t EXP_MDMCFG4   = 0x5C;
static constexpr uint8_t EXP_MDMCFG3   = 0x04;
static constexpr uint8_t EXP_DEVIATN   = 0x44;
static constexpr uint8_t EXP_FOCCFG    = 0x2E;
static constexpr uint8_t EXP_AGCCTRL1  = 0x09;
static constexpr uint8_t EXP_FREND1    = 0xB6;
static constexpr uint8_t EXP_FSCAL3    = 0xEA;

static constexpr uint32_t CC1101_FOSC_HZ = 26000000UL;
static constexpr uint32_t CC1101_DEFAULT_FREQ_HZ = 868950000UL;
static constexpr uint32_t CC1101_READ_POLL_US = 1800;
static constexpr uint32_t CC1101_POLL_STEP_US = 80;

static const char *marc_state_name_(uint8_t state) {
  switch (state & 0x1F) {
    case 0x00: return "SLEEP";
    case 0x01: return "IDLE";
    case 0x02: return "XOFF";
    case 0x03: return "VCOON_MC";
    case 0x04: return "REGON_MC";
    case 0x05: return "MANCAL";
    case 0x06: return "VCOON";
    case 0x07: return "REGON";
    case 0x08: return "STARTCAL";
    case 0x09: return "BWBOOST";
    case 0x0A: return "FS_LOCK";
    case 0x0B: return "IFADCON";
    case 0x0C: return "ENDCAL";
    case 0x0D: return "RX";
    case 0x0E: return "RX_END";
    case 0x0F: return "RX_RST";
    case 0x10: return "TXRX_SWITCH";
    case 0x11: return "RXFIFO_OVERFLOW";
    case 0x12: return "FSTXON";
    case 0x13: return "TX";
    case 0x14: return "TX_END";
    case 0x15: return "RXTX_SWITCH";
    case 0x16: return "TXFIFO_UNDERFLOW";
    default: return "UNKNOWN";
  }
}

static const char *yes_no_(bool v) { return v ? "YES" : "NO"; }
static const char *ok_warn_(bool v) { return v ? "OK" : "WARN"; }
static const char *ok_bad_(bool v) { return v ? "OK" : "BAD"; }

static const char *pkt_length_mode_name_(uint8_t pktctrl0) {
  switch (pktctrl0 & 0x03) {
    case 0x00: return "fixed";
    case 0x01: return "variable";
    case 0x02: return "infinite";
    case 0x03: return "reserved";
    default: return "unknown";
  }
}

static const char *gdo_signal_name_(uint8_t value) {
  switch (value & 0x3F) {
    case GDO_RXFIFO_THR: return "RXFIFO_THRESHOLD";
    case GDO_SYNC_WORD: return "SYNC_WORD";
    case 0x2E: return "HIGH_Z";
    default: return "OTHER";
  }
}

static bool reg_ok_(uint8_t got, uint8_t expected) { return got == expected; }

// 0x00 and 0xFF are the two values a silent SPI bus produces (MISO stuck low or
// pulled high), so they mean "no chip answered", not "some other chip answered".
static bool version_responds_(uint8_t version) { return version != 0x00 && version != 0xFF; }

static bool version_known_(uint8_t version) {
  for (uint8_t known : KNOWN_VERSIONS) {
    if (version == known) return true;
  }
  return false;
}

static bool fscal3_config_ok_(uint8_t got, uint8_t expected) {
  // FSCAL3[7:4] contains configuration bits.
  // FSCAL3[3:0] is a runtime calibration result and may legitimately change after SCAL.
  return (got & 0xF0) == (expected & 0xF0);
}

static void log_expected_reg_(const char *name, uint8_t got, uint8_t expected,
                              const char *meaning_en, const char *meaning_pl) {
  if (got == expected) {
    ESP_LOGI(TAG, LOG_TR("CC1101 check OK: %s=0x%02X (%s)", "CC1101 test OK: %s=0x%02X (%s)"),
             name, got, LOG_TR(meaning_en, meaning_pl));
  } else {
    ESP_LOGE(TAG,
             LOG_TR("CC1101 CONFIG MISMATCH: %s expected=0x%02X got=0x%02X (%s)",
                    "CC1101 blad konfiguracji: %s oczekiwano=0x%02X odczyt=0x%02X (%s)"),
             name, expected, got, LOG_TR(meaning_en, meaning_pl));
  }
}


uint8_t CC1101::strobe_(uint8_t cmd) {
  uint8_t status = 0;
  for (uint8_t attempt = 0; attempt < CC1101_WRITE_RETRIES; attempt++) {
    status = this->raw_strobe_(cmd);
    if (chip_ready_(status)) return status;
    // CHIP_RDYn was still high, so the chip never saw the strobe. Every strobe
    // used here (SRES, SCAL, SRX, SIDLE, SFRX, SNOP) is safe to issue again.
    this->chip_not_ready_count_++;
    esp_rom_delay_us(CC1101_RETRY_GAP_US);
  }
  return status;
}

// Single transaction with no readiness handling, for callers that must not
// recurse into the retry logic.
uint8_t CC1101::raw_strobe_(uint8_t cmd) {
  this->delegate_->begin_transaction();
  const uint8_t status = this->delegate_->transfer(cmd);
  this->delegate_->end_transaction();
  return status;
}

// Poll CHIP_RDYn with SNOP until the crystal is running. Returns false on
// timeout; the caller carries on, because a chip that never reports ready is
// diagnosed far better by the startup config check than by a silent stall.
bool CC1101::wait_chip_ready_(uint32_t timeout_us) {
  const int64_t deadline = esp_timer_get_time() + (int64_t) timeout_us;
  do {
    if (chip_ready_(this->raw_strobe_(CC1101_SNOP))) return true;
    esp_rom_delay_us(100);
  } while (esp_timer_get_time() < deadline);
  this->chip_not_ready_count_++;
  return false;
}

uint8_t CC1101::read_reg_(uint8_t address) {
  this->delegate_->begin_transaction();
  const uint8_t status = this->delegate_->transfer(address | CC1101_READ);
  const uint8_t value = this->delegate_->transfer(0x00);
  this->delegate_->end_transaction();
  // A read taken before CHIP_RDYn went low returns 0xFF, not the register.
  if (!chip_ready_(status)) this->chip_not_ready_count_++;
  return value;
}

uint8_t CC1101::read_status_(uint8_t address) {
  this->delegate_->begin_transaction();
  const uint8_t status = this->delegate_->transfer(address | CC1101_READ | CC1101_BURST);
  const uint8_t value = this->delegate_->transfer(0x00);
  this->delegate_->end_transaction();
  if (!chip_ready_(status)) this->chip_not_ready_count_++;
  return value;
}

void CC1101::write_reg_(uint8_t address, uint8_t value) {
  for (uint8_t attempt = 0; attempt < CC1101_WRITE_RETRIES; attempt++) {
    this->delegate_->begin_transaction();
    const uint8_t status = this->delegate_->transfer(address);
    this->delegate_->transfer(value);
    this->delegate_->end_transaction();
    if (chip_ready_(status)) return;
    this->chip_not_ready_count_++;
    esp_rom_delay_us(CC1101_RETRY_GAP_US);
  }
  ESP_LOGW(TAG,
           LOG_TR("CC1101 register 0x%02X may not have been written: chip reported CHIP_RDYn after %u "
                  "attempts",
                  "CC1101: zapis rejestru 0x%02X mogl nie dojsc: uklad zglasza CHIP_RDYn po %u probach"),
           address, (unsigned) CC1101_WRITE_RETRIES);
}

void CC1101::write_burst_(uint8_t address, const uint8_t *data, size_t len) {
  if (len == 0) return;
  this->delegate_->begin_transaction();
  const uint8_t status = this->delegate_->transfer(address | CC1101_BURST);
  for (size_t i = 0; i < len; i++) this->delegate_->transfer(data[i]);
  this->delegate_->end_transaction();
  if (!chip_ready_(status)) this->chip_not_ready_count_++;
}

void CC1101::read_burst_(uint8_t address, uint8_t *data, size_t len) {
  if (len == 0) return;
  this->delegate_->begin_transaction();
  const uint8_t status = this->delegate_->transfer(address | CC1101_READ | CC1101_BURST);
  for (size_t i = 0; i < len; i++) data[i] = this->delegate_->transfer(0x00);
  this->delegate_->end_transaction();
  // Never retried: a second FIFO read would consume bytes this one already took.
  if (!chip_ready_(status)) this->chip_not_ready_count_++;
}

// RXBYTES changes while bytes arrive, so one SPI read can be corrupt
// (cc1101_stable_read). A corrupt count larger than the FIFO holds would read
// past its end - an RX FIFO underflow and garbage in the frame.
uint8_t CC1101::rxbytes_raw_() {
  return cc1101_stable_read([this]() { return this->read_status_(REG_RXBYTES); });
}
uint8_t CC1101::rxbytes_count_() { return this->rxbytes_raw_() & 0x7F; }
bool CC1101::rx_overflow_() { return (this->rxbytes_raw_() & 0x80) != 0; }

bool CC1101::wait_marcstate_(uint8_t expected) {
  const bool ready = cc1101_wait_state(
      [this]() { return this->last_wait_state_ = this->read_status_(REG_MARCSTATE); },
      []() { return esp_timer_get_time(); }, []() { esp_rom_delay_us(20); }, expected, 10000);
  if (!ready) {
    this->state_wait_timeouts_++;
    // Rate-limit failure logging: a failed board must not flood the RX task.
    if (this->state_wait_timeouts_ == 1 || (this->state_wait_timeouts_ % 64) == 0)
      ESP_LOGW(TAG, "RX state timeout: expected=0x%02X observed=0x%02X total=%u",
               expected, this->last_wait_state_ & 0x1F, (unsigned) this->state_wait_timeouts_);
  }
  return ready;
}

void CC1101::enter_rx_() {
  this->strobe_(CC1101_SRX);
  if (this->rx_state_wait_ && !this->wait_marcstate_(0x0D)) this->abort_requested_ = true;
}

bool CC1101::flush_rx_() {
  this->strobe_(CC1101_SIDLE);
  if (this->rx_state_wait_) {
    if (!this->wait_marcstate_(0x01)) {
      this->abort_requested_ = true;
      this->chunk_len_ = 0;
      this->chunk_idx_ = 0;
      this->rssi_captured_ = false;
      this->last_rssi_dbm_ = -127;
      return false;  // SFRX must not be sent before IDLE is confirmed.
    }
  } else {
    esp_rom_delay_us(120);
  }
  this->strobe_(CC1101_SFRX);
  if (!this->rx_state_wait_) esp_rom_delay_us(120);
  return true;
}

void CC1101::service_idle_rx() {
  if (!this->idle_rx_refresh_) return;
  if (this->gdo2_pin_ == nullptr || !cc1101_idle_refresh_safe(
          [this]() { return this->gdo2_pin_->digital_read(); },
          [this]() { return this->rxbytes_raw_(); },
          [this]() { return this->read_status_(REG_MARCSTATE); })) {
    this->idle_refresh_skipped_++;
    return;
  }
  this->idle_refresh_count_++;
  this->restart_rx();
}

void CC1101::reset_cc1101_() {
  // TI SWRS061I manual reset sequence: wait for SO to go low (CHIP_RDYn) before
  // issuing SRES, and again afterwards. Skipping this is only safe when the
  // caller instead honours tsp,pd from Table 22 - and that 150 us figure was
  // measured on a CC1101EM reference board, not on an arbitrary module.
  this->wait_chip_ready_(CC1101_CHIP_READY_TIMEOUT_US);
  this->raw_strobe_(CC1101_SRES);
  delay(10);
  this->wait_chip_ready_(CC1101_CHIP_READY_TIMEOUT_US);
}

void CC1101::set_frequency_mhz(float frequency_mhz) {
  if (frequency_mhz < 300.0f || frequency_mhz > 928.0f) {
    ESP_LOGW(TAG, "CC1101 frequency %.3f MHz out of supported range, falling back to 868.950 MHz", frequency_mhz);
    this->configured_frequency_hz_ = CC1101_DEFAULT_FREQ_HZ;
    return;
  }
  this->configured_frequency_hz_ = (uint32_t) (frequency_mhz * 1000000.0f + 0.5f);
}

bool CC1101::set_frequency_(uint32_t frequency_hz) {
  const uint32_t freq = (uint32_t) (((uint64_t) frequency_hz << 16) / CC1101_FOSC_HZ);
  // Verified like the rest of the profile. These three used to be the only
  // startup registers written without a read-back, and issue #22 caught exactly
  // that: FREQ1 landed while FREQ2 and FREQ0 stayed at their reset defaults,
  // leaving the radio listening on 790.961 MHz while every other register was
  // correct.
  bool ok = this->write_reg_verified_(REG_FREQ2, (uint8_t) ((freq >> 16) & 0xFF));
  ok &= this->write_reg_verified_(REG_FREQ1, (uint8_t) ((freq >> 8) & 0xFF));
  ok &= this->write_reg_verified_(REG_FREQ0, (uint8_t) (freq & 0xFF));
  return ok;
}

void CC1101::set_sync_word_(uint8_t sync2) {
  // A sync word that fails to land means the receiver listens for a pattern that
  // is never transmitted and hears nothing at all - silently. Worth two extra
  // reads per RX restart, which is noise next to the flush this sits beside.
  this->write_reg_verified_(REG_SYNC1, 0x54);
  this->write_reg_verified_(REG_SYNC0, sync2);
}

// Write a configuration register, read it back, and repeat while they differ.
//
// The startup self-check already reports that the profile is wrong, but only
// after the fact and only as a list of final values. It cannot say which write
// failed, whether repeating it helps, or how often. That distinction is the
// whole diagnosis: if a repeat fixes the value the transport is corrupting
// bytes, and if the register keeps reverting to its reset default no amount of
// retrying will help and the fault is in the part or its supply.
//
// Failure is reported, never fatal. A few registers may legitimately read back
// differently from what was written (reserved or read-only bits), and refusing
// to boot over that would be worse than the problem being measured.
bool CC1101::write_reg_verified_(uint8_t address, uint8_t value) {
  for (uint8_t attempt = 0; attempt < CC1101_VERIFY_RETRIES; attempt++) {
    this->write_reg_(address, value);
    const uint8_t got = this->read_reg_(address);
    if (got == value) {
      this->reg_retry_count_ += attempt;
      return true;
    }
    esp_rom_delay_us(CC1101_RETRY_GAP_US);
  }
  this->reg_retry_count_ += CC1101_VERIFY_RETRIES;
  this->reg_failed_count_++;
  const uint8_t last = this->read_reg_(address);
  ESP_LOGW(TAG,
           LOG_TR("CC1101 register 0x%02X did not hold 0x%02X after %u attempts (last read 0x%02X)",
                  "CC1101: rejestr 0x%02X nie utrzymal 0x%02X po %u probach (ostatni odczyt 0x%02X)"),
           address, value, (unsigned) CC1101_VERIFY_RETRIES, last);
  return false;
}

void CC1101::apply_radio_profile_() {
  // CC1101 RF profile adjusted to the known-working Szczepan/Kubasa-style
  // wM-Bus 868.950 MHz profile. Keep our hardware model intact:
  // - GDO2 = sync detect IRQ
  // - GDO0 = FIFO threshold/data hint
  // - non-inverted GDO levels, because this driver uses rising-edge IRQ and
  //   polls the actual GDO levels directly.
  this->write_reg_verified_(REG_IOCFG2, GDO_SYNC_WORD);
  this->write_reg_verified_(REG_IOCFG1, 0x2E);  // GDO1 high impedance, do not fight MISO/GDO1
  this->write_reg_verified_(REG_IOCFG0, GDO_RXFIFO_THR);

  // Source: TI CC1101 datasheet, FIFOTHR.FIFO_THRESHOLD. 0x07 selects the
  // 32-byte RX FIFO threshold that drives GDO0 (GDO_RXFIFO_THR above).
  this->write_reg_verified_(REG_FIFOTHR, 0x07);

  this->set_frequency_(this->configured_frequency_hz_);
  // wM-Bus sync word 0x543D, shared by mode T and mode C. See restart_rx() for
  // why 0x54CD is not a second sync word to listen on. S1: the last 16 chips of
  // the S-mode sync, 0x7696 (the chip has a 16-bit sync register).
  this->write_reg_verified_(REG_SYNC1, this->exp_sync1_());
  this->write_reg_verified_(REG_SYNC0, this->exp_sync0_());
  this->write_reg_verified_(REG_PKTLEN, 0xFF);
  this->write_reg_verified_(REG_PKTCTRL1, 0x00);  // no address check, no appended status

  // Source: TI CC1101 datasheet, PKTCTRL0.LENGTH_CONFIG — 0b10 = infinite packet
  // length. This is the documented setting for receiving packets whose length is
  // not known in advance; it is not a fork-specific discovery.
  // Why it matters HERE: this bridge forwards raw T1 3-of-6, which can exceed the
  // 255 bytes that fixed/variable length mode can express. Szczepan's component
  // used 0x00 (fixed) until PR #407 (JarDol, merged 2026-07-19) changed it to
  // 0x02 as well — his design decodes on the ESP, where frames are shorter, so
  // fixed length looked adequate there until someone fed it a long telegram.
  this->write_reg_verified_(REG_PKTCTRL0, 0x02);  // infinite packet length, CRC off, whitening off
  this->write_reg_verified_(REG_ADDR, 0x00);
  this->write_reg_verified_(REG_CHANNR, 0x00);

  // ---------------------------------------------------------------------------
  // RF profile — PROVENANCE: inherited, not derived here.
  //
  // These values are the wM-Bus @868.95 MHz profile carried by the SzczepanLeon /
  // kubasaw ESPHome components. Verified 2026-07-28: every register this bridge
  // and SzczepanLeon/esphome-components@main both write holds an IDENTICAL value
  // (39 of 39 common registers, zero differences) — so treat this block as a
  // compatibility baseline taken from them, and do not claim it as original work.
  // Register semantics: TI CC1101 datasheet (MDMCFG*, DEVIATN, AGCCTRL*, FSCAL*,
  // FREND*, TEST* — the TEST/FSCAL/FREND group is the usual SmartRF Studio export
  // block, which is why the individual bytes carry no independent rationale).
  //
  // It replaced an earlier hand-rolled profile that stayed in RX but never
  // detected sync on hardware that worked with Szczepan's firmware — i.e. the
  // reason to inherit was empirical, not theoretical.
  //
  // Deviations from that baseline are deliberate and are commented at the site
  // that deviates (PKTCTRL0 above, dual-GDO IOCFG mapping further up).
  // ---------------------------------------------------------------------------
  this->write_reg_verified_(REG_FSCTRL1, 0x08);
  this->write_reg_verified_(REG_FSCTRL0, 0x00);
  // T1/C1: 0x5C/0x04 = RX filter 325 kHz, 103 kbaud (100 kcps chips).
  // S1 (dev, 2026-11-13): S-mode is 32.768 kcps Manchester, +-50 kHz deviation
  // at 868.30 MHz. Until now the chip stayed on the T1 rate in S1 and could
  // only report the sync ("raw sniffer"). Computed for fXOSC = 26 MHz:
  //   MDMCFG4 0x6A: CHANBW_E=1, CHANBW_M=2 -> 270.8 kHz; DRATE_E=10
  //   MDMCFG3 0x4A: DRATE_M=74 -> (256+74)*2^10*26e6/2^28 = 32 730 baud (-0.12 %)
  //   DEVIATN 0x47: E=4, M=7 -> 26e6/2^17*15*2^4 = 47.6 kHz
  // These are the Radio Link A (S-mode) values of TI AN067 (SWRA234), which
  // also sets BSCFG 0x6D, AGCCTRL2 0x04, AGCCTRL0 0xB2 and MDMCFG2 0x05 for S
  // (see the exp_*_() helpers). TI: 270 kHz is the minimum filter for the full
  // range of valid S signals; receiver deviation 40-50 kHz, 47 kHz for link A.
  // Not yet measured on hardware.
  this->write_reg_verified_(REG_MDMCFG4, this->exp_mdmcfg4_());
  this->write_reg_verified_(REG_MDMCFG3, this->exp_mdmcfg3_());
  // 0x06 = 16/16 sync bits + carrier sense; cc1101_sync_15_16 -> 0x05.
  this->write_reg_verified_(REG_MDMCFG2, this->exp_mdmcfg2_());
  this->write_reg_verified_(REG_MDMCFG1, 0x22);
  this->write_reg_verified_(REG_MDMCFG0, 0xF8);
  this->write_reg_verified_(REG_DEVIATN, this->exp_deviatn_());

  this->write_reg_verified_(REG_MCSM2, 0x07);
  this->write_reg_verified_(REG_MCSM1, 0x00);
  this->write_reg_verified_(REG_MCSM0, 0x18);  // auto-calibrate from IDLE to RX/TX
  this->write_reg_verified_(REG_FOCCFG, 0x2E);
  this->write_reg_verified_(REG_BSCFG, this->exp_bscfg_());
  // 0x43 forbids the top DVGA gain step (0x03 measured worse, see __init__.py).
  this->write_reg_verified_(REG_AGCCTRL2, this->exp_agcctrl2_());
  this->write_reg_verified_(REG_AGCCTRL1, 0x09);
  this->write_reg_verified_(REG_AGCCTRL0, this->exp_agcctrl0_());
  this->write_reg_verified_(REG_WOREVT1, 0x87);
  this->write_reg_verified_(REG_WOREVT0, 0x6B);
  this->write_reg_verified_(REG_WORCTRL, 0xFB);
  this->write_reg_verified_(REG_FREND1, 0xB6);
  this->write_reg_verified_(REG_FREND0, 0x10);
  this->write_reg_verified_(REG_FSCAL3, 0xEA);
  this->write_reg_verified_(REG_FSCAL2, 0x2A);
  this->write_reg_verified_(REG_FSCAL1, 0x00);
  this->write_reg_verified_(REG_FSCAL0, 0x1F);
  this->write_reg_verified_(REG_RCCTRL1, 0x41);
  this->write_reg_verified_(REG_RCCTRL0, 0x00);
  this->write_reg_verified_(REG_FSTEST, 0x59);
  this->write_reg_verified_(REG_PTEST, 0x7F);
  this->write_reg_verified_(REG_AGCTEST, 0x3F);
  this->write_reg_verified_(REG_TEST2, 0x81);
  this->write_reg_verified_(REG_TEST1, 0x35);
  this->write_reg_verified_(REG_TEST0, 0x09);

  if (this->reg_retry_count_ != 0 || this->reg_failed_count_ != 0) {
    ESP_LOGW(TAG,
             LOG_TR("CC1101 profile write-back: %u register(s) never held their value, "
                    "%u extra attempt(s) were needed",
                    "CC1101 zapis profilu: %u rejestr(ow) nie utrzymalo wartosci, "
                    "potrzeba bylo %u dodatkowych prob"),
             (unsigned) this->reg_failed_count_, (unsigned) this->reg_retry_count_);
    // CHIP_RDYn was checked for every one of these and was never the cause
    // (chip_not_ready_count_ is logged separately and covers that). A write
    // that needed a retry means the chip accepted the transaction and the
    // value still did not match on readback - the bus corrupted a byte in
    // transit. Issue #22 traced one real case of this to an intermittent
    // short between two jumper wires: reg_retry_count_ went from double
    // digits to zero the moment the short was fixed, with nothing else
    // changed. One correlated report is a lead, not a proof, hence "likely".
    if (this->reg_failed_count_ != 0) {
      ESP_LOGW(TAG,
               LOG_TR("CC1101 hint: registers that never held their value even after retries "
                      "point at a persistent fault, not an intermittent one - reseat or resolder every "
                      "connection on this module, check for a short between adjacent pins/wires, and try a "
                      "shorter cable before suspecting the chip itself",
                      "CC1101 wskazowka: rejestry ktore nie utrzymaly "
                      "wartosci mimo powtorek wskazuja na trwaly, nie przejsciowy blad - sprawdz kazde "
                      "polaczenie na tym module, szukaj zwarcia miedzy sasiednimi pinami/przewodami i "
                      "sprobuj krotszego kabla, zanim podejrzewasz sam uklad"));
    } else {
      ESP_LOGW(TAG,
               LOG_TR("CC1101 hint: registers needing a retry but eventually landing likely "
                      "means a marginal SPI connection - a loose header pin, an intermittent short between "
                      "two wires, or a cable that is too long for the clock speed. Worth checking the "
                      "wiring even though setup will proceed",
                      "CC1101 wskazowka: rejestry ktore potrzebowaly powtorki, ale "
                      "ostatecznie sie zapisaly, wskazuja prawdopodobnie na niepewne polaczenie SPI - luzny "
                      "pin, przejsciowe zwarcie miedzy dwoma przewodami albo kabel za dlugi jak na predkosc "
                      "zegara. Warto sprawdzic okablowanie, mimo ze uruchomienie przejdzie dalej"));
    }
  }

  this->strobe_(CC1101_SCAL);
  delay(2);
}

// Every re-arm: after a frame, and every 5 s of silence. Without this a chip that
// was reset by a dip of its supply stayed on its reset values until the ESP was
// restarted: 800 MHz, MARCSTATE = RX, and not one frame (seen on a board,
// 2026-12-24, with SRES sent on purpose). The caller has put the chip in IDLE.
void CC1101::restore_config_if_reset_() {
  const bool reset = cc1101_looks_reset(this->read_reg_(REG_PKTCTRL0), this->read_reg_(REG_FREND1));
  if (!reset && !this->config_incomplete_) return;
  if (reset) {
    this->chip_reset_count_++;
    ESP_LOGW(TAG,
             LOG_TR("CC1101: the radio chip lost its settings (reset #%u since boot), setting it up again. "
                    "If this repeats, check the 3.3 V supply and the wiring of the module",
                    "CC1101: uklad radiowy stracil ustawienia (reset nr %u od startu), ustawiam go od nowa. "
                    "Jesli to sie powtarza, sprawdz zasilanie 3,3 V i polaczenia modulu"),
             (unsigned) this->chip_reset_count_);
  }
  const uint32_t failed_before = this->reg_failed_count_;
  this->apply_radio_profile_();
  this->config_incomplete_ = this->reg_failed_count_ != failed_before;
}

bool CC1101::validate_startup_config_() {
  const uint8_t partnum = this->read_status_(REG_PARTNUM);
  const uint8_t version = this->read_status_(REG_VERSION);

  const uint8_t iocfg2 = this->read_reg_(REG_IOCFG2);
  const uint8_t iocfg0 = this->read_reg_(REG_IOCFG0);
  const uint8_t fifothr = this->read_reg_(REG_FIFOTHR);
  const uint8_t pktctrl1 = this->read_reg_(REG_PKTCTRL1);
  const uint8_t pktctrl0 = this->read_reg_(REG_PKTCTRL0);
  const uint8_t sync1 = this->read_reg_(REG_SYNC1);
  const uint8_t sync0 = this->read_reg_(REG_SYNC0);

  const uint8_t fsctrl1 = this->read_reg_(REG_FSCTRL1);
  const uint8_t mdmcfg4 = this->read_reg_(REG_MDMCFG4);
  const uint8_t mdmcfg3 = this->read_reg_(REG_MDMCFG3);
  const uint8_t mdmcfg2 = this->read_reg_(REG_MDMCFG2);
  const uint8_t deviatn = this->read_reg_(REG_DEVIATN);
  const uint8_t foccfg = this->read_reg_(REG_FOCCFG);
  const uint8_t bscfg = this->read_reg_(REG_BSCFG);
  const uint8_t agc2 = this->read_reg_(REG_AGCCTRL2);
  const uint8_t agc1 = this->read_reg_(REG_AGCCTRL1);
  const uint8_t agc0 = this->read_reg_(REG_AGCCTRL0);
  const uint8_t frend1 = this->read_reg_(REG_FREND1);
  const uint8_t fscal3 = this->read_reg_(REG_FSCAL3);

  const uint8_t freq2 = this->read_reg_(REG_FREQ2);
  const uint8_t freq1 = this->read_reg_(REG_FREQ1);
  const uint8_t freq0 = this->read_reg_(REG_FREQ0);

  bool ok = true;

  ESP_LOGI(TAG, LOG_TR("CC1101 self-check", "Autotest konfiguracji CC1101"));

  auto check = [&ok](const char *name, uint8_t got, uint8_t expected,
                    const char *meaning_en, const char *meaning_pl) {
    const bool pass = got == expected;
    ok = ok && pass;
    log_expected_reg_(name, got, expected, meaning_en, meaning_pl);
  };

  // Chip identity is reported, not enforced. A revision byte the author has not
  // seen is not a reason to refuse to receive - the register checks below are the
  // identity test, and they are the ones that can actually explain a dead radio.
  if (version_known_(version) && partnum == EXP_PARTNUM) {
    ESP_LOGI(TAG,
             LOG_TR("CC1101 check OK: PARTNUM=0x%02X VERSION=0x%02X (known CC1101 revision)",
                    "CC1101 test OK: PARTNUM=0x%02X VERSION=0x%02X (znana rewizja CC1101)"),
             partnum, version);
  } else {
    ESP_LOGW(TAG,
             LOG_TR("CC1101 unknown revision: PARTNUM=0x%02X VERSION=0x%02X "
                    "(known: PARTNUM=0x00, VERSION=0x04 or 0x14). Continuing - the register "
                    "self-check below decides",
                    "CC1101 nieznana rewizja: PARTNUM=0x%02X VERSION=0x%02X "
                    "(znane: PARTNUM=0x00, VERSION=0x04 lub 0x14). Kontynuuje - decyduje autotest "
                    "rejestrow ponizej"),
             partnum, version);
  }

  check("IOCFG2", iocfg2, EXP_IOCFG2, "GDO2 = sync detect IRQ", "GDO2 = przerwanie wykrycia sync");
  check("IOCFG0", iocfg0, EXP_IOCFG0, "GDO0 = RX FIFO threshold", "GDO0 = prog RX FIFO");
  check("FIFOTHR", fifothr, EXP_FIFOTHR, "FIFO threshold around 32 bytes", "prog FIFO okolo 32 bajtow");
  check("PKTCTRL1", pktctrl1, EXP_PKTCTRL1, "no address filtering/status append", "bez filtrowania adresu i statusu");
  check("PKTCTRL0", pktctrl0, EXP_PKTCTRL0, "infinite packet mode for long T1 raw frames", "tryb infinite dla dlugich ramek T1 raw");
  check("SYNC1", sync1, this->exp_sync1_(), "wM-Bus sync high byte", "starszy bajt sync wM-Bus");
  check("SYNC0", sync0, this->exp_sync0_(), "sync low byte (T1/C1 or S1)", "mlodszy bajt sync (T1/C1 albo S1)");

  check("FSCTRL1", fsctrl1, EXP_FSCTRL1, "RF frequency offset profile", "profil przesuniecia czestotliwosci RF");
  check("MDMCFG4", mdmcfg4, this->exp_mdmcfg4_(), "RX bandwidth / data rate profile", "profil pasma RX / predkosci danych");
  check("MDMCFG3", mdmcfg3, this->exp_mdmcfg3_(), "data rate profile", "profil predkosci danych");
  check("MDMCFG2", mdmcfg2, this->exp_mdmcfg2_(), "modem/sync profile", "profil modemu/synchronizacji");
  check("DEVIATN", deviatn, this->exp_deviatn_(), "frequency deviation profile", "profil dewiacji czestotliwosci");
  check("FOCCFG", foccfg, EXP_FOCCFG, "frequency offset compensation", "kompensacja odchylki czestotliwosci");
  check("BSCFG", bscfg, this->exp_bscfg_(), "bit synchronization", "synchronizacja bitow");
  check("AGCCTRL2", agc2, this->exp_agcctrl2_(), "AGC profile", "profil AGC");
  check("AGCCTRL1", agc1, EXP_AGCCTRL1, "AGC profile", "profil AGC");
  check("AGCCTRL0", agc0, this->exp_agcctrl0_(), "AGC profile", "profil AGC");
  check("FREND1", frend1, EXP_FREND1, "RF frontend profile", "profil toru RF");
  const bool fscal3_ok = fscal3_config_ok_(fscal3, EXP_FSCAL3);
  ok = ok && fscal3_ok;
  if (fscal3_ok) {
    ESP_LOGI(TAG,
             LOG_TR("CC1101 check OK: FSCAL3=0x%02X "
                    "(config bits match 0x%02X; result nibble may vary after SCAL)",
                    "CC1101 test OK: FSCAL3=0x%02X "
                    "(bity konfiguracji zgodne z 0x%02X; wynik kalibracji moze sie zmieniac po SCAL)"),
             fscal3, EXP_FSCAL3 & 0xF0);
  } else {
    ESP_LOGE(TAG,
             LOG_TR("CC1101 CONFIG MISMATCH: FSCAL3 expected config bits=0x%02X got=0x%02X "
                    "(only FSCAL3[7:4] are validated)",
                    "CC1101 blad konfiguracji: FSCAL3 oczekiwane bity konfiguracji=0x%02X odczyt=0x%02X "
                    "(sprawdzane sa tylko bity FSCAL3[7:4])"),
             EXP_FSCAL3 & 0xF0, fscal3);
  }

  // FREQ2/1/0 is the only part of the profile that depends on user YAML, and it
  // used to be written without ever being read back. A carrier that silently
  // stayed at the reset default cannot be told apart from a dead antenna in any
  // other log line, so it is checked here explicitly.
  const uint32_t freq_want = (uint32_t) (((uint64_t) this->configured_frequency_hz_ << 16) / CC1101_FOSC_HZ);
  const uint32_t freq_got = ((uint32_t) freq2 << 16) | ((uint32_t) freq1 << 8) | (uint32_t) freq0;
  const bool freq_ok = freq_got == freq_want;
  ok = ok && freq_ok;
  if (freq_ok) {
    ESP_LOGI(TAG,
             LOG_TR("CC1101 check OK: FREQ=0x%06X (%.3f MHz carrier)",
                    "CC1101 test OK: FREQ=0x%06X (nosna %.3f MHz)"),
             (unsigned) freq_got, this->configured_frequency_hz_ / 1000000.0f);
  } else {
    const double got_mhz = ((double) freq_got * (double) CC1101_FOSC_HZ) / 65536.0 / 1000000.0;
    ESP_LOGE(TAG,
             LOG_TR("CC1101 CONFIG MISMATCH: FREQ expected=0x%06X got=0x%06X "
                    "(radio is tuned to %.3f MHz instead of %.3f MHz)",
                    "CC1101 blad konfiguracji: FREQ oczekiwano=0x%06X odczyt=0x%06X "
                    "(radio jest nastrojone na %.3f MHz zamiast %.3f MHz)"),
             (unsigned) freq_want, (unsigned) freq_got, got_mhz,
             this->configured_frequency_hz_ / 1000000.0f);
  }

  if (ok) {
    ESP_LOGI(TAG,
             LOG_TR("CC1101 self-check result: CONFIG_OK - SPI, GDO mapping, packet mode and RF profile look correct",
                    "CC1101 wynik autotestu: CONFIG_OK - SPI, GDO, tryb pakietu i profil RF wygladaja poprawnie"));
  } else {
    ESP_LOGE(TAG,
             LOG_TR("CC1101 self-check result: CONFIG_ERROR - receiver will be stopped",
                    "CC1101 wynik autotestu: CONFIG_ERROR - odbiornik zostanie zatrzymany"));
    ESP_LOGE(TAG,
             LOG_TR("CC1101 hint: this is not an RF-range problem; the chip configuration does not match the expected T1 profile",
                    "CC1101 wskazowka: to nie jest problem zasiegu RF, konfiguracja ukladu nie zgadza sie z oczekiwanym profilem T1"));
  }

  return ok;
}

void CC1101::read_debug_regs_(DebugRegs &r) {
  r.partnum = this->read_status_(REG_PARTNUM);
  r.version = this->read_status_(REG_VERSION);
  r.marc_raw = this->read_status_(REG_MARCSTATE);
  r.rxbytes_raw = this->read_status_(REG_RXBYTES);
  r.iocfg2 = this->read_reg_(REG_IOCFG2);
  r.iocfg0 = this->read_reg_(REG_IOCFG0);
  r.fifothr = this->read_reg_(REG_FIFOTHR);
  r.pktctrl1 = this->read_reg_(REG_PKTCTRL1);
  r.pktctrl0 = this->read_reg_(REG_PKTCTRL0);
  r.fsctrl1 = this->read_reg_(REG_FSCTRL1);
  r.mdmcfg4 = this->read_reg_(REG_MDMCFG4);
  r.mdmcfg3 = this->read_reg_(REG_MDMCFG3);
  r.mdmcfg2 = this->read_reg_(REG_MDMCFG2);
  r.deviatn = this->read_reg_(REG_DEVIATN);
  r.foccfg = this->read_reg_(REG_FOCCFG);
  r.bscfg = this->read_reg_(REG_BSCFG);
  r.agc2 = this->read_reg_(REG_AGCCTRL2);
  r.agc1 = this->read_reg_(REG_AGCCTRL1);
  r.agc0 = this->read_reg_(REG_AGCCTRL0);
  r.frend1 = this->read_reg_(REG_FREND1);
  r.fscal3 = this->read_reg_(REG_FSCAL3);
  r.sync1 = this->read_reg_(REG_SYNC1);
  r.sync0 = this->read_reg_(REG_SYNC0);
  r.gdo0 = this->gdo0_pin_ != nullptr ? (int) this->gdo0_pin_->digital_read() : -1;
  r.gdo2 = this->gdo2_pin_ != nullptr ? (int) this->gdo2_pin_->digital_read() : -1;
  r.valid = true;
}

// Reads and prints. Used from the receive task and from setup(); never from loop().
void CC1101::dump_debug_status(const char *reason) {
  DebugRegs r;
  this->read_debug_regs_(r);
  this->print_debug_status_(reason, r);
}

// Prints a snapshot taken by read_debug_regs_(). No SPI access.
void CC1101::print_debug_status_(const char *reason, const DebugRegs &r) {
  const uint8_t partnum = r.partnum;
  const uint8_t version = r.version;
  const uint8_t marc_raw = r.marc_raw;
  const uint8_t rxbytes_raw = r.rxbytes_raw;
  const uint8_t iocfg2 = r.iocfg2;
  const uint8_t iocfg0 = r.iocfg0;
  const uint8_t fifothr = r.fifothr;
  const uint8_t pktctrl1 = r.pktctrl1;
  const uint8_t pktctrl0 = r.pktctrl0;
  const uint8_t fsctrl1 = r.fsctrl1;
  const uint8_t mdmcfg4 = r.mdmcfg4;
  const uint8_t mdmcfg3 = r.mdmcfg3;
  const uint8_t mdmcfg2 = r.mdmcfg2;
  const uint8_t deviatn = r.deviatn;
  const uint8_t foccfg = r.foccfg;
  const uint8_t bscfg = r.bscfg;
  const uint8_t agc2 = r.agc2;
  const uint8_t agc1 = r.agc1;
  const uint8_t agc0 = r.agc0;
  const uint8_t frend1 = r.frend1;
  const uint8_t fscal3 = r.fscal3;
  const uint8_t sync1 = r.sync1;
  const uint8_t sync0 = r.sync0;
  const uint8_t marc = marc_raw & 0x1F;
  const uint8_t rxbytes = rxbytes_raw & 0x7F;
  const bool overflow = (rxbytes_raw & 0x80) != 0;
  const int gdo0 = r.gdo0;
  const int gdo2 = r.gdo2;

  const bool after_setup = reason != nullptr && std::strcmp(reason, "after_setup") == 0;
  // boot_log and after_setup look at one instant. "No sync right now" is the normal
  // state between transmissions there, not a fault; only a receive-wait timeout says
  // that nothing has arrived for a while.
  const bool snapshot = after_setup || (reason != nullptr && std::strcmp(reason, "boot_log") == 0);

  const bool spi_ok = version_responds_(version);
  const bool chip_id_known = version_known_(version) && partnum == EXP_PARTNUM;
  const bool rx_running = marc == 0x0D;
  const bool rx_recovering = marc == 0x0E || marc == 0x0F;
  // STARTCAL..ENDCAL (0x08-0x0C) is the calibration the chip runs on its way into RX;
  // after_setup reads MARCSTATE right after SRX and usually lands in it.
  const bool rx_entering = marc >= 0x08 && marc <= 0x0C;
  const bool rx_state_ok = rx_running || rx_recovering || rx_entering;
  const bool rx_overflow_state = marc == 0x11 || overflow;
  const bool sync_seen_now = gdo2 > 0;
  const bool fifo_threshold_now = gdo0 > 0;
  const bool has_fifo_data = rxbytes > 0;

  const bool gdo2_cfg_ok = reg_ok_(iocfg2, EXP_IOCFG2);
  const bool gdo0_cfg_ok = reg_ok_(iocfg0, EXP_IOCFG0);
  const bool fifothr_ok = reg_ok_(fifothr, EXP_FIFOTHR);
  const bool pktctrl1_ok = reg_ok_(pktctrl1, EXP_PKTCTRL1);
  const bool pktctrl0_ok = reg_ok_(pktctrl0, EXP_PKTCTRL0);
  const bool pkt_infinite = (pktctrl0 & 0x03) == 0x02;
  const bool sync_t1 = sync1 == EXP_SYNC1 && sync0 == EXP_SYNC_T1;
  const bool sync_c1 = sync1 == EXP_SYNC1 && sync0 == EXP_SYNC_C1;
  const bool sync_s1 = this->s1_() && sync1 == 0x76 && sync0 == 0x96;
  const bool sync_known = sync_t1 || sync_c1 || sync_s1;

  const bool rf_profile_ok =
      reg_ok_(fsctrl1, EXP_FSCTRL1) && reg_ok_(mdmcfg4, this->exp_mdmcfg4_()) &&
      reg_ok_(mdmcfg3, this->exp_mdmcfg3_()) && reg_ok_(mdmcfg2, this->exp_mdmcfg2_()) &&
      reg_ok_(deviatn, this->exp_deviatn_()) && reg_ok_(foccfg, EXP_FOCCFG) &&
      reg_ok_(bscfg, this->exp_bscfg_()) && reg_ok_(agc2, this->exp_agcctrl2_()) &&
      reg_ok_(agc1, EXP_AGCCTRL1) && reg_ok_(agc0, this->exp_agcctrl0_()) &&
      reg_ok_(frend1, EXP_FREND1) && fscal3_config_ok_(fscal3, EXP_FSCAL3);

  // chip_id_known is deliberately not part of config_ok: it says which CC1101
  // revision answered, not whether the radio is configured to receive.
  const bool config_ok = spi_ok && gdo2_cfg_ok && gdo0_cfg_ok &&
                         fifothr_ok && pktctrl1_ok && pktctrl0_ok && rf_profile_ok && sync_known;

  const char *diag_code = "UNKNOWN";
  const char *diag_en = "State could not be classified.";
  const char *diag_pl = "Nie udalo sie sklasyfikowac stanu.";
  bool severe = false;
  bool warning = true;

  if (!spi_ok) {
    diag_code = "SPI_FAIL";
    diag_en = "CC1101 does not respond on SPI. Check CS, MISO, MOSI, SCK and power.";
    diag_pl = "CC1101 nie odpowiada po SPI. Sprawdz CS, MISO, MOSI, SCK oraz zasilanie.";
    severe = true;
  } else if (!gdo2_cfg_ok) {
    diag_code = "CONFIG_BAD_GDO2";
    diag_en = "GDO2 is not configured as sync-detect IRQ. Receiver may never start packet read.";
    diag_pl = "GDO2 nie jest ustawione jako wykrycie sync. Odbiornik moze nigdy nie zaczac czytania ramki.";
    severe = true;
  } else if (!gdo0_cfg_ok) {
    diag_code = "CONFIG_BAD_GDO0";
    diag_en = "GDO0 is not configured as RX FIFO threshold. FIFO drain timing will be wrong.";
    diag_pl = "GDO0 nie jest ustawione jako prog RX FIFO. Oproznianie FIFO bedzie bledne.";
    severe = true;
  } else if (!pktctrl0_ok) {
    diag_code = "CONFIG_BAD_PACKET_MODE";
    diag_en = "Packet mode is not infinite. Long T1 raw frames may fail or be truncated.";
    diag_pl = "Tryb pakietu nie jest infinite. Dlugie ramki T1 raw moga sie ucinac albo nie przechodzic.";
    severe = true;
  } else if (!rf_profile_ok) {
    diag_code = "CONFIG_BAD_RF_PROFILE";
    diag_en = "CC1101 RF modem profile does not match the known-good wM-Bus T1 profile.";
    diag_pl = "Profil modemu RF CC1101 nie zgadza sie ze sprawdzonym profilem wM-Bus T1.";
    severe = true;
  } else if (!sync_known) {
    diag_code = "CONFIG_BAD_SYNC";
    diag_en = "Sync word is not T1 or C1. Receiver will not detect expected wM-Bus frames.";
    diag_pl = "Slowo sync nie jest T1 ani C1. Odbiornik nie wykryje oczekiwanych ramek wM-Bus.";
    severe = true;
  } else if (rx_overflow_state) {
    diag_code = "RX_FIFO_OVERFLOW";
    diag_en = "CC1101 received data, but the 64-byte RX FIFO overflowed before it was drained. Frame was dropped and RX will be restarted.";
    diag_pl = "CC1101 odebral dane, ale 64-bajtowe RX FIFO przepelnilo sie zanim zostalo oproznione. Ramka zostala odrzucona i RX zostanie uruchomiony ponownie.";
  } else if (!rx_state_ok) {
    diag_code = "RADIO_NOT_IN_RX";
    diag_en = "CC1101 is not in RX/listening state. RX should be restarted.";
    diag_pl = "CC1101 nie jest w stanie RX/nasluchu. RX powinien zostac uruchomiony ponownie.";
  } else if (after_setup && config_ok && rx_state_ok) {
    diag_code = "CONFIG_OK";
    diag_en = "Startup configuration is valid. SPI, GDO mapping, packet mode and RF profile look correct.";
    diag_pl = "Konfiguracja startowa jest poprawna. SPI, GDO, tryb pakietu i profil RF wygladaja dobrze.";
    warning = false;
  } else if (snapshot && rx_running && !has_fifo_data && !sync_seen_now && !fifo_threshold_now) {
    diag_code = "RX_LISTENING";
    diag_en = "CC1101 is listening. No frame is in flight at this instant, which is normal between transmissions; received frames appear as 'Have data' lines.";
    diag_pl = "CC1101 slucha. W tej chwili zadna ramka nie leci, co jest normalne miedzy transmisjami; odebrane ramki widac w liniach 'Have data'.";
    warning = false;
  } else if (rx_running && !has_fifo_data && !sync_seen_now && !fifo_threshold_now) {
    diag_code = "RADIO_OK_NO_RF_SYNC";
    diag_en = "CC1101 is alive and listening, but no T1/C1 sync or data was detected. This is not a decoder problem. Check 868 MHz module, antenna, RF signal, transmitter presence or RF profile.";
    diag_pl = "CC1101 dziala i slucha, ale nie wykryto sync ani danych T1/C1. To nie jest problem dekodera. Sprawdz modul 868 MHz, antene, sygnal RF, obecnosc nadajnika albo profil RF.";
  } else if (has_fifo_data && !sync_seen_now) {
    diag_code = "DATA_IN_FIFO_NO_SYNC_NOW";
    diag_en = "FIFO contains bytes but GDO2 sync is currently idle. This can be normal after sync deasserts; if frequent, inspect GDO2 wiring/timing.";
    diag_pl = "FIFO zawiera bajty, ale GDO2 sync jest teraz nieaktywne. To moze byc normalne po zaniku sync; jesli powtarza sie czesto, sprawdz GDO2 i timing.";
  } else if (sync_seen_now && !has_fifo_data) {
    diag_code = "SYNC_ACTIVE_FIFO_EMPTY";
    diag_en = "GDO2 sync is active but FIFO is empty. Check GDO2 polarity/wiring or RF false triggers.";
    diag_pl = "GDO2 sync jest aktywne, ale FIFO jest puste. Sprawdz polaryzacje/przewod GDO2 albo falszywe wyzwolenia RF.";
  } else if (has_fifo_data) {
    diag_code = "DATA_STAGE_REACHED";
    diag_en = "RX path reached FIFO data stage. If frame later drops, inspect FIFO drain, T1 decode or CRC stage.";
    diag_pl = "Tor RX doszedl do etapu danych w FIFO. Jesli ramka pozniej spadnie, sprawdz oproznianie FIFO, dekodowanie T1 albo CRC.";
    warning = false;
  } else {
    diag_code = "STATE_SANE";
    diag_en = "State looks sane.";
    diag_pl = "Stan wyglada poprawnie.";
    warning = false;
  }

  if (severe) {
    ESP_LOGE(TAG, LOG_TR("CC1101 DIAG result: %s", "CC1101 wynik diag: %s"), diag_code);
    ESP_LOGE(TAG, LOG_TR("CC1101 DIAG explanation: %s", "CC1101 wyjasnienie: %s"), LOG_TR(diag_en, diag_pl));
  } else if (warning) {
    ESP_LOGW(TAG, LOG_TR("CC1101 DIAG result: %s", "CC1101 wynik diag: %s"), diag_code);
    ESP_LOGW(TAG, LOG_TR("CC1101 DIAG explanation: %s", "CC1101 wyjasnienie: %s"), LOG_TR(diag_en, diag_pl));
  } else {
    ESP_LOGI(TAG, LOG_TR("CC1101 DIAG result: %s", "CC1101 wynik diag: %s"), diag_code);
    ESP_LOGI(TAG, LOG_TR("CC1101 DIAG explanation: %s", "CC1101 wyjasnienie: %s"), LOG_TR(diag_en, diag_pl));
  }

  if (spi_ok && !chip_id_known) {
    ESP_LOGW(TAG,
             LOG_TR("CC1101 chip id: PARTNUM=0x%02X VERSION=0x%02X is not a revision "
                    "seen here before (known: PARTNUM=0x00, VERSION=0x04 or 0x14). This alone "
                    "does not stop reception; read the config line above",
                    "CC1101 identyfikator ukladu: PARTNUM=0x%02X VERSION=0x%02X to rewizja wczesniej "
                    "tu niewidziana (znane: PARTNUM=0x00, VERSION=0x04 lub 0x14). To samo w sobie nie "
                    "zatrzymuje odbioru; patrz linia konfiguracji powyzej"),
             partnum, version);
  }

  // The four detail lines below take the verdict's level, so a healthy radio does not
  // print a block of warnings at every boot.
#define CC1101_DETAIL_LOG(...) \
  do { \
    if (severe || warning) { \
      ESP_LOGW(TAG, __VA_ARGS__); \
    } else { \
      ESP_LOGI(TAG, __VA_ARGS__); \
    } \
  } while (0)

  const char *rx_summary = rx_running ? "LISTENING" : (rx_overflow_state ? "FIFO_OVERFLOW" : marc_state_name_(marc));
  const char *data_summary = has_fifo_data ? "DATA_IN_FIFO" : "FIFO_EMPTY";
  const char *event_summary = sync_seen_now ? "SYNC_ACTIVE" : (fifo_threshold_now ? "FIFO_THRESHOLD_ACTIVE" : "NO_RF_EVENT_NOW");
  const bool gdo2_inverted = (iocfg2 & 0x40) != 0;
  const bool gdo0_inverted = (iocfg0 & 0x40) != 0;

  CC1101_DETAIL_LOG(
           LOG_TR("CC1101 health: ", "CC1101 ocena: ") "SPI=%s config=%s RX=%s(%s) FIFO=%s overflow=%s event=%s "
           "GDO0=%s/%s%s GDO2=%s/%s%s packet=%s sync=%s",
           ok_bad_(spi_ok), ok_bad_(config_ok), rx_summary, marc_state_name_(marc),
           data_summary, yes_no_(overflow), event_summary,
           gdo_signal_name_(iocfg0), ok_warn_(gdo0_cfg_ok), gdo0_inverted ? "/INVERTED" : "",
           gdo_signal_name_(iocfg2), ok_warn_(gdo2_cfg_ok), gdo2_inverted ? "/INVERTED" : "",
           pkt_length_mode_name_(pktctrl0),
           sync_t1 ? "T1(0x543D)" : (sync_c1 ? "C1(0x54CD)" : "UNKNOWN"));

  CC1101_DETAIL_LOG(
           LOG_TR("CC1101 plain status: ", "CC1101 po ludzku: ") "chip=%s, config=%s, radio=%s, fifo_bytes=%u, "
           "sync_pin=%s, fifo_pin=%s, packet_mode=%s, rf_profile=%s",
           spi_ok ? "responds" : "NOT_RESPONDING",
           config_ok ? "OK" : "BAD",
           rx_running ? "listening" : marc_state_name_(marc),
           (unsigned) rxbytes,
           sync_seen_now ? "active" : "idle",
           fifo_threshold_now ? "active" : "idle",
           pkt_infinite ? "OK(infinite)" : "BAD(not infinite)",
           rf_profile_ok ? "OK" : "BAD");

  CC1101_DETAIL_LOG(
           LOG_TR("CC1101 debug status: ", "CC1101 status debug: ") "reason=%s PARTNUM=0x%02X VERSION=0x%02X "
           "MARCSTATE=0x%02X(%u) RXBYTES=0x%02X(count=%u overflow=%s) "
           "GDO0=%d GDO2=%d chip_not_ready=%u reg_write_failed=%u reg_write_retries=%u",
           reason ? reason : "unknown", partnum, version,
           marc_raw, (unsigned) marc, rxbytes_raw, (unsigned) rxbytes,
           overflow ? "true" : "false", gdo0, gdo2,
           (unsigned) this->chip_not_ready_count_, (unsigned) this->reg_failed_count_,
           (unsigned) this->reg_retry_count_);

  CC1101_DETAIL_LOG(
           LOG_TR("CC1101 config snapshot: ", "CC1101 zrzut konfiguracji: ") "IOCFG2=0x%02X IOCFG0=0x%02X "
           "FIFOTHR=0x%02X PKTCTRL1=0x%02X PKTCTRL0=0x%02X FSCTRL1=0x%02X "
           "MDMCFG4=0x%02X MDMCFG3=0x%02X MDMCFG2=0x%02X DEVIATN=0x%02X "
           "FOCCFG=0x%02X BSCFG=0x%02X AGCCTRL2=0x%02X AGCCTRL1=0x%02X AGCCTRL0=0x%02X "
           "FREND1=0x%02X FSCAL3=0x%02X SYNC=0x%02X%02X",
           iocfg2, iocfg0, fifothr, pktctrl1, pktctrl0, fsctrl1,
           mdmcfg4, mdmcfg3, mdmcfg2, deviatn, foccfg, bscfg, agc2, agc1, agc0,
           frend1, fscal3, sync1, sync0);
#undef CC1101_DETAIL_LOG
  ESP_LOGI(TAG, "CC1101 RX bench: state_wait=%s idle_refresh_ms=%u refreshes=%u skipped=%u state_timeouts=%u",
           this->rx_state_wait_ ? "on" : "off", (unsigned) this->idle_rx_poll_interval_ms(),
           (unsigned) this->idle_refresh_count_, (unsigned) this->idle_refresh_skipped_,
           (unsigned) this->state_wait_timeouts_);
}

void CC1101::log_reg_status() {
  // Prints the snapshot taken at the end of setup(). Must not touch SPI: this
  // runs in the main task in parallel with radio_recv.
  if (!this->boot_regs_.valid) return;
  this->print_debug_status_("boot_log", this->boot_regs_);
}

static const char *const CC1101_KEY_RX_BW = "wmbus_radio.cc1101_rx_bw";
static const char *const CC1101_KEY_CS = "wmbus_radio.cc1101_cs";

void CC1101::setup() {
  this->apply_stored_settings_();
  // The RX filter and carrier sense were switchable from the add-on during
  // the 2026-11 bench tests. Both are settled (232 kHz default, carrier sense
  // on) and YAML-only now. A value an older build stored is dropped, not
  // applied, so it cannot change reception without anything showing it.
  for (const char *key : {CC1101_KEY_RX_BW, CC1101_KEY_CS}) {
    if (runtime_settings::load_u8(key) != runtime_settings::NONE) {
      runtime_settings::save_u8(key, runtime_settings::NONE);
      ESP_LOGW(TAG, "CC1101: dropped a value stored by the add-on (%s); YAML applies: rx_bandwidth=%u kHz, "
               "carrier_sense=%s", key, (unsigned) this->rx_bw_khz_(), this->cs_ ? "on" : "off");
    }
  }
  // CC1101 deliberately does not use the generic reset_pin/irq_pin-only setup.
  // It needs both GDO2(sync) and GDO0(FIFO threshold) for deterministic RX.
  this->spi_setup();
  if (this->gdo2_pin_ != nullptr) this->gdo2_pin_->setup();
  if (this->gdo0_pin_ != nullptr) this->gdo0_pin_->setup();
  this->irq_pin_ = this->gdo2_pin_;

  ESP_LOGI(TAG, "Setup CC1101 experimental RX path: GDO2=sync IRQ, GDO0=FIFO threshold");
  this->reset_cc1101_();
  const uint8_t version = this->read_status_(REG_VERSION);
  if (!version_responds_(version)) {
    ESP_LOGE(TAG, LOG_TR("Invalid CC1101 VERSION=0x%02X. Check SPI wiring", "Zly odczyt CC1101 VERSION=0x%02X, sprawdz SPI"), version);
    this->mark_failed();
    return;
  }
  ESP_LOGI(TAG, "CC1101 VERSION=0x%02X%s", version,
           version_known_(version) ? "" : LOG_TR(" (unknown revision, continuing)", " (nieznana rewizja, kontynuuje)"));

  this->apply_radio_profile_();
  char rf_buf[112];
  if (this->s1_()) {
    snprintf(rf_buf, sizeof(rf_buf),
             "CC1101 S1 (experimental, TI AN067 link A): freq=%.3fMHz DR=32.73kbaud fdev~48kHz RxBW~271kHz",
             this->configured_frequency_hz_ / 1000000.0f);
  } else {
    snprintf(rf_buf, sizeof(rf_buf),
             "CC1101 compat: freq=%.3fMHz DR=100kbps fdev~47kHz RxBW~%ukHz CS=%s infinite-packet",
             this->configured_frequency_hz_ / 1000000.0f, (unsigned) this->rx_bw_khz_(), this->cs_ ? "on" : "off");
  }
  this->rf_params_str_ = rf_buf;
  if (!this->validate_startup_config_()) {
    this->read_debug_regs_(this->boot_regs_);
    this->print_debug_status_("startup_config_error", this->boot_regs_);
    this->mark_failed();
    return;
  }
  this->restart_rx();
  // One SPI read serves both the after_setup report and the later boot_log
  // print (log_reg_status() is not allowed to read SPI). radio_recv does not
  // exist yet, so nothing else is on the bus.
  this->read_debug_regs_(this->boot_regs_);
  this->print_debug_status_("after_setup", this->boot_regs_);
}

void CC1101::dump_config() {
  ESP_LOGCONFIG(TAG, "  Bench RX: state_wait=%s idle_refresh_ms=%u (sync option independent)",
                this->rx_state_wait_ ? "on" : "off", (unsigned) this->idle_rx_poll_interval_ms());
  ESP_LOGCONFIG(TAG, "Transceiver: %s", this->get_name());
  LOG_PIN("  GDO0/FIFO Pin: ", this->gdo0_pin_);
  LOG_PIN("  GDO2/SYNC Pin: ", this->gdo2_pin_);
  ESP_LOGCONFIG(TAG, "  Frequency: %.3f MHz", this->configured_frequency_hz_ / 1000000.0f);
  ESP_LOGCONFIG(TAG, "  SPI/RX: experimental CC1101, requires GDO0+GDO2");
  ESP_LOGCONFIG(TAG, "  RF profile: compatibility modem profile, infinite packet mode");
  // Only when the bench option is set: users who never touch it see no line.
  if ((this->sync_15_16_ || !this->cs_ || this->rx_bw_ != 2) && !this->s1_()) {
    ESP_LOGCONFIG(TAG, "  Bench: sync_15_16=%s carrier_sense=%s (MDMCFG2=0x%02X) rx_bandwidth=%ukHz (MDMCFG4=0x%02X)",
                  this->sync_15_16_ ? "on" : "off", this->cs_ ? "on" : "off", this->exp_mdmcfg2_(),
                  (unsigned) this->rx_bw_khz_(), this->exp_mdmcfg4_());
  }
  const char *mode_str = (this->listen_mode_ == LISTEN_MODE_T1) ? "T1 only"
                       : (this->listen_mode_ == LISTEN_MODE_C1) ? "C1 only"
                       : (this->listen_mode_ == LISTEN_MODE_S1) ? "S1 only (experimental, 32.768 kcps profile)"
                       : "T1+C1 (both)";
  ESP_LOGCONFIG(TAG, "  Listen mode: %s", mode_str);
}

void CC1101::restart_rx() {
  uint8_t sync2;
  if (this->listen_mode_ == LISTEN_MODE_S1) {
    // 16-bit sync register: the last 16 chips of the S-mode sync. The modem runs
    // the S1 profile set in apply_radio_profile_() (32.768 kcps); the receiver
    // task raw-drains and packet.cpp decodes the Manchester chips.
    sync2 = 0x96;
    if (!this->flush_rx_()) return;
    this->restore_config_if_reset_();
    this->write_reg_verified_(REG_SYNC1, 0x76);
    this->write_reg_verified_(REG_SYNC0, sync2);
    this->chunk_len_ = 0;
    this->chunk_idx_ = 0;
    this->rssi_captured_ = false;
    this->last_rssi_dbm_ = -127;
    this->abort_requested_ = false;
    this->enter_rx_();
    return;
  }
  // One sync word for t1, c1 and both: 0x543D. Per EN 13757-4 the C-mode header
  // is 0x543D followed by 0x54CD (format A) or 0x543D (format B), and the last
  // 16 chips of the T-mode header also read 0x543D. Arming on 0x543D therefore
  // catches all three; the two bytes after it tell them apart (0x54 0xCD = C1-A,
  // 0x54 0x3D = C1-B, anything else = T1), which is what receive_frame() and
  // packet.cpp already expect. Until 2026-09-30 c1/both armed on 0x54CD every
  // 4th time: those arms missed T1 and C1-B outright, and a C1-A frame caught on
  // its second word lost its 0x54 0xCD marker and was parsed as T1. On a radio
  // that triggers only on real preamble such an arm also sat out its whole 5 s
  // hop, so the deaf share was well above a quarter.
  //
  // CC1101 had this settled in the same direction by its own C1 capture (issue
  // #22), where 0x54CD arrived as data; the cycle was kept only for consistency
  // with the sibling drivers, which are now fixed too.
  sync2 = 0x3D;

  if (!this->flush_rx_()) return;
  this->restore_config_if_reset_();
  this->set_sync_word_(sync2);
  this->chunk_len_ = 0;
  this->chunk_idx_ = 0;
  this->rssi_captured_ = false;
  this->last_rssi_dbm_ = -127;
  this->abort_requested_ = false;
  this->enter_rx_();
}

void CC1101::capture_rssi_() {
  const uint8_t raw = this->read_status_(REG_RSSI);
  int16_t rssi;
  if (raw >= 128) {
    rssi = ((int16_t) raw - 256) / 2 - 74;
  } else {
    rssi = ((int16_t) raw) / 2 - 74;
  }
  this->last_rssi_dbm_ = (int8_t) std::clamp<int16_t>(rssi, -127, 20);
  this->rssi_captured_ = true;
  // Bench instrument, verbose only, so the normal path gains no SPI access. Read
  // here, once per frame, because infinite packet mode never drops to IDLE on its
  // own (DN015 reads it in IDLE, right after the packet) and the estimate has to
  // belong to this frame, not to the empty channel after it.
  if (this->diag_verbose_) {
    this->last_freqest_raw_ = (int8_t) this->read_status_(REG_FREQEST);
    this->freq_error_fresh_ = true;
  }
}

// take_frame_freq_error: FREQEST for the frame, once. Two's complement in steps of
// fXOSC / 2^14 (1587 Hz at 26 MHz, datasheet 0x32). It holds the transmitter's
// crystal error plus this module's, so a value shared by all meters points at the
// module. FSCTRL0 stays 0, so there is no applied correction to report as afc.
bool CC1101::take_frame_freq_error(int32_t *afc_hz, int32_t *fei_hz) {
  if (!this->freq_error_fresh_)
    return false;
  this->freq_error_fresh_ = false;
  if (afc_hz != nullptr)
    *afc_hz = 0;
  if (fei_hz != nullptr)
    *fei_hz = (int32_t) (((int64_t) this->last_freqest_raw_ * 26000000LL) / 16384);
  return true;
}

optional<uint8_t> CC1101::drain_fifo_once_() {
  // One (stable) read for both the overflow bit and the count.
  const uint8_t rxbytes_raw = this->rxbytes_raw_();
  if ((rxbytes_raw & 0x80) != 0) {
    this->fifo_overrun_count_++;
    this->abort_requested_ = true;
    ESP_LOGW(TAG, LOG_TR("RX FIFO overflow", "Przepelnienie RX FIFO"));
    this->flush_rx_();
    return {};
  }

  const uint8_t rx_bytes = rxbytes_raw & 0x7F;
  if (rx_bytes == 0) return {};

  if (!this->rssi_captured_) this->capture_rssi_();

  // If sync is still asserted, keep one byte in FIFO while streaming.
  // Near the end / after deassert, drain everything that is left.
  const bool sync_asserted = this->gdo2_pin_ != nullptr && this->gdo2_pin_->digital_read();
  size_t safe = rx_bytes;
  if (sync_asserted && safe > 1) safe -= 1;
  if (safe == 0) return {};

  const size_t n = std::min<size_t>(safe, this->chunk_buffer_.size());
  this->read_burst_(REG_FIFO, this->chunk_buffer_.data(), n);
  this->chunk_len_ = n;
  this->chunk_idx_ = 0;
  return this->chunk_buffer_[this->chunk_idx_++];
}

optional<uint8_t> CC1101::read() {
  if (this->chunk_idx_ < this->chunk_len_) {
    return this->chunk_buffer_[this->chunk_idx_++];
  }

  const int64_t deadline = esp_timer_get_time() + CC1101_READ_POLL_US;
  while (esp_timer_get_time() < deadline) {
    if (auto byte = this->drain_fifo_once_(); byte.has_value()) {
      return byte;
    }
    if (this->abort_requested_) return {};
    esp_rom_delay_us(CC1101_POLL_STEP_US);
  }

  return {};
}

int8_t CC1101::get_rssi() { return this->last_rssi_dbm_; }

bool CC1101::consume_rx_abort_request() {
  const bool abort = this->abort_requested_;
  this->abort_requested_ = false;
  return abort;
}

uint32_t CC1101::take_fifo_overrun_count() {
  const uint32_t count = this->fifo_overrun_count_;
  this->fifo_overrun_count_ = 0;
  return count;
}

const char *CC1101::get_name() { return TAG; }

// ---------------------------------------------------------------------------
// Spectrum scanner (spectrum.h, transceiver.h)
// ---------------------------------------------------------------------------
// Datasheet SWRS061I and design note DN505 (SWRA114D). Filter: CHANBW_E=3,
// CHANBW_M=3 = 26 MHz / 448 = 58.0 kHz, the narrowest the chip has (Table 26);
// LR1121 and SX1262 use 29.3 kHz.
//
// The RSSI register is frozen once a sync word is found (section 17.3). The data
// rate is therefore 10 kbaud: the 16 sync bits alone last 1.6 ms, longer than a
// point is measured. MDMCFG2 and the sync word can stay as they are.
//
// Time to a valid RSSI (DN505, equations 3, 5, 7 and 8) with this filter and
// data rate, WAIT_TIME=0 and FILTER_LENGTH=1: first value after 0.41 ms, then
// 0.22 ms for every gain change; TI saw up to 4 gain updates there.
static constexpr uint32_t SPECTRUM_BW_HZ = 58000;
static constexpr int64_t SPECTRUM_SETTLE_US = 1300;
static constexpr uint32_t SPECTRUM_CAL_HZ = 866500000UL;  // middle of the allowed range
static constexpr uint8_t SPECTRUM_FSCTRL1 = 0x06;  // IF 152 kHz, TI's value for this filter
static constexpr uint8_t SPECTRUM_MDMCFG4 = 0xF8;  // 58.0 kHz, DRATE_E=8
static constexpr uint8_t SPECTRUM_MDMCFG3 = 0x93;  // DRATE_M=147 -> 9993 baud
static constexpr uint8_t SPECTRUM_FOCCFG = 0x00;   // FOC_LIMIT=0: do not pull towards a carrier next to the point
static constexpr uint8_t SPECTRUM_AGCCTRL2 = 0x43;  // as T1/C1, in S1 too, so the levels compare
static constexpr uint8_t SPECTRUM_AGCCTRL0 = 0x81;  // WAIT_TIME=0, AGC_FREEZE=0, FILTER_LENGTH=1 (16 samples)
static constexpr uint8_t GDO_LOW = 0x2F;            // "HW to 0"
static constexpr uint8_t RSSI_RAW_NONE = 0x80;      // -138 dBm, what the register holds before the first value

uint32_t CC1101::spectrum_begin() {
  this->flush_rx_();
  // No interrupts while scanning: GDO2 is the sync interrupt of the receiver task.
  this->write_reg_verified_(REG_IOCFG2, GDO_LOW);
  this->write_reg_verified_(REG_FSCTRL1, SPECTRUM_FSCTRL1);
  this->write_reg_verified_(REG_MDMCFG4, SPECTRUM_MDMCFG4);
  this->write_reg_verified_(REG_MDMCFG3, SPECTRUM_MDMCFG3);
  this->write_reg_verified_(REG_FOCCFG, SPECTRUM_FOCCFG);
  this->write_reg_verified_(REG_AGCCTRL2, SPECTRUM_AGCCTRL2);
  this->write_reg_verified_(REG_AGCCTRL0, SPECTRUM_AGCCTRL0);
  // Section 28.2, method 3: one full calibration here, then no charge pump
  // calibration (FSCAL3[5:4]=0) at the points, because that current does not
  // depend on the frequency. SRX then takes 0.22 ms instead of 0.79 ms; the VCO
  // is still calibrated at every point.
  this->write_reg_verified_(REG_FSCAL3, EXP_FSCAL3);
  this->set_frequency_(SPECTRUM_CAL_HZ);
  this->strobe_(CC1101_SCAL);
  delay(2);
  this->write_reg_verified_(REG_FSCAL3, (uint8_t) (this->read_reg_(REG_FSCAL3) & ~0x30));
  this->chunk_len_ = 0;
  this->chunk_idx_ = 0;
  return SPECTRUM_BW_HZ;
}

void CC1101::spectrum_tune(uint32_t freq_hz) {
  this->spectrum_point_ok_ = false;
  // IDLE first: the synthesizer is calibrated on the way from IDLE to RX.
  this->strobe_(CC1101_SIDLE);
  if (!this->wait_marcstate_(0x01)) return;
  // Read back like every other register (issue #22), but in one burst. A point
  // whose frequency did not land gives no reading instead of a wrong one.
  const uint32_t freq = (uint32_t) (((uint64_t) freq_hz << 16) / CC1101_FOSC_HZ);
  const uint8_t want[3] = {(uint8_t) (freq >> 16), (uint8_t) (freq >> 8), (uint8_t) freq};
  uint8_t got[3] = {0, 0, 0};
  this->write_burst_(REG_FREQ2, want, sizeof(want));
  this->read_burst_(REG_FREQ2, got, sizeof(got));
  if (std::memcmp(want, got, sizeof(want)) != 0) return;
  this->strobe_(CC1101_SRX);
  if (!this->wait_marcstate_(0x0D)) return;
  this->spectrum_rx_us_ = esp_timer_get_time();
  this->spectrum_point_ok_ = true;
}

bool CC1101::spectrum_read(float *dbm) {
  if (!this->spectrum_point_ok_) return false;
  int64_t left_us = SPECTRUM_SETTLE_US - (esp_timer_get_time() - this->spectrum_rx_us_);
  // Sleep a tick rather than spin: on a single-core ESP32-C3 this task would
  // otherwise take most of the time from WiFi. A tick can end at once, so the
  // rest is still waited out below.
  if (left_us > 300) {
    vTaskDelay(1);
    left_us = SPECTRUM_SETTLE_US - (esp_timer_get_time() - this->spectrum_rx_us_);
  }
  if (left_us > 0) esp_rom_delay_us((uint32_t) left_us);
  const uint8_t raw = cc1101_stable_read([this]() { return this->read_status_(REG_RSSI); });
  if (raw == RSSI_RAW_NONE) return false;
  // Offset 74 dB as in capture_rssi_(), but in the chip's 0.5 dB steps.
  *dbm = (float) (int8_t) raw / 2.0f - 74.0f;
  return true;
}

// Every register spectrum_begin() and spectrum_tune() changed, from the same
// values as apply_radio_profile_(). false = one of them did not take its value.
bool CC1101::spectrum_restore_() {
  bool ok = this->set_frequency_(this->configured_frequency_hz_);
  ok &= this->write_reg_verified_(REG_FSCTRL1, EXP_FSCTRL1);
  ok &= this->write_reg_verified_(REG_MDMCFG4, this->exp_mdmcfg4_());
  ok &= this->write_reg_verified_(REG_MDMCFG3, this->exp_mdmcfg3_());
  ok &= this->write_reg_verified_(REG_FOCCFG, EXP_FOCCFG);
  ok &= this->write_reg_verified_(REG_AGCCTRL2, this->exp_agcctrl2_());
  ok &= this->write_reg_verified_(REG_AGCCTRL0, this->exp_agcctrl0_());
  ok &= this->write_reg_verified_(REG_FSCAL3, EXP_FSCAL3);
  ok &= this->write_reg_verified_(REG_IOCFG2, EXP_IOCFG2);
  this->strobe_(CC1101_SCAL);
  delay(2);
  return ok;
}

void CC1101::spectrum_end() {
  this->flush_rx_();
  if (!this->spectrum_restore_()) {
    // A register left at its scan value would mean a board that hears nothing
    // until someone restarts it. Start the chip from its reset state instead,
    // with the whole profile, as setup() does.
    ESP_LOGW(TAG, LOG_TR("CC1101: registers did not return after the scan, resetting the radio",
                         "CC1101: rejestry nie wrocily po skanie, resetuje radio"));
    this->reset_cc1101_();
    this->apply_radio_profile_();
    if (!this->validate_startup_config_()) {
      ESP_LOGE(TAG, LOG_TR("CC1101: the radio is still misconfigured after the scan; restart the board and check "
                           "the SPI wiring",
                           "CC1101: radio nadal ma zla konfiguracje po skanie; zrestartuj plytke i sprawdz "
                           "polaczenia SPI"));
    }
  }
  this->restart_rx();
}

}  // namespace wmbus_radio
}  // namespace esphome
