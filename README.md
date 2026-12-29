# Moog Modular

A modular synthesizer instrument in C++20 and JUCE: VST3, AU and Standalone for macOS, Windows and Linux.

**Status: 1.0.0, release candidate.** All ten phases are written. Compiled and tested on Linux only; Windows, macOS and real
DAWs are still ahead. A patchable voice with 25 cabinet modules and up to 32 added ones, four LFOs, a
16-slot modulation matrix, a 64-step sequencer with eight patterns, and an arpeggiator, in time with the host, MIDI clock
or its own clock. 250 factory presets with eight macros each, a browser, A/B comparison and morphing. Nine stereo
effects in any order. A drawn cabinet with cables to pull, an oscilloscope, and a generator that invents
patches.

* [User manual](docs/MANUAL.md) / [Uputstvo](docs/UPUTSTVO.md)
* [Changelog](CHANGELOG.md) and [what a release still needs](docs/RELEASING.md)
* [Building](docs/BUILDING.md)
* [Architecture](docs/ARCHITECTURE.md)
* [DSP notes and measurements](docs/DSP.md)
* Phase reports: [1](docs/phases/PHASE-01.md), [2](docs/phases/PHASE-02.md), [3](docs/phases/PHASE-03.md), [4](docs/phases/PHASE-04.md), [5](docs/phases/PHASE-05.md), [6](docs/phases/PHASE-06.md), [7](docs/phases/PHASE-07.md), [8](docs/phases/PHASE-08.md), [9](docs/phases/PHASE-09.md), [10](docs/phases/PHASE-10.md)

```
source/core     The instrument. No JUCE, no GUI.
source/plugin   JUCE adapter, host parameters, state and editor.
tests           Core tests and a VST3 host test.
tools           Offline renderer, preset measurements.
```

The name uses a registered trademark and JUCE has a licence of its own: read [Releasing](docs/RELEASING.md) before you give the
plugin to anyone.
