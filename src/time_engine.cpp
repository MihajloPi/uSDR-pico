/*
 * time_engine.cpp
 *
 * Created: May 2022
 * Author: Arjan te Marvelde
 *
 * Signal processing of RX and TX branch, to be run on the second processor
 * core.
 * Each branch has a dedicated routine that must run on set times.
 * The period is determined by reads from the inter-core fifo, by the Dsp::Run()
 * routine.
 * This fifo is written from core0 from a 16us timer callback routine (i.e.
 * 62.5kHz)
 *
 * The RX branch:
 * - Sample I and Q QSD channels, and shift into I and Q delay line (62.5 kHz
 *   per channel)
 * - Low pass filter: Fc=4kHz
 * - Quarter rate (15.625 kHz) to improve low freq behavior of Hilbert transform
 * - Calculate 15 tap Hilbert transform on Q
 * - Demodulate, taking proper delays into account
 * - Push to Audio output DAC
 *
 * Always perform audio sampling (62.5kHz) and level detections, in case of VOX
 * active
 *
 * The TX branch (if VOX or PTT):
 * - Low pass filter: Fc=3kHz
 * - Eight rate (7.8125 kHz) to improve low F behavior of Hilbert transform
 * - Generate Q samples by doing a Hilbert transform
 * - Push I and Q to QSE output DACs
 *
 */

#include "time_engine.h"

#include <string.h>

#include "hardware/pwm.h"

#include "usdr.h"

