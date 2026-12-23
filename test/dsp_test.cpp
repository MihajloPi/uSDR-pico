/*
 * dsp_test.cpp
 *
 * Checks when the radio transmits, and the automatic gain control.
 */
#include "dsp.h"

#include <stdlib.h>

#include "simulator.h"
#include "usdr.h"

using usdr::AgcSpeed;
using usdr::Dsp;
using usdr::Mode;
using usdr::VoxLevel;

namespace {

Dsp dsp;

bool IsTransmitting() {
  sim::Run(0.2);
  EXPECT(dsp.tx_enabled() == sim::GetPin(usdr::kPinPttOut));
  return sim::GetPin(usdr::kPinPttOut);
}

int GetIfGain() {
  const std::string levels = sim::CaptureOutput([] { dsp.PrintLevels(); });
  return atoi(levels.c_str() + levels.find("IF-AGC:") + 7);
}

void TestPtt() {
  EXPECT(!IsTransmitting());
  for (const Mode mode : {Mode::kUsb, Mode::kLsb, Mode::kAm}) {
    dsp.SetMode(mode);
    dsp.SetPtt(true);
    EXPECT(IsTransmitting());
    dsp.SetPtt(false);
    EXPECT(!IsTransmitting());
  }
  dsp.ForceTx(true);
  EXPECT(IsTransmitting());
  dsp.ForceTx(false);
  EXPECT(!IsTransmitting());
}

void TestVox() {
  dsp.SetVox(VoxLevel::kLow);
  EXPECT(!IsTransmitting());
  sim::SetAudioLevel(1000);
  sim::Run(1);
  EXPECT(IsTransmitting());
  sim::SetAudioLevel(0);
  sim::Run(3);
  EXPECT(!IsTransmitting());
  dsp.SetVox(VoxLevel::kOff);
}

// Received samples must not end up in the transmit signal, and vice versa
void TestSwitchingIsSilent() {
  const auto expect_silence = [](int pin) {
    for (int i = 0; i < 2000; ++i) {
      sim::Run(0.0001);
      EXPECT_NEAR(sim::GetPwm(pin), usdr::kDacBias, 10);
    }
  };
  sim::SetNoise(false);
  sim::SetRfLevel(1000);
  sim::Run(1);
  dsp.SetPtt(true);
  while (!dsp.tx_enabled()) {
    sim::Run(0.0001);
  }
  sim::SetRfLevel(0);
  expect_silence(usdr::kPinDacI);
  expect_silence(usdr::kPinDacQ);

  sim::SetAudioLevel(1000);
  sim::Run(1);
  dsp.SetPtt(false);
  while (dsp.tx_enabled()) {
    sim::Run(0.0001);
  }
  sim::SetAudioLevel(0);
  expect_silence(usdr::kPinDacA);
  sim::SetNoise(true);
}

// Nothing may start a transmission in CW
void TestCwIsBlocked() {
  dsp.SetMode(Mode::kCw);
  dsp.SetPtt(true);
  EXPECT(!IsTransmitting());
  dsp.SetPtt(false);
  dsp.ForceTx(true);
  EXPECT(!IsTransmitting());

  // Changing the mode during a transmission
  dsp.SetMode(Mode::kUsb);
  EXPECT(IsTransmitting());
  dsp.SetMode(Mode::kCw);
  EXPECT(!IsTransmitting());
  dsp.ForceTx(false);
  dsp.SetMode(Mode::kUsb);
  EXPECT(!IsTransmitting());
}

void TestTimeLimit() {
  dsp.SetPtt(true);
  sim::Run(usdr::kTxTimeLimitS - 1);
  EXPECT(IsTransmitting());
  sim::Run(1);
  EXPECT(!IsTransmitting());

  // Another mode or source doesn't restart it, as PTT was not released
  dsp.SetMode(Mode::kLsb);
  dsp.ForceTx(true);
  EXPECT(!IsTransmitting());
  dsp.SetPtt(false);
  EXPECT(!IsTransmitting());
  dsp.ForceTx(false);
  EXPECT(!IsTransmitting());

  dsp.SetPtt(true);
  EXPECT(IsTransmitting());
  dsp.SetPtt(false);
  dsp.SetMode(Mode::kUsb);
  EXPECT(!IsTransmitting());
}

void TestAgc() {
  dsp.SetAgc(AgcSpeed::kSlow);
  sim::SetRfLevel(3);
  sim::Run(10);
  const int weak_gain = GetIfGain();
  EXPECT(weak_gain > 20);

  dsp.SetAgc(AgcSpeed::kNone);
  sim::SetRfLevel(300);
  sim::Run(3);
  EXPECT(GetIfGain() == weak_gain);

  dsp.SetAgc(AgcSpeed::kSlow);
  sim::Run(3);
  EXPECT(GetIfGain() <= 2);

  // Fast must reduce the gain sooner than slow
  int gains[2];
  int i = 0;
  for (const AgcSpeed speed : {AgcSpeed::kSlow, AgcSpeed::kFast}) {
    dsp.SetAgc(speed);
    sim::SetRfLevel(3);
    sim::Run(10);
    sim::SetRfLevel(300);
    sim::Run(0.1);
    gains[i++] = GetIfGain();
  }
  EXPECT(gains[1] < gains[0] / 2);
  sim::SetRfLevel(0);
}

}  // namespace

int main() {
  dsp.Init();
  sim::Run(1);
  TestPtt();
  TestVox();
  TestSwitchingIsSilent();
  TestCwIsBlocked();
  TestTimeLimit();
  TestAgc();
  return sim::Finish();
}
