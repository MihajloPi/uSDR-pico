/*
 * simulator.h
 *
 * Controls the simulated board, and offers simple test macros.
 *
 * Time only advances in Run() and is counted in samples of 64 us. The code of
 * each core runs until it waits, so the simulation is repeatable but does not
 * show whether the real processor is fast enough.
 */
#ifndef USDR_PICO_SIMULATOR_H_
#define USDR_PICO_SIMULATOR_H_

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

namespace sim {

// Starts the main function of the firmware on core 0
void Boot(int (*firmware_main)());

// Lets time pass on the board
void Run(double seconds);

// Inputs. Pins are high by default. A falling edge triggers the interrupt.
void SetPin(int pin, bool value);
void Press(int pin);
// Amplitudes in ADC steps, the maximum is 2047
void SetRfLevel(double amplitude);
void SetAudioLevel(double amplitude);
// Noise of all ADC inputs, on by default
void SetNoise(bool enabled);
// Types a line in the command shell
void Type(const std::string& line);

// Outputs
bool GetPin(int pin);
int GetPwm(int pin);
// Value of a register, or of the outputs of an I/O expander (reg = 0)
uint8_t GetI2cRegister(int address, int reg);
// Frequency of Si5351 output 0, calculated from its registers
double GetVfoFrequency();
// Nr of erased flash sectors
int GetNumErases();
// Pixels of the display, 320 x 240
const std::vector<uint16_t>& GetScreen();

// Everything printed by function, or by the firmware while it runs
template <typename Function>
std::string CaptureOutput(Function function) {
  char* text = nullptr;
  size_t size = 0;
  FILE* const original = stdout;
  stdout = open_memstream(&text, &size);
  function();
  fclose(stdout);
  stdout = original;
  const std::string result(text, size);
  free(text);
  return result;
}

// Reports a failed check. The test continues.
void Fail(const char* file, int line, const std::string& message);

// Prints the result, returns the exit code for main()
int Finish();

}  // namespace sim

#define EXPECT(condition)                        \
  do {                                           \
    if (!(condition)) {                          \
      sim::Fail(__FILE__, __LINE__, #condition); \
    }                                            \
  } while (false)

#define EXPECT_NEAR(actual, expected, tolerance)                     \
  do {                                                               \
    const double actual_value = (actual);                            \
    const double expected_value = (expected);                        \
    if (!(fabs(actual_value - expected_value) <= (tolerance))) {     \
      sim::Fail(__FILE__, __LINE__,                                  \
                #actual " is " + std::to_string(actual_value) +      \
                    ", expected " + std::to_string(expected_value)); \
    }                                                                \
  } while (false)

#endif  // USDR_PICO_SIMULATOR_H_
