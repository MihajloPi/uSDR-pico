/*
 * monitor.h
 *
 * Created: Mar 2021
 * Author: Arjan te Marvelde
 *
 * See monitor.cpp for more information
 */
#ifndef USDR_PICO_MONITOR_H_
#define USDR_PICO_MONITOR_H_

#include "dsp.h"
#include "hmi.h"
#include "lcd.h"
#include "relay.h"
#include "si5351.h"

namespace usdr {

class Monitor {
 public:
  Monitor(Dsp& dsp, Hmi& hmi, Lcd& lcd, Relay& relay, Si5351& si5351)
      : dsp_(dsp), hmi_(hmi), lcd_(lcd), relay_(relay), si5351_(si5351) {}
  Monitor(const Monitor&) = delete;
  Monitor& operator=(const Monitor&) = delete;

  void Init();

  // Handles at most one character from stdin. To be called regularly.
  void Evaluate();

 private:
  struct Command {
    const char* name;
    void (Monitor::*handler)();
    const char* syntax;
    const char* help;
  };

  static constexpr int kMaxLine = 80;
  static constexpr int kMaxArgs = 16;

  static const Command kCommands[];

  void Execute();

  // Command handlers
  void Flash();
  void DumpRegisters();
  void DumpVfo();
  void TestLcd();
  void PrintOverruns();
  void TogglePtt();
  void BandRelays();
  void RxRelays();
  void PrintLevels();

  // Returns true if the command has the form: <name> w ...
  bool IsWrite() const;

  Dsp& dsp_;
  Hmi& hmi_;
  Lcd& lcd_;
  Relay& relay_;
  Si5351& si5351_;

  char line_[kMaxLine + 1] = {};  // Command string buffer
  int length_ = 0;
  const char* args_[kMaxArgs] = {};  // Argument pointers
  int num_args_ = 0;
  bool ptt_ = false;
};

}  // namespace usdr

#endif  // USDR_PICO_MONITOR_H_
