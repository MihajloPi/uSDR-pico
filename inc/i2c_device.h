/*
 * i2c_device.h
 *
 * One device on an I2C bus.
 * The blocking SDK functions return too soon, potentially causing overlapping
 * calls. These wrappers use the timeout variants instead.
 */
#ifndef USDR_PICO_I2C_DEVICE_H_
#define USDR_PICO_I2C_DEVICE_H_

#include <stddef.h>
#include <stdint.h>

#include "hardware/i2c.h"

namespace usdr {

class I2cDevice {
 public:
  I2cDevice(i2c_inst_t* bus, uint8_t address) : bus_(bus), address_(address) {}

  // Return the number of bytes transferred, or a negative SDK error code.
  // With nostop set, the bus is kept for a following transfer.
  int Write(const uint8_t* data, size_t length, bool nostop = false) const;
  int Read(uint8_t* data, size_t length, bool nostop = false) const;

  // Reads without timeout.
  int ReadBlocking(uint8_t* data, size_t length) const;

 private:
  i2c_inst_t* bus_;
  uint8_t address_;
};

}  // namespace usdr

#endif  // USDR_PICO_I2C_DEVICE_H_
