/*
 * usdr.c
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * The main loop of the application.
 * This initializes the units that do the actual work, and then loops in the
 * background.
 * Other units are:
 * - dsp.c, containing all signal processing in RX and TX branches. This part
 *   runs on the second processor core.
 * - si5351.c, containing all controls for setting up the si5351 clock
 *   generator.
 * - lcd.c, contains all functions to put something on the LCD
 * - hmi.c, contains all functions that handle user inputs
 */

#include "usdr.h"

#include <stdio.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "hardware/timer.h"
#include "pico/sem.h"
#include "pico/stdlib.h"

#include "dsp.h"
#include "hmi.h"
#include "lcd.h"
#include "monitor.h"
#include "relay.h"
#include "si5351.h"

/*
 * Wrappers around i2c_write_blocking() and i2c_read_blocking()
 * The SDK functions return too soon, potentially causing overlapping calls
 */

int I2cPutData(i2c_inst_t* i2c, uint8_t addr, const uint8_t* src, size_t len,
               bool nostop) {
  int r = i2c_write_timeout_us(i2c, addr, src, len, nostop, I2C_XACT_US(len));
  // sleep_us(I2C_LINGER_US);
  return r;
}

int I2cGetData(i2c_inst_t* i2c, uint8_t addr, uint8_t* dst, size_t len,
               bool nostop) {
  int r = i2c_read_timeout_us(i2c, addr, dst, len, nostop, I2C_XACT_US(len));
  // sleep_us(I2C_LINGER_US);
  return r;
}

/*
 * LED TIMER definition and callback routine
 */
struct repeating_timer led_timer;
bool LedCallback(struct repeating_timer* t) {
  static bool led_state;

  gpio_put(PICO_DEFAULT_LED_PIN, led_state);
  led_state = (led_state ? false : true);
  return true;
}

/*
 * Scheduler callback function.
 * This executes every LOOP_MS.
 */
semaphore_t loop_sem;
struct repeating_timer loop_timer;
bool LoopCallback(struct repeating_timer* t) {
  sem_release(&loop_sem);
  return true;
}

int main() {
  /*
   * Main loop rnning on Core 0
   * Optional: increase core voltage (normally 1.1V)
   * Optional: overclock the CPU to 250MHz  (normally 125MHz)
   * Note that clk_peri (e.g. I2C) is derived from the SYS PLL
   * Note that clk_adc sampling clock is derived from the 48MHz USB PLL.
   */
  // vreg_set_voltage(VREG_VOLTAGE_1_25); sleep_ms(10);
  // set_sys_clock_khz(250000, false); sleep_ms(10);

  /*
   * Initialize LED pin output
   */
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, true);  // Set LED on
  add_repeating_timer_ms(-LED_MS, LedCallback, NULL, &led_timer);

  /*
   * i2c0 is used for the si5351 and expander interfaces
   * spi1 is used for the LCD interface
   * Do not invoke i2c functions from interrupt handlers!
   */
  i2c_init(i2c0, I2C0_CLOCK);  // i2c0 initialisation
  gpio_set_function(I2C0_SDA, GPIO_FUNC_I2C);
  gpio_set_function(I2C0_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(I2C0_SDA);
  gpio_pull_up(I2C0_SCL);

  spi_init(spi1, SPI1_CLOCK);  // spi1 initialisation at 40 MHz
  gpio_set_function(LCD_CLK, GPIO_FUNC_SPI);
  gpio_set_function(LCD_MOSI, GPIO_FUNC_SPI);
  // 8 bit transfer, clock idle low, clock rising edge
  spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

  /* Initialize the SW units */
  SiEnable(0, false);  // Disable VFO
  MonInit();           // Monitor shell on stdio
  LcdInit();           // LCD output unit
  HmiInit();           // HMI user inputs
  SiInit();            // VFO control unit
  DspInit();           // Signal processing unit
  RelayInit();

  /* A simple round-robin scheduler */
  sem_init(&loop_sem, 1, 1);
  add_repeating_timer_ms(-LOOP_MS, LoopCallback, NULL, &loop_timer);
  while (1) {
    sem_acquire_blocking(&loop_sem);  // Wait until timer callback releases sem
    HmiEvaluate();                    // Refresh HMI (and VFO, BPF, etc)
    MonEvaluate();                    // Check monitor input
  }

  return 0;
}
