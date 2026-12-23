/*
 * dsp.cpp
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * Signal processing of RX and TX branch, to be run on the second processor core
 * (CORE1).
 *
 * The actual DSP engine can be either FFT based in the frequency domain, or in
 * the time domain. This is selected compile-time, with kUseFftEngine in usdr.h
 *
 * All functions used during signal processing are placed in RAM for speed.
 */

#include "dsp.h"

#include <stdio.h>

#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/structs/bus_ctrl.h"
#include "pico/flash.h"
#include "pico/multicore.h"

namespace usdr {
namespace {

// Channel indexes, in order of the ADC inputs
constexpr int kChannelI = 0;
constexpr int kChannelQ = 1;
constexpr int kChannelA = 2;

/*
 * AGC reference level is log2(0x40) = 6, where 0x40 is the MSB of half
 * kDacRange
 * 1/decay and 1/attack are multipliers before agc_gain value integrator
 * The time it takes to a gain change is the ( (Set time)/(signal delta) ) /
 * samplerate
 * So when delta is 1, and attack is 64, the time is 64/15625 = 4msec (fast
 * attack)
 * The decay time is about 100x this value
 * Slow attack would be about 4096
 */
// These are powers of 2, to avoid divisions
constexpr int kAgcDecayShift = 13;       // 8192
constexpr int kAgcAttackFastShift = 6;   // 64
constexpr int kAgcAttackSlowShift = 12;  // 4096
constexpr int kIfAgcTop = 1023;
constexpr int kTxAgcTop = 2047;

// Time to wait before releasing TX mode
constexpr int kVoxLingerMs = 500;

constexpr int kMaxTxBlocks =
    kTxTimeLimitS * kSampleRate / Dsp::Engine::kBlockSize;

/*
 * Level measurement uses a simple regression IIR single pole low pass filter:
 *  y(n) = y(n-1) + (x(n) - y(n-1)>>b)
 * Here the filtered value is maintained in higher accuracy, i.e. left shifted
 * by b bits.
 * Before using the value shift it back: y >> b.
 * RC = ((1<<b)-1)*64us, i.e. 0.26sec
 */
constexpr int kLevelShift = 12;

__force_inline uint32_t FilterLevel(uint32_t average, int32_t level) {
  if (level < 1) {
    level = 1;  // Prevent 0 level
  }
  const int32_t delta = (static_cast<uint32_t>(level) << 16) - average;
  return average + (delta >> kLevelShift);
}

// Calculates the gain needed to bring level to top. The result is 1 to top.
__force_inline int32_t GainFor(int32_t top, uint16_t level) {
  const int32_t gain = (level == 0) ? top : top / level;
  return (gain == 0) ? 1 : gain;
}

/*
 * The ADC result is transferred by DMA, raising an interrupt when all samples
 * are taken.
 *
 * From RP2040 datasheet, DMA Status/Control register layout
 * 0x80000000 [31]    : AHB_ERROR (0): Logical OR of the READ_ERROR and
 *                      WRITE_ERROR flags
 * 0x40000000 [30]    : READ_ERROR (0): If 1, the channel received a read bus
 *                      error
 * 0x20000000 [29]    : WRITE_ERROR (0): If 1, the channel received a write bus
 *                      error
 * 0x01000000 [24]    : BUSY (0): This flag goes high when the channel starts a
 *                      new transfer sequence, and low when the...
 * 0x00800000 [23]    : SNIFF_EN (0): If 1, this channel's data transfers are
 *                      visible to the sniff hardware, and each...
 * 0x00400000 [22]    : BSWAP (0): Apply byte-swap transformation to DMA data
 * 0x00200000 [21]    : IRQ_QUIET (0): In QUIET mode, the channel does not
 *                      generate IRQs at the end of every transfer block
 * 0x001f8000 [20:15] : TREQ_SEL (0): Select a Transfer Request signal
 * 0x00007800 [14:11] : CHAIN_TO (0): When this channel completes, it will
 *                      trigger the channel indicated by CHAIN_TO
 * 0x00000400 [10]    : RING_SEL (0): Select whether RING_SIZE applies to read
 *                      or write addresses
 * 0x000003c0 [9:6]   : RING_SIZE (0): Size of address wrap region
 * 0x00000020 [5]     : INCR_WRITE (0): If 1, the write address increments with
 *                      each transfer
 * 0x00000010 [4]     : INCR_READ (0): If 1, the read address increments with
 *                      each transfer
 * 0x0000000c [3:2]   : DATA_SIZE (0): Set the size of each bus transfer
 *                      (byte/halfword/word)
 * 0x00000002 [1]     : HIGH_PRIORITY (0): HIGH_PRIORITY gives a channel
 *                      preferential treatment in issue scheduling: in...
 * 0x00000001 [0]     : EN (0): DMA Channel Enable
 */
constexpr uint kDmaChannel = 0;
// IRQ_QUIET=0x0, TREQ_SEL=0x24, CHAIN_TO=0, INCR_WRITE=1, INCR_READ=0,
// DATA_SIZE=1, HIGH_PRIORITY=1, EN=1
constexpr uint32_t kDmaControl = 0x00120027;

__force_inline uint32_t DmaAddress(const volatile void* pointer) {
  return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

// Sets up a PWM slice in free running mode
void InitPwmSlice(uint slice) {
  pwm_set_clkdiv_int_frac(slice, 1, 0);  // Full system clock
  // Set cycle length; nr of counts until wrap, i.e. 125/kDacRange MHz
  pwm_set_wrap(slice, kDacRange - 1);
  pwm_set_enabled(slice, true);
}

}  // namespace

Dsp* Dsp::instance_ = nullptr;
Dsp::Engine Dsp::engine_;

/** CORE0: External interfaces, mostly used by hmi.cpp **/

void Dsp::Init() {
  instance_ = this;
  // Set Core 1 prio on bus to high
  bus_ctrl_hw->priority = BUSCTRL_BUS_PRIORITY_PROC1_BITS;
  multicore_launch_core1(Core1Main);
}

/*
 * S-Meter is for now based on RSSI, which is in fact the signal level in the
 * preprocessor, in uV equivalent. The S level makes 6dB steps, i.e. factor 2 in
 * voltage. The length of the (I,Q) vector (amplitude) of Rx signal is taken as
 * reference for RSSI. This covers the whole sampled RX band, and is not
 * specific to a particular station. To realize that, the S value must be
 * calculated after FFT and for the specific tuning frequency.
 * Returned S value is highest bit set, i.e. RSSI of 512 corresponds with S9
 * (S=log2(RSSI))
 * This value was calibrated roughly by using the sam antenna and
 *   comparing an IC R71-E with my uSDR HW implementation and 8 ADC samples.
 * +20dB means 10x the S-9 RSSI level, or >5120
 * +40dB means 100x the S-9 RSSI level, or >51200
 */
int Dsp::GetSMeter() const {
  static constexpr struct {
    uint16_t threshold;
    uint8_t value;
  } kLevels[] = {{51200, 94}, {16180, 93}, {5120, 92}, {1618, 91},
                 {512, 9},    {256, 8},    {128, 7},   {64, 6},
                 {32, 5},     {16, 4},     {8, 3},     {4, 2}};
  const uint16_t rssi = rssi_level();  // Local copy to prevent access glitches
  for (const auto& level : kLevels) {
    if (rssi > level.threshold) {
      return level.value;
    }
  }
  return 1;
}

// The level of detection is derived from the maximum ADC range.
void Dsp::SetVox(VoxLevel level) {
  switch (level) {
    case VoxLevel::kOff:
      vox_level_ = 0;
      vox_count_ = 0;
      break;
    case VoxLevel::kLow:
      vox_level_ = kAdcBias / 16;
      break;
    case VoxLevel::kMedium:
      vox_level_ = kAdcBias / 4;
      break;
    case VoxLevel::kHigh:
      vox_level_ = kAdcBias / 2;
      break;
  }
}

void Dsp::PrintOverruns() const {
  printf("ADCcnt        : %d\n", adc_overrun_);
  printf("DSP overruns  : %ld\n", block_overrun_);
  engine_.PrintStatus();
}

void Dsp::PrintLevels() const {
  printf("Bias  : %u, %u, %u\n", bias_[0], bias_[1], bias_[2]);
  printf("RSSI  : %5u\n", rssi_level());
  printf("VOX   : %5u\n", audio_level());
  printf("IF-AGC: %5u\n", if_agc_);
  printf("RX-AGC: %5u\n", rx_agc_);
  printf("TX-AGC: %5u\n", tx_agc_);
}

/** CORE1: DMA IRQ handler **/
/*
 * Called when the sample buffer adc_samples_[][] is full.
 * It only stops the ADC conversions and resets DMA interrupt flag, samples are
 * processed in ProcessSample().
 */
void __not_in_flash("Dsp") Dsp::OnDmaComplete() {
  adc_run(false);                     // Stop freerunning ADC
  dma_hw->ints0 = 1u << kDmaChannel;  // Clear the interrupt request.
  ++instance_->adc_overrun_;
}

/** CORE1: Timer callback routine **/
/*
 * This runs every kSampleUs, i.e. 64usec, and hence this determines the
 * effective sample rate
 * The ADC is free running, nr of samples is limited by the attached DMA
 * (kAdcSamples per ADC channel)
 * One ADC cycle takes 6usec to complete (2usec per channel), times kAdcSamples.
 * So max kAdcSamples depth is about 10, disregarding the time needed in this
 * routine, so choose a lower value.
 * The ADC result is saved after processing the raw samples, so a new ADC burst
 * can be started.
 * Also the DACs are written with the next output sample, either A or I&Q
 * channels.
 * The timing is critical, it assumes that the ADC is finished, so:
 * --> do not put any other stuff in this callback routine that may affect
 * timing!
 */
bool __not_in_flash("Dsp") Dsp::OnTimer(repeating_timer_t* timer) {
  static_cast<Dsp*>(timer->user_data)->ProcessSample();
  return true;
}

void __not_in_flash("Dsp") Dsp::ProcessSample() {
  // Integration and DC bias removal
  // Adds kAdcSamples samples for each channel, after first removing DC bias
  //    this implicitly converts from unsigned to signed int
  // Summation increases dynamic range and has implicit LPF (but it may be
  // better to use proper filter coefficients)
  int32_t result[kNumChannels];
  for (int channel = 0; channel < kNumChannels; ++channel) {
    int32_t sum = 0;
    for (int n = 0; n < kAdcSamples; ++n) {
      sum += adc_samples_[n][channel];
    }
    result[channel] = sum - kAdcSamples * bias_[channel];
  }
  UpdateBias();

  // Raw samples are no longer used, so kick-off a new ADC acquisition phase
  adc_select_input(0);  // Start with ADC0
  while (!adc_fifo_is_empty()) {
    adc_fifo_get();  // Empty leftovers from fifo, if any
  }
  StartAdc();
  --adc_overrun_;

  /*
   * To be done for noise suppression:
   * Add I-Q adc results to median delay line
   * Calculate amplitude and add to delay line
   * Choose median amplitude entry for further processing
   */

  // Derive RSSI level from IF sample vector length
  // Then determine IF AGC wrt to top level
  if (!tx_enabled_) {
    rssi_ = FilterLevel(rssi_, Magnitude(result[kChannelI], result[kChannelQ]));
    UpdateIfGain();
  }

  // Likewise, derive VOX level from Audio sample amplitude
  audio_level_ = FilterLevel(audio_level_, Abs(result[kChannelA]));
  tx_agc_ = GainFor(kTxAgcTop, audio_level());

  // Exchange samples, and signal background processing when a block is ready
  bool ready;
  if (tx_enabled_) {
    ready = engine_.ExchangeTx(tx_agc_ * result[kChannelA]);
  } else {
    const int32_t gain = Engine::kUsesIfAgc ? if_agc_ : rx_agc_;
    ready =
        engine_.ExchangeRx(gain * result[kChannelI], gain * result[kChannelQ]);
  }
  if (ready) {
    ++block_overrun_;
    sem_release(&block_ready_);
  }
}

// Moves the IF gain towards the value needed for the current RSSI. The attack
// time applies when the signal gets stronger, the decay time when it fades.
void __not_in_flash("Dsp") Dsp::UpdateIfGain() {
  const int32_t delta = (GainFor(kIfAgcTop, rssi_level()) << 16) - if_gain_;
  switch (agc_speed_) {
    case AgcSpeed::kNone:  // Hold the current gain
      break;
    case AgcSpeed::kSlow:
      if_gain_ += delta >> ((delta < 0) ? kAgcAttackSlowShift : kAgcDecayShift);
      break;
    case AgcSpeed::kFast:
      if_gain_ += delta >> ((delta < 0) ? kAgcAttackFastShift : kAgcDecayShift);
      break;
  }
  if_agc_ = if_gain_ >> 16;
}

// Low pass filtering for bias_, based on running average.
void __not_in_flash("Dsp") Dsp::UpdateBias() {
  uint16_t* oldest = bias_history_[bias_index_];
  for (int channel = 0; channel < kNumChannels; ++channel) {
    const uint16_t sample = adc_samples_[0][channel];
    bias_sum_[channel] += sample - oldest[channel];
    bias_[channel] = bias_sum_[channel] >> kBiasShift;
    oldest[channel] = sample;
  }
  if (++bias_index_ >= kBiasLength) {
    bias_index_ = 0;
  }
}

// Starts the DMA channel and the ADC
void __not_in_flash("Dsp") Dsp::StartAdc() {
  dma_hw->ch[kDmaChannel].read_addr = DmaAddress(&adc_hw->fifo);
  dma_hw->ch[kDmaChannel].write_addr = DmaAddress(adc_samples_);
  dma_hw->ch[kDmaChannel].transfer_count = kAdcSamples * kNumChannels;
  dma_hw->ch[kDmaChannel].ctrl_trig = kDmaControl;  // This starts the DMA
  adc_run(true);
}

/** CORE1: initialization and processing loop **/

void Dsp::InitDac() {
  // GP20 is PWM for Q DAC (Slice 2, Channel A)
  gpio_set_function(kPinDacQ, GPIO_FUNC_PWM);
  // GP21 is PWM for I DAC (Slice 2, Channel B)
  gpio_set_function(kPinDacI, GPIO_FUNC_PWM);
  InitPwmSlice(pwm_gpio_to_slice_num(kPinDacQ));

  // GP22 is PWM for Audio DAC (Slice 3, Channel A)
  gpio_set_function(kPinDacA, GPIO_FUNC_PWM);
  InitPwmSlice(pwm_gpio_to_slice_num(kPinDacA));
}

// Initialize ADCs, use in round robin mode (3 channels)
void Dsp::InitAdc() {
  adc_init();
  adc_gpio_init(kPinAdcQ);
  adc_gpio_init(kPinAdcI);
  adc_gpio_init(kPinAdcA);
  // Sequence ADC 0-1-2 (GP 26, 27, 28) free running
  adc_set_round_robin(0x01 + 0x02 + 0x04);
  adc_select_input(0);  // Start with ADC0
  // IRQ result, DMA req, fifo thr=3: xfer per 3 x 16 bits
  adc_fifo_setup(true, true, 3, false, false);
  adc_set_clkdiv(0);  // Fastest clock (500 kSps)

  for (auto& samples : bias_history_) {
    for (uint16_t& sample : samples) {
      sample = kAdcBias;
    }
  }

  // Raise IRQ line 0 when the channel finishes a block
  dma_channel_set_irq0_enabled(kDmaChannel, true);
  irq_set_exclusive_handler(DMA_IRQ_0, OnDmaComplete);
  irq_set_enabled(DMA_IRQ_0, true);
  // Prevent race condition with timer
  irq_set_priority(DMA_IRQ_0, PICO_HIGHEST_IRQ_PRIORITY);
}

void Dsp::Core1Main() { instance_->Run(); }

/*
 * Background signal processing, triggered by semaphore block_ready_
 * --> In Time Domain processing this is released every sample collection slot
 * (64 us),
 * --> In Frequency Domain processing this is triggered when buffers are
 * switched (64*512 us)
 */
void __not_in_flash("Dsp") Dsp::Run() {
  // Allows core 0 to stop this core while it writes to flash
  flash_safe_execute_core_init();

  tx_enabled_ = false;
  vox_active_ = false;

  InitDac();
  InitAdc();
  StartAdc();

  /*
   * Use an alarm pool created on core1 for a core1 associated timer.
   * For the core1 alarm pool don't use the default alarm_num (usually 3) but
   * e.g. 1
   */
  sem_init(&block_ready_, 0, 1);
  alarm_pool_t* pool = alarm_pool_create(1, 4);
  alarm_pool_add_repeating_timer_us(pool, -kSampleUs, OnTimer, this, &timer_);

  block_overrun_ = 0;

  Mode mode = mode_;
  while (true) {
    sem_acquire_blocking(&block_ready_);
    UpdateVox();

    if (tx_enabled_) {             // Use previous setting
      gpio_put(kPinPttOut, true);  // Drive PTT high (active)
      engine_.ProcessTx(mode);
    } else {
      gpio_put(kPinPttOut, false);  // Drive PTT low (inactive)
      engine_.ProcessRx(mode);
    }

    // Settings for the next block. The mode is copied, because it can change
    // at any time and CW may not be transmitted.
    mode = mode_;
    const bool transmit = MayTransmit(mode);
    if (transmit != tx_enabled_) {
      engine_.Clear();
    }
    tx_enabled_ = transmit;

    --block_overrun_;
    engine_.CaptureLoad();
  }
}

// Returns whether to transmit the next block, and guards the time limit
bool __not_in_flash("Dsp") Dsp::MayTransmit(Mode mode) {
  if (!vox_active_ && !ptt_active_ && !tx_forced_) {
    tx_blocks_ = 0;
    return false;
  }
  // CW transmission is not implemented, the signal would be undefined
  if ((mode == Mode::kCw) || (tx_blocks_ >= kMaxTxBlocks)) {
    return false;
  }
  ++tx_blocks_;
  return true;
}

// Compares actual audio level with set threshold
void __not_in_flash("Dsp") Dsp::UpdateVox() {
  if (vox_level_ == 0) {  // VOX is disabled
    vox_active_ = false;
    vox_count_ = 0;
  } else if (audio_level() > vox_level_) {
    // Audio present, set linger counter
    vox_count_ = (kSampleRate * kVoxLingerMs / 1000) / Engine::kBlockSize;
    vox_active_ = true;
  } else if (vox_active_) {
    // No audio but vox still active, wait until linger counter expires
    if (--vox_count_ == 0) {
      vox_active_ = false;
    }
  }
}

}  // namespace usdr
