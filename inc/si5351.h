/*
 * si5351.h
 *
 * Created: March 2021
 * Author: Arjan
 *
 * Driver for Si5351A chip.
 * VFO 0 is a quadrature clock on outputs 0 and 1,
 * VFO 1 is a regular clock on output 2.
 *
 * VFO 0 allows to set frequency and phase offsets of 0-90-180-270 deg (delay
 * clk1 wrt clk0)
 * VFO 1 just allows to set frequency, phase is ignored
 *
 * Make regular calls to Evaluate() to change the frequency.
 * To get smooth tuning, a suggested interval is 0.1sec, e.g. from a timer loop
 *
 * See si5351.cpp for more information
 */
#ifndef USDR_PICO_SI5351_H_
#define USDR_PICO_SI5351_H_

#include <stdint.h>

#include "i2c_device.h"

namespace usdr {

// Phase of clk1 with respect to clk0, in quarter waves
enum class Phase : uint8_t { k0Deg, k90Deg, k180Deg, k270Deg };

struct Vfo {
  uint32_t freq = 0;           // type can hold up to 4GHz
  Phase phase = Phase::k0Deg;  // only used for VFO 0
  uint8_t ri = 0;              // Ri (1 .. 128), but should be 1 for VFO 0
  uint8_t msi = 0;             // MSi parameter a (4, 6, 8 .. 126)
  double msn = 0;              // MSN (24.0 .. 35.9999)
};

class Si5351 {
 public:
  static constexpr int kNumVfos = 2;

  explicit Si5351(i2c_inst_t* bus);
  Si5351(const Si5351&) = delete;
  Si5351& operator=(const Si5351&) = delete;

  void Init();

  // Switches the outputs of a VFO on or off
  void Enable(int index, bool enable);

  // Sets the phase of VFO 0
  void SetPhase(Phase phase) { vfo_[0].phase = phase; }

  // Tunes a VFO if the frequency differs from the current setting.
  // Returns true when the frequency was changed.
  bool Evaluate(int index, uint32_t freq);

  // Reads chip registers, from first to first+length-1
  void ReadRegisters(uint8_t* data, uint8_t first, uint8_t length) const;

  // index must be valid
  const Vfo& vfo(int index) const { return vfo_[index]; }

  static constexpr bool IsValid(int index) {
    return (index >= 0) && (index < kNumVfos);
  }

 private:
  void WriteMsn(int index);
  void WriteMsi(int index);

  I2cDevice device_;
  Vfo vfo_[kNumVfos];  // 0: clk0 / clk1     1: clk2
};

}  // namespace usdr

#endif  // USDR_PICO_SI5351_H_
