/*
 * dsp_fft.inc
 * ==>TO BE INCLUDED IN dsp.c
 *
 * Created: May 2022
 * Author: Arjan te Marvelde
 *
 * Signal processing of RX and TX branch, to be run on the second processor core
 * (CORE1).
 * A branch has a dedicated routine that must run on set times.
 * In this case it runs when half FFT_SIZE of samples is ready to be processed.
 *
 *
 * The pace for sampling is set by a timer at 64usec (15.625 kHz)
 * The associated timer callback routine:
 * - handles data transfer to/from physical interfaces
 * - starts a new ADC conversion sequence
 * - maintains dsp_tick counter
 * - when dsp_tick == FFT_SIZE/2 (one buffer), the dsp-loop is triggered.
 *
 * The ADC functions in round-robin and fifo mode, triggering IRQ after 3
 * conversions (ADC[0..2])
 * The ADC FIFO IRQ handler reads the 3 samples from the fifo after stopping the
 * ADC
 *
 * Buffer structure, built from half FFT_SIZE buffers.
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
 * The bin step is the sampling frequency divided by the FFT_SIZE.
 * So for S_RATE=15625 and FFT_SIZE=1024 this step is 15625/1024=15.259 Hz
 * The Subcarrier offset (Fc) is at about half the Nyquist frequency: bin 256 or
 * 3906 Hz
 *
 */

#include "dsp.h"
#include "fix_fft.h"
#include "usdr.h"

/*
 * FFT buffer allocation
 * Buffer size is FFT_SIZE/2 (see fix_fft.h).
 * In case FFT_SIZE of 1024, a buffer is 1kB
 *  RX:  3 buffers for I samples, 3 buffers for Q samples, 3 buffers for Audio
 *  DSP: 4 buffers for FFT, complex samples and these have to be consecutive!
 *  TX:  re-use RX buffers in reverse order
 * Total of 13kByte RAM is required.
 * Samples are 16 bit signed integer, but align buffers on 32bit boundaries
 * dsp_tick points into I, Q and A buffers, so wrap once per two FFTs
 * When tick==FFT_SIZE/2: do buffer copy
 */
#define BUFSIZE FFT_SIZE / 2
// I sample queue, 3x buffer of FFT_SIZE/2
int16_t i_buf[3][BUFSIZE] __attribute__((aligned(4)));
// Q sample queue, 3x buffer of FFT_SIZE/2
int16_t q_buf[3][BUFSIZE] __attribute__((aligned(4)));
// A sample queue, 3x buffer of FFT_SIZE/2
int16_t a_buf[3][BUFSIZE] __attribute__((aligned(4)));
// Re FFT buffer, 1x buffer of FFT_SIZE
int16_t xi_buf[FFT_SIZE] __attribute__((aligned(4)));
// Im FFT buffer, 1x buffer of FFT_SIZE
int16_t xq_buf[FFT_SIZE] __attribute__((aligned(4)));

// Sample buffer indexes, updated by timer callback
volatile int dsp_active = 0;      // I, Q, A active buffer number (0..2)
volatile uint32_t dsp_tick = 0;   // Index in active buffer
volatile uint32_t dsp_tickx = 0;  // Load indicator DSP loop

// Spectrum bins for a frequency
#define BIN(f)   (int)(((f) * FFT_SIZE + S_RATE / 2) / S_RATE)
#define BIN_FC   256  // Use BIN_FC > BIN_3000 to avoid aliasing!
#define BIN_100  7    // 110Hz bin
#define BIN_300  20   // 300Hz bin
#define BIN_900  59   // 900Hz bin
#define BIN_3000 197  // 3000Hz bin
#define BIN_3600 236  // 3600Hz bin

