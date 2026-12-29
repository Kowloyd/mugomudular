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

## Ladder filter [Phase 2 design]

Four one-pole stages with trapezoidal integrators; `tanh` at the input and in each stage, representing
the transistor pairs; global feedback `k` from 0 to slightly above 4, where the linear circuit starts
to oscillate. The implicit loop is solved per sample by Newton iteration, starting from the previous
sample and limited to a fixed number of steps, so worst-case time is bounded. This keeps cutoff tuning
correct at high resonance and under audio-rate modulation, where a unit delay in the loop would detune it.

Acceptance tests: -24 dB/octave slope; self-oscillation within a few cents of the 1 V/octave setting
across the keyboard; low-frequency loss as resonance rises, as in the original circuit; stability with
full-scale noise on every input at every sample rate and oversampling factor.

904B: the same solver in a high-pass arrangement. 904C: coupler, series for band-pass and parallel for
band-reject. 914: fixed band-pass bank with low and high shelves.

## Phase 1 limits, by design

There is no filter, envelope, noise or mixer yet, so the raw oscillator is bright and organ-like. The
gate contour is fixed (1 ms rise, 6 ms fall time constants) and velocity has no effect until ADSRs arrive.
