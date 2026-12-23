/*
 * settings_store_test.cpp
 *
 * Checks storing the settings in flash. A new SettingsStore object stands for a
 * restart of the radio.
 */
#include "settings_store.h"

#include <string.h>

#include "fake_sdk.h"
#include "simulator.h"

using usdr::Settings;
using usdr::SettingsStore;

namespace {

constexpr int kSize = 2 * FLASH_SECTOR_SIZE;  // Part of the flash in use

uint8_t* GetStorage() { return fake_flash + PICO_FLASH_SIZE_BYTES - kSize; }

Settings MakeSettings(uint32_t freq) {
  return {freq, static_cast<uint8_t>(freq % 4), static_cast<uint8_t>(freq % 3),
          static_cast<uint8_t>(freq % 5), 0};
}

// Returns the stored frequency after a restart, or 0 when there is none
uint32_t Restart() {
  SettingsStore store;
  Settings settings = {};
  if (!store.Load(&settings)) {
    return 0;
  }
  EXPECT(settings == MakeSettings(settings.freq));
  return settings.freq;
}

void TestManySaves() {
  EXPECT(Restart() == 0);
  SettingsStore store;
  Settings settings;
  EXPECT(!store.Load(&settings));
  for (uint32_t freq = 1; freq <= 200; ++freq) {
    EXPECT(store.Save(MakeSettings(freq)));
    EXPECT(Restart() == freq);
  }
  EXPECT(sim::GetNumErases() <= 200 / 16);

  // A restart before each save must not cost more erases
  const int erases = sim::GetNumErases();
  for (uint32_t freq = 201; freq <= 400; ++freq) {
    SettingsStore restarted;
    EXPECT(restarted.Load(&settings));
    EXPECT(restarted.Save(MakeSettings(freq)));
    EXPECT(Restart() == freq);
  }
  EXPECT(sim::GetNumErases() - erases <= 200 / 16 + 1);
}

// Stops the power at every possible moment during a save
void TestPowerFailure() {
  static uint8_t before[kSize];
  static uint8_t after[kSize];
  for (uint32_t freq = 1000; freq < 1040; ++freq) {
    memcpy(before, GetStorage(), kSize);
    const uint32_t old_freq = Restart();
    SettingsStore store;
    Settings settings;
    store.Load(&settings);
    EXPECT(store.Save(MakeSettings(freq)));
    memcpy(after, GetStorage(), kSize);

    for (int num_written = 0; num_written < 32; ++num_written) {
      // The first bytes that differ are written, the others are not yet. An
      // erased sector does not count, that is finished before writing.
      int count = 0;
      for (int i = 0; i < kSize; ++i) {
        const bool erased = (after[i] == 0xff);
        const bool written =
            erased || (after[i] == before[i]) || (count++ < num_written);
        GetStorage()[i] = written ? after[i] : 0xff;
      }
      const uint32_t result = Restart();
      EXPECT((result == old_freq) || (result == freq));

      // The next save must work
      SettingsStore restarted;
      restarted.Load(&settings);
      EXPECT(restarted.Save(MakeSettings(5000)));
      EXPECT(Restart() == 5000);
    }
    memcpy(GetStorage(), after, kSize);
  }
}

// Other data in this part of the flash must not be taken for settings
void TestGarbage() {
  for (int i = 0; i < kSize; ++i) {
    GetStorage()[i] = i * 7;
  }
  EXPECT(Restart() == 0);
  SettingsStore store;
  Settings settings;
  EXPECT(!store.Load(&settings));
  EXPECT(store.Save(MakeSettings(42)));
  EXPECT(Restart() == 42);
}

}  // namespace

int main() {
  TestManySaves();
  TestPowerFailure();
  TestGarbage();
  return sim::Finish();
}
