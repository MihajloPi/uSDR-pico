/*
 * simulator.cpp
 *
 * Simulation of the board behind the fake Pico SDK. Each processor core is a
 * coroutine, which gives control back when it has to wait.
 *
 * It also checks rules for the firmware, such as not using I2C in interrupts.
 */
#include "simulator.h"

#include <deque>
#include <string.h>
#include <ucontext.h>

#include "fake_sdk.h"

i2c_inst_t fake_i2c0;
spi_inst_t fake_spi1;
bus_ctrl_hw_t fake_bus_ctrl;
adc_hw_t fake_adc;
dma_hw_t fake_dma;
uint8_t fake_flash[PICO_FLASH_SIZE_BYTES];

namespace {

constexpr int kTickUs = 64;
constexpr int kNumPins = 30;
constexpr int kNumRegisters = 256;
constexpr int kSi5351Address = 0x60;
constexpr double kXtalFrequency = 25001414;  // The same as in si5351.cpp
constexpr int kScreenWidth = 320;
constexpr int kScreenHeight = 240;
constexpr int kPinLcdData = 12;
constexpr int kPinPttOut = 18;
constexpr uint32_t kDmaControl = 0x00120027;  // The same as in dsp.cpp

struct Core {
  ucontext_t context;
  void (*entry)() = nullptr;
  int64_t wake_tick = 0;
  alignas(16) char stack[1 << 20];
};

struct Timer {
  repeating_timer_t* timer;
  int64_t period;
  int64_t next;
};

Core cores[2];
Core* current = nullptr;  // nullptr in the simulator, and in interrupts
ucontext_t simulator_context;
int (*main_function)() = nullptr;
std::vector<Timer> timers;
int64_t tick = 0;
bool in_interrupt = false;
int num_failures = 0;

bool pins[kNumPins];
uint32_t pin_events[kNumPins];
gpio_irq_callback_t gpio_callback = nullptr;
int pwm_levels[kNumPins];
int pwm_wrap = 0;  // All slices have the same setting

uint8_t registers[128][kNumRegisters];
uint8_t register_index[128];

bool adc_running = false;
void (*dma_handler)() = nullptr;
double rf_level = 0;
double audio_level = 0;
bool noise_enabled = true;
uint32_t noise_state = 1;

// Erased at the start, before main() and global objects
const bool flash_ready = memset(fake_flash, 0xff, sizeof(fake_flash));
bool flash_safe = false;
bool core1_allows_flash = false;
int num_erases = 0;

std::deque<char> input;

// Display controller
std::vector<uint16_t> screen(kScreenWidth* kScreenHeight);
int lcd_command = 0;
std::vector<uint8_t> lcd_data;
int x_start = 0;
int x_end = 0;
int y_start = 0;
int y_end = 0;
int lcd_x = 0;
int lcd_y = 0;

void CheckNotInInterrupt(const char* function) {
  if (in_interrupt) {
    sim::Fail("firmware", 0, std::string(function) + " used in an interrupt");
  }
}

void Wait() { swapcontext(&current->context, &simulator_context); }

void RunCoreEntry() { current->entry(); }

void StartCore(Core& core, void (*entry)()) {
  core.entry = entry;
  getcontext(&core.context);
  core.context.uc_stack.ss_sp = core.stack;
  core.context.uc_stack.ss_size = sizeof(core.stack);
  core.context.uc_link = &simulator_context;
  makecontext(&core.context, RunCoreEntry, 0);
}

void ResumeCore(Core& core) {
  if ((core.entry != nullptr) && (tick >= core.wake_tick)) {
    current = &core;
    swapcontext(&simulator_context, &core.context);
    current = nullptr;
  }
}

template <typename Function>
void Interrupt(Function function) {
  in_interrupt = true;
  function();
  in_interrupt = false;
}

uint16_t AdcSample(double value) {
  noise_state = noise_state * 1103515245 + 12345;
  const int noise =
      noise_enabled ? static_cast<int>((noise_state >> 16) % 5) - 2 : 0;
  return fmin(fmax(2048 + value + noise, 0), 4095);
}

// Converts samples of the I, Q and audio inputs, if the ADC is running
void ConvertAdc() {
  const dma_channel_hw_t& channel = fake_dma.ch[0];
  if (!adc_running || (dma_handler == nullptr)) {
    return;
  }
  EXPECT(channel.ctrl_trig == kDmaControl);
  auto* const samples = reinterpret_cast<volatile uint16_t*>(
      static_cast<uintptr_t>(channel.write_addr));
  const int count = channel.transfer_count;
  for (int i = 0; i < count; ++i) {
    const double t = (tick + static_cast<double>(i) / count) * kTickUs * 1e-6;
    // A signal 800 Hz above the tuned frequency, see Dsp::kFcOffset
    const double rf_phase = 2 * M_PI * 4700 * t;
    switch (i % 3) {
      case 0:
        samples[i] = AdcSample(rf_level * cos(rf_phase));
        break;
      case 1:
        samples[i] = AdcSample(rf_level * sin(rf_phase));
        break;
      case 2:
        samples[i] = AdcSample(audio_level * sin(2 * M_PI * 1000 * t));
        break;
    }
  }
  Interrupt(dma_handler);
}

void WriteLcdData(uint8_t value) {
  lcd_data.push_back(value);
  switch (lcd_command) {
    case 0x2A:  // Column range
      if (lcd_data.size() == 4) {
        x_start = lcd_data[0] << 8 | lcd_data[1];
        x_end = lcd_data[2] << 8 | lcd_data[3];
      }
      break;
    case 0x2B:  // Page range
      if (lcd_data.size() == 4) {
        y_start = lcd_data[0] << 8 | lcd_data[1];
        y_end = lcd_data[2] << 8 | lcd_data[3];
      }
      break;
    case 0x2C:  // Pixels
      if (lcd_data.size() == 2) {
        screen.at(lcd_y * kScreenWidth + lcd_x) =
            lcd_data[0] << 8 | lcd_data[1];
        lcd_data.clear();
        if (++lcd_x > x_end) {
          lcd_x = x_start;
          lcd_y = (lcd_y == y_end) ? y_start : lcd_y + 1;
        }
      }
      break;
  }
}

// Returns the ratio of a PLL or divider, see AN619 of Silicon Labs
double GetRatio(int first) {
  const uint8_t* const r = &registers[kSi5351Address][first];
  const uint32_t p1 = (r[2] & 0x03) << 16 | r[3] << 8 | r[4];
  const uint32_t p2 = (r[5] & 0x0f) << 16 | r[6] << 8 | r[7];
  const uint32_t p3 = (r[5] & 0xf0) << 12 | r[0] << 8 | r[1];
  return (p1 + 512 + static_cast<double>(p2) / p3) / 128;
}

}  // namespace

