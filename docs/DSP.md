# DSP notes

## Oscillator [implemented]

`dsp/VcoCore` runs one phase accumulator and derives saw, triangle, pulse and sine from it, all
usable at once as on the hardware.

**Method.** The naive waveform is delayed by 16 samples. At every step or corner the band-limiting
residual is added around the event at its true sub-sample position: BLEP for steps (saw, pulse),
BLAMP for corners (triangle). The kernel is a 32-tap sinc with a Kaiser window (beta 7.857), stored
at 256 phases with linear interpolation.

**Why not two- or four-point PolyBLEP.** They are cheaper, but the short kernel is also a gentle
low-pass: about -1.5 dB at 10 kHz for two points and -3 dB for four at 44.1 kHz, with much more
aliasing. Cost here is only paid at each event, so low notes are nearly free.

**Why not wavetables.** Hard sync, audio-rate pulse-width modulation and through-patch FM produce
steps at arbitrary times and heights. The event mechanism handles these without special cases.

**Measured** (`mm_tests Oscillator`, 44.1 kHz, pulse width 30 %, loudest inharmonic component below
18.5 kHz, relative to the fundamental):

| Fundamental | Saw | Triangle | Pulse |
|---|---|---|---|
| 101 Hz  | -128 dB | -176 dB | -126 dB |
| 876 Hz  | -112 dB | -146 dB | -116 dB |
| 2093 Hz | -107 dB | -130 dB | -113 dB |
| 4039 Hz | -105 dB | -122 dB | -106 dB |

Harmonics match the ideal Fourier series within 0.05 dB up to 0.40 of the sample rate (17.6 kHz at
44.1 kHz). Between about 18.6 kHz and Nyquist, residual images are allowed to fold.

**Trade-off.** Linear phase costs 16 samples of delay (0.36 ms at 44.1 kHz). Every VCO has the same
delay, so mixing and FM between oscillators stay aligned. Feedback *through* a VCO sees it as extra
loop delay. If Phase 4 listening tests show that this matters, a minimum-phase kernel can replace the
table without touching the oscillator. The delay is not reported to the host as plugin latency.

## Smoothing [implemented]

One-pole, advanced per sample, landing exactly on the target. Range, semitone and waveform are switches:
pitch jumps immediately, and waveforms crossfade over 2 ms. A waveform that joins is held out of the
crossfade for 16 samples until its delay line is full; otherwise it would enter with a click.

Glide is a one-pole on pitch volts, like a capacitor charging. The knob shows the time to cover about
98 % of the interval (four time constants).

## Sync and FM [implemented]

A sync signal is 0 except when the master starts a cycle; its value then encodes how far before the
sample that happened. The slave is advanced to that instant, jumped, and advanced again, with a step and a
slope correction for each waveform. Measured aliasing below 18.5 kHz for hard sync at 446 Hz and ratios up to
5.13: -90 dB or better.

Soft sync accepts the pulse only in the last quarter of the slave's cycle, so it locks near-matching
intervals and leaves others alone. Linear FM stops at zero frequency; it does not run backwards.

## Analogue character [implemented]

Each oscillator has a fixed tolerance and a slow random drift, plus one drift shared by all, and the filter has
its own. Everything is seeded, so renders repeat exactly. Limits at 100 %: 8 cents per oscillator, 3 cents
shared, a quarter of a semitone for the filter. At 0 % the pitch error measures under 0.01 cent.

## Ladder filter 904A [implemented]

Four trapezoidal stages, `dv/dt = w (sat(in) - sat(v))`, with global feedback `k`. The implicit loop is solved
by Newton's method starting from the previous sample, with at most eight steps. The Jacobian is bidiagonal plus
one corner, so a step costs one small elimination. `sat` is a rational tanh, accurate to 0.0007.

| Property | Measured |
|---|---|
| Small-signal response against the ideal ladder, 44.1 to 192 kHz, up to 80 % resonance | within 0.4 dB |
| Slope | 24 dB/octave |
| Self-oscillation pitch, notes 36 to 96, 44.1 and 96 kHz | within 0.3 cent |
| Full-scale noise on input and cutoff, maximum resonance and drive, every rate and factor | bounded |

*Tuning.* Saturation flattens a real oscillating ladder and this one too (49 cents at full resonance). The
measured curve is corrected, as a technician would trim the hardware.
*Bass.* Resonance removes lows by `1 / (1 + k)`, as in the original circuit. BASS restores them if wanted.
*Drive aliasing.* 4.9 kHz sine at +18 dB drive, 44.1 kHz: -22 dB at 1x, -54 dB at 2x, -109 dB at 4x, -120 dB at
8x. Use 4x or 8x for hard drive on high notes.

## 904B, 904C, 914 and multimode [implemented]

* **904B**: saturating input, four one-pole high-passes, no resonance, like the original. Its cutoff stops at a
  quarter of the internal rate, which matters only at 1x.
* **904C**: coupler. Cutoff becomes the centre and WIDTH the distance between both filters: in series for
  band-pass, in parallel for band-reject. Changing mode fades through silence for 4 ms.
* **914**: twelve band-passes half an octave apart, plus first-order low and high ends. With every band fully up
  the response stays within -2.4 and +4.8 dB.
* **Multimode**: linear two-pole filter. Low-pass and high-pass lose level as resonance rises.

These follow published behaviour of the modules. They have **not** been compared with recordings of hardware.

## Noise [implemented]

Seeded white noise with constant power per hertz at any sample rate. Pink is six pole-zero pairs, within 0.8 dB of
-3 dB/octave from 100 Hz to 20 kHz.

## Envelopes [implemented]

Segment times are exact to two samples at every rate, for all curves. Types: ADSR, AR, and Loop, which repeats
attack and decay while the key is held. Triggers: Multi (every key), Single (first key only), Reset (each key falls
to zero in 1.5 ms and starts again). The shortest segment is 0.3 ms, to avoid clicks.

## Level safety [implemented]

The feedback return is AC-coupled and saturated. An output limiter keeps the
sum below -1 dBFS: its gain falls at once, holds for 40 ms and recovers over 150 ms, and is exactly 1 below the ceiling. With the
limiter off, the output is untouched up to +6 dBFS and rounded off to a
ceiling of +12 dBFS, so no patch can produce more.

## Modern modules (Phase 10)

* **Wavefolder.** The signal, scaled by 1 to 10 quarter turns per volt, goes through a sine or a triangle. Each output is the mean
  of that curve between two samples (the difference of its integral over the distance), inside the instrument's oversampling. A
  2 kHz sine at full fold has no alias above -90 dB below 16 kHz, at 2x and more. A 5 Hz high-pass removes the DC of asymmetry.
* **Digital oscillator.** Four banks of eight waves, made by adding harmonics, each in ten versions with 1 to 512 of them, 4096
  points, cubic interpolation. The richest version whose top harmonic stays below 0.58 of the sample rate is read, faded over a
  quarter of an octave. Below 0.4 of the sample rate aliases are at least 78 dB down from 65 Hz to over 4 kHz at all rates tested.
* **Quantizer.** Nearest note of the scale. The held note keeps a tenth of a semitone more room on each side, against flutter.

## CPU (Phase 10)

* **Ladder.** Newton's method now starts from where the four stages were heading, and stops at a step of 2e-4. The remaining error
  is below -140 dB; the reference scenes differed from before by less than -160 dB.
* **Patch graph.** Silent cables are skipped before their signal is looked up.
* **Drift** is computed every 16 samples with straight lines between. **Oscillators** skip smoothing while all knobs rest. The
  **914 bank** has fixed coefficients and runs its bands side by side.