/*
 * Downshift frequency with Fs/4 = Fc
 * SEE: Lyons, Understanding DSP, CHAPTER 13.1.2
 *
 * Shift center frequency back to DC by multipling time domain samples with
 * e(-j*w*t)
 * w = 2*pi*f, where f is FC_OFFSET (3906Hz)
 * t = n*Ts, where Ts is 1/S_RATE (1/15625Hz)
 * So the exponent becomes n*2*pi*FC_OFFSET/S_RATE = n*pi/2 (since FC_OFFSET =
 * S_RATE/4)
 * The complex offset is then cos(-n*pi/2) + j*sin(-n*pi/2) ==> (a,b) = ( 1, 0);
 * ( 0,-1); (-1, 0); ( 0, 1); ...
 * Complex multiply: (a+jb)*(I+jQ)=(aI-bQ) + j(aQ+bI)       ==> (I,Q) = ( I, Q);
 * ( Q,-I); (-I,-Q); (-Q, I); ...
 */
void __not_in_flash_func(DspShift)(void) {
  int i;
  uint16_t x;

  for (i = 0; i < FFT_SIZE; i += 4) {
    x = xi_buf[i + 1];
    xi_buf[i + 1] = xq_buf[i + 1];
    xq_buf[i + 1] = -x;
    xi_buf[i + 2] = -xi_buf[i + 2];
    xq_buf[i + 2] = -xq_buf[i + 2];
    x = xi_buf[i + 3];
    xi_buf[i + 3] = -xq_buf[i + 3];
    xq_buf[i + 3] = x;
  }
}

/*
 * NOTE THAT FLTERING SHOULD REALLY BE DONE BY MULTIPLY WITH FFT OF FILTER
 * IMPULSE RESPONSE
 * SEE: The Scientist and Engineer's Guide to Digital Signal Processing, CHAPTER
 * 18
 *
 * This applies a bandpass filter to XI and XQ buffers
 * lowbin and highbin edges must be between 3 and FFT_SIZE/2 - 3
 * Edge is a 7 bin raised cosine flank, i.e. 100Hz wide
 * Coefficients are: 0, 0.067, 0.25, 0.5, 0.75, 0.933, 1
 *    where the edge bin is in the center of this flank
 * Note: maybe make slope less steep, e.g. 9 or 11 bins
 *   ____                      ____
 * _/USB0\____________________/LSB0\_
 * [-------|-------][-------|-------]
 * ^                ^               ^
 * 0                BUFSIZE         FFTSIZE
 *
 * The parameter sidebands determines whether LSB (-1) USB (+1) or DSB(0) is
 * passed.
 */