// All functions used during signal processing are placed in RAM for speed.
namespace usdr {
namespace {

/*
 * Low pass FIR filters Fc=3, 7 and 15 kHz (see http://t-filter.engineerjs.com/)
 * Settings: sample rates 62500, 31250 or 15625 Hz, stopband -40dB, passband
 * ripple 5dB
 * Note: 8 bit precision, so divide sum by 256 (this could be improved when
 * 32bit accumulator)
 *
 * Alternatives for other pass bands and sample rates:
 * Pass: 0-3000, Stop: 6000-31250
 *   3, 3, 5, 7, 9, 10, 11, 11, 11, 10, 9, 7, 5, 3, 3
 * Pass: 0-3000, Stop: 6000-15625
 *   -2, -3, -3, 1, 10, 21, 31, 35, 31, 21, 10, 1, -3, -3, -2
 * Pass: 0-7000, Stop: 10000-31250
 *   -2, -1, 1, 7, 16, 26, 33, 36, 33, 26, 16, 7, 1, -1, -2
 * Pass: 0-7000, Stop: 10000-15625
 *   -1, 4, 9, 2, -12, -2, 40, 66, 40, -2, -12, 2, 9, 4, -1
 * Pass: 0-15000, Stop: 20000-31250
 *   -1, 3, 12, 6, -12, -4, 40, 69, 40, -4, -12, 6, 12, 3, -1
 */
// Pass: 0-3000, Stop: 4500-7812, at 15625 Hz sampling
// The table is placed in RAM for speed
const int16_t __not_in_flash("TimeEngineTable") kLowPass3kHz[15] = {
    3, 4, -3, -14, -15, 6, 38, 53, 38, 6, -15, -14, -3, 4, 3};

template <typename T, int kSize>
__force_inline void ShiftIn(T (&line)[kSize], int32_t sample) {
  for (int i = 0; i < kSize - 1; ++i) {
    line[i] = line[i + 1];
  }
  line[kSize - 1] = sample;
}

template <typename T>
__force_inline int32_t LowPass(const T (&line)[15]) {
  int32_t sum = 0;
  for (int i = 0; i < 15; ++i) {
    sum += line[i] * kLowPass3kHz[i];
  }
  return sum / 256;
}

// Classic Hilbert transform 15 taps, 12 bits (see Iowa Hills calculator)
template <typename T>
__force_inline int32_t Hilbert(const T (&line)[15]) {
  const int32_t sum = (line[0] - line[14]) * 315 + (line[2] - line[12]) * 440 +
                      (line[4] - line[10]) * 734 + (line[6] - line[8]) * 2202;
  return sum / 4096;
}

__force_inline int32_t Clip(int32_t value, int32_t max) {
  return (value < 0) ? 0 : ((value > max) ? max : value);
}

}  // namespace

void TimeEngine::Clear() {
  i_sample_ = kDacBias;
  q_sample_ = kDacBias;
  a_sample_ = kDacBias;
  memset(i_raw_, 0, sizeof(i_raw_));
  memset(q_raw_, 0, sizeof(q_raw_));
  memset(i_filtered_, 0, sizeof(i_filtered_));
  memset(q_filtered_, 0, sizeof(q_filtered_));
  memset(a_raw_, 0, sizeof(a_raw_));
  memset(a_filtered_, 0, sizeof(a_filtered_));
}

bool __not_in_flash("TimeEngine") TimeEngine::ExchangeTx(int32_t a) {
  a_sample_ = a;  // Store A sample for background processing
  pwm_set_gpio_level(kPinDacI, i_sample_);
  pwm_set_gpio_level(kPinDacQ, q_sample_);
  return true;
}

bool __not_in_flash("TimeEngine") TimeEngine::ExchangeRx(int32_t i, int32_t q) {
  q_sample_ = q;  // Store I and Q samples for background processing
  i_sample_ = i;
  pwm_set_gpio_level(kPinDacA, a_sample_);
  return true;
}

/** CORE1: RX Branch **/
/*
 * Execute RX branch signal processing
 * max time to spend is <64us (kSampleUs)
 * The pre-processed I/Q samples are passed in i_sample_ and q_sample_
 * The calculated A sample is passed in a_sample_
 */
void __not_in_flash("TimeEngine") TimeEngine::ProcessRx(Mode mode) {
  ShiftIn(q_raw_, q_sample_);
  ShiftIn(i_raw_, i_sample_);
  ShiftIn(q_filtered_, LowPass(q_raw_));
  ShiftIn(i_filtered_, LowPass(i_raw_));

  /*** DEMODULATION, I is 7 samples back to match the Hilbert transform ***/
  const int32_t i = i_filtered_[7];
  int32_t a = a_sample_;
  switch (mode) {
    case Mode::kUsb:
      a = i - Hilbert(q_filtered_);
      break;
    case Mode::kLsb:
      a = i + Hilbert(q_filtered_);
      break;
    case Mode::kAm:
      // sqrt(sqr(i)+sqr(q)), approximated
      a = Magnitude(i, q_filtered_[7]);
      break;
    case Mode::kCw:  // Not implemented
      break;
  }

  /*** AUDIO GENERATION, scale -18dB and add bias level ***/
  a_sample_ = Clip(a / 64 + kDacBias, kDacRange);
}

/** CORE1: TX branch **/
/*
 * Execute TX branch signal processing,
 * max time to spend is <64us (kSampleUs)
 * The pre-processed audio sample is passed in a_sample_
 * The calculated I and Q samples are passed in i_sample_ and q_sample_
 */
void __not_in_flash("TimeEngine") TimeEngine::ProcessTx(Mode mode) {
  ShiftIn(a_raw_, a_sample_);
  ShiftIn(a_filtered_, LowPass(a_raw_));

  /*** MODULATION, I is 7 samples back to match the Hilbert transform ***/
  const int16_t i = a_filtered_[7];
  int16_t q = 0;
  switch (mode) {
    case Mode::kUsb:
      q = -Hilbert(a_filtered_);
      break;
    case Mode::kLsb:
      q = Hilbert(a_filtered_);
      break;
    case Mode::kAm:
      q = i;  // I and Q values are identical
      break;
    case Mode::kCw:  // Not implemented, keep Q at bias level
      break;
  }

  /*
   * Write I and Q to QSE DACs
   * Need to multiply AC with kDacRange/kAdcRange (appr 1/8)
   * Any case: clip to range
   */
  q_sample_ = Clip(kDacBias - q / 8, kDacRange - 1);
  i_sample_ = Clip(kDacBias + i / 8, kDacRange - 1);
}

}  // namespace usdr
