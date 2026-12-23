/*
 * fft_engine.h
 *
 * Frequency domain signal processing, see fft_engine.cpp for more information
 */
#ifndef USDR_PICO_FFT_ENGINE_H_
#define USDR_PICO_FFT_ENGINE_H_

#include <stdint.h>

#include "dsp_common.h"
#include "fix_fft.h"

namespace usdr {

class FftEngine {
 public:
  // RX carrier in bin kFftSize/4 ==> kSampleRate/4
  static constexpr int kFcOffset = kSampleRate / 4;
  // Number of samples between calls of ProcessRx() or ProcessTx()
  static constexpr int kBlockSize = kFftSize / 2;
  static constexpr bool kUsesIfAgc = true;

  FftEngine() = default;
  FftEngine(const FftEngine&) = delete;
  FftEngine& operator=(const FftEngine&) = delete;

  // Called for every sample from the timer callback. These exchange samples
  // between the ADC, the buffers and the DACs.
  // Return true when a block is ready to be processed.
  bool ExchangeRx(int32_t i, int32_t q);
  bool ExchangeTx(int32_t a);

  // Process one block, called in background
  void ProcessRx(Mode mode);
  void ProcessTx(Mode mode);

  // Removes old samples. Reception and transmission share buffers, so use this
  // when switching between them.
  void Clear();

  // Captures how far we are in sampling the next block
  void CaptureLoad();

  // Prints processor load and FFT scaling
  void PrintStatus() const;

 private:
  enum class Sidebands { kLsb, kUsb, kBoth };

  bool Advance();
  void Downshift();
  void ClearBins(int first, int last);
  void ShapeEdge(int first, int step);
  void Bandpass(int low_bin, int high_bin, Sidebands sidebands);
  void CopyBin(int to, int from);
  void MoveBin(int to, int from);

  // I, Q and A sample queues, 3 buffers each
  alignas(4) int16_t i_buf_[3][kBlockSize] = {};
  alignas(4) int16_t q_buf_[3][kBlockSize] = {};
  alignas(4) int16_t a_buf_[3][kBlockSize] = {};
  // Real and imaginary FFT buffers
  alignas(4) int16_t xi_buf_[kFftSize] = {};
  alignas(4) int16_t xq_buf_[kFftSize] = {};

  // Sample buffer indexes, updated by timer callback
  volatile int active_ = 0;     // I, Q, A active buffer number (0..2)
  volatile uint32_t tick_ = 0;  // Index in active buffer

  volatile uint32_t load_ = 0;  // Load indicator DSP loop
  volatile int fft_scale_ = 0;
  volatile int ifft_scale_ = 0;
};

}  // namespace usdr

#endif  // USDR_PICO_FFT_ENGINE_H_