#define DSP_PASS_LSB -1
#define DSP_PASS_USB 1
#define DSP_PASS_DSB 0
void __not_in_flash_func(DspBandpass)(int lowbin, int highbin, int sidebands) {
  int i, lo1, lo2, hi1, hi2;

  if ((lowbin < 3) || (highbin > (FFT_SIZE / 2 - 3)) ||
      (highbin - lowbin < 6)) {
    return;
  }

  // Boundaries are inclusive
  lo1 = lowbin - 2;
  lo2 = highbin + 2;
  hi1 = FFT_SIZE - highbin - 2;
  hi2 = FFT_SIZE - lowbin + 2;

  // Null all bins excluded from passbands
  // Calculate filter edges as raised cosine
  xi_buf[0] = 0;
  xq_buf[0] = 0;  // Block DC

  for (i = 1; i < lo1; i++) {  // Block until low filter side
    xi_buf[i] = 0;
    xq_buf[i] = 0;
  }

  if (sidebands == DSP_PASS_LSB) {
    for (i = lo1; i < lo2; i++) {  // LSB only: block USB bins
      xi_buf[i] = 0;
      xq_buf[i] = 0;
    }
  } else {  // USB or DSB: apply filter curve
    i = lo1;
    xi_buf[i] = xi_buf[i] * 0.067;
    xq_buf[i] = xq_buf[i] * 0.067;
    i++;
    xi_buf[i] = xi_buf[i] * 0.250;
    xq_buf[i] = xq_buf[i] * 0.250;
    i++;
    xi_buf[i] = xi_buf[i] * 0.500;
    xq_buf[i] = xq_buf[i] * 0.500;
    i++;
    xi_buf[i] = xi_buf[i] * 0.750;
    xq_buf[i] = xq_buf[i] * 0.750;
    i++;
    xi_buf[i] = xi_buf[i] * 0.933;
    xq_buf[i] = xq_buf[i] * 0.933;
    i = lo2;
    xi_buf[i] = xi_buf[i] * 0.067;
    xq_buf[i] = xq_buf[i] * 0.067;
    i--;
    xi_buf[i] = xi_buf[i] * 0.250;
    xq_buf[i] = xq_buf[i] * 0.250;
    i--;
    xi_buf[i] = xi_buf[i] * 0.500;
    xq_buf[i] = xq_buf[i] * 0.500;
    i--;
    xi_buf[i] = xi_buf[i] * 0.750;
    xq_buf[i] = xq_buf[i] * 0.750;
    i--;
    xi_buf[i] = xi_buf[i] * 0.933;
    xq_buf[i] = xq_buf[i] * 0.933;
  }
  for (i = lo2 + 1; i < hi1; i++) {  // Block unused negative freq bins
    xi_buf[i] = 0;
    xq_buf[i] = 0;
  }

  if (sidebands == DSP_PASS_USB) {
    for (i = hi1; i < hi2; i++) {  // USB only: block LSB bins
      xi_buf[i] = 0;
      xq_buf[i] = 0;
    }
  } else {  // LSB or DSB: apply filter curve
    i = hi1;
    xi_buf[i] = xi_buf[i] * 0.067;
    xq_buf[i] = xq_buf[i] * 0.067;
    i++;
    xi_buf[i] = xi_buf[i] * 0.250;
    xq_buf[i] = xq_buf[i] * 0.250;
    i++;
    xi_buf[i] = xi_buf[i] * 0.500;
    xq_buf[i] = xq_buf[i] * 0.500;
    i++;
    xi_buf[i] = xi_buf[i] * 0.750;
    xq_buf[i] = xq_buf[i] * 0.750;
    i++;
    xi_buf[i] = xi_buf[i] * 0.933;
    xq_buf[i] = xq_buf[i] * 0.933;
    i = hi2;
    xi_buf[i] = xi_buf[i] * 0.067;
    xq_buf[i] = xq_buf[i] * 0.067;
    i--;
    xi_buf[i] = xi_buf[i] * 0.250;
    xq_buf[i] = xq_buf[i] * 0.250;
    i--;
    xi_buf[i] = xi_buf[i] * 0.500;
    xq_buf[i] = xq_buf[i] * 0.500;
    i--;
    xi_buf[i] = xi_buf[i] * 0.750;
    xq_buf[i] = xq_buf[i] * 0.750;
    i--;
    xi_buf[i] = xi_buf[i] * 0.933;
    xq_buf[i] = xq_buf[i] * 0.933;
  }
  for (i = hi2 + 1; i < FFT_SIZE; i++) {  // Block from high filter side
    xi_buf[i] = 0;
    xq_buf[i] = 0;
  }
}

/** CORE1: RX branch **/
/*
 * Execute RX branch signal processing
 * max time to spend is <32ms (BUFSIZE*TIM_US)
 * The pre-processed I/Q samples are passed in I_BUF and Q_BUF
 * The calculated A samples are passed in A_BUF
 */
