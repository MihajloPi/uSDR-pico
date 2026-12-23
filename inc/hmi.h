/*
 * hmi.h
 *
 * Created: Apr 2021
 * Author: Arjan te Marvelde
 *
 * See hmi.cpp for more information
 */
#ifndef USDR_PICO_HMI_H_
#define USDR_PICO_HMI_H_

#include <stdint.h>

#include "pico/types.h"

#include "dsp.h"
#include "lcd.h"
#include "relay.h"
#include "settings_store.h"
#include "si5351.h"

namespace usdr {

/*
 * There can be only one instance, as it owns the GPIO interrupt.
 */
class Hmi {
 public:
  Hmi(Dsp& dsp, Lcd& lcd, Relay& relay, Si5351& si5351, SettingsStore& store);
  Hmi(const Hmi&) = delete;
  Hmi& operator=(const Hmi&) = delete;

  void Init();

  // Refreshes the display and applies the settings. To be called regularly.
  void Evaluate();

  // Restores the complete display, after it was used for something else
  void Redraw() { DrawLayout(); }

 private:
  enum State { kTune, kModeMenu, kAgcMenu, kGainMenu, kVoxMenu, kNumStates };
  enum Event {
    kIncrement,
    kDecrement,
    kAccept,
    kLeft,
    kRight,
    kCancel,
    kNumEvents
  };

  // Menu to select one of a list of options
  struct Menu {
    const char* label;
    const char* const* options;
    int num_options;
    int stored;    // Option in use
    int selected;  // Option shown in the menu, not accepted yet
  };

  static const State kNextState[kNumEvents][kNumStates];
  static Hmi* instance_;  // For the interrupt handler

  static void OnGpio(uint gpio, uint32_t events);

  void HandleEvent(Event event);
  void HandleTuneEvent(Event event);
  void HandleMenuEvent(Menu& menu, Event event);
  void ApplySetting(State state);

  void DrawLayout();
  void DrawTopLine();
  void DrawFrequency();
  void DrawMenu();
  void UpdatePtt();
  void UpdateAttenuator();
  void UpdateFrequency();

  Settings GetSettings() const;
  void LoadSettings();
  void SaveSettings();

  Dsp& dsp_;
  Lcd& lcd_;
  Relay& relay_;
  Si5351& si5351_;
  SettingsStore& store_;

  State state_ = kTune;
  Menu menus_[kNumStates];  // Indexed with the state, kTune is not used

  uint32_t freq_ = 0;     // Frequency from Tune state
  int digit_ = 0;         // Active tune digit, -1 when not tuning
  int stored_digit_ = 0;  // Backup of active tune digit
  int band_ = -1;         // Index of the band filter in use
  int ptt_count_ = 0;     // Debounce counter
  // Set by the interrupt handler, the relays are switched in the main loop
  volatile bool attenuator_changed_ = false;

  Settings saved_ = {};      // Settings in flash
  Settings previous_ = {};   // Settings in the previous cycle
  int unchanged_count_ = 0;  // Nr of cycles without changes
};

}  // namespace usdr

#endif  // USDR_PICO_HMI_H_
