# Development guide

Read [Software architecture](architecture.md) first for an overview of the code,
and [Getting started](getting-started.md) for how to build it.

## Code style

The code follows the
[Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html), with
one exception: source files end in `.cpp` instead of `.cc`.

- Use `switch` instead of `if`/`else if` when comparing one value with constants.
- Format the code with clang-format. The settings are in `.clang-format`:

  ```sh
  clang-format -i src/*.cpp src/fonts/*.cpp inc/*.h
  ```

- Write commit messages as described in
  [Google's guide](https://google.github.io/eng-practices/review/developer/cl-descriptions.html):
  a short summary line, followed by what changed and why.

## Common changes

| To change | Edit |
|---|---|
| The DSP engine | `kUseFftEngine` in `inc/usdr.h` |
| Pins, I2C addresses, bus speeds | `inc/usdr.h` |
| The crystal frequency of the VFO | `kXtalFreq` in `src/si5351.cpp` |
| Frequency at first startup | `kDefaultFreq` in `src/hmi.cpp` |
| Menu settings at first startup | The constructor of `Hmi` in `src/hmi.cpp` |
| Tuning range, limits of the band filters | The constants at the top of `src/hmi.cpp` |
| Colours of the display | The constants at the top of `src/hmi.cpp` |
| VOX time | `kVoxLingerMs` in `src/dsp.cpp` |
| VOX thresholds | `Dsp::SetVox()` in `src/dsp.cpp` |
| Bandwidth of the FFT engine | The `kBin` constants in `src/fft_engine.cpp` |

If the VFO has to run at a multiple of the mixer frequency, change `kFreqFactor`
in `src/hmi.cpp`.

### Adding a source file

Add it to the list in `CMakeLists.txt`.

### Adding a shell command

1. Declare a member function in `inc/monitor.h`.
2. Implement it in `src/monitor.cpp`. The arguments are in `args_`, starting with
   the command itself, and their number is in `num_args_`.
3. Add it to `kCommands`. A command matches when the typed text *starts* with its
   name, so no name may be the start of another one.

### Adding a menu option

Add it at the same position to both lists in `src/hmi.cpp`: the names, such as
`kModeNames`, and the settings, such as `kModes`. Names have to fit in the 11 or
12 characters that are left after the label.

The radio saves the position in the list. If you change the order or remove an
option, increase `kVersion` in `src/settings_store.cpp`. The radio then ignores
the old settings.

### Adding a menu

1. Add a state to `State` in `inc/hmi.h`, before `kNumStates`.
2. In `src/hmi.cpp`, add a column to `kNextState`, an entry to `menus_` in the
   constructor, and a case to `ApplySetting()`.
3. Add the state to the list in `Hmi::Init()` that applies the startup settings.
4. To save the setting, add it to `Settings` in `inc/settings_store.h`, and to
   `GetSettings()` and `LoadSettings()` in `src/hmi.cpp`. Increase `kVersion` in
   `src/settings_store.cpp`.

## Pitfalls

**Keep time-critical code in RAM.** Everything that runs for each sample or block
is marked with `__not_in_flash()`. The compiler may still replace loops by calls
to library functions in flash. That is why `CMakeLists.txt` has a special option
for `time_engine.cpp`. To check, look for *veneer* calls in the RAM functions:

```sh
arm-none-eabi-objdump -dC build/uSDR-Pico.elf | less
```

**Keep the timer interrupt short.** `Dsp::ProcessSample()` must finish well within
64 µs, and the time domain engine has to fit in the same slot. Use the command
`or` to check for overruns.

**Do not use I2C in interrupt handlers.** A transfer could interrupt another one.
For example, the button interrupt only marks that the Gain menu was changed. The
main loop then switches the relays, in `Hmi::UpdateAttenuator()`.

**Watch the stack.** The SDK reserves 2 kB per core. `Lcd::PutChar()` uses
3.3 kB by itself, for the pixels of one character. It fits in the 4 kB memory
bank of core 0, but leaves little room. Do not call it from deeply nested
functions, and avoid other large local arrays.

**Create only one `Dsp` and one `Hmi`.** Their interrupt handlers use a static
pointer to the object.

## Automatic builds

The workflow in `.github/workflows` runs the [automatic tests](#automatic-tests)
and builds the firmware, for each push and for pull requests to `main`. It uses
a fixed SDK version, set by `PICO_SDK_VERSION`. Update that number, and the one in
[Getting started](getting-started.md), to move to a newer SDK.

## Automatic tests

The tests in `test` run the firmware on a Linux PC or in WSL, without a Pico or
the Pico SDK. You need CMake 3.20 or newer and GCC:

```sh
cmake -S test -B build/test
cmake --build build/test --parallel
ctest --test-dir build/test --output-on-failure
```

| File | Purpose |
|---|---|
| `si5351_test.cpp` | VFO frequency for many tuning steps |
| `dsp_test.cpp` | PTT, VOX, time limit, switching between receive and transmit, and AGC |
| `settings_store_test.cpp` | Saving settings, also when the power fails |
| `restore_test.cpp` | Startup with saved settings |
| `firmware_test.cpp` | The complete firmware, operated with buttons and commands |
| `simulator.cpp` | Simulates the pins, ADC, I2C chips and display |
| `fake_sdk.h` | Replaces the headers of the Pico SDK |

Each test runs with both DSP engines. The simulator also reports I2C or display
access from interrupts, and DAC values out of range. When you use a new SDK
function, add it to `fake_sdk.h` and `simulator.cpp`.

The simulation does not check timing or sound quality.

## Testing on a radio

Connect a dummy load, and check:

1. Tune through all bands and listen for the relays.
2. Receive a known station in each mode, and check the frequency.
3. Try all menus.
4. Transmit in USB and LSB with PTT and VOX, and check the signal on another
   receiver.
5. Check with `or` that the overrun counters do not keep growing.

## Merging changes from the original project

The original project has different file names, and is written in C. Git can't
merge its changes automatically. Compare the versions and copy changes by hand:

| Original | This repository |
|---|---|
| `uSDR.c` | `src/main.cpp` |
| `dsp.c` | `src/dsp.cpp`, `inc/dsp_common.h` |
| `dsp_fft.c` | `src/fft_engine.cpp` |
| `dsp_tim.c` | `src/time_engine.cpp` |
| `lcd.h` | `inc/lcd.h`, `inc/lcd_colors.h` |
| `fontAR.c` and other fonts | `src/fonts/font_ar.cpp`, and so on |
| Other `.c` files | The same name in `src`, with `.cpp` |
