# Phase 2 - Classic DSP

## Done

* Four VCOs: LO to 2', five waveforms, hard and soft sync, exponential and linear FM, PWM, reset phase,
  keyboard on/off, drift and jitter.
* Noise (white, pink, low-pass, high-pass); mixer with ring modulation, external input, feedback, saturation, routing.
* 904A, 904B and 904C; 914-style bank; multimode filter; oversampling 1x to 8x; linear and exponential VCA.
* Four envelopes: ADSR, AR, Loop; three curves; three trigger modes; velocity.
* 138 host parameters.
* External input bus. State version 2, with migration from Phase 1.

## Fixed wiring until Phase 4

| Source | Goes to |
|---|---|
| VCO 3 | FM and PWM of VCO 1 and 2, filter FM, amplitude modulation, sync of VCO 1 |
| VCO 4 | FM and PWM of VCO 3, sync of VCO 3 |
| VCO 1 | sync of VCO 2; ring modulation with VCO 2 |
| Noise | FM and PWM of VCO 4, filter FM |
| Envelope 1 / 2 / 3 / 4 | VCA / 904 cutoff / VCO pitch and width / multimode cutoff |

## Verified on Linux x64

51 core tests with GCC 13.3, Clang 18.1, Debug, address + undefined-behaviour and thread sanitizers; VST3 in a JUCE
host; a state saved by the Phase 1 VST3 loaded into this one.

## Not verified

* macOS, Windows and the AU: still never compiled. No DAW has been used. The manual Windows workflow has not been started.
* No comparison with real hardware, and no listening judgement by a person yet.

## Open

* **CPU.** One voice costs about 2 to 2.5 % of a core of the build machine at 48 kHz and 2x. Sixteen would need
  30 to 40 %, so Phase 3 must skip idle voices and unused modules, and SIMD follows in Phase 10.
* **Multi-stage envelope.** Listed in the specification, not built. It joins the utilities in Phase 5.
* Sustain pedal, other note priorities and unison: Phase 3.

## Found and fixed by the tests

* Self-oscillation was up to 49 cents flat.
* The 914 bank had a 10 dB hole where the low end met 125 Hz.
* Pink noise lost its top octave at 44.1 kHz.
* Envelopes could overshoot 1.0 by a rounding error.
* The high-pass overshot badly under fast cutoff modulation at 1x.
* Extreme patches could reach dangerous levels.