volatile int scale0;
volatile int scale1;
bool __not_in_flash_func(Rx)(void) {
  int b;
  int i;
  int16_t *ip, *qp, *ap, *xip, *xqp;
  int16_t peak;

  b = dsp_active;  // Point to Active sample buffer

  /*** Copy saved I/Q buffers to FFT filter buffer ***/
  // Point to Old Saved sample buffer
  if (++b > 2) {
    b = 0;
  }
  ip = &i_buf[b][0];
  xip = &xi_buf[0];
  qp = &q_buf[b][0];
  xqp = &xq_buf[0];
  for (i = 0; i < BUFSIZE; i++) {
    *xip++ = *ip++;
    *xqp++ = *qp++;
  }
  // Point to New Saved sample buffer
  if (++b > 2) {
    b = 0;
  }
  ip = &i_buf[b][0];
  xip = &xi_buf[BUFSIZE];
  qp = &q_buf[b][0];
  xqp = &xq_buf[BUFSIZE];
  for (i = 0; i < BUFSIZE; i++) {
    *xip++ = *ip++;
    *xqp++ = *qp++;
  }

  /*** Downshift time samples with FC_OFFSET ***/
  DspShift();  // In effect Fc moves to DC

  /*** Execute FFT ***/
  // Conversion to frequency domain
  scale0 = FixFft(&xi_buf[0], &xq_buf[0], false);

  /*** Filter sidebands ***/
  // At this point positive USB0 and LSB0 surround DC
  // [USB0---|---USB1][LSB1---|---LSB0]
  switch (dsp_mode) {
    case MODE_USB:
      // [USB0---|-------][-------|-------]
      DspBandpass(BIN_100, BIN_3000, DSP_PASS_USB);
      break;
    case MODE_LSB:
      // [-------|-------][-------|---LSB0]
      DspBandpass(BIN_100, BIN_3000, DSP_PASS_LSB);
      break;
    case MODE_AM:
      // [USB0---|-------][-------|---LSB0]
      DspBandpass(BIN_100, BIN_3000, DSP_PASS_DSB);
      break;
    case MODE_CW:
      // Bandpass CW, 600Hz
      DspBandpass(BIN_900 - BIN_300, BIN_900 + BIN_300, DSP_PASS_USB);
      break;
  }

  /*** Execute inverse FFT ***/
  scale1 = FixFft(&xi_buf[0], &xq_buf[0], true);

  /*** Export FFT buffer to A ***/
  b = dsp_active;  // Assume active buffer not changed, i.e. no overruns
  // Point to oldest (will be next for output)
  if (++b > 2) {
    b = 0;
  }
  ap = &a_buf[b][0];
  xip = &xi_buf[BUFSIZE];
  for (i = 0; i < BUFSIZE; i++) {
    *ap++ = *xip++;  // Copy newest results (overlap-save method)
  }

  /*** Scale down into DAC_RANGE! ***/
  peak = 256;
  for (i = 0; i < BUFSIZE; i++) {
    a_buf[b][i] /= peak;
  }

  return true;
}

/** CORE1: TX branch **/
/*
 * Execute TX branch signal processing
 * max time to spend is <32ms (BUFSIZE*TIM_US)
 * The pre-processed A samples are passed in A_BUF
 * The calculated I and Q samples are passed in I_BUF and Q_BUF
 */
