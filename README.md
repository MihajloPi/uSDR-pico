# uSDR-Pico

An experimental HF transceiver built around the Raspberry Pi Pico. All
modulation, demodulation and filtering is done in software on the Pico's RP2040
processor.

![The uSDR-Pico in its enclosure](doc/uSDR-Pico-4.jpg)

This repository contains the firmware, the PCB designs and the documentation.
It is a fork of [ArjanteMarvelde/uSDR-pico](https://github.com/ArjanteMarvelde/uSDR-pico)
by Arjan te Marvelde (PE1ATM), who designed the hardware and wrote the original
firmware. In this fork the firmware has been restructured and converted to C++.

> [!NOTE]
> This is a platform for experiments, not a finished kit. The C++ firmware has
> been tested in simulation, but not on a radio yet. See the
> [known limitations](doc/user-manual.md#known-limitations).

## Features

- Tuning from 30 kHz to 30 MHz in steps of 100 Hz to 10 MHz
- USB, LSB and AM, plus CW reception
- Five switched band filters, a 10 dB preamplifier and 10 to 30 dB attenuation
- Automatic gain control with two speeds
- Push-to-talk and voice-activated transmission (VOX), with a time limit
- Remembers the frequency, mode, AGC and gain when switched off
- 320x240 colour display, rotary encoder and four buttons
- Command shell over USB for testing and diagnostics
- Two signal processing engines: frequency domain (FFT, the default) and time
  domain

## How it works

```mermaid
flowchart LR
  ANT([Antenna]) <--> TX[TX board<br>power amplifier,<br>antenna relay]
  TX --> BPF[BPF board<br>band filters] --> RX[RX board<br>preamplifier,<br>attenuators] --> MIX[Mixer board<br>QSD, QSE, Si5351 VFO]
  MIX --> TX
  MIX <-->|I and Q| CPU[CPU-IO board<br>Raspberry Pi Pico]
  CPU <--> UI([Display, encoder, buttons,<br>audio, PTT, USB])
```

The mixer board converts a slice of the RF spectrum down to two low frequency
signals, I and Q. The Pico samples these 15,625 times per second and calculates
the audio. For transmission, it does the reverse. One processor core does the
signal processing, the other handles the display and controls.

## A look inside

The radio consists of five boards of 51 x 94 mm, stacked in a holder and
connected by a bus.

<p>
  <img src="doc/images/enclosure.jpg" alt="Inside of the enclosure, with the power supply at the top and the stack of boards below it" height="380">
  <img src="doc/images/mechanical-layout.png" alt="Drawing of the power supply and the five boards in the enclosure" height="380">
</p>

These are the most important parts of the v4.0 schematics. Click on one for the
complete schematic and a description of the board.

### Processor

The Raspberry Pi Pico connects directly to the controls and the display on the
left. On the right, resistors bias its ADC inputs at half their range, and simple
RC filters turn its PWM outputs into the transmit signals.

[![Schematic detail: the Raspberry Pi Pico and its connections](doc/images/detail-pico.png)](doc/hardware.md#cpu-io-board)

### Receive mixer

An FST3253 switch connects the antenna signal to four capacitors in turn, at the
rate of the VFO. The voltages on the capacitors are the signal at 0, 90, 180 and
270 degrees. Two amplifiers combine these into the two signals I and Q.

[![Schematic detail: the FST3253 receive mixer and I/Q amplifiers](doc/images/detail-receive-mixer.png)](doc/hardware.md#mixer-board)

### Receiver gain

Relays switch a preamplifier and two attenuators into the signal path. The
firmware combines them to -30, -20, -10, 0 or +10 dB.

[![Schematic detail: the preamplifier and two attenuators](doc/images/detail-rx-gain.png)](doc/hardware.md#rx-board)

### Transmitter

A small push-pull amplifier should deliver about 500 mW. The relay on the right
switches the antenna between the transmitter and the receiver.

[![Schematic detail: the power amplifier and antenna relay](doc/images/detail-tx-amplifier.png)](doc/hardware.md#tx-board)

> [!CAUTION]
> The 30 MHz low pass filter does not suppress the harmonics of the lower bands
> enough. Add a filter before you transmit on an antenna.

### Band filters

The firmware selects one of five filters for the tuned frequency. The graph shows
their calculated response.

[![Schematic detail: the five band filters](doc/images/detail-band-filters.png)](doc/hardware.md#bpf-board)

![Calculated response of the five band filters](doc/images/bpf-response.png)

## Quick start

On Ubuntu, or Ubuntu in WSL on Windows:

```sh
sudo apt install cmake build-essential git gcc-arm-none-eabi \
    libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
git clone https://github.com/MihajloPi/uSDR-pico.git
cd uSDR-pico
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
    -DPICO_SDK_FETCH_FROM_GIT=1 -DPICO_SDK_FETCH_FROM_GIT_TAG=2.3.1
cmake --build build --parallel
```

Hold the BOOTSEL button while connecting the Pico to USB, and copy
`build/uSDR-Pico.uf2` to the drive that appears. The
[getting started guide](doc/getting-started.md) explains each step, and how to
download ready-built firmware instead.

## Documentation

| Page | Read this to |
|---|---|
| [Getting started](doc/getting-started.md) | Build the firmware and load it on the Pico |
| [User manual](doc/user-manual.md) | Operate the radio and use the command shell |
| [Hardware](doc/hardware.md) | Build and wire the boards, including the required patches |
| [Software architecture](doc/architecture.md) | Find your way around the code |
| [Signal processing](doc/signal-processing.md) | Understand how signals are received and transmitted |
| [Development guide](doc/development.md) | Change the firmware |

The original PDF manuals are kept as an [archive](doc/README.md#pdf-archive).

## Repository layout

| Folder | Contents |
|---|---|
| `src` | C++ source files, with the display fonts in `src/fonts` |
| `inc` | Header files. `inc/usdr.h` has the pin assignments and build options |
| `test` | Automatic tests, which run on a PC |
| `doc` | Documentation |
| `kicad` | KiCad project with the schematics and PCBs of all boards |
| `package` | Archived PCB designs with production files, and older firmware packages |
| `.github` | The workflow that builds the firmware on GitHub |

## Ideas for further work

- Test the firmware on the v4.1 hardware
- Add a waterfall display as tuning aid
- Support the Pico 2
- Audio over USB

## History

The project started in 2021. This early prototype on a breadboard, with a 16x2
character display, is tuned to the 40 m FT8 frequency:

<img src="doc/FT8-40m-2.jpg" alt="Early prototype on a breadboard, tuned to 7074 kHz" width="600">

## License

From the original author:

> The code and electronic designs as well as the implementations presented in
> this repository can be copied and modified freely, for non-commercial use.
> Use for commercial purposes is allowed as well, as long as a reference to this
> repository is included in the product.

Some of the font files are by STMicroelectronics and carry their own license
text.

See also the author's
[Wave Form Generator](https://github.com/ArjanteMarvelde/uWFG-Pico) project.
