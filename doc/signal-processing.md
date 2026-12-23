# Signal processing

This page explains how the firmware turns I and Q signals into audio, and the
reverse. For the structure of the code, see
[Software architecture](architecture.md).

- [Overview](#overview)
- [Sampling](#sampling)
- [Levels, gain and VOX](#levels-gain-and-vox)
- [FFT engine](#fft-engine)
- [Time domain engine](#time-domain-engine)
- [The fixed-point FFT](#the-fixed-point-fft)

## Overview

A quadrature mixer produces two signals: I (in-phase), and Q, which is a quarter
period behind. Together they describe a rotating vector. The speed of the
rotation is the distance to the mixer frequency, and the direction tells whether
a signal is above or below it. That is why both are needed to separate the upper
and lower sidebands.

| Property | Value |
|---|---|
| Sample rate | 15,625 per second (every 64 µs) |
| Input channels | 3: I, Q and audio |
| ADC range | 12 bits |
| DAC range | 8 bits, PWM at 488 kHz |
| FFT size | 1024 samples |
| Audio bandwidth | About 100 to 3000 Hz |

## Sampling

The ADC converts the three channels in turn, at 2 µs per conversion. In each slot
of 64 µs, it takes six samples of each channel and then stops. DMA stores them in
memory.

`Dsp::ProcessSample()` then handles them, at the start of the next slot:

1. **Add up** the six samples of each channel. This increases the resolution and
   reduces noise.
2. **Remove the DC bias.** The inputs are biased at about half the ADC range. The
   actual value is the average of the last 256 slots, using one sample per slot.
3. **Start the ADC again** for the next slot.
4. **Update the levels**, as described below.
5. **Exchange** samples with the engine, and write its output to the DACs.

I and Q are sampled 2 µs apart. At 4 kHz this is a phase error of about 3
degrees, which is not corrected.

## Levels, gain and VOX

Two levels are measured, each with a low pass filter with a time constant of
0.26 seconds:

- **RSSI**, the received signal strength: the length of the (I, Q) vector.
  Calculating a square root takes too long, so it is approximated. With *max* the
  larger and *min* the smaller of |I| and |Q|:

  ```
  length = max(max, 29/32 max + 61/128 min)
  ```

  The error is less than 2.4%.
- **Audio level**, the absolute value of the audio input.

### S-meter

The S value increases by one when the RSSI doubles, which is 6 dB:

| RSSI above | S value | RSSI above | S value |
|---|---|---|---|
| | S1 | 256 | S8 |
| 4 | S2 | 512 | S9 |
| 8 | S3 | 1618 | S9 +10 dB |
| 16 | S4 | 5120 | S9 +20 dB |
| 32 | S5 | 16180 | S9 +30 dB |
| 64 | S6 | 51200 | S9 +40 dB |
| 128 | S7 | | |

### Gain

Weak signals are amplified to use the full range of the calculations:

| Direction | Target | Speed |
|---|---|---|
| Receive, FFT engine | 1023 / RSSI | Set by the AGC menu |
| Receive, time domain engine | Fixed at 1 | |
| Transmit | 2047 / audio level | Immediate |

`Dsp::UpdateIfGain()` moves the receive gain towards its target by a fixed
fraction of the difference per sample, which gives an exponential curve:

| AGC | Signal gets stronger (attack) | Signal fades (decay) |
|---|---|---|
| Slow | 1/4096, or 0.26 s | 1/8192, or 0.52 s |
| Fast | 1/64, or 4 ms | 1/8192, or 0.52 s |
| None | Gain is held | Gain is held |

The RSSI filter adds its own 0.26 seconds, so the total response is slower. Until
the gain has adapted, strong signals are limited to the 16-bit range of the FFT.

### VOX

Before each block, `Dsp::UpdateVox()` compares the audio level with the selected
threshold. Transmission continues for 0.5 seconds after the level drops below it.

| Setting | Threshold |
|---|---|
| Low | 128 |
| Medium | 512 |
| High | 1024 |

## FFT engine

`FftEngine` is the default. It converts blocks of samples to a spectrum, removes
the unwanted part, and converts the rest back.

### Why the VFO is tuned 3.9 kHz too low

Mixers produce noise and offsets around 0 Hz. To avoid these, the VFO is set a
quarter of the sample rate (3906 Hz) below the frequency on the display. The
wanted signal is then found at 3906 Hz, and is moved to 0 Hz in software.

This is simple at exactly a quarter of the sample rate, as each sample only has
to be rotated by a multiple of 90 degrees:

| Sample | 0 | 1 | 2 | 3 |
|---|---|---|---|---|
| I becomes | I | Q | -I | -Q |
| Q becomes | Q | -I | -Q | I |

### Buffers

I, Q and audio each have three buffers of 512 samples. One is exchanged with the
ADC and DACs, while the other two are processed. When it is full, after
32.8 ms, they change places.

Each FFT uses 1024 samples: the 512 newest and the 512 before that. Filtering
disturbs the start of a block, so only the last 512 results are used. This is
called the *overlap-save* method.

```
block n      [ 512 older | 512 newer ]
block n+1                [ 512 older | 512 newer ]
result                     block n     block n+1
```

The buffers take 13 kB of RAM.

### Receiving

`FftEngine::ProcessRx()`:

1. Copy the last 1024 I and Q samples.
2. Move the signal from 3906 Hz to 0 Hz.
3. Convert to a spectrum with the FFT.
4. Clear everything outside the wanted band.
5. Convert back with the inverse FFT.
6. Use the real part of the last 512 samples as audio.

The spectrum has 1024 bins of 15.3 Hz. The first half holds the frequencies above
the carrier (upper sideband), the second half those below it (lower sideband):

```
bin   0            512           1024
      | USB   |      |      |   LSB |
      0 Hz    3 kHz         -3 kHz  0 Hz
```

| Mode | Passed band |
|---|---|
| USB | 100 to 3000 Hz, upper sideband |
| LSB | 100 to 3000 Hz, lower sideband |
| AM | 100 to 3000 Hz, both sidebands |
| CW | 600 to 1200 Hz, upper sideband |

The edges of the filter are about 100 Hz wide and follow a raised cosine. Sharp
edges would cause ringing.

### Transmitting

`FftEngine::ProcessTx()`:

1. Copy the last 1024 audio samples to the real part, and clear the imaginary
   part.
2. Convert to a spectrum with the FFT.
3. Clear everything outside the wanted band, as for receiving.
4. Move the result up by 256 bins (3906 Hz), as the VFO is that much too low.
5. Convert back with the inverse FFT.
6. Use the last 512 real and imaginary samples as I and Q.

For AM no carrier is added. For CW, steps 3 and 4 have not been implemented.

## Time domain engine

`TimeEngine` processes every sample separately, so its delay is much shorter. It
is kept for reference. The VFO is set to the frequency on the display, so noise
around 0 Hz is audible.

**Receiving:** I and Q pass a 3 kHz low pass filter. Then:

| Mode | Audio |
|---|---|
| USB | I - H(Q) |
| LSB | I + H(Q) |
| AM | Length of the (I, Q) vector |
| CW | Not supported |

**Transmitting:** the audio passes the same filter. I is the filtered audio, and
Q is:

| Mode | Q |
|---|---|
| USB | -H(audio) |
| LSB | H(audio) |
| AM | The same as I |
| CW | Not supported, constant |

H is a Hilbert transform, which shifts all frequencies by 90 degrees. When the
shifted Q is combined with I, one sideband disappears and the other becomes twice
as strong. Both the filter and the transform have 15 coefficients. The transform
delays its signal by 7 samples, so I is delayed equally.

The coefficients were calculated with
[T-Filter](http://t-filter.engineerjs.com/) and the tools of Iowa Hills, which
are still available from the
[Wayback Machine](https://web.archive.org/web/20210819042054/http://www.iowahills.com/8DownloadPage.html).

## The fixed-point FFT

`FixFft()` calculates the discrete Fourier transform of N = 1024 complex samples:

$$X(k) = \sum_{n=0}^{N-1} x(n) \, e^{-j 2 \pi n k / N}$$

Done directly, this takes N² (about a million) complex multiplications. The FFT
gets the same result with at most N/2 · log₂N, or 5120.

The RP2040 can't calculate with fractions in hardware, so 16-bit integers are
used. The function works in place, in two parts:

1. **Reorder** the samples. Each one changes places with the sample whose index
   has the same bits in reverse order. These indexes are stored in a table.
2. **Combine** the samples in ten stages. Each stage takes pairs of values,
   multiplies one by a factor from a sine table, and replaces the pair by its sum
   and difference (a *butterfly*):

   ```
   a' = a + W b
   b' = a - W b
   ```

To prevent overflow, a stage first divides all values by two if any of them is
larger than half the range. The function returns how often this happened. The
command `or` shows it as *FFT scale*.

The inverse transform is the same, with the sign of the sine reversed. The
overall scale is not corrected.

## Further reading

- R. Lyons, *Understanding Digital Signal Processing*, chapter 13.1.2 on
  frequency translation
- S. Smith, *The Scientist and Engineer's Guide to Digital Signal Processing*,
  chapter 18 on FFT convolution
- J. Arndt, *Matters Computational* (`fxtbook.pdf`), the source of the FFT
  algorithm
- The RP2040 datasheet and the Pico C/C++ SDK manual, by Raspberry Pi
