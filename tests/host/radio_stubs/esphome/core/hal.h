// SPDX-License-Identifier: GPL-3.0-or-later
// Host stand-ins for the ESPHome and ESP-IDF calls a radio driver makes. Time
// is simulated: it moves only when the driver waits (fake_now_us).
#pragma once
#include <cstdint>
extern int64_t fake_now_us;
extern int fake_sleeps;
namespace esphome {
namespace gpio {
enum InterruptType : uint8_t { INTERRUPT_RISING_EDGE = 1, INTERRUPT_FALLING_EDGE = 2 };
}
class InternalGPIOPin {
 public:
  virtual ~InternalGPIOPin() = default;
  virtual void setup() {}
  virtual bool digital_read() { return false; }
  virtual void digital_write(bool value) {}
  template<typename T> void attach_interrupt(void (*)(T *), T *, gpio::InterruptType) {}
};
inline uint32_t millis() { return (uint32_t) (fake_now_us / 1000); }
inline uint32_t micros() { return (uint32_t) fake_now_us; }
inline void delay(uint32_t ms) {
  fake_sleeps++;
  fake_now_us += (int64_t) ms * 1000;
}
inline void delayMicroseconds(uint32_t us) { fake_now_us += us; }
}  // namespace esphome
