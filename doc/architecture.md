# Software architecture

The firmware is written in C++17 and uses the Raspberry Pi Pico SDK. It has no
operating system and does not allocate memory while running.

## The two cores

| | Core 0 | Core 1 |
|---|---|---|
| Task | Display, controls, VFO, relays, command shell | Signal processing |
| Rhythm | Main loop, every 100 ms | A sample every 64 µs |
| Started by | `main()` | `Dsp::Init()` |
| Deadlines | None | Must finish in time, or samples are lost |

Core 1 gets priority when both cores access memory. Its time-critical functions
are placed in RAM, because reading instructions from flash can cause delays.

## Classes

```mermaid
flowchart TD
  main[main.cpp] --> Hmi & Monitor
  Hmi --> Dsp & Lcd & Relay & Si5351 & SettingsStore
  Monitor --> Hmi & Dsp & Lcd & Relay & Si5351
  Relay --> I2cDevice
  Si5351 --> I2cDevice
  Dsp --> Engine[FftEngine<br>or TimeEngine]
  Engine --> FixFft
```

`main.cpp` creates one object of each class. `Hmi` and `Monitor` get references
to the others in their constructor. Everything is in the namespace `usdr`.

| File | Class | Responsibility |
|---|---|---|
| `main.cpp` | | Startup and main loop |
| `hmi.cpp` | `Hmi` | Buttons, encoder, menus, display contents, PTT input, choice of band filter |
| `monitor.cpp` | `Monitor` | Command shell on USB |
| `dsp.cpp` | `Dsp` | Sampling, level detection, VOX, and switching between RX and TX |
| `fft_engine.cpp` | `FftEngine` | Signal processing in the frequency domain |
| `time_engine.cpp` | `TimeEngine` | Signal processing in the time domain |
| `fix_fft.cpp` | | `FixFft()`, a fixed-point FFT |
| `si5351.cpp` | `Si5351` | VFO |
| `relay.cpp` | `Relay` | Band filter, preamplifier and attenuator relays |
| `settings_store.cpp` | `SettingsStore` | Saves the settings in flash |
| `lcd.cpp` | `Lcd` | Display driver for the ILI9341 |
| `i2c_device.cpp` | `I2cDevice` | I2C transfers with a timeout |
| `fonts/*.cpp` | | Character fonts |

Headers without a source file:

| File | Contents |
|---|---|
| `usdr.h` | Pin assignments, bus settings, and the choice of DSP engine |
| `dsp_common.h` | Sample rate, ADC and DAC ranges, and modulation modes |
| `fonts.h` | List of the fonts |
| `lcd_colors.h` | Colours |

## Startup

`main()` initializes everything in this order:

1. LED, I2C bus and SPI bus
2. VFO outputs off
3. `Monitor`, which also starts USB
4. `Lcd`
5. `Hmi`, which also loads and applies the settings
6. `Si5351`, which switches the VFO outputs on
7. `Dsp`, which starts core 1
8. `Relay`

## Core 0: main loop

A timer releases a semaphore every 100 ms. The main loop waits for it, and then
calls:

- `Hmi::Evaluate()`, which reads the PTT input, redraws the display, and updates
  the relays and the VFO when the gain setting or frequency has changed.
- `Monitor::Evaluate()`, which handles at most one typed character.

Buttons and the encoder cause an interrupt. The handler, `Hmi::OnGpio()`, turns
it into an event for a state machine. The state is either tuning, or one of the
four menus:

| Event | Tuning | Menu |
|---|---|---|
| Increment, decrement | Change the frequency | Change the option shown |
| Accept | | Apply the option |
| Left, right | Select a digit | Go to another menu |
| Cancel | Go to the Mode menu | Go to tuning |

The table `kNextState` in `hmi.cpp` holds the next state for each combination.

PTT is not handled by an interrupt. It is read in the main loop, and must be
stable for three readings.

## Core 1: signal processing

```mermaid
sequenceDiagram
  participant T as Timer, every 64 µs
  participant A as ADC and DMA
  participant L as Processing loop
  T->>T: Process the samples of the previous slot
  T->>A: Start sampling
  T->>T: Update levels, write the DACs
  T-->>L: Release semaphore when a block is ready
  A-->>A: Stop after 6 samples per channel
  L->>L: ProcessRx() or ProcessTx()
```

- `Dsp::ProcessSample()` runs in the timer interrupt. It exchanges one sample
  with the ADC and DACs.
- `Dsp::OnDmaComplete()` stops the ADC when all samples of a slot are taken.
- `Dsp::Run()` is the processing loop. It runs in the background and processes
  one block at a time. A block is 512 samples for `FftEngine` and one sample for
  `TimeEngine`.

After each block, the loop decides from the PTT and VOX state whether the next
one is received or transmitted.

Both engines have the same functions, and `Dsp` uses the one selected by
`kUseFftEngine` in `usdr.h`. The compiler leaves out the other one. See
[Signal processing](signal-processing.md) for what they do.

## Sharing data between the cores

The cores share the members of `Dsp`. Core 0 only writes settings, such as the
mode and the PTT state. Core 1 writes the levels and counters that core 0 shows.
These are single `volatile` variables, which the processor reads or writes in one
step, so no locks are used.

## Saved settings

`Hmi::SaveSettings()` saves the settings when they have not changed for
5 seconds. `SettingsStore` writes them to the last two sectors (8 kB) of the
flash memory.

Flash can only be erased per sector of 4 kB, which wears it out. So each save
uses the next page of 256 bytes, and a sector is erased only when its first page
is needed again. Each record has a sequence number and a checksum. When the power
fails during a save, the radio uses the previous record.

No code can run from flash while it is written. `flash_safe_execute()` of the SDK
therefore stops core 1 and all interrupts, which is why the radio does not save
during a transmission.

## VFO

The Si5351A multiplies its crystal frequency by a factor MSN, giving a PLL
frequency of 400 to 900 MHz, and divides that by the integers MSi and Ri:

```
f = 25 MHz x MSN / (MSi x Ri)
```

Small frequency changes only change MSN, which does not interrupt the output.
When the PLL would leave its range, all three are calculated again. This resets
the PLL and causes a click.

The Si5351A can delay an output by a number of quarter PLL periods. A delay of
MSi quarter periods is exactly 90 degrees, provided that MSi is an integer and
Ri is 1. The firmware uses larger values for Ri below 3 MHz.

Set `kXtalFreq` in `si5351.cpp` to the measured frequency of your crystal to
correct the frequency on the display.
