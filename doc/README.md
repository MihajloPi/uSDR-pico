# uSDR-Pico documentation

| Page | Contents |
|---|---|
| [Getting started](getting-started.md) | Installing the tools, building, and loading the firmware |
| [User manual](user-manual.md) | Controls, menus, transmitting, command shell, known limitations |
| [Hardware](hardware.md) | Boards, pin assignments, bus, schematics and patches |
| [Software architecture](architecture.md) | Classes, the two cores, timing and startup |
| [Signal processing](signal-processing.md) | Sampling, level detection, both DSP engines and the FFT |
| [Development guide](development.md) | Code style, common changes, and pitfalls |

These pages describe the current C++ firmware in combination with the v4.0
boards, with patches.

## PDF archive

The PDF files in this folder are the original manuals by Arjan te Marvelde. Each
describes the hardware and the C firmware of its time:

| Manual | Display | Matching package |
|---|---|---|
| v1 to v1.5 | 16x2 characters | |
| v2.0 to v2.02 | 16x2 characters | `CODEv2.zip`, `PCBv2.zip` |
| v3.00, v3.10 | 16x2 characters | `CODEv3.zip` |
| v4.00, v4.10 | 320x240 graphical | `CODEv4.zip`, `CODEv4.1.zip`, `PCBv4.zip` |

The v4 board designs are also in the [KiCad project](hardware.md#kicad-project).
`PCBv4.1 DRAFT.zip` contains a newer, unfinished board design. See
[Hardware](hardware.md#v41-draft-boards) before using it.

### Errors in the v4.10 manual

The v4.10 manual still has the most background on the hardware. Where it differs
from these pages, use these pages: they were checked against the source code and
the KiCad files. The main differences are:

| Subject | v4.10 manual | Actual design |
|---|---|---|
| PTT pins | GP18 is input, GP19 is output | GP18 is output, GP19 is input |
| Transmit signals | GP20 is I, GP21 is Q | GP20 is Q, GP21 is I |
| Display pins | GP11 to GP13 are backlight, reset and data/control | These are GP10 to GP12 |
| Display driver | A 16x2 display on I2C | A 320x240 display on SPI |
| FFT buffers | Overlap-add, padded with zeros | Overlap-save with 50% overlap |
| S-meter | S1 to S9 in steps of 3 dB | Steps of 6 dB |
| Transmit path | Passes the band filters | Bypasses them, see [Hardware](hardware.md#tx-board) |
| VFO clock | Twice the frequency, divided by flip-flops | The mixer frequency itself, after the mixer board patch |
