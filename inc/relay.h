/*
 * relay.h
 *
 * Created: Nov 2021
 * Author: Arjan te Marvelde
 *
 * See relay.cpp for more information
 */
#ifndef USDR_PICO_RELAY_H_
#define USDR_PICO_RELAY_H_

#include <stdint.h>

#include "i2c_device.h"

namespace usdr {

// Relay::SetBand() values
enum BandFilter : uint8_t {
  kLpf2 = 0x01,
  kBpf6 = 0x02,
  kBpf12 = 0x04,
  kBpf24 = 0x08,
  kBpf40 = 0x10,
};

// Relay::SetAttenuator() values
enum Attenuator : uint8_t {
  kAttenuate30 = 0x06,
  kAttenuate20 = 0x04,
  kAttenuate10 = 0x02,
  kAttenuateNone = 0x00,
  kPreamp10 = 0x01,
};

class Relay {
 public:
  explicit Relay(i2c_inst_t* bus);
  Relay(const Relay&) = delete;
  Relay& operator=(const Relay&) = delete;

  void Init();

  // The setters accept any combination of relay bits
  void SetBand(uint8_t bits);
  void SetAttenuator(uint8_t bits);

  // Return the relay bits, or a negative SDK error code
  int GetBand() const;
  int GetAttenuator() const;

 private:
  I2cDevice rx_expander_;
  I2cDevice bpf_expander_;
};

}  // namespace usdr

#endif  // USDR_PICO_RELAY_H_
