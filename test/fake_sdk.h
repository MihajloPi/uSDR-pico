/*
 * fake_sdk.h
 *
 * Replaces the parts of the Pico SDK that the firmware uses, to run it on a PC.
 * CMakeLists.txt generates headers with the names of the SDK headers, which all
 * include this file. Use simulator.h to control the simulated board.
 */
#ifndef USDR_PICO_FAKE_SDK_H_
#define USDR_PICO_FAKE_SDK_H_

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

using uint = unsigned int;

#define __not_in_flash(group)
#define __not_in_flash_func(function)   function
#define __force_inline                  inline __attribute__((always_inline))
#define PICO_DEFAULT_LED_PIN            25
#define PICO_ERROR_TIMEOUT              (-1)
#define PICO_HIGHEST_IRQ_PRIORITY       0
#define BUSCTRL_BUS_PRIORITY_PROC1_BITS 0x10
#define DMA_IRQ_0                       11

// GPIO
enum { GPIO_OUT = 1 };
enum { GPIO_FUNC_SPI = 1, GPIO_FUNC_I2C = 3, GPIO_FUNC_PWM = 4 };
enum { GPIO_DRIVE_STRENGTH_8MA = 2 };
enum { GPIO_IRQ_EDGE_FALL = 4, GPIO_IRQ_EDGE_RISE = 8 };
using gpio_irq_callback_t = void (*)(uint gpio, uint32_t events);
void gpio_init(uint pin);
void gpio_init_mask(uint mask);
void gpio_set_dir(uint pin, bool out);
void gpio_set_dir_out_masked(uint32_t mask);
void gpio_set_dir_in_masked(uint32_t mask);
void gpio_put(uint pin, bool value);
bool gpio_get(uint pin);
void gpio_set_function(uint pin, int function);
void gpio_pull_up(uint pin);
void gpio_set_drive_strength(uint pin, int strength);
void gpio_set_irq_enabled(uint pin, uint32_t events, bool enabled);
void gpio_set_irq_enabled_with_callback(uint pin, uint32_t events, bool enabled,
                                        gpio_irq_callback_t callback);

// I2C
struct i2c_inst_t {};
extern i2c_inst_t fake_i2c0;
#define i2c0 (&fake_i2c0)
uint i2c_init(i2c_inst_t* bus, uint baudrate);
int i2c_write_timeout_us(i2c_inst_t* bus, uint8_t address, const uint8_t* data,
                         size_t length, bool nostop, uint timeout_us);
int i2c_read_timeout_us(i2c_inst_t* bus, uint8_t address, uint8_t* data,
                        size_t length, bool nostop, uint timeout_us);
int i2c_read_blocking(i2c_inst_t* bus, uint8_t address, uint8_t* data,
                      size_t length, bool nostop);

// SPI
struct spi_inst_t {};
extern spi_inst_t fake_spi1;
#define spi1 (&fake_spi1)
enum { SPI_CPOL_0 = 0 };
enum { SPI_CPHA_0 = 0 };
enum { SPI_MSB_FIRST = 1 };
uint spi_init(spi_inst_t* spi, uint baudrate);
void spi_set_format(spi_inst_t* spi, uint bits, int cpol, int cpha, int order);
int spi_write_blocking(spi_inst_t* spi, const uint8_t* data, size_t length);

// Time and synchronisation
struct semaphore_t {
  int permits;
  int max_permits;
};
void sem_init(semaphore_t* sem, int16_t permits, int16_t max_permits);
bool sem_release(semaphore_t* sem);
void sem_acquire_blocking(semaphore_t* sem);

struct repeating_timer_t;
using repeating_timer_callback_t = bool (*)(repeating_timer_t* timer);
struct repeating_timer_t {
  int64_t delay_us;
  repeating_timer_callback_t callback;
  void* user_data;
};
struct alarm_pool_t {};
bool add_repeating_timer_ms(int32_t delay_ms,
                            repeating_timer_callback_t callback,
                            void* user_data, repeating_timer_t* timer);
alarm_pool_t* alarm_pool_create(uint alarm, uint max_timers);
bool alarm_pool_add_repeating_timer_us(alarm_pool_t* pool, int64_t delay_us,
                                       repeating_timer_callback_t callback,
                                       void* user_data,
                                       repeating_timer_t* timer);
void sleep_ms(uint32_t ms);

// Standard I/O and system
bool stdio_init_all();
int getchar_timeout_us(uint32_t timeout_us);
void reset_usb_boot(uint32_t gpio_mask, uint32_t disable_mask);
void multicore_launch_core1(void (*entry)());
struct bus_ctrl_hw_t {
  volatile uint32_t priority;
};
extern bus_ctrl_hw_t fake_bus_ctrl;
#define bus_ctrl_hw (&fake_bus_ctrl)

// Flash. fake_flash is the entire flash memory.
#define PICO_OK                  0
#define PICO_ERROR_NOT_PERMITTED (-4)
#define FLASH_PAGE_SIZE          (1u << 8)
#define FLASH_SECTOR_SIZE        (1u << 12)
#define PICO_FLASH_SIZE_BYTES    (2 * 1024 * 1024)
extern uint8_t fake_flash[PICO_FLASH_SIZE_BYTES];
#define XIP_BASE reinterpret_cast<uintptr_t>(fake_flash)
void flash_range_erase(uint32_t offset, size_t count);
void flash_range_program(uint32_t offset, const uint8_t* data, size_t count);
bool flash_safe_execute_core_init();
int flash_safe_execute(void (*function)(void*), void* param,
                       uint32_t timeout_ms);

// PWM
uint pwm_gpio_to_slice_num(uint pin);
void pwm_set_clkdiv_int_frac(uint slice, uint8_t integer, uint8_t fraction);
void pwm_set_wrap(uint slice, uint16_t wrap);
void pwm_set_enabled(uint slice, bool enabled);
void pwm_set_gpio_level(uint pin, uint16_t level);

// ADC
struct adc_hw_t {
  volatile uint32_t fifo;
};
extern adc_hw_t fake_adc;
#define adc_hw (&fake_adc)
void adc_init();
void adc_gpio_init(uint pin);
void adc_set_round_robin(uint mask);
void adc_select_input(uint input);
void adc_fifo_setup(bool enable, bool dreq, uint16_t threshold, bool error,
                    bool shift);
void adc_set_clkdiv(float divider);
void adc_run(bool run);
bool adc_fifo_is_empty();
uint16_t adc_fifo_get();

// DMA and interrupts
struct dma_channel_hw_t {
  volatile uint32_t read_addr;
  volatile uint32_t write_addr;
  volatile uint32_t transfer_count;
  volatile uint32_t ctrl_trig;
};
struct dma_hw_t {
  dma_channel_hw_t ch[12];
  volatile uint32_t ints0;
};
extern dma_hw_t fake_dma;
#define dma_hw (&fake_dma)
void dma_channel_set_irq0_enabled(uint channel, bool enabled);
void irq_set_exclusive_handler(uint irq, void (*handler)());
void irq_set_enabled(uint irq, bool enabled);
void irq_set_priority(uint irq, uint8_t priority);

#endif  // USDR_PICO_FAKE_SDK_H_