bool __not_in_flash_func(Tx)(void) {
  int b;
  int i;
  int16_t *ip, *qp, *ap, *xip, *xqp;
  int16_t peak;

  b = dsp_active;  // Point to Active sample buffer

  /*** Copy saved A buffers to FFT buffers, NULL Im. part ***/
  // Point to Old Saved sample buffer
  if (++b > 2) {
    b = 0;
  }
  ap = &a_buf[b][0];
  xip = &xi_buf[0];
  xqp = &xq_buf[0];
  for (i = 0; i < BUFSIZE; i++) {
    *xip++ = *ap++;
    *xqp++ = 0;
  }
  // Point to New Saved sample buffer
  if (++b > 2) {
    b = 0;
  }
  ap = &a_buf[b][0];
  xip = &xi_buf[BUFSIZE];
  xqp = &xq_buf[BUFSIZE];
  for (i = 0; i < BUFSIZE; i++) {
    *xip++ = *ap++;
    *xqp++ = 0;
  }

  /*** Execute FFT ***/
  scale0 = FixFft(&xi_buf[0], &xq_buf[0], false);

  /*** Shift and filter sidebands ***/
  xi_buf[0] = 0;
  xq_buf[0] = 0;  // Block DC
  switch (dsp_mode) {
    case MODE_USB:
      // Bandpass Audio, USB only
      DspBandpass(BIN_100, BIN_3000, 1);
      // Shift USB up to to Fc, assumes Fc > bandwidth
      for (i = 1; i < BIN_3000; i++) {
        xi_buf[BIN_FC + i] = xi_buf[i];
        xq_buf[BIN_FC + i] = xq_buf[i];
        xi_buf[i] = 0;
        xq_buf[i] = 0;
      }
      for (i = 1; i < BIN_3000; i++) {
        xi_buf[FFT_SIZE - BIN_FC - i] = xi_buf[BIN_FC + i];
        xq_buf[FFT_SIZE - BIN_FC - i] = xq_buf[BIN_FC + i];
      }
      break;
    case MODE_LSB:
      // Bandpass Audio, LSB only
      DspBandpass(BIN_100, BIN_3000, -1);
      // Shift LSB up to Fc
      for (i = 1; i < BIN_3000; i++) {
        xi_buf[BIN_FC - i] = xi_buf[FFT_SIZE - i];
        xq_buf[BIN_FC - i] = xq_buf[FFT_SIZE - i];
        xi_buf[FFT_SIZE - i] = 0;
        xq_buf[FFT_SIZE - i] = 0;
      }
      for (i = 1; i < BIN_3000; i++) {
        xi_buf[FFT_SIZE - BIN_FC + i] = xi_buf[BIN_FC - i];
        xq_buf[FFT_SIZE - BIN_FC + i] = xq_buf[BIN_FC - i];
      }
      break;
    case MODE_AM:
      // Bandpass Audio
      DspBandpass(BIN_100, BIN_3000, 0);
      // Shift DSB up to Fc
      for (i = 1; i < BIN_3000; i++) {
        xi_buf[BIN_FC + i] = xi_buf[i];
        xq_buf[BIN_FC + i] = xq_buf[i];
        xi_buf[i] = 0;
        xq_buf[i] = 0;
        xi_buf[BIN_FC - i] = xi_buf[FFT_SIZE - i];
        xq_buf[BIN_FC - i] = xq_buf[FFT_SIZE - i];
        xi_buf[FFT_SIZE - i] = 0;
        xq_buf[FFT_SIZE - i] = 0;
      }
      for (i = 1; i < BIN_3000; i++) {
        xi_buf[FFT_SIZE - BIN_FC - i] = xi_buf[BIN_FC + i];
        xq_buf[FFT_SIZE - BIN_FC - i] = xq_buf[BIN_FC + i];
        xi_buf[FFT_SIZE - BIN_FC + i] = xi_buf[BIN_FC - i];
        xq_buf[FFT_SIZE - BIN_FC + i] = xq_buf[BIN_FC - i];
      }
      break;
    case MODE_CW:

      // Create a carrier on 900Hz from Fc

      break;
  }

  /*** Execute inverse FFT ***/
  scale1 = FixFft(&xi_buf[0], &xq_buf[0], true);

  /*** Export FFT buffer to I and Q ***/
  b = dsp_active;  // Assume active buffer not changed, i.e. no overruns
  // Point to oldest (will be next for output)
  if (++b > 2) {
    b = 0;
  }
  qp = &q_buf[b][0];
  xqp = &xq_buf[BUFSIZE];
  ip = &i_buf[b][0];
  xip = &xi_buf[BUFSIZE];
  for (i = 0; i < BUFSIZE; i++) {
    *qp++ = *xqp++;  // Copy newest results (overlap-save method)
    *ip++ = *xip++;
  }

  /*** Scale down into DAC_RANGE! ***/
  peak = 256;  // !!! Why 256 ???
  for (i = 0; i < BUFSIZE; i++) {
    q_buf[b][i] /= peak;
    i_buf[b][i] /= peak;
  }

  return true;
}
