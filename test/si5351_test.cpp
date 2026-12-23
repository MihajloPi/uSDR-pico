/*
 * si5351_test.cpp
 *
 * Checks the VFO frequency for many tuning steps.
 */
#include "si5351.h"

#include <stdlib.h>

#include "fake_sdk.h"
#include "simulator.h"

int main() {
  constexpr uint32_t kSteps[] = {10000000, 1000000, 100000, 10000, 1000, 100};
  constexpr uint32_t kMinFreq = 26000;  // 30 kHz, minus the offset of the DSP
  constexpr uint32_t kMaxFreq = 30000000;

  usdr::Si5351 si5351(i2c0);
  si5351.Init();

  srand(1);
  uint32_t freq = 7070094;
  for (int i = 0; i < 100000; ++i) {
    const uint32_t step = kSteps[rand() % 6];
    if (rand() % 50 == 0) {
      freq = kMinFreq + rand() % (kMaxFreq - kMinFreq);
    } else if ((rand() % 2 == 0) && (freq + step <= kMaxFreq)) {
      freq += step;
    } else if (freq >= kMinFreq + step) {
      freq -= step;
    }
    si5351.Evaluate(0, freq);
    EXPECT_NEAR(sim::GetVfoFrequency(), freq, freq * 1e-6);

    const double vco = 25001414.0 * si5351.vfo(0).msn;
    EXPECT((vco > 370e6) && (vco < 901e6));
  }
  return sim::Finish();
}
