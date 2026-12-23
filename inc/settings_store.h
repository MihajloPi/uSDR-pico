/*
 * settings_store.h
 *
 * Keeps the settings of the user in flash memory, when the power is off.
 */
#ifndef USDR_PICO_SETTINGS_STORE_H_
#define USDR_PICO_SETTINGS_STORE_H_

#include <stdint.h>

namespace usdr {

// When changing this, or the order of menu options, also change kVersion in
// settings_store.cpp
struct Settings {
  uint32_t freq;  // Hz
  // Selected options of the menus
  uint8_t mode;
  uint8_t agc;
  uint8_t gain;
  uint8_t reserved;  // Always 0

  bool operator==(const Settings& other) const {
    return (freq == other.freq) && (mode == other.mode) && (agc == other.agc) &&
           (gain == other.gain);
  }
  bool operator!=(const Settings& other) const { return !(*this == other); }
};

class SettingsStore {
 public:
  SettingsStore() = default;
  SettingsStore(const SettingsStore&) = delete;
  SettingsStore& operator=(const SettingsStore&) = delete;

  // Finds the latest settings. Returns false when there are none, settings is
  // not changed then. Must be called before Save().
  bool Load(Settings* settings);

  // Writes the settings, returns whether this succeeded. This stops both cores
  // for about 1 ms, or for about 50 ms once every 16 times.
  bool Save(const Settings& settings);

 private:
  int slot_ = -1;  // Slot that was used last
  uint32_t sequence_ = 0;
};

}  // namespace usdr

#endif  // USDR_PICO_SETTINGS_STORE_H_
