# Moog Modular

A modular synthesizer instrument in C++20 and JUCE: VST3, AU and Standalone for macOS, Windows and Linux.

**Status: Phase 9 of 10 (interface).** A patchable voice with 25 cabinet modules and up to 32 added ones, four LFOs, a
16-slot modulation matrix, a 64-step sequencer with eight patterns, and an arpeggiator, in time with the host, MIDI clock
or its own clock. 250 factory presets with eight macros each, a browser, A/B comparison and morphing. Nine stereo
effects in any order. A drawn cabinet with cables to pull, and an oscilloscope.

* [Building](docs/BUILDING.md)
* [Architecture](docs/ARCHITECTURE.md)
* [DSP notes and measurements](docs/DSP.md)
* Phase reports: [1](docs/phases/PHASE-01.md), [2](docs/phases/PHASE-02.md), [3](docs/phases/PHASE-03.md), [4](docs/phases/PHASE-04.md), [5](docs/phases/PHASE-05.md), [6](docs/phases/PHASE-06.md), [7](docs/phases/PHASE-07.md), [8](docs/phases/PHASE-08.md), [9](docs/phases/PHASE-09.md)

```
source/core     The instrument. No JUCE, no GUI.
source/plugin   JUCE adapter, host parameters, state and editor.
tests           Core tests and a VST3 host test.
tools           Offline WAV renderer.
```

## Before you release it

* **Name.** MOOG is a registered trademark. Choose another product name, or obtain permission, before
  distributing. Change it with the identity settings at the top of `CMakeLists.txt`.
* **JUCE licence.** JUCE is dual-licensed: AGPLv3 or the commercial JUCE licence. A closed-source release
  needs the latter. Add your own licence file accordingly.
