/*
 * firmware_test.cpp
 *
 * Runs the complete firmware, and operates it like a user.
 */
#include <stdlib.h>

#include "dsp.h"
#include "settings_store.h"
#include "simulator.h"
#include "usdr.h"

int FirmwareMain();  // This is main() in main.cpp, renamed by CMakeLists.txt

namespace {

constexpr int kStartFrequency = 7074000;

double GetFrequency() { return sim::GetVfoFrequency() + usdr::Dsp::kFcOffset; }

void Press(int pin) {
  sim::Press(pin);
  sim::Run(0.2);
}

void Turn(bool increment) {
  sim::SetPin(usdr::kPinEncoderB, !increment);
  Press(usdr::kPinEncoderA);
}

// Types a command, returns the output
std::string Execute(const std::string& command) {
  return sim::CaptureOutput([&command] {
    sim::Type(command);
    sim::Run(0.1 * (command.size() + 5));  // The shell reads slowly
  });
}

void TestTuning() {
  EXPECT_NEAR(GetFrequency(), kStartFrequency, 10);
  Turn(true);  // The kHz digit is active
  EXPECT_NEAR(GetFrequency(), kStartFrequency + 1000, 10);
  Turn(false);
  EXPECT_NEAR(GetFrequency(), kStartFrequency, 10);
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressBpf, 0) == 0x04);

  for (int i = 0; i < 4; ++i) {
    Press(usdr::kPinButtonLeft);
  }
  Turn(true);  // Large step, to another band
  EXPECT_NEAR(GetFrequency(), kStartFrequency + 10000000, 20);
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressBpf, 0) == 0x08);
  Turn(false);
  EXPECT_NEAR(GetFrequency(), kStartFrequency, 10);
}

void TestGainMenu() {
  Press(usdr::kPinButtonCancel);  // Mode menu
  Press(usdr::kPinButtonRight);   // AGC menu
  Press(usdr::kPinButtonRight);   // Gain menu
  Turn(true);                     // +10 dB
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressRx, 0) == 0x00);
  Press(usdr::kPinButtonAccept);
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressRx, 0) == 0x01);
  Turn(false);
  Press(usdr::kPinButtonAccept);
  EXPECT(sim::GetI2cRegister(usdr::kI2cAddressRx, 0) == 0x00);
  Press(usdr::kPinButtonCancel);  // Back to tuning
}

// Returns the settings that the radio would use after a restart
usdr::Settings GetStoredSettings() {
  usdr::SettingsStore store;
  usdr::Settings settings = {};
  store.Load(&settings);
  return settings;
}

void TestSavingSettings() {
  sim::Run(6);
  const int start = GetStoredSettings().freq;

  Turn(true);  // Still at the 10 MHz digit
  sim::Run(4);
  EXPECT(static_cast<int>(GetStoredSettings().freq) == start);  // Too early
  Turn(false);
  Turn(true);
  sim::Run(4);
  EXPECT(static_cast<int>(GetStoredSettings().freq) == start);
  sim::Run(2);
  EXPECT(GetStoredSettings().freq == kStartFrequency + 10000000);

  // Wait for the end of a transmission
  Turn(false);
  sim::SetPin(usdr::kPinPttIn, false);
  sim::Run(20);
  EXPECT(GetStoredSettings().freq == kStartFrequency + 10000000);
  sim::SetPin(usdr::kPinPttIn, true);
  sim::Run(6);
  EXPECT(GetStoredSettings().freq == kStartFrequency);

  Press(usdr::kPinButtonCancel);  // Mode menu
  Turn(true);
  Press(usdr::kPinButtonAccept);  // LSB
  sim::Run(6);
  EXPECT(GetStoredSettings().mode == 1);
  Turn(false);
  Press(usdr::kPinButtonAccept);
  Press(usdr::kPinButtonCancel);
  sim::Run(6);
  EXPECT(GetStoredSettings().mode == 0);
}

void TestPtt() {
  sim::SetPin(usdr::kPinPttIn, false);
  sim::Run(0.6);
  EXPECT(sim::GetPin(usdr::kPinPttOut));
  sim::SetPin(usdr::kPinPttIn, true);
  sim::Run(0.6);
  EXPECT(!sim::GetPin(usdr::kPinPttOut));
}

void TestCommands() {
  EXPECT(Execute("help").find("Dumps Si5351 registers") != std::string::npos);
  EXPECT(Execute("rx r").find("relays: 00") != std::string::npos);
  EXPECT(Execute("vfo 0").find("Frequency: ") != std::string::npos);

  Execute("pt");
  sim::Run(5);
  EXPECT(sim::GetPin(usdr::kPinPttOut));
  Execute("pt");
  EXPECT(!sim::GetPin(usdr::kPinPttOut));
}

// The display must be restored after the LCD test
void TestLcdCommand() {
  sim::Run(1);
  const std::vector<uint16_t> before = sim::GetScreen();
  Execute("lt");
  sim::Run(2);
  EXPECT(sim::GetScreen() != before);
  sim::Type("");  // Any key
  sim::Run(1);
  EXPECT(sim::GetScreen() == before);
}

// Presses random buttons and types random commands. The simulator checks that
// the firmware doesn't use the buses in interrupts, and the range of the DACs.
void TestRandomInput() {
  constexpr int kButtons[] = {usdr::kPinEncoderA,     usdr::kPinEncoderA,
                              usdr::kPinButtonCancel, usdr::kPinButtonRight,
                              usdr::kPinButtonAccept, usdr::kPinButtonLeft};
  constexpr const char* kCommands[] = {"or",     "adc",      "si 0 200",
                                       "bp r",   "rx w 6",   "vfo 1",
                                       "vfo -1", "si 199 9", "   x  y  z a b"};
  constexpr double kLevels[] = {0, 5, 100, 1500, 4000};
  srand(1);
  sim::CaptureOutput([&] {
    for (int i = 0; i < 1500; ++i) {
      sim::SetPin(usdr::kPinEncoderB, rand() % 2);
      sim::Press(kButtons[rand() % 6]);
      if (rand() % 20 == 0) {
        sim::Type(kCommands[rand() % 9]);
        sim::SetRfLevel(kLevels[rand() % 5]);
        sim::SetAudioLevel(kLevels[rand() % 5]);
        sim::SetPin(usdr::kPinPttIn, rand() % 3 != 0);
      }
      sim::Run(0.01 * (rand() % 20));
    }
  });
}

}  // namespace

int main() {
  sim::Boot(FirmwareMain);
  sim::CaptureOutput([] { sim::Run(2); });
  TestTuning();
  TestGainMenu();
  TestSavingSettings();
  TestPtt();
  TestCommands();
  TestLcdCommand();
  TestRandomInput();
  return sim::Finish();
}
