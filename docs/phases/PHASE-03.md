# Phase 3 - Voice architecture

## Done

* **Mono:** last, lowest and highest note priority; legato and retrigger through the envelope trigger modes; glide
  (equal time) and portamento (equal speed, time per octave), always or only when legato; unison of up to eight voices
  with detune and stereo spread.
* **Poly:** 16 voices with an adjustable limit; round robin, oldest, lowest and highest priority; click-free stealing.
* **Expression:** velocity, pitch bend, channel and polyphonic pressure, mod wheel, controller 74, sustain pedal,
  reset controllers.
* **MPE:** lower zone, master on channel 1, notes on 2 to 16, own bend range; bend, pressure and timbre per note.
* Stereo engine output. Lamps for the 16 voices.

## Measured cost, 16 voices, 48 kHz, 512-sample blocks, share of one core of the build machine

| Patch | GCC 13 | Clang 18 |
|---|---|---|
| Two oscillators, 904A, 2x | 20 % | 28 % |
| Four oscillators and noise, 2x | 24 % | 35 % |
| As above, all filters, high resonance and drive, 2x | 29 % | 43 % |
| The same at 4x | 40 % | 42 % |

Before this phase's optimisation, one voice cost 1.9 to 2.5 % whatever the patch. Idle voices now cost nothing.

## Verified locally on Linux x64

70 core tests with GCC, Clang, address + undefined-behaviour and thread sanitizers; the VST3 in a JUCE host with a chord,
the pedal and system exclusive data.

## Not verified

* Windows, macOS and AU have still not been compiled. The manual Windows workflow has not been started.
* No real MPE controller and no DAW has been used.

## Decisions to know about

* MPE is switched on by hand. MPE configuration messages from the controller are not read yet.
* Unison belongs to mono mode; it is not multiplied with polyphony.
* Pressure, timbre and wheel reach vibrato and cutoff. The modulation matrix in Phase 5 opens other destinations.

## Fixed from earlier phases

* The on-screen keyboard used a mutex on the audio thread (Phase 1). It now uses a lock-free queue.
* System exclusive messages could allocate memory on the audio thread. They are skipped before being copied.
