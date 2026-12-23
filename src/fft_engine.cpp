/*
 * fft_engine.cpp
 *
 * Created: May 2022
 * Author: Arjan te Marvelde
 *
 * Signal processing of RX and TX branch, to be run on the second processor core
 * (CORE1).
 * A branch has a dedicated routine that must run on set times.
 * In this case it runs when half kFftSize of samples is ready to be processed.
 *
 *
 * The pace for sampling is set by a timer at 64usec (15.625 kHz)
 * The associated timer callback routine:
 * - handles data transfer to/from physical interfaces
 * - starts a new ADC conversion sequence
 * - maintains tick_ counter
 * - when tick_ == kFftSize/2 (one buffer), the dsp-loop is triggered.
 *
 * The ADC functions in round-robin and fifo mode, triggering IRQ after 3
 * conversions (ADC[0..2])
 * The ADC FIFO IRQ handler reads the 3 samples from the fifo after stopping the
 * ADC
 *
 * Buffer structure, built from half kFftSize buffers.
 * The I, Q and A external interfaces communicate each through 3x buffers.
 * One buffer is being filled or emptied, depending on data direction.
 * The other two are swapped with the FFT signal processing buffers.
 * Since we use complex FFT, the algorithm uses 4x buffers.
 *
 * I, Q and A buffers are used as queues. RX case looks like:
 *
 *        +--+--+--+                                   +--+--+--+
 *  i --> |  |  |  |                                   |  |  |  | --> a
 *        +--+--+--+                                   +--+--+--+
 *            \  \  \     +--+--+                     /  /
 *             ---------> |  |  |                    /  /
 *                        +--+--+    FFT-DSP-iFFT ------
 *             ---------> |  |  |
 *            /  /  /     +--+--+
 *        +--+--+--+
 *  q --> |  |  |  |
 *        +--+--+--+
 *
 * RX, when triggered by timer callback:
 * - The oldest two I and Q buffers are copied into the FFT buffers
 * - FFT is executed
 * - Signal processing is done
 * - iFFT is executed
 * - The oldest real FFT buffer is moved to the A output queue
 *
 *        +--+--+--+                                   +--+--+--+
 *  a --> |  |  |  |                                   |  |  |  | --> i
 *        +--+--+--+                                   +--+--+--+
 *            \  \  \     +--+--+                     /  /
 *              --------> |  |  |                 -------
 *                        +--+--+    FFT-DSP-iFFT
 *                        |  |  |                 -------
 *                        +--+--+                     \  \
 *                                                     +--+--+--+
 *                                                     |  |  |  | --> q
 *                                                     +--+--+--+
 *
 * TX, when triggered by timer callback:
 * - The oldest two A buffers are copied to the real FFT buffer, the imaginary
 *   FFT buffer is nulled
 * - FFT is executed
 * - Signal processing is done
 * - iFFT is executed
 * - The oldest FFT buffers are appended to the I/Q output queues
 *
 * The bin step is the sampling frequency divided by the kFftSize.
 * So for kSampleRate=15625 and kFftSize=1024 this step is 15625/1024=15.259 Hz
 * The Subcarrier offset (Fc) is at about half the Nyquist frequency: bin 256 or
 * 3906 Hz
 *
 */

#include "fft_engine.h"

#include <stdio.h>
#include <string.h>

#include "hardware/pwm.h"

#include "usdr.h"

/*
 * FFT buffer allocation
 * Buffer size is kFftSize/2 (see fix_fft.h).
 * In case kFftSize of 1024, a buffer is 1kB
 *  RX:  3 buffers for I samples, 3 buffers for Q samples, 3 buffers for Audio
 *  DSP: 4 buffers for FFT, complex samples and these have to be consecutive!
 *  TX:  re-use RX buffers in reverse order
 * Total of 13kByte RAM is required.
 * Samples are 16 bit signed integer, but align buffers on 32bit boundaries
 * tick_ points into I, Q and A buffers, so wrap once per two FFTs
 * When tick_==kFftSize/2: do buffer copy
 *
 * All functions used during signal processing are placed in RAM for speed.
 */