/*** Control of the simulation ***/

namespace sim {

void Boot(int (*firmware_main)()) {
  main_function = firmware_main;
  StartCore(cores[0], [] { main_function(); });
}

void Run(double seconds) {
  const int64_t end = tick + llround(seconds * 1e6 / kTickUs);
  while (tick < end) {
    ++tick;
    ConvertAdc();
    for (size_t i = 0; i < timers.size(); ++i) {
      if (tick >= timers[i].next) {
        timers[i].next += timers[i].period;
        repeating_timer_t* const timer = timers[i].timer;
        Interrupt([timer] { timer->callback(timer); });
      }
    }
    ResumeCore(cores[0]);
    ResumeCore(cores[1]);
  }
}

void SetPin(int pin, bool value) {
  const bool falling = pins[pin] && !value;
  pins[pin] = value;
  if (falling && (pin_events[pin] & GPIO_IRQ_EDGE_FALL)) {
    Interrupt([pin] { gpio_callback(pin, GPIO_IRQ_EDGE_FALL); });
  }
}

void Press(int pin) {
  SetPin(pin, false);
  SetPin(pin, true);
}

void SetRfLevel(double amplitude) { rf_level = amplitude; }
void SetAudioLevel(double amplitude) { audio_level = amplitude; }
void SetNoise(bool enabled) { noise_enabled = enabled; }

void Type(const std::string& line) {
  input.insert(input.end(), line.begin(), line.end());
  input.push_back('\r');
}

bool GetPin(int pin) { return pins[pin]; }
int GetPwm(int pin) { return pwm_levels[pin]; }

uint8_t GetI2cRegister(int address, int reg) { return registers[address][reg]; }

double GetVfoFrequency() {
  const int r_divider = 1 << ((registers[kSi5351Address][44] >> 4) & 0x07);
  return kXtalFrequency * GetRatio(26) / GetRatio(42) / r_divider;
}

int GetNumErases() { return num_erases; }

const std::vector<uint16_t>& GetScreen() { return screen; }

void Fail(const char* file, int line, const std::string& message) {
  constexpr int kMaxMessages = 20;
  if (++num_failures > kMaxMessages) {
    return;
  }
  fprintf(stderr, "%s:%d: failed: %s\n", file, line, message.c_str());
}

int Finish() {
  if (num_failures == 0) {
    fprintf(stderr, "All checks passed\n");
    return 0;
  }
  fprintf(stderr, "%d checks failed\n", num_failures);
  return 1;
}

}  // namespace sim

