/*
 * usdr.h
 *
 * Created: Aug 2022
 * Author: Arjan te Marvelde
 *
 * This file contains the system-wide configuration and pin assignments.
 */
#ifndef USDR_PICO_USDR_H_
#define USDR_PICO_USDR_H_

#include <stdint.h>

#include "pico/types.h"

namespace usdr {

// Set this to true to use the FFT engine, false for the time domain engine
inline constexpr bool kUseFftEngine = true;

// Maximum duration of a transmission in seconds. After that, the radio only
// transmits again when PTT, VOX and the "pt" command have all been released.
inline constexpr int kTxTimeLimitS = 180;

/* GPIO assignments and pinning */

// Pins 1, 2, 4 and 5 (GPIO 0-3) are auxiliary
inline constexpr uint kPinEncoderA = 4;  // Pin  6: Encoder channel A
inline constexpr uint kPinEncoderB = 5;  // Pin  7: Encoder channel B

inline constexpr uint kPinButtonCancel = 6;  // Pin  9: Cancel
inline constexpr uint kPinButtonRight = 7;   // Pin 10: Right move
inline constexpr uint kPinButtonLeft = 8;    // Pin 11: Left move
inline constexpr uint kPinButtonAccept = 9;  // Pin 12: Accept

inline constexpr uint kPinLcdBacklight = 10;  // Pin 14: LCD backlight, on
inline constexpr uint kPinLcdReset = 11;      // Pin 15: LCD reset, on
inline constexpr uint kPinLcdData = 12;       // Pin 16: LCD data/control, on
// Pin 17: LCD Chip select (NC, always low)
inline constexpr uint kPinLcdSelect = 13;

inline constexpr uint kPinLcdClock = 14;  // Pin 19: LCD SPI clock
inline constexpr uint kPinLcdMosi = 15;   // Pin 20: LCD SPI data

inline constexpr uint kPinI2cSda = 16;  // Pin 21: I2C channel 0 - data
inline constexpr uint kPinI2cScl = 17;  // Pin 22: I2C channel 0 - clock

// Pin 24: Output PTT to bus, TX=1, RX=0
inline constexpr uint kPinPttOut = 18;
// Pin 25: Input PTT from Mic, TX=0, RX=1
inline constexpr uint kPinPttIn = 19;
inline constexpr uint kPinDacQ = 20;  // Pin 26: PWM DAC Q channel
inline constexpr uint kPinDacI = 21;  // Pin 27: PWM DAC I channel

inline constexpr uint kPinDacA = 22;  // Pin 29: PWM DAC A channel
inline constexpr uint kPinAdcI = 26;  // Pin 31: ADC 0, I channel
inline constexpr uint kPinAdcQ = 27;  // Pin 32: ADC 1, Q channel
inline constexpr uint kPinAdcA = 28;  // Pin 34: ADC 2, A channel

/* Timer values */

inline constexpr int kLedMs = 1000;  // LED flashing, half cycle duration
inline constexpr int kLoopMs = 100;  // Core 0 main loop timer (see main.cpp)

/* I2C bus */

// Clock on i2c bus: 100kHz, cycle=10usec
inline constexpr uint kI2cClockHz = 100 * 1000;
inline constexpr uint8_t kI2cAddressRx = 0x21;   // Expander on Rx board
inline constexpr uint8_t kI2cAddressBpf = 0x20;  // Expander on Filter board
inline constexpr uint8_t kI2cAddressVfo = 0x60;  // Si5351A

/* SPI bus */

// Clock on spi1 interface: 40MHz
inline constexpr uint kSpiClockHz = 40 * 1000 * 1000;

}  // namespace usdr

#endif  // USDR_PICO_USDR_H_
