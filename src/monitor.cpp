/*
 * monitor.cpp
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * Command shell on stdin/stdout.
 * Collects characters and parses commandstring.
 * Additional commands can easily be added.
 */

#include "monitor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/bootrom.h"
#include "pico/stdlib.h"

#include "lcd_colors.h"

namespace usdr {
namespace {

constexpr int kReadTimeoutUs = 10;

constexpr bool IsPrintable(char c) { return (c > ' ') && (c < 127); }
constexpr bool IsWhitespace(char c) { return (c != '\0') && (c <= ' '); }

}  // namespace

/*
 * Command shell table, organizes the command handlers below
 */
const Monitor::Command Monitor::kCommands[] = {
    {"flash", &Monitor::Flash, "flash", "Reboots into USB bootloader mode"},
    {"si", &Monitor::DumpRegisters, "si <start> <nr of reg>",
     "Dumps Si5351 registers"},
    {"vfo", &Monitor::DumpVfo, "vfo <id>", "Dumps vfo[id] registers"},
    {"lt", &Monitor::TestLcd, "lt (no parameters)",
     "LCD test, dumps characterset on LCD"},
    {"or", &Monitor::PrintOverruns, "or (no parameters)",
     "Returns overrun information"},
    {"pt", &Monitor::TogglePtt, "pt (no parameters)", "Toggles PTT status"},
    {"bp", &Monitor::BandRelays, "bp {r|w} <value>",
     "Read or Write BPF relays"},
    {"rx", &Monitor::RxRelays, "rx {r|w} <value>", "Read or Write RX relays"},
    {"adc", &Monitor::PrintLevels, "adc (no parameters)",
     "Dump latest ADC readouts"},
};

/*** Initialisation, called at startup ***/
void Monitor::Init() {
  stdio_init_all();
  printf("\n");
  printf("=============\n");
  printf(" uSDR-Pico   \n");
  printf("  PE1ATM     \n");
  printf(" 2021, Udjat \n");
  printf("=============\n");
  printf("Pico> ");
}

/*** Command handlers ***/

// Reboots the Pico as a USB mass storage device, ready to be programmed
void Monitor::Flash() { reset_usb_boot(1u << PICO_DEFAULT_LED_PIN, 0); }

// Dumps a defined range of Si5351 registers
void Monitor::DumpRegisters() {
  constexpr int kNumRegisters = 200;
  int first = 0;
  int count = 0;
  if (num_args_ > 2) {
    first = atoi(args_[1]);
    count = atoi(args_[2]);
  }
  if ((first < 0) || (first > kNumRegisters) || (count < 0) ||
      (count > kNumRegisters - first)) {
    return;
  }

  uint8_t registers[kNumRegisters];
  memset(registers, 0xaa, sizeof(registers));
  si5351_.ReadRegisters(registers, first, count);
  for (int i = 0; i < count; ++i) {
    printf("%03d : %02x \n", first + i, registers[i]);
  }
  printf("\n");
}

// Dumps the VFO registers
void Monitor::DumpVfo() {
  const int index = (num_args_ > 1) ? atoi(args_[1]) : 0;
  if (!Si5351::IsValid(index)) {
    return;
  }
  const Vfo& vfo = si5351_.vfo(index);
  printf("Frequency: %lu\n", vfo.freq);
  printf("Phase    : %d\n", static_cast<int>(vfo.phase));
  printf("Ri       : %d\n", vfo.ri);
  printf("MSi      : %d\n", vfo.msi);
  printf("MSN      : %g\n\n", vfo.msn);
}

// Dumps the entire built-in and programmed characterset on the LCD
void Monitor::TestLcd() {
  printf("Check LCD...");
  lcd_.Test();
  printf("\n");
  // Wait for a key
  // NOTE: this is the only SDK way to read from stdin
  while (getchar_timeout_us(kReadTimeoutUs) == PICO_ERROR_TIMEOUT) {
  }
  lcd_.Clear(0, 0, Lcd::kWidth, Lcd::kHeight, kBlack);
}

// Toggles the PTT status, overriding the HW signal
void Monitor::TogglePtt() {
  ptt_ = !ptt_;
  printf(ptt_ ? "PTT active\n" : "PTT released\n");
  dsp_.ForceTx(ptt_);
}

bool Monitor::IsWrite() const {
  return (num_args_ > 1) && (args_[1][0] == 'w');
}

// BPF relay read or write
void Monitor::BandRelays() {
  if (IsWrite()) {
    if (num_args_ > 2) {
      relay_.SetBand(atoi(args_[2]));
    }
    sleep_ms(1);
  }
  printf("BPF relays: %02x\n", relay_.GetBand());
}

// RX relay read or write
void Monitor::RxRelays() {
  if (IsWrite()) {
    if (num_args_ > 2) {
      relay_.SetAttenuator(atoi(args_[2]));
    }
    sleep_ms(1);
  }
  printf("Pre-amp relays: %02x\n", relay_.GetAttenuator());
}

// Checks for overruns
void Monitor::PrintOverruns() { dsp_.PrintOverruns(); }

// Bias and Levels
void Monitor::PrintLevels() { dsp_.PrintLevels(); }

/*** Commandstring parser and monitor process ***/

// Splits the command string in arguments and executes the command
void Monitor::Execute() {
  num_args_ = 0;
  char* p = line_;
  while (IsWhitespace(*p)) {
    ++p;
  }
  while ((*p != '\0') && (num_args_ < kMaxArgs)) {
    args_[num_args_++] = p;
    while (IsPrintable(*p)) {
      ++p;
    }
    while (IsWhitespace(*p)) {
      ++p;
    }
  }
  if (num_args_ == 0) {
    return;
  }

  // Only the start of the argument needs to match the command
  for (const Command& command : kCommands) {
    if (strncmp(args_[0], command.name, strlen(command.name)) == 0) {
      (this->*command.handler)();
      return;
    }
  }

  // Unknown command, print help
  for (const Command& command : kCommands) {
    printf("%s\n   %s\n", command.syntax, command.help);
  }
}

/*
 * Monitor process
 * This function collects characters from stdin until CR
 * Then the command is send to a parser and executed.
 */
void Monitor::Evaluate() {
  // NOTE: this is the only SDK way to read from stdin
  const int c = getchar_timeout_us(kReadTimeoutUs);
  if (c == PICO_ERROR_TIMEOUT) {
    return;
  }

  switch (c) {
    case '\r':        // Need to parse command string
      putchar('\n');  // Echo character, assume terminal appends CR
      line_[length_] = '\0';
      if (length_ > 0) {
        Execute();
      }
      length_ = 0;
      printf("Pico> ");
      break;
    case '\n':
      break;  // Ignore, assume CR as terminator
    case '\b':
      if (length_ > 0) {
        --length_;
      }
      putchar('\b');  // Erase sequence
      putchar(' ');
      putchar('\b');
      break;
    default:
      // Only allow printable characters and space
      if ((c < ' ') || (c >= 127)) {
        break;
      }
      putchar(c);  // Echo character
      line_[length_] = c;
      if (length_ < kMaxLine) {
        ++length_;
      }
      break;
  }
}

}  // namespace usdr
