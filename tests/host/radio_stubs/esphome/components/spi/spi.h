// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "esphome/core/hal.h"
#include <cstddef>
#include <cstdint>
namespace esphome {
class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void dump_config() {}
  void mark_failed() { failed = true; }
  bool failed{false};
};
namespace spi {
enum SPIBitOrder { BIT_ORDER_MSB_FIRST };
enum SPIClockPolarity { CLOCK_POLARITY_LOW };
enum SPIClockPhase { CLOCK_PHASE_LEADING };
enum SPIDataRate : uint32_t { DATA_RATE_2MHZ = 2000000 };
class SPIDelegate {
 public:
  virtual ~SPIDelegate() = default;
  virtual void begin_transaction() = 0;
  virtual uint8_t transfer(uint8_t data) = 0;
  virtual void transfer(uint8_t *ptr, size_t length) = 0;
  virtual void end_transaction() = 0;
};
template<SPIBitOrder, SPIClockPolarity, SPIClockPhase, SPIDataRate> class SPIDevice {
 public:
  void spi_setup() {}

 protected:
  SPIDelegate *delegate_{nullptr};
};
}  // namespace spi
}  // namespace esphome
