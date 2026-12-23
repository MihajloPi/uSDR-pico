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

The range is 30 kHz to 30 MHz. The matching band filter is selected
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

| Menu | Options | First startup |
|---|---|---|
| Mode | USB, LSB, AM, CW | USB |
| AGC | None, Slow, Fast | Slow |
| Gain | -30, -20, -10, 0, +10 dB | 0 dB |
| Vox | None, Low, Medium, High | None |

- **Gain** switches the attenuators and the preamplifier on the RX board.
- **Vox** sets the audio level that starts a transmission. *Low* is the most
  sensitive: it needs the lowest level.
- **AGC** (automatic gain control) sets how fast the gain is reduced when a
  signal gets stronger. With *Slow* this takes about a second, with *Fast* about
  0.1 seconds. When the signal fades, the gain takes a few seconds to recover in
  both cases. *None* holds the gain at its current value.

### Saved settings

The radio remembers the frequency, mode, AGC and gain. It saves them 5 seconds
after the last change, but not during a transmission. Changes just before
switching off can therefore be lost.

These are not restored:

- **Vox** always starts at *None*, so the radio can't start to transmit by itself.
- **AGC** starts at *Slow* if it was *None*, because the gain that was held is not
  saved.

Saving interrupts the reception for about a millisecond, and for about 50 ms once
every 16 times. You may hear a click. New firmware normally keeps the settings.

## Transmitting

There are two ways to transmit:

- **PTT:** connect the PTT input to ground, for example with the switch on a
  microphone. It takes about 0.3 seconds before the radio responds.
- **VOX:** choose a level in the Vox menu. The radio transmits while the audio
  input is above that level, and for about half a second after that.

Audio comes from the microphone and line inputs, which are mixed. The trimmer on
the CPU-IO board sets the microphone gain.

Transmission works in USB, LSB and AM. In CW mode the radio does not transmit,
because this has not been implemented.

A transmission stops after 3 minutes, in case PTT or VOX gets stuck. To transmit
again, first release PTT, let the audio drop below the VOX level, and switch off
`pt` if you used it. The limit is `kTxTimeLimitS` in `inc/usdr.h`.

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
| `pt` | Start transmitting, or stop when used again |

> [!CAUTION]
> `pt` keeps transmitting until you use it again, or until the time limit of
> 3 minutes. After that, use `pt` twice to transmit again.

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
much of the available time one block takes (FFT engine only). The counters can
change a little when the radio [saves the settings](#saved-settings).

## Known limitations

These also apply to the original C firmware.

- **The time domain engine has no AGC.** The AGC menu only affects the FFT
  engine, which is the default.
- **CW is incomplete.** The radio does not transmit in CW, and the display does
  not correct for the 900 Hz tone: tune 900 Hz below a CW signal to hear it. The
  time domain engine does not support CW at all.
- **Reception below 3 MHz is limited.** The VFO outputs do not keep their
  90 degree phase difference there, so the other sideband is not suppressed
  properly.