namespace usdr {
namespace {

// Spectrum bins for a frequency
constexpr int kBinFc = 256;    // Use kBinFc > kBin3000 to avoid aliasing!
constexpr int kBin100 = 7;     // 110Hz bin
constexpr int kBin300 = 20;    // 300Hz bin
constexpr int kBin900 = 59;    // 900Hz bin
constexpr int kBin3000 = 197;  // 3000Hz bin

// Scale factor from FFT output to DAC range
constexpr int kOutputScale = 256;  // !!! Why 256 ???

// Limits the value to the range of the sample buffers
__force_inline int16_t Saturate(int32_t value) {
  return (value > INT16_MAX) ? INT16_MAX
                             : ((value < INT16_MIN) ? INT16_MIN : value);
}

__force_inline int NextBuffer(int buffer) {
  return (buffer < 2) ? buffer + 1 : 0;
}

}  // namespace

bool __not_in_flash("FftEngine") FftEngine::ExchangeTx(int32_t a) {
  a_buf_[active_][tick_] = Saturate(a);
  pwm_set_gpio_level(kPinDacI, i_buf_[active_][tick_] + kDacBias);
  pwm_set_gpio_level(kPinDacQ, q_buf_[active_][tick_] + kDacBias);
  return Advance();
}

bool __not_in_flash("FftEngine") FftEngine::ExchangeRx(int32_t i, int32_t q) {
  i_buf_[active_][tick_] = Saturate(i);
  q_buf_[active_][tick_] = Saturate(q);

  /*** ==> Need to insert RX_AGC mechanism here ***/

  pwm_set_gpio_level(kPinDacA, a_buf_[active_][tick_] + kDacBias);
  return Advance();
}

// When buffers are full, move to the next
bool __not_in_flash("FftEngine") FftEngine::Advance() {
  if (++tick_ < static_cast<uint32_t>(kBlockSize)) {
    return false;
  }
  tick_ = 0;
  active_ = NextBuffer(active_);
  return true;
}

void FftEngine::Clear() {
  memset(i_buf_, 0, sizeof(i_buf_));
  memset(q_buf_, 0, sizeof(q_buf_));
  memset(a_buf_, 0, sizeof(a_buf_));
}

void __not_in_flash("FftEngine") FftEngine::CaptureLoad() { load_ = tick_; }

void FftEngine::PrintStatus() const {
  printf("DSP loop load : %lu%%\n", (100 * load_) / kBlockSize);
  printf("FFT scale = %d, iFFT scale = %d\n", fft_scale_, ifft_scale_);
}

/*
 * Downshift frequency with Fs/4 = Fc
 * SEE: Lyons, Understanding DSP, CHAPTER 13.1.2
 *
 * Shift center frequency back to DC by multipling time domain samples with
 * e(-j*w*t)
 * w = 2*pi*f, where f is kFcOffset (3906Hz)
 * t = n*Ts, where Ts is 1/kSampleRate (1/15625Hz)
 * So the exponent becomes n*2*pi*kFcOffset/kSampleRate = n*pi/2
 * The complex offset is then cos(-n*pi/2) + j*sin(-n*pi/2)
 *   ==> (a,b) = ( 1, 0); ( 0,-1); (-1, 0); ( 0, 1); ...
 * Complex multiply: (a+jb)*(I+jQ)=(aI-bQ) + j(aQ+bI)
 *   ==> (I,Q) = ( I, Q); ( Q,-I); (-I,-Q); (-Q, I); ...
 */
void __not_in_flash("FftEngine") FftEngine::Downshift() {
  for (int i = 0; i < kFftSize; i += 4) {
    int16_t x = xi_buf_[i + 1];
    xi_buf_[i + 1] = xq_buf_[i + 1];
    xq_buf_[i + 1] = -x;
    xi_buf_[i + 2] = -xi_buf_[i + 2];
    xq_buf_[i + 2] = -xq_buf_[i + 2];
    x = xi_buf_[i + 3];
    xi_buf_[i + 3] = -xq_buf_[i + 3];
    xq_buf_[i + 3] = x;
  }
}

// Clears bins first up to, but not including, last
void __not_in_flash("FftEngine") FftEngine::ClearBins(int first, int last) {
  for (int i = first; i < last; ++i) {
    xi_buf_[i] = 0;
    xq_buf_[i] = 0;
  }
}

// Applies a raised cosine flank to 5 bins, starting at the blocked side
void __not_in_flash("FftEngine") FftEngine::ShapeEdge(int first, int step) {
  constexpr double kFlank[] = {0.067, 0.250, 0.500, 0.750, 0.933};
  int i = first;
  for (const double factor : kFlank) {
    xi_buf_[i] = xi_buf_[i] * factor;
    xq_buf_[i] = xq_buf_[i] * factor;
    i += step;
  }
}

/*
 * NOTE THAT FLTERING SHOULD REALLY BE DONE BY MULTIPLY WITH FFT OF FILTER
 * IMPULSE RESPONSE
 * SEE: The Scientist and Engineer's Guide to Digital Signal Processing, CHAPTER
 * 18
 *
 * This applies a bandpass filter to XI and XQ buffers
 * low_bin and high_bin edges must be between 3 and kFftSize/2 - 3
 * Edge is a 7 bin raised cosine flank, i.e. 100Hz wide
 * Coefficients are: 0, 0.067, 0.25, 0.5, 0.75, 0.933, 1
 *    where the edge bin is in the center of this flank
 * Note: maybe make slope less steep, e.g. 9 or 11 bins
 *   ____                      ____
 * _/USB0\____________________/LSB0\_
 * [-------|-------][-------|-------]
 * ^                ^               ^
 * 0                kBlockSize      kFftSize
 *
 * The parameter sidebands determines which of the sidebands is passed.
 */
void __not_in_flash("FftEngine") FftEngine::Bandpass(int low_bin, int high_bin,
                                                     Sidebands sidebands) {
  if ((low_bin < 3) || (high_bin > (kFftSize / 2 - 3)) ||
      (high_bin - low_bin < 6)) {
    return;
  }

  // Boundaries are inclusive
  const int usb_first = low_bin - 2;
  const int usb_last = high_bin + 2;
  const int lsb_first = kFftSize - high_bin - 2;
  const int lsb_last = kFftSize - low_bin + 2;

  ClearBins(0, usb_first);  // Block DC, until low filter side
  if (sidebands == Sidebands::kLsb) {
    ClearBins(usb_first, usb_last);
  } else {
    ShapeEdge(usb_first, 1);
    ShapeEdge(usb_last, -1);
  }
  ClearBins(usb_last + 1, lsb_first);  // Block unused negative freq bins
  if (sidebands == Sidebands::kUsb) {
    ClearBins(lsb_first, lsb_last);
  } else {
    ShapeEdge(lsb_first, 1);
    ShapeEdge(lsb_last, -1);
  }
  ClearBins(lsb_last + 1, kFftSize);  // Block from high filter side
}

void __not_in_flash("FftEngine") FftEngine::CopyBin(int to, int from) {
  xi_buf_[to] = xi_buf_[from];
  xq_buf_[to] = xq_buf_[from];
}

void __not_in_flash("FftEngine") FftEngine::MoveBin(int to, int from) {
  CopyBin(to, from);
  xi_buf_[from] = 0;
  xq_buf_[from] = 0;
}

/** CORE1: RX branch **/
/*
 * Execute RX branch signal processing
 * max time to spend is <32ms (kBlockSize*kSampleUs)
 * The pre-processed I/Q samples are passed in i_buf_ and q_buf_
 * The calculated A samples are passed in a_buf_
 */
void __not_in_flash("FftEngine") FftEngine::ProcessRx(Mode mode) {
  /*** Copy saved I/Q buffers to FFT filter buffer, oldest first ***/
  const int oldest = NextBuffer(active_);
  const int newest = NextBuffer(oldest);
  memcpy(xi_buf_, i_buf_[oldest], sizeof(i_buf_[oldest]));
  memcpy(xq_buf_, q_buf_[oldest], sizeof(q_buf_[oldest]));
  memcpy(xi_buf_ + kBlockSize, i_buf_[newest], sizeof(i_buf_[newest]));
  memcpy(xq_buf_ + kBlockSize, q_buf_[newest], sizeof(q_buf_[newest]));

  /*** Downshift time samples, in effect Fc moves to DC ***/
  Downshift();

  /*** Conversion to frequency domain ***/
  fft_scale_ = FixFft(xi_buf_, xq_buf_, false);

  /*** Filter sidebands ***/
  // At this point positive USB0 and LSB0 surround DC
  // [USB0---|---USB1][LSB1---|---LSB0]
  switch (mode) {
    case Mode::kUsb:
      // [USB0---|-------][-------|-------]
      Bandpass(kBin100, kBin3000, Sidebands::kUsb);
      break;
    case Mode::kLsb:
      // [-------|-------][-------|---LSB0]
      Bandpass(kBin100, kBin3000, Sidebands::kLsb);
      break;
    case Mode::kAm:
      // [USB0---|-------][-------|---LSB0]
      Bandpass(kBin100, kBin3000, Sidebands::kBoth);
      break;
    case Mode::kCw:
      // Bandpass CW, 600Hz
      Bandpass(kBin900 - kBin300, kBin900 + kBin300, Sidebands::kUsb);
      break;
  }

  /*** Execute inverse FFT ***/
  ifft_scale_ = FixFft(xi_buf_, xq_buf_, true);

  /*** Export newest results to A (overlap-save method) ***/
  // The oldest buffer will be next for output
  const int output = NextBuffer(active_);
  for (int i = 0; i < kBlockSize; ++i) {
    a_buf_[output][i] = xi_buf_[kBlockSize + i] / kOutputScale;
  }
}

/** CORE1: TX branch **/
/*
 * Execute TX branch signal processing
 * max time to spend is <32ms (kBlockSize*kSampleUs)
 * The pre-processed A samples are passed in a_buf_
 * The calculated I and Q samples are passed in i_buf_ and q_buf_
 */
void __not_in_flash("FftEngine") FftEngine::ProcessTx(Mode mode) {
  /*** Copy saved A buffers to FFT buffers, NULL Im. part ***/
  const int oldest = NextBuffer(active_);
  const int newest = NextBuffer(oldest);
  memcpy(xi_buf_, a_buf_[oldest], sizeof(a_buf_[oldest]));
  memcpy(xi_buf_ + kBlockSize, a_buf_[newest], sizeof(a_buf_[newest]));
  memset(xq_buf_, 0, sizeof(xq_buf_));

  /*** Execute FFT ***/
  fft_scale_ = FixFft(xi_buf_, xq_buf_, false);

  /*** Shift and filter sidebands ***/
  // Shifting up to Fc assumes Fc > bandwidth
  ClearBins(0, 1);  // Block DC
  switch (mode) {
    case Mode::kUsb:
      Bandpass(kBin100, kBin3000, Sidebands::kUsb);
      for (int i = 1; i < kBin3000; ++i) {
        MoveBin(kBinFc + i, i);
      }
      for (int i = 1; i < kBin3000; ++i) {
        CopyBin(kFftSize - kBinFc - i, kBinFc + i);
      }
      break;
    case Mode::kLsb:
      Bandpass(kBin100, kBin3000, Sidebands::kLsb);
      for (int i = 1; i < kBin3000; ++i) {
        MoveBin(kBinFc - i, kFftSize - i);
      }
      for (int i = 1; i < kBin3000; ++i) {
        CopyBin(kFftSize - kBinFc + i, kBinFc - i);
      }
      break;
    case Mode::kAm:
      Bandpass(kBin100, kBin3000, Sidebands::kBoth);
      for (int i = 1; i < kBin3000; ++i) {
        MoveBin(kBinFc + i, i);
        MoveBin(kBinFc - i, kFftSize - i);
      }
      for (int i = 1; i < kBin3000; ++i) {
        CopyBin(kFftSize - kBinFc - i, kBinFc + i);
        CopyBin(kFftSize - kBinFc + i, kBinFc - i);
      }
      break;
    case Mode::kCw:
      // To be done: create a carrier on 900Hz from Fc
      break;
  }

  /*** Execute inverse FFT ***/
  ifft_scale_ = FixFft(xi_buf_, xq_buf_, true);

  /*** Export newest results to I and Q (overlap-save method) ***/
  // The oldest buffer will be next for output
  const int output = NextBuffer(active_);
  for (int i = 0; i < kBlockSize; ++i) {
    q_buf_[output][i] = xq_buf_[kBlockSize + i] / kOutputScale;
    i_buf_[output][i] = xi_buf_[kBlockSize + i] / kOutputScale;
  }
}

}  // namespace usdr
