# Phase 1 - Foundation

## Done

* Project structure, CMake presets, pinned JUCE, CI definition for macOS, Windows and Linux.
* JUCE-free core with the module contract, sample-accurate engine and realtime rules.
* Parameter system: ten working parameters from one table, with versioned state.
* Real audio: a band-limited VCO (five waveforms), VCA, monophonic last-note priority, glide, pitch bend.
* Plugin shell: VST3, AU (macOS) and Standalone, mono or stereo, 32- or 64-bit host buffers, panel and keyboard.

## Verified on Linux x64

| Check | Result |
|---|---|
| Core with GCC 13.3 and Clang 18.1, warnings as errors | clean |
| 23 core tests in Release and Debug | pass |
| Address, undefined-behaviour and thread sanitizers on the core | clean |
| VST3 loaded in a JUCE host: scan, 12 rate/block combinations, automation, state, damaged state, editor | pass |
| Valgrind on the hosted VST3 | no errors, no definite leaks |
| Standalone application | starts and draws; no audio device was available |

## Not verified

* macOS and Windows have not been compiled. The AU has never been built.
* No DAW has loaded the plugin yet, and nobody has listened to it through a DAW.
* The CI workflow has not run.

## Deliberately absent, with the phase that adds it

Mixer, noise, ladder filter, ADSR, velocity, sync, FM, analogue drift, oversampling, external input (2);
low/high priority, retrigger, sustain pedal, unison, polyphony, MPE (3); patching (4). None of these appears
in the interface as a dead control.

## Found and fixed

* Switching waveform produced a click, because the new waveform entered the crossfade before its
  16-sample delay line had filled. A test now covers it.
