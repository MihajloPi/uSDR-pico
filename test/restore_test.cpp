/*
 * restore_test.cpp
 *
 * Starts the complete firmware with stored settings. The number of the test case
 * is the argument, as the firmware can only start once in a program.
 */
#include <stdlib.h>

#include "dsp.h"
#include "settings_store.h"
#include "simulator.h"
#include "usdr.h"

int FirmwareMain();  // This is main() in main.cpp, renamed by CMakeLists.txt

namespace {

struct TestCase {
  usdr::Settings stored;
  uint32_t freq;  // Expected results
  int band_relay;
  int gain_relays;
  bool transmits;  // The radio does not transmit in CW
};

constexpr TestCase kTestCases[] = {
    // CW, None, +10 dB
    {{28074000, 3, 0, 4, 0}, 28074000, 0x10, 0x01, false},
    // LSB, Fast, -20 dB
    {{3573000, 1, 2, 1, 0}, 3573000, 0x02, 0x04, true},
    {{7074000, 0, 1, 3, 0}, 7074000, 0x04, 0x00, true},
    // Values out of range, these must be replaced by the defaults
    {{4000000000, 4, 3, 5, 0}, 7074000, 0x04, 0x00, true},
    {{0, 255, 255, 255, 0}, 7074000, 0x04, 0x00, true},
};

}  // namespace

int main(int argc, char* argv[]) {
  const TestCase& test = kTestCases[(argc > 1) ? atoi(argv[1]) : 0];

  usdr::Settings settings = {};
  {
    usdr::SettingsStore store;
    store.Load(&settings);
    EXPECT(store.Save(test.stored));
  }

  sim::Boot(FirmwareMain);
  sim::CaptureOutput([] { sim::Run(2); });
  EXPECT_NEAR(sim::GetVfoFrequency() + usdr::Dsp::kFcOffset, test.freq, 30);
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressBpf, 0) == test.band_relay);
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressRx, 0) == test.gain_relays);
  EXPECT(!sim::GetPin(usdr::kPinPttOut));

  // The receiver must not start with a fixed low gain
  sim::SetRfLevel(3);
  const std::string levels = sim::CaptureOutput([] {
    sim::Run(8);
    sim::Type("adc");
    sim::Run(1);
  });
  EXPECT(atoi(levels.c_str() + levels.find("IF-AGC:") + 7) > 20);

  sim::SetPin(usdr::kPinPttIn, false);
  sim::Run(1);
  EXPECT(sim::GetPin(usdr::kPinPttOut) == test.transmits);
  return sim::Finish();
}
