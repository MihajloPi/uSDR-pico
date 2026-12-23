#include "i2c_device.h"

namespace usdr {
namespace {

// Transaction time: 10 bits * 10 usec cycle * length, with factor 2 margin
constexpr uint TransactionUs(size_t length) {
  return (static_cast<uint>(length) + 1) * 10 * 10 * 2;
}

}  // namespace

int I2cDevice::Write(const uint8_t* data, size_t length, bool nostop) const {
  return i2c_write_timeout_us(bus_, address_, data, length, nostop,
                              TransactionUs(length));
}

int I2cDevice::Read(uint8_t* data, size_t length, bool nostop) const {
  return i2c_read_timeout_us(bus_, address_, data, length, nostop,
                             TransactionUs(length));
}

int I2cDevice::ReadBlocking(uint8_t* data, size_t length) const {
  return i2c_read_blocking(bus_, address_, data, length, false);
}

}  // namespace usdr