/*** Functions of the Pico SDK ***/

void gpio_init(uint) {}
void gpio_init_mask(uint) {}
void gpio_set_dir(uint, bool) {}
void gpio_set_dir_out_masked(uint32_t) {}
void gpio_set_dir_in_masked(uint32_t) {}
void gpio_put(uint pin, bool value) { pins[pin] = value; }
bool gpio_get(uint pin) { return pins[pin]; }
void gpio_set_function(uint, int) {}
void gpio_pull_up(uint pin) { pins[pin] = true; }
void gpio_set_drive_strength(uint, int) {}

void gpio_set_irq_enabled(uint pin, uint32_t events, bool enabled) {
  if (enabled) {
    pin_events[pin] |= events;
  } else {
    pin_events[pin] &= ~events;
  }
}

void gpio_set_irq_enabled_with_callback(uint pin, uint32_t events, bool enabled,
                                        gpio_irq_callback_t callback) {
  gpio_set_irq_enabled(pin, events, enabled);
  gpio_callback = callback;
}

uint i2c_init(i2c_inst_t*, uint baudrate) { return baudrate; }

// The Si5351 has numbered registers, the I/O expanders have only one
int i2c_write_timeout_us(i2c_inst_t*, uint8_t address, const uint8_t* data,
                         size_t length, bool, uint) {
  CheckNotInInterrupt("I2C");
  if (address == kSi5351Address) {
    register_index[address] = data[0];
    for (size_t i = 1; i < length; ++i) {
      registers[address][register_index[address]++] = data[i];
    }
  } else {
    registers[address][0] = data[length - 1];
  }
  return length;
}

int i2c_read_timeout_us(i2c_inst_t*, uint8_t address, uint8_t* data,
                        size_t length, bool, uint) {
  CheckNotInInterrupt("I2C");
  for (size_t i = 0; i < length; ++i) {
    data[i] = (address == kSi5351Address)
                  ? registers[address][register_index[address]++]
                  : registers[address][0];
  }
  return length;
}

int i2c_read_blocking(i2c_inst_t* bus, uint8_t address, uint8_t* data,
                      size_t length, bool nostop) {
  return i2c_read_timeout_us(bus, address, data, length, nostop, 0);
}

uint spi_init(spi_inst_t*, uint baudrate) { return baudrate; }
void spi_set_format(spi_inst_t*, uint, int, int, int) {}

int spi_write_blocking(spi_inst_t*, const uint8_t* data, size_t length) {
  CheckNotInInterrupt("SPI");
  for (size_t i = 0; i < length; ++i) {
    if (pins[kPinLcdData]) {
      WriteLcdData(data[i]);
    } else {
      lcd_command = data[i];
      lcd_data.clear();
      lcd_x = x_start;
      lcd_y = y_start;
    }
  }
  return length;
}

void sem_init(semaphore_t* sem, int16_t permits, int16_t max_permits) {
  *sem = {permits, max_permits};
}

bool sem_release(semaphore_t* sem) {
  if (sem->permits >= sem->max_permits) {
    return false;
  }
  ++sem->permits;
  return true;
}

void sem_acquire_blocking(semaphore_t* sem) {
  while (sem->permits == 0) {
    Wait();
  }
  --sem->permits;
}

