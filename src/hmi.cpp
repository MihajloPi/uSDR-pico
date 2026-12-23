/*
 * hmi.cpp
 *
 * Created: Apr 2021
 * Author: Arjan te Marvelde
 *
 * This file contains the HMI driver, processing user inputs.
 * It will also do the logic behind these, and write feedback to the LCD.
 *
 * *** MMI controls ***
 *
 * The 4 buttons have the following functions (kPinButton...):
 * 0 - Enter, confirm   [V] : Used to select menu items or make choices from a
 *                            list
 * 1 - Escape, cancel   [X] : Used to exit a (sub)menu or cancel the current
 *                            action
 * 2 - Left             [<] : Used to move left, e.g. to select a digit
 * 3 - Right            [>] : Used to move right, e.g. to select a digit
 *
 * The rotary encoder (ENCA, ENCB) controls an up/down counter connected to some
 * field.
 * It may be that the encoder has a bushbutton as well, this can be connected to
 * GP4.
 *     ___     ___
 * ___|   |___|   |___  A
 *   ___     ___     _
 * _|   |___|   |___|   B
 *
 * Encoder channel A triggers on falling edge.
 * Depending on B level, count is incremented or decremented.
 *
 * The PTT is connected to kPinPttIn connects to Microphone PTT switch (active
 * low).
 * A separate PTT output (kPinPttOut) is used to signal other system components
 * (active high).
 *
 *
 * *** Display layout ***
 *
 * TFT 320x240, divided in 4 areas:
 * +--------------------------+
 * | v USB       [||||||||||] | ---> Rx/Tx, Modulation, S-meter
 * | >  0dB   PTT   Slow      | ---> Display main settings
 * | +----------------------+ |
 * | |   1 4 0 7 4 . 0   kHz| | ---> Frequency of carrier
 * | +----------------------+ |
 * |                          | \
 * |                          |  |-> Three menu lines: RF gain, Vox, AGC, etc.
 * |                          | /
 * |    [V]  [<]  [>]  [X]    | ---> Button labels (Accept, Left, Right, Cancel)
 * +--------------------------+
 *
 * In the hmi TUNE state only tuning is possible:
 *   Left '<' and Right '>' buttons to select digit, active digit is highlighted
 *   Encoder to change value,
 *   Accept 'V' button to commit change.
 *
 * Use Cancel 'X' button to enter the hmi MENU state for parameter settings.
 * In parameter settings:
 *   Encoder to change parameter value
 *   Accept to accept the shown value
 *   Left/Right to change parameter (if not accepted first, new value is
 *   discarded)
 *   Cancel to exit parameter settings
 *
 * Parameter    Values
 * ------------------------------------------
 * Mode:        USB, LSB, AM, CW
 * AGC:         Fast, Slow, Off
 * Pre:         +10dB, 0dB, -10dB, -20dB, -30dB
 * Vox:         NoVOX, Low, Medium, High
 *
 * --to be extended--
 */
#include "hmi.h"

#include <stdio.h>
#include <string.h>

#include "hardware/gpio.h"

#include "fonts.h"
#include "lcd_colors.h"
#include "usdr.h"

