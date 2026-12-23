/*
 * relay.cpp
 *
 * Created: Nov 2021
 * Author: Arjan te Marvelde
 *
 * Two PCF8574 expanders are on the I2C bus, one on the RX and one on the BPF
 * board.
 * The RX (0x42) bit assignments:
 *  0x03: Enable -20dB and -10dB attenuators    kAttenuate30
 *  0x01: Enable -20dB attenuator               kAttenuate20
 *  0x02: Enable -10dB attenuator               kAttenuate10
 *  0x04: Enable +10dB pre-amplifier            kPreamp10
 *  0x00: No attenuator or pre-amp              kAttenuateNone
 *
 * The BPF (0x40) bit assignments:
 *  0x01: Enable LPF  2.5 MHz                   kLpf2
 *  0x02: Enable BPF  2.0 - 6.0 MHz             kBpf6
 *  0x04: Enable BPF  5.0 -12.0 MHz             kBpf12
 *  0x08: Enable BPF 10.0 -24.0 MHz             kBpf24
 *  0x10: Enable BPF 20.0 -40.0 MHz             kBpf40
 *
 */
#include "relay.h"

#include "pico/stdlib.h"

#include "usdr.h"

namespace usdr {
namespace {

// Both transfers are tried twice
void WriteBits(const I2cDevice& device, uint8_t bits) {
  if (device.Write(&bits, 1) < 0) {
    device.Write(&bits, 1);
  }
  sleep_ms(1);
}

int ReadBits(const I2cDevice& device) {
  uint8_t bits = 0;
  int result = device.Read(&bits, 1);
  if (result < 0) {
    result = device.Read(&bits, 1);
  }
  return (result < 0) ? result : bits;
}

}  // namespace

Relay::Relay(i2c_inst_t* bus)
    : rx_expander_(bus, kI2cAddressRx), bpf_expander_(bus, kI2cAddressBpf) {}

void Relay::Init() {
  SetAttenuator(kAttenuateNone);
  sleep_ms(1);
  SetBand(kBpf12);
}

void Relay::SetBand(uint8_t bits) { WriteBits(bpf_expander_, bits); }

void Relay::SetAttenuator(uint8_t bits) {
  WriteBits(rx_expander_, bits & 0x07);
}

int Relay::GetBand() const { return ReadBits(bpf_expander_); }

int Relay::GetAttenuator() const { return ReadBits(rx_expander_); }

}  // namespace usdr