bool alarm_pool_add_repeating_timer_us(alarm_pool_t*, int64_t delay_us,
                                       repeating_timer_callback_t callback,
                                       void* user_data,
                                       repeating_timer_t* timer) {
  *timer = {delay_us, callback, user_data};
  const int64_t period = llabs(delay_us) / kTickUs;
  timers.push_back({timer, period, tick + period});
  return true;
}

bool add_repeating_timer_ms(int32_t delay_ms,
                            repeating_timer_callback_t callback,
                            void* user_data, repeating_timer_t* timer) {
  return alarm_pool_add_repeating_timer_us(nullptr, delay_ms * int64_t{1000},
                                           callback, user_data, timer);
}

alarm_pool_t* alarm_pool_create(uint, uint) { return nullptr; }

void sleep_ms(uint32_t ms) {
  CheckNotInInterrupt("sleep_ms()");
  if (current != nullptr) {
    current->wake_tick = tick + ms * 1000 / kTickUs + 1;
    Wait();
  }
}

bool stdio_init_all() { return true; }

// The firmware may poll this in a loop, so time has to pass
int getchar_timeout_us(uint32_t) {
  if (input.empty()) {
    Wait();
    return PICO_ERROR_TIMEOUT;
  }
  const char c = input.front();
  input.pop_front();
  return c;
}

void reset_usb_boot(uint32_t, uint32_t) {}

void multicore_launch_core1(void (*entry)()) { StartCore(cores[1], entry); }

void flash_range_erase(uint32_t offset, size_t count) {
  EXPECT(flash_safe);
  EXPECT((offset % FLASH_SECTOR_SIZE == 0) && (count % FLASH_SECTOR_SIZE == 0));
  EXPECT(offset + count <= sizeof(fake_flash));
  memset(&fake_flash[offset], 0xff, count);
  num_erases += count / FLASH_SECTOR_SIZE;
}

// This can only change bits from 1 to 0
void flash_range_program(uint32_t offset, const uint8_t* data, size_t count) {
  EXPECT(flash_safe);
  EXPECT((offset % FLASH_PAGE_SIZE == 0) && (count % FLASH_PAGE_SIZE == 0));
  EXPECT(offset + count <= sizeof(fake_flash));
  for (size_t i = 0; i < count; ++i) {
    fake_flash[offset + i] &= data[i];
  }
}

bool flash_safe_execute_core_init() {
  core1_allows_flash = (current == &cores[1]);
  return true;
}

int flash_safe_execute(void (*function)(void*), void* param, uint32_t) {
  CheckNotInInterrupt("Flash");
  if (pins[kPinPttOut]) {
    sim::Fail("firmware", 0, "Flash written during transmission");
  }
  if ((cores[1].entry != nullptr) && !core1_allows_flash) {
    return PICO_ERROR_NOT_PERMITTED;
  }
  flash_safe = true;
  function(param);
  flash_safe = false;
  return PICO_OK;
}

uint pwm_gpio_to_slice_num(uint pin) { return (pin >> 1) & 7; }
void pwm_set_clkdiv_int_frac(uint, uint8_t, uint8_t) {}
void pwm_set_wrap(uint, uint16_t wrap) { pwm_wrap = wrap; }
void pwm_set_enabled(uint, bool) {}
void pwm_set_gpio_level(uint pin, uint16_t level) {
  EXPECT(level <= pwm_wrap + 1);  // The output is always high at wrap + 1
  pwm_levels[pin] = level;
}

void adc_init() {}
void adc_gpio_init(uint) {}
void adc_set_round_robin(uint) {}
void adc_select_input(uint) {}
void adc_fifo_setup(bool, bool, uint16_t, bool, bool) {}
void adc_set_clkdiv(float) {}
void adc_run(bool run) { adc_running = run; }
bool adc_fifo_is_empty() { return true; }
uint16_t adc_fifo_get() { return 0; }

void dma_channel_set_irq0_enabled(uint, bool) {}
void irq_set_exclusive_handler(uint, void (*handler)()) {
  dma_handler = handler;
}
void irq_set_enabled(uint, bool) {}
void irq_set_priority(uint, uint8_t) {}
