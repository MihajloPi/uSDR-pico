/*
 * dsp.h
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * See dsp.cpp for more information
 *
 * The selection between time or frequency domain processing is made with
 * kUseFftEngine in usdr.h
 */
#ifndef USDR_PICO_DSP_H_
#define USDR_PICO_DSP_H_

#include <stdint.h>
#include <type_traits>

#include "pico/sem.h"
#include "pico/time.h"

#include "dsp_common.h"
#include "fft_engine.h"
#include "time_engine.h"
#include "usdr.h"

namespace usdr {

enum class VoxLevel { kOff, kLow, kMedium, kHigh };

enum class AgcSpeed { kNone, kSlow, kFast };

/*
 * Runs the signal processing on core 1.
 * There can be only one instance, as it owns the ADC, the DACs and core 1.
 */
class Dsp {
 public:
  using Engine = std::conditional_t<kUseFftEngine, FftEngine, TimeEngine>;

  // Offset of the VFO with respect to the tuned frequency
  static constexpr int kFcOffset = Engine::kFcOffset;

  Dsp() = default;
  Dsp(const Dsp&) = delete;
  Dsp& operator=(const Dsp&) = delete;

  // Starts processing on core 1
  void Init();

  void SetMode(Mode mode) { mode_ = mode; }
  void SetVox(VoxLevel level);
  void SetAgc(AgcSpeed speed) { agc_speed_ = speed; }

  // Transmission starts when PTT or VOX is active, or when forced. It stops
  // after kTxTimeLimitS. There is no transmission in CW mode.
  void SetPtt(bool active) { ptt_active_ = active; }

  // Keeps transmitting while enabled, regardless of PTT and VOX
  void ForceTx(bool enable) { tx_forced_ = enable; }
  bool tx_enabled() const { return tx_enabled_; }

  // Returns S value 1-9, or 91-94 for S9 +10dB to S9 +40dB
  int GetSMeter() const;

  // Diagnostics
  void PrintOverruns() const;
  void PrintLevels() const;

 private:
  static constexpr int kNumChannels = 3;
  // Nr of samples for integration, maximum is about 10
  static constexpr int kAdcSamples = 6;
  // Bias shift size for the moving average; length is 2^kBiasShift
  static constexpr int kBiasShift = 8;
  static constexpr int kBiasLength = 1 << kBiasShift;

  static void Core1Main();
  static void OnDmaComplete();
  static bool OnTimer(repeating_timer_t* timer);

  void Run();
  void InitDac();
  void InitAdc();
  void StartAdc();
  void ProcessSample();
  void UpdateBias();
  void UpdateIfGain();
  void UpdateVox();
  bool MayTransmit(Mode mode);

  uint16_t rssi_level() const { return rssi_ >> 16; }
  uint16_t audio_level() const { return audio_level_ >> 16; }

  static Dsp* instance_;  // For interrupt handlers without parameters
  // Static, so the large buffers are not part of the initialized data in flash
  static Engine engine_;

  semaphore_t block_ready_ = {};  // Triggers the processing loop
  repeating_timer_t timer_ = {};

  volatile Mode mode_ = Mode::kUsb;
  volatile bool ptt_active_ = false;
  volatile bool tx_forced_ = false;
  volatile bool tx_enabled_ = false;  // TX branch active
  int tx_blocks_ = 0;  // Nr of blocks transmitted since the last release

  volatile AgcSpeed agc_speed_ = AgcSpeed::kSlow;
  int32_t if_gain_ = 1 << 16;  // Integrator for if_agc_ (fixed point 16.16)

  volatile uint16_t vox_count_ = 0;  // Linger time in # of blocks
  volatile uint16_t vox_level_ = 0;  // Threshold, 0 when VOX is disabled
  // Is set when audio energy > vox level (and not OFF)
  volatile bool vox_active_ = false;

  // Signal levels for IF and Audio ADC channels (fixed point 16.16)
  volatile uint32_t rssi_ = 0;
  volatile uint32_t audio_level_ = 0;
  // Factor as level adjustment (IF, RX audio, TX audio)
  volatile uint16_t if_agc_ = 1;
  volatile uint16_t rx_agc_ = 1;
  volatile uint16_t tx_agc_ = 1;

  // Overrun counters (could be underrun too), negative when timeout is too
  // early
  volatile int32_t block_overrun_ = 0;
  volatile int adc_overrun_ = 0;

  // ADC sample buffers, filled by DMA (one per channel)
  volatile uint16_t adc_samples_[kAdcSamples][kNumChannels] = {};
  // ADC dynamic bias (DC) level: running average of kBiasLength samples
  uint16_t bias_history_[kBiasLength][kNumChannels] = {};
  uint32_t bias_sum_[kNumChannels] = {
      kAdcBias * kBiasLength, kAdcBias * kBiasLength, kAdcBias * kBiasLength};
  volatile uint16_t bias_[kNumChannels] = {kAdcBias, kAdcBias, kAdcBias};
  int bias_index_ = 0;
};

}  // namespace usdr

#endif  // USDR_PICO_DSP_H_
