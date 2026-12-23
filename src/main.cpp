/*
 * main.cpp
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * The main loop of the application.
 * This initializes the units that do the actual work, and then loops in the
 * background.
 * Other units are:
 * - dsp.cpp, containing all signal processing in RX and TX branches. This part
 *   runs on the second processor core.
 * - si5351.cpp, containing all controls for setting up the si5351 clock
 *   generator.
 * - relay.cpp, switching the band filter and attenuator relays
 * - lcd.cpp, contains all functions to put something on the LCD
 * - hmi.cpp, contains all functions that handle user inputs
 * - settings_store.cpp, keeps the settings in flash
 * - monitor.cpp, a command shell on the serial interface
 */

#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "pico/sem.h"
#include "pico/stdlib.h"

#include "dsp.h"
#include "hmi.h"
#include "lcd.h"
#include "monitor.h"
#include "relay.h"
#include "settings_store.h"
#include "si5351.h"
#include "usdr.h"

namespace {

// The units of the application, these exist as long as it runs
usdr::Si5351 si5351(i2c0);
usdr::Relay relay(i2c0);
usdr::Lcd lcd(spi1);
usdr::Dsp dsp;
usdr::SettingsStore settings_store;
usdr::Hmi hmi(dsp, lcd, relay, si5351, settings_store);
usdr::Monitor monitor(dsp, hmi, lcd, relay, si5351);

repeating_timer_t led_timer;
repeating_timer_t loop_timer;
semaphore_t loop_sem;

// Toggles the LED, every kLedMs
bool OnLedTimer(repeating_timer_t*) {
  static bool led_state = false;
  gpio_put(PICO_DEFAULT_LED_PIN, led_state);
  led_state = !led_state;
  return true;
}

// Triggers the main loop, every kLoopMs
bool OnLoopTimer(repeating_timer_t*) {
  sem_release(&loop_sem);
  return true;
}

void InitLed() {
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, true);
  add_repeating_timer_ms(-usdr::kLedMs, OnLedTimer, nullptr, &led_timer);
}

/*
 * i2c0 is used for the si5351 and expander interfaces
 * spi1 is used for the LCD interface
 * Do not invoke i2c functions from interrupt handlers!
 */
void InitBuses() {
  i2c_init(i2c0, usdr::kI2cClockHz);
  gpio_set_function(usdr::kPinI2cSda, GPIO_FUNC_I2C);
  gpio_set_function(usdr::kPinI2cScl, GPIO_FUNC_I2C);
  gpio_pull_up(usdr::kPinI2cSda);
  gpio_pull_up(usdr::kPinI2cScl);

  spi_init(spi1, usdr::kSpiClockHz);
  gpio_set_function(usdr::kPinLcdClock, GPIO_FUNC_SPI);
  gpio_set_function(usdr::kPinLcdMosi, GPIO_FUNC_SPI);
  // 8 bit transfer, clock idle low, clock rising edge
  spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

}  // namespace

/*
 * Main loop running on Core 0
 * Optional: increase core voltage (normally 1.1V)
 *   vreg_set_voltage(VREG_VOLTAGE_1_25); sleep_ms(10);
 * Optional: overclock the CPU to 250MHz (normally 125MHz)
 *   set_sys_clock_khz(250000, false); sleep_ms(10);
 * Note that clk_peri (e.g. I2C) is derived from the SYS PLL
 * Note that clk_adc sampling clock is derived from the 48MHz USB PLL.
 */
int main() {
  InitLed();
  InitBuses();

  si5351.Enable(0, false);
  monitor.Init();
  lcd.Init();
  hmi.Init();
  si5351.Init();
  dsp.Init();
  relay.Init();

  /* A simple round-robin scheduler */
  sem_init(&loop_sem, 1, 1);
  add_repeating_timer_ms(-usdr::kLoopMs, OnLoopTimer, nullptr, &loop_timer);
  while (true) {
    sem_acquire_blocking(&loop_sem);  // Wait until timer callback releases sem
    hmi.Evaluate();                   // Refresh HMI (and VFO, BPF, etc)
    monitor.Evaluate();               // Check monitor input
  }
}
