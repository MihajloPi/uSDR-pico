# Hardware

The radio is a stack of five boards of 2" x 3.7" (51 x 94 mm), joined by an
11-pin bus. This page describes the v4.0 boards. The designs are in the
[KiCad project](#kicad-project).

> [!WARNING]
> The v4.0 boards don't work properly without modifications. See the
> [patches](#required-patches) before ordering or building them.

| Board | Function | Main parts |
|---|---|---|
| [CPU-IO](#cpu-io-board) | Processor, audio, connections for the controls | Raspberry Pi Pico, MCP6024 |
| [Mixer](#mixer-board) | Conversion between RF and I/Q signals, VFO | 2x FST3253, Si5351A module, LM4562 |
| [RX](#rx-board) | Preamplifier and attenuators | PCF8574, ULN2803A |
| [TX](#tx-board) | Power amplifier, antenna relay | 2x BS170 |
| [BPF](#bpf-board) | Five switched band filters | PCF8574, ULN2803A |

In addition you need a 12 V supply, a 320x240 SPI display with an ILI9341
controller, a rotary encoder and four push buttons.

## Required patches

These modifications are from the v4.10 manual:

| Board | Modification | Reason |
|---|---|---|
| CPU-IO | Connect 82 Ω between C13 and the 3V3 rail | Gives the 3 V reference diode enough current |
| Mixer | Cut the output of U4C at pin 8, and connect pin 9 to pins 12 and 13 | Reverses the PTT polarity, so the transmit mixer is on during transmission |
| Mixer | Remove U3. Connect U4 pin 3 to U3 pad 5, and U4 pin 6 to U3 pad 9 | Uses the 90 degree phase difference made by the Si5351, instead of the unreliable flip-flops |
| RX | Add 1.2 kΩ pull-ups on the signals between U7 and U6 | The PCF8574 can't drive the ULN2803A by itself |
| BPF | Add 1.2 kΩ pull-ups on the five signals between U5 and U4 | The same |

The RX board uses only three of the signals between U7 and U6.

## Pin assignments

The firmware defines these in [`inc/usdr.h`](../inc/usdr.h). They match the
CPU-IO schematic.

| GPIO | Pico pin | Direction | Function |
|---|---|---|---|
| 0 to 3 | 1, 2, 4, 5 | | Free, on connector J1 |
| 4, 5 | 6, 7 | In | Encoder A and B |
| 6 | 9 | In | Cancel button |
| 7 | 10 | In | Right button |
| 8 | 11 | In | Left button |
| 9 | 12 | In | Accept button |
| 10 | 14 | Out | Display backlight |
| 11 | 15 | Out | Display reset |
| 12 | 16 | Out | Display data/control |
| 13 | 17 | Out | Display chip select, always low and not connected |
| 14 | 19 | Out | Display clock (SPI1) |
| 15 | 20 | Out | Display data (SPI1) |
| 16 | 21 | Both | I2C0 data (SDA) |
| 17 | 22 | Out | I2C0 clock (SCL) |
| 18 | 24 | Out | PTT to the bus, high during transmission |
| 19 | 25 | In | PTT switch, low to transmit |
| 20 | 26 | Out | Transmit Q (PWM) |
| 21 | 27 | Out | Transmit I (PWM) |
| 22 | 29 | Out | Receiver audio (PWM) |
| 25 | | Out | LED on the Pico |
| 26 | 31 | In | Receive I (ADC0) |
| 27 | 32 | In | Receive Q (ADC1) |
| 28 | 34 | In | Microphone and line audio (ADC2) |

The buttons and the encoder connect their pin to ground. The board has 220 nF
capacitors on these pins to suppress contact bounce.

> [!NOTE]
> The labels for receive I and Q in the schematic are the other way around: the
> bus line labelled Rx-I goes to ADC1, which the firmware uses as Q. Keep this in
> mind when you connect a mixer of your own. Swapping I and Q swaps the upper and
> lower sideband.

## Bus

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | +12 V | 7 | Ground |
| 2 | Ground | 8 | Rx-Q |
| 3 | SDA | 9 | Tx-I |
| 4 | SCL | 10 | Ground |
| 5 | PTT | 11 | Tx-Q |
| 6 | Rx-I | | |

The I2C bus runs at 100 kHz and has these devices:

| Address | Device | Function |
|---|---|---|
| `0x20` | PCF8574 on the BPF board | Band filter relays |
| `0x21` | PCF8574 on the RX board | Preamplifier and attenuator relays |
| `0x60` | Si5351A on the mixer board | VFO |

The schematics show the addresses of the PCF8574 as `0x40` and `0x42`. That is
the same address in 8-bit notation.

## Display

Any 320x240 display with an ILI9341 controller and SPI interface should work.
The driver was made for the 2.4" display by Waveshare. Connector J4 on the
CPU-IO board has these signals:

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| 1 | 3.3 V | 5 | Chip select (ground) |
| 2 | Ground | 6 | Data/control |
| 3 | Data in | 7 | Reset |
| 4 | Clock | 8 | Backlight |

## CPU-IO board

![Schematic of the CPU-IO board](images/schematic-cpu-io.png)

- The ADC inputs are biased at half the reference voltage of about 3 V. Signals
  must stay between 0 and 3 V.
- The transmit I and Q outputs are filtered at 15.3 kHz. The audio inputs and
  output are filtered at 3.3 kHz.
- RV1 sets the microphone gain. The PTT switch is on the microphone connector,
  J7.

## Mixer board

![Schematic of the mixer board](images/schematic-mixer.png)

Two FST3253 multiplexers are used as mixers: U1 for reception (quadrature
sampling detector, QSD) and U2 for transmission (quadrature sampling exciter,
QSE). The transmit mixer is only enabled during transmission.

The Si5351A module supplies two clocks at the mixer frequency, with a phase
difference of 90 degrees. This requires the patch described above.

The filters pass signals up to about 7.2 kHz. The FFT engine needs that, as it
receives stations at 3.9 kHz instead of 0 Hz. If you increase the sample rate in
the firmware, change these filters too.

## RX board

![Schematic of the RX board](images/schematic-rx.png)

Three relays switch a 10 dB preamplifier, a 10 dB attenuator and a 20 dB
attenuator in or out of the signal path.

| PCF8574 output | Relay |
|---|---|
| P0 | +10 dB |
| P1 | -10 dB |
| P2 | -20 dB |

## TX board

![Schematic of the TX board](images/schematic-tx.png)

A class A driver is followed by a push-pull amplifier with two BS170 MOSFETs in
class AB, and a 30 MHz low pass filter. It should be able to deliver about
500 mW. It is an example that still needs testing, and can be replaced by
another design.

- Match the threshold voltage of the BS170 pair. Connect gate and drain together,
  feed them from 12 V through 330 Ω, and compare the gate voltage. It should be
  around 3 V, and the same for both.
- Adjust the bias for a standing current of 20 to 25 mA per MOSFET.

The PTT signal operates the antenna relay on this board:

| | Antenna connected to | Amplifier output |
|---|---|---|
| Receive | BPF board | 56 Ω resistor |
| Transmit | Low pass filter of the amplifier | Antenna |

> [!CAUTION]
> The transmit signal does not pass the band filters. Only the 30 MHz low pass
> filter suppresses harmonics, which is not enough for the lower bands. Add a
> suitable filter before you transmit on an antenna.

## BPF board

![Schematic of the BPF board](images/schematic-bpf.png)

| PCF8574 output | Filter |
|---|---|
| P0 | Low pass, 2.5 MHz |
| P1 | 2 to 6 MHz |
| P2 | 5 to 12 MHz |
| P3 | 10 to 24 MHz |
| P4 | 20 to 40 MHz |

The filters were calculated with the program ELSIE. The coil data is in the
schematic.

![Calculated response of the band filters](images/bpf-response.png)

## Audio cable for a computer

This circuit separates the grounds of the radio and a computer, for example for
digital modes. This avoids noise from the computer. The trimmers set the levels.

![Schematic of the audio cable](images/audio-cable.png)

## Enclosure

The original is built into a Teko Euro93 enclosure, type 936. The boards are in
a 3D printed holder. A bus board connects them on the left side, and another one
connects the RF signals on the right side.

![Placement of the boards in the enclosure](images/mechanical-layout.png)
![Inside of the enclosure](images/enclosure.jpg)

## KiCad project

Open `kicad/uSDR-pico.kicad_pro` in KiCad 7 or newer to browse all boards. The
main schematic has one sheet for each board:

| Folder | Contents |
|---|---|
| `kicad/v4.0` | The five v4.0 boards |
| `kicad/v4.1-draft` | The [v4.1 draft](#v41-draft-boards) boards, and an audio schematic without PCB |

KiCad links only one PCB to a project. Each board therefore also has its own
project file, for example `kicad/v4.0/RX.kicad_pro`. Both use the same schematic
file, so a change is visible in both. Use the board's own project to:

- update the PCB from the schematic
- run the electrical rules check (ERC)
- export a netlist or parts list

The boards use the same component numbers, so these functions give wrong results
in the main project. Don't annotate the schematics there either, or the numbers
no longer match the boards.

The production files (Gerbers) of the v4.0 boards are in `package/PCBv4.zip`.

## v4.1 draft boards

`kicad/v4.1-draft` contains a design that includes the CPU-IO, RX and
BPF patches. It is not finished.

> [!WARNING]
> The mixer board of this draft does not match the firmware. It divides the third
> Si5351 output (clk2) by four to make the mixer clocks, so it needs four times
> the mixer frequency there. The firmware supplies the mixer clocks on clk0 and
> clk1, and keeps clk2 switched off.