namespace usdr {
namespace {

constexpr uint32_t kInputMask =
    (1u << kPinEncoderA) | (1u << kPinEncoderB) | (1u << kPinButtonCancel) |
    (1u << kPinButtonRight) | (1u << kPinButtonLeft) | (1u << kPinButtonAccept);
constexpr uint32_t kPttInMask = 1u << kPinPttIn;
constexpr uint32_t kOutputMask = 1u << kPinPttOut;

constexpr uint32_t kBothEdges = GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE;

// Tuning
constexpr uint32_t kMaxFreq = 30000000;
constexpr uint32_t kMinFreq = 30000;  // The VFO can't go much lower
constexpr uint32_t kDefaultFreq = 7074000;
constexpr uint32_t kFreqFactor = 1;  // Factor between HMI and VFO frequency
constexpr int kNumDigits = 6;
// Frequency digit increments
constexpr uint32_t kStep[kNumDigits] = {10000000, 1000000, 100000,
                                        10000,    1000,    100};

// Band filters, with the frequency where the next filter takes over
constexpr struct {
  uint32_t end_freq;
  BandFilter filter;
} kBands[] = {{2500000, kLpf2},
              {6000000, kBpf6},
              {12000000, kBpf12},
              {24000000, kBpf24},
              {UINT32_MAX, kBpf40}};
constexpr int kNumBands = sizeof(kBands) / sizeof(kBands[0]);

// Menu options, with their display strings and settings
constexpr const char* kModeNames[] = {"USB", "LSB", "AM ", "CW "};
constexpr Mode kModes[] = {Mode::kUsb, Mode::kLsb, Mode::kAm, Mode::kCw};

constexpr const char* kAgcNames[] = {"None", "Slow", "Fast"};
constexpr AgcSpeed kAgcSpeeds[] = {AgcSpeed::kNone, AgcSpeed::kSlow,
                                   AgcSpeed::kFast};

constexpr const char* kGainNames[] = {"-30dB", "-20dB", "-10dB", "  0dB",
                                      "+10dB"};
constexpr Attenuator kGains[] = {kAttenuate30, kAttenuate20, kAttenuate10,
                                 kAttenuateNone, kPreamp10};

constexpr const char* kVoxNames[] = {"None", "Low", "Medium", "High"};
constexpr VoxLevel kVoxLevels[] = {VoxLevel::kOff, VoxLevel::kLow,
                                   VoxLevel::kMedium, VoxLevel::kHigh};

template <typename T, int kSize>
constexpr int Size(const T (&)[kSize]) {
  return kSize;
}

constexpr int kPttDebounce = 3;  // Nr of cycles for debounce

// Settings are saved when they did not change for this nr of cycles (5 seconds)
constexpr int kSaveDelay = 5000 / kLoopMs;

/*
 * Display layout
 * Left and right margins : 10 pix
 * Top lines   : 72 rows,   0 -  71,    max 2 lines of 32 pix (4, 36)
 *                                      or 24 pix (8, 40)
 * Freq window : 58 rows,  72 - 129,    max symbol height 50 pix (76)
 * Menu window : 76 rows, 130 - 205,    max 3 lines of 24 pix (132, 156, 180)
 * Button row  : 34 rows, 206 - 239,    max symbol height 32 pix
 */
constexpr uint16_t kBackground = kBackgroundBlue;
constexpr uint16_t kTextColor = kLightGray;
constexpr uint16_t kHighlightColor = kLightBlue;
constexpr uint16_t kFreqColor = kLightGreen;
constexpr uint16_t kButtonColor = kWhite;

constexpr int kMenuX = 20;
constexpr int kMenuY = 180;
constexpr int kMenuWidth = 17;  // Characters of 16 pix width

}  // namespace

/*********************************************************************/
/*** HMI control logic - Finite State Machine                      ***/
/*********************************************************************/

/*
 * Events are generated by the different buttons and rotary encoder.
 * Depending on HMI state the event leads to a certain action.
 *
 * After the action, the next state is taken from this 2 dimensional array
 * indexed with event and state.
 */
// clang-format off
const Hmi::State Hmi::kNextState[kNumEvents][kNumStates] = {
    /*                kTune      kModeMenu  kAgcMenu   kGainMenu  kVoxMenu */
    /* kIncrement */ {kTune,     kModeMenu, kAgcMenu,  kGainMenu, kVoxMenu},
    /* kDecrement */ {kTune,     kModeMenu, kAgcMenu,  kGainMenu, kVoxMenu},
    /* kAccept    */ {kTune,     kModeMenu, kAgcMenu,  kGainMenu, kVoxMenu},
    /* kLeft      */ {kTune,     kVoxMenu,  kModeMenu, kAgcMenu,  kGainMenu},
    /* kRight     */ {kTune,     kAgcMenu,  kGainMenu, kVoxMenu,  kModeMenu},
    /* kCancel    */ {kModeMenu, kTune,     kTune,     kTune,     kTune},
};
// clang-format on

Hmi* Hmi::instance_ = nullptr;

// The stored options are the settings at the first startup: USB, Slow, 0dB and
// VOX off
Hmi::Hmi(Dsp& dsp, Lcd& lcd, Relay& relay, Si5351& si5351, SettingsStore& store)
    : dsp_(dsp),
      lcd_(lcd),
      relay_(relay),
      si5351_(si5351),
      store_(store),
      menus_{{"", nullptr, 0, 0, 0},
             {"Mode: ", kModeNames, Size(kModeNames), 0, 0},
             {"AGC: ", kAgcNames, Size(kAgcNames), 1, 0},
             {"Gain: ", kGainNames, Size(kGainNames), 3, 0},
             {"Vox: ", kVoxNames, Size(kVoxNames), 0, 0}} {}

void Hmi::HandleEvent(Event event) {
  if (state_ == kTune) {
    HandleTuneEvent(event);
  } else {
    HandleMenuEvent(menus_[state_], event);
  }
  state_ = kNextState[event][state_];
}

void Hmi::HandleTuneEvent(Event event) {
  switch (event) {
    case kIncrement:
      if (freq_ < (kMaxFreq - kStep[digit_])) {
        freq_ += kStep[digit_];
      }
      break;
    case kDecrement:
      if (freq_ > (kMinFreq + kStep[digit_])) {
        freq_ -= kStep[digit_];
      }
      break;
    case kRight:
      if (digit_ < kNumDigits - 1) {
        ++digit_;
      }
      break;
    case kLeft:
      if (digit_ > 0) {
        --digit_;
      }
      break;
    case kCancel:  // Leave TUNE mode, menus start at the options in use
      stored_digit_ = digit_;
      digit_ = -1;
      for (Menu& menu : menus_) {
        menu.selected = menu.stored;
      }
      break;
    default:
      break;
  }
}

void Hmi::HandleMenuEvent(Menu& menu, Event event) {
  switch (event) {
    case kIncrement:
      if (menu.selected < menu.num_options - 1) {
        ++menu.selected;
      }
      break;
    case kDecrement:
      if (menu.selected > 0) {
        --menu.selected;
      }
      break;
    case kAccept:
      menu.stored = menu.selected;
      ApplySetting(state_);
      break;
    case kCancel:
      digit_ = stored_digit_;  // Leave MENU mode, restore tune digit
      [[fallthrough]];
    case kLeft:
    case kRight:
      menu.selected = menu.stored;  // Exit without change
      break;
    default:
      break;
  }
}

// Activates the stored option of a menu. This is called from the interrupt
// handler, so it may not use the I2C bus.
void Hmi::ApplySetting(State state) {
  const int option = menus_[state].stored;
  switch (state) {
    case kModeMenu:
      dsp_.SetMode(kModes[option]);
      break;
    case kAgcMenu:
      dsp_.SetAgc(kAgcSpeeds[option]);
      break;
    case kGainMenu:
      attenuator_changed_ = true;
      break;
    case kVoxMenu:
      dsp_.SetVox(kVoxLevels[option]);
      break;
    default:
      break;
  }
}

// Determines event and invokes the HMI state machine
void Hmi::OnGpio(uint gpio, uint32_t events) {
  if (!(events & GPIO_IRQ_EDGE_FALL)) {
    return;
  }
  switch (gpio) {
    case kPinEncoderA:
      // Increment when low, decrement otherwise
      instance_->HandleEvent(gpio_get(kPinEncoderB) ? kDecrement : kIncrement);
      break;
    case kPinButtonAccept:
      instance_->HandleEvent(kAccept);
      break;
    case kPinButtonLeft:
      instance_->HandleEvent(kLeft);
      break;
    case kPinButtonRight:
      instance_->HandleEvent(kRight);
      break;
    case kPinButtonCancel:
      instance_->HandleEvent(kCancel);
      break;
    default:
      break;
  }
}

/*********************************************************************/
/*** Prepare display layout, printing areas and buttons            ***/
/*********************************************************************/

// Initialize overall display layout
void Hmi::DrawLayout() {
  lcd_.Clear(0, 0, Lcd::kWidth, Lcd::kHeight, kBackground);
  lcd_.Clear(15, 6, 94, 27, kBlack);   // Mode window
  lcd_.Clear(115, 6, 94, 27, kBlack);  // Pre-amp window
  lcd_.Clear(215, 6, 90, 27, kBlack);  // S-meter window
  lcd_.Clear(15, 39, 94, 27, kBlack);
  lcd_.Clear(115, 39, 94, 27, kBlack);
  lcd_.Clear(215, 39, 90, 27, kBlack);
  lcd_.Clear(15, 72, Lcd::kWidth - 30, 58, kBlack);  // Freq window

  // Paint 4 Buttons: Enter, Left, Right, Escape
  int x = 32;
  for (const char symbol : {'S', '?', 'T', 'r'}) {
    lcd_.Clear(x, 216, 62, 23, kBlack);
    lcd_.PutChar(x + 24, 219, symbol, kFontSym16, kButtonColor, kBlack);
    x += 66;
  }
}

// Print top line, font Arial Rounded 16x24
void Hmi::DrawTopLine() {
  // Tx or Rx symbol & Mode
  lcd_.PutChar(22, 12, dsp_.tx_enabled() ? 'O' : 'P', kFontSym16, kOrange,
               kBlack);
  lcd_.Write(48, 8, kModeNames[menus_[kModeMenu].stored], kFontAr, kTextColor,
             kBlack);

  // Current Rx pre-amp setting
  lcd_.Write(120, 8, kGainNames[menus_[kGainMenu].stored], kFontAr, kTextColor,
             kBlack);

  // S-Meter, a bar is lit when the S value is higher than its level
  static constexpr struct {
    uint8_t level;
    uint16_t color;
  } kBars[] = {{0, kLightBlue},  {1, kLightBlue},  {2, kLightBlue},
               {3, kLightGreen}, {4, kLightGreen}, {5, kLightGreen},
               {6, kYellow},     {7, kYellow},     {8, kYellow},
               {90, kOrange},    {91, kOrange},    {92, kOrange},
               {93, kOrange}};
  const int s_value = dsp_.GetSMeter();
  int x = 222;
  for (const auto& bar : kBars) {
    lcd_.Clear(x, 11, 4, 16, s_value > bar.level ? bar.color : kBackground);
    x += 6;
  }
}

// Print frequency window, 1 row 7 Segment 32x50
// Highlight digit only when in TUNE mode
void Hmi::DrawFrequency() {
  constexpr int kPointPosition = 5;
  char text[32];
  // Format is important: 12345.6
  snprintf(text, sizeof(text), "%7.1f", freq_ / 1000.0);

  for (int i = 0; i < 7; ++i) {
    // The font has a blank in place of the slash
    const char c = (text[i] == ' ') ? '/' : text[i];
    // The last digit comes after the decimal point
    const int digit = (i < kPointPosition) ? i : i - 1;
    const bool highlight = (i != kPointPosition) && (digit == digit_);
    lcd_.PutChar(20 + i * 32, 76, c, kFont7Spp,
                 highlight ? kHighlightColor : kFreqColor, kBlack);
  }
  lcd_.Write(250, 96, "kHz", kFontGr, kFreqColor, kBlack);
}

// Print menu area, 1 row Arial Rounded 16x24
void Hmi::DrawMenu() {
  if (state_ == kTune) {
    lcd_.Write(kMenuX, kMenuY, "                 ", kFontAr, kTextColor,
               kBackground);
    return;
  }

  // Label, followed by the selected option padded to the full width
  const Menu& menu = menus_[state_];
  const int label_length = strlen(menu.label);
  const int option_length = kMenuWidth - label_length;
  char text[kMenuWidth + 1];
  snprintf(text, sizeof(text), "%-*.*s", option_length, option_length,
           menu.options[menu.selected]);
  lcd_.Write(kMenuX, kMenuY, menu.label, kFontAr, kTextColor, kBackground);
  lcd_.Write(kMenuX + label_length * kFontAr.width, kMenuY, text, kFontAr,
             kHighlightColor, kBackground);
}

/*********************************************************************/
/*** HMI evaluation routine                                        ***/
/*********************************************************************/

/*
 * This core routine is called on a regular basis from the main loop.
 * - Test PTT state
 * - Redraw the display, representing the current state.
 * - If a parameter was changed by HMI, activate it in system
 */
void Hmi::Evaluate() {
  UpdatePtt();

  // Redraw display, assuming layout is not changed
  DrawTopLine();
  DrawFrequency();
  DrawMenu();

  UpdateAttenuator();
  UpdateFrequency();
  SaveSettings();
}

// PTT detect and debounce, the input is active low
void Hmi::UpdatePtt() {
  if (gpio_get(kPinPttIn)) {
    if (ptt_count_ < kPttDebounce) {
      ++ptt_count_;
    }
  } else {
    if (ptt_count_ > 0) {
      --ptt_count_;
    }
  }
  switch (ptt_count_) {
    case kPttDebounce:
      dsp_.SetPtt(false);
      break;
    case 0:
      dsp_.SetPtt(true);
      break;
    default:  // Still debouncing, keep current state
      break;
  }
}

// Switch the attenuator and preamplifier relays, if the gain was changed
void Hmi::UpdateAttenuator() {
  if (attenuator_changed_) {
    attenuator_changed_ = false;
    relay_.SetAttenuator(kGains[menus_[kGainMenu].stored]);
  }
}

Settings Hmi::GetSettings() const {
  return {freq_, static_cast<uint8_t>(menus_[kModeMenu].stored),
          static_cast<uint8_t>(menus_[kAgcMenu].stored),
          static_cast<uint8_t>(menus_[kGainMenu].stored), 0};
}

// Restores the settings, except for values that are not valid.
// VOX is not restored, so the radio can't transmit by itself at startup.
void Hmi::LoadSettings() {
  Settings settings;
  if (store_.Load(&settings)) {
    if ((settings.freq >= kMinFreq) && (settings.freq <= kMaxFreq)) {
      freq_ = settings.freq;
    }
    const auto restore = [this](State state, int option) {
      if (option < menus_[state].num_options) {
        menus_[state].stored = option;
      }
    };
    restore(kModeMenu, settings.mode);
    // "None" holds the current gain. That is not known after a restart, so use
    // the default instead.
    if ((settings.agc < Size(kAgcSpeeds)) &&
        (kAgcSpeeds[settings.agc] != AgcSpeed::kNone)) {
      restore(kAgcMenu, settings.agc);
    }
    restore(kGainMenu, settings.gain);
  }
  saved_ = GetSettings();
  previous_ = saved_;
}

// Saves the settings some time after the last change. Not during transmission,
// because writing to flash interrupts the signal processing.
void Hmi::SaveSettings() {
  const Settings settings = GetSettings();
  if (settings != previous_) {
    previous_ = settings;
    unchanged_count_ = 0;
  }
  if ((settings == saved_) || dsp_.tx_enabled()) {
    return;
  }
  if (++unchanged_count_ >= kSaveDelay) {
    unchanged_count_ = 0;  // After a failure, wait before trying again
    if (store_.Save(settings)) {
      saved_ = settings;
    }
  }
}

// Update frequency and band filter, if the frequency was changed
void Hmi::UpdateFrequency() {
  const uint32_t freq = freq_;  // The interrupt handler can change it
  si5351_.Evaluate(0, kFreqFactor * (freq - Dsp::kFcOffset));

  int band = 0;
  while ((band < kNumBands - 1) && (freq >= kBands[band].end_freq)) {
    ++band;
  }
  if (band != band_) {
    band_ = band;
    relay_.SetBand(kBands[band_].filter);
  }
}

/*
 * Initialize the User interface
 */
void Hmi::Init() {
  instance_ = this;

  /*
   * Notes on using GPIO interrupts:
   * The callback handles interrupts for all GPIOs with IRQ enabled.
   * Level interrupts don't seem to work properly.
   * For debouncing, the GPIO pins should be pulled-up and connected to gnd with
   * 100nF.
   * PTT has separate debouncing logic
   */

  // Init output GPIOs
  gpio_init_mask(kOutputMask);
  gpio_set_dir_out_masked(kOutputMask);

  // Init input GPIOs
  gpio_init_mask(kInputMask | kPttInMask);
  gpio_set_dir_in_masked(kInputMask | kPttInMask);
  for (const uint pin :
       {kPinEncoderA, kPinEncoderB, kPinButtonCancel, kPinButtonRight,
        kPinButtonLeft, kPinButtonAccept, kPinPttIn}) {
    gpio_pull_up(pin);
  }

  // Enable interrupt on edge detected. PTT will be polled, no IRQ
  for (const uint pin : {kPinEncoderA, kPinButtonCancel, kPinButtonRight,
                         kPinButtonLeft, kPinButtonAccept}) {
    gpio_set_irq_enabled(pin, kBothEdges, true);
  }
  // Install callback, one function for all GPIOs, and enable interrupt line
  gpio_set_irq_enabled_with_callback(kPinEncoderA, kBothEdges, true, OnGpio);

  // Initialize frequency
  state_ = kTune;
  digit_ = 4;  // TUNE state: kHz active digit
  freq_ = kDefaultFreq;
  LoadSettings();

  si5351_.SetPhase(Phase::k270Deg);  // Depends on mixer type
  si5351_.Evaluate(0, kFreqFactor * (freq_ - Dsp::kFcOffset));

  ptt_count_ = kPttDebounce;
  dsp_.SetPtt(false);

  // Update uSDR settings according to HMI initialisation
  for (const State state : {kModeMenu, kVoxMenu, kAgcMenu, kGainMenu}) {
    ApplySetting(state);
  }

  DrawLayout();
}

}  // namespace usdr
