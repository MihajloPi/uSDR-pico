/*
 * dsp_common.h
 *
 * Definitions shared by the signal processing engines.
 */
#ifndef USDR_PICO_DSP_COMMON_H_
#define USDR_PICO_DSP_COMMON_H_

#include <stdint.h>

#include "pico.h"

namespace usdr {

enum class Mode { kUsb, kLsb, kAm, kCw };

// Every kSampleUs one sample of each channel is processed. This determines the
// effective sample rate.
inline constexpr int kSampleUs = 64;
inline constexpr int kSampleRate = 1000000 / kSampleUs;  // 15625 Hz

/*
 * kDacRange defines PWM cycle, determining DAC resolution and PWM frequency.
 * DAC resolution = Vcc / kDacRange
 * PWM frequency = Fsys / kDacRange
 * A value of 250 means 125MHz/250=500kHz
 * ADC is 12 bit, so resolution is by definition 4096
 */
inline constexpr int kDacRange = 256;
inline constexpr int kDacBias = kDacRange / 2;
inline constexpr int kAdcRange = 4096;
inline constexpr int kAdcBias = kAdcRange / 2;

__force_inline constexpr int Abs(int x) { return (x < 0) ? -x : x; }

/*
 * Calculation of vector length:
 * Z = alpha*max(i,q) + beta*min(i,q);
 * alpha = 1/1, beta = 3/8 (error<6.8%)
 * alpha = 15/16, beta = 15/32 (error<6.25%)
 * Better algorithm:
 * Z = max( max(i,q), alpha*max(i,q)+beta*min(i,q) )
 * alpha = 29/32, beta = 61/128 (error<2.4%)
 */
__force_inline constexpr uint16_t Magnitude(int16_t i, int16_t q) {
  const int abs_i = Abs(i);
  const int abs_q = Abs(q);
  const int high = (abs_i > abs_q) ? abs_i : abs_q;
  const int low = (abs_i > abs_q) ? abs_q : abs_i;
  const int estimate = (29 * high / 32) + (61 * low / 128);
  return (high > estimate) ? high : estimate;
}

}  // namespace usdr

#endif  // USDR_PICO_DSP_COMMON_H_
