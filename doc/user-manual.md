# User manual

> [!IMPORTANT]
> You need an amateur radio license to transmit. Test the transmitter on a dummy
> load first, and check that its output is clean before connecting an antenna.

## Controls

The radio has a rotary encoder and four buttons. The symbols at the bottom of
the display show what the buttons do:

| Symbol | Button | While tuning | In a menu |
|---|---|---|---|
| ✓ | Accept | No function | Use the option shown |
| ◁ | Left | Select the digit to the left | Go to the previous menu |
| ▷ | Right | Select the digit to the right | Go to the next menu |
| ✗ | Cancel | Open the menus | Return to tuning |
| | Encoder | Change the selected digit | Show another option |

## Display

| Area | Shows |
|---|---|
| Top line, left | Arrow (down for receive, up for transmit) and the mode |
| Top line, middle | Preamplifier or attenuator setting |
| Top line, right | S-meter |
| Middle | Frequency in kHz. The selected digit is blue |
| Below the frequency | The open menu, empty while tuning |

The S-meter has 13 bars. The first nine are S1 to S9, the four orange ones are
S9 +10, +20, +30 and +40 dB. It measures everything the mixer receives around
the tuned frequency, not only the station you hear. It has not been calibrated
accurately.

## Tuning

After switching on, the radio is tuned to 7074.0 kHz with the 1 kHz digit
selected.

1. Select a digit with **Left** and **Right**.
2. Turn the encoder to change it. The new frequency is used immediately.

The range is 100 Hz to 30 MHz. The matching band filter is selected
automatically:

| Frequency | Filter |
|---|---|
| Below 2.5 MHz | Low pass, 2.5 MHz |
| 2.5 to 6 MHz | 2 to 6 MHz |
| 6 to 12 MHz | 5 to 12 MHz |
| 12 to 24 MHz | 10 to 24 MHz |
| Above 24 MHz | 20 to 40 MHz |

## Menus

1. Press **Cancel** to open the menus. The Mode menu appears first.
2. Go to another menu with **Left** or **Right**.
3. Turn the encoder until the option you want is shown.
4. Press **Accept** to use it. If you leave the menu without pressing it, the
   setting is not changed.
5. Press **Cancel** to return to tuning.

| Menu | Options | At startup |
|---|---|---|
| Mode | USB, LSB, AM, CW | USB |
| AGC | None, Slow, Fast | Slow |
| Gain | -30, -20, -10, 0, +10 dB | 0 dB |
| Vox | None, Low, Medium, High | None |

- **Gain** switches the attenuators and the preamplifier on the RX board.
- **Vox** sets the audio level that starts a transmission. *Low* is the most
  sensitive: it needs the lowest level.
- **AGC** has no effect yet, see [known limitations](#known-limitations).

Settings are not stored. The radio always starts with the values above.

## Transmitting

There are two ways to transmit:

- **PTT:** connect the PTT input to ground, for example with the switch on a
  microphone. It takes about 0.3 seconds before the radio responds.
- **VOX:** choose a level in the Vox menu. The radio transmits while the audio
  input is above that level, and for about half a second after that.

Audio comes from the microphone and line inputs, which are mixed. The trimmer on
the CPU-IO board sets the microphone gain.

Transmission works in USB, LSB and AM. **Do not transmit in CW**: this has not
been implemented, and the resulting signal is undefined.

## Command shell

The command shell is meant for testing. Connect the Pico to a computer with USB
and open its serial port with a terminal program, such as PuTTY or `minicom`.
The baud rate does not matter. Press Enter to get the prompt, `Pico>`.

The shell reads ten characters per second, so pasted text appears slowly.

| Command | Function |
|---|---|
| `flash` | Restart in USB drive mode, to load new firmware |
| `or` | Show overrun counters, processor load and FFT scaling |
| `adc` | Show ADC bias, signal levels and gain factors |
| `vfo <id>` | Show the settings of VFO 0 (the mixer clock) or 1 (not used) |
| `si <start> <count>` | Show registers of the Si5351, up to number 199 |
| `bp r` | Show the band filter relays |
| `bp w <value>` | Switch the band filter relays |
| `rx r` | Show the preamplifier and attenuator relays |
| `rx w <value>` | Switch the preamplifier and attenuator relays |
| `lt` | Show a test pattern on the display, until you press a key |
| `pt` | Toggle transmission, see [known limitations](#known-limitations) |

Anything else shows a list of the commands.

Enter relay values as decimal numbers. They are shown in hexadecimal:

| `bp` value | Filter | `rx` value | Setting |
|---|---|---|---|
| 1 | Below 2.5 MHz | 0 | 0 dB |
| 2 | 2 to 6 MHz | 1 | +10 dB |
| 4 | 5 to 12 MHz | 2 | -10 dB |
| 8 | 10 to 24 MHz | 4 | -20 dB |
| 16 | 20 to 40 MHz | 6 | -30 dB |

The radio changes the band filter again when you tune to another band.

### Checking for overruns

`or` shows whether the signal processing keeps up. `DSP overruns` and `ADCcnt`
should stay about the same each time you use the command. If they keep growing,
the processor is too slow for the work it is given. `DSP loop load` shows how
much of the available time one block takes (FFT engine only).

## Known limitations

These follow from the source code. Most also apply to the original C firmware.

- **Wrong frequency after a large step.** When a new frequency needs other VFO
  divider settings, these are calculated from the *previous* frequency. The
  radio is then off frequency until you tune once more. Turn the encoder one
  step back and forth after changing bands.
- **The AGC menu has no effect.** The setting is stored, but not used. The FFT
  engine always controls the gain automatically, at a fixed speed.
- **CW is incomplete.** Transmission is not implemented, and the display does
  not correct for the 900 Hz tone: tune 900 Hz below a CW signal to hear it. The
  time domain engine does not support CW at all.
- **The `pt` command has little effect.** The signal processing sets the
  transmit state again after each block, so the toggle lasts 33 ms at most.
- **Reception below 3 MHz is limited.** The VFO outputs do not keep their
  90 degree phase difference there, so the other sideband is not suppressed
  properly.
- **The display is not restored after `lt`.** The background and button symbols
  stay away until you restart the radio.
