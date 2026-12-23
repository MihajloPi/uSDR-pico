/*
 * time_engine.h
 *
 * Time domain signal processing, see time_engine.cpp for more information
 */
#ifndef USDR_PICO_TIME_ENGINE_H_
#define USDR_PICO_TIME_ENGINE_H_

#include <stdint.h>

#include "dsp_common.h"

namespace usdr {

// Has the same interface as FftEngine
class TimeEngine {
 public:
  static constexpr int kFcOffset = 0;  // Must be 0 for time-domain DSP
  static constexpr int kBlockSize = 1;
  static constexpr bool kUsesIfAgc = false;

  TimeEngine() = default;
  TimeEngine(const TimeEngine&) = delete;
  TimeEngine& operator=(const TimeEngine&) = delete;

  bool ExchangeRx(int32_t i, int32_t q);
  bool ExchangeTx(int32_t a);
  void ProcessRx(Mode mode);
  void ProcessTx(Mode mode);

  // Removes old samples. Reception and transmission share buffers, so use this
  // when switching between them.
  void Clear();
  void CaptureLoad() {}
  void PrintStatus() const {}

 private:
  static constexpr int kTaps = 15;

  // Latest processed sample values, shared with the timer callback
  volatile int32_t i_sample_ = 0;
  volatile int32_t q_sample_ = 0;
  volatile int32_t a_sample_ = 0;

  // Delay lines, raw samples minus DC bias and filtered samples
  int32_t i_raw_[kTaps] = {};
  int32_t q_raw_[kTaps] = {};
  int32_t i_filtered_[kTaps] = {};
  int32_t q_filtered_[kTaps] = {};
  int16_t a_raw_[kTaps] = {};
  int16_t a_filtered_[kTaps] = {};
};

}  // namespace usdr

#endif  // USDR_PICO_TIME_ENGINE_H_
