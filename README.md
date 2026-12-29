# Moog Modular

A modular synthesizer instrument in C++20 and JUCE: VST3, AU and Standalone for macOS, Windows and Linux.

**Status: Phase 5 of 10 (modulation).** A patchable voice with 24 cabinet modules and up to 32 added ones, four LFOs, a
16-slot modulation matrix, clocks, and modules that are shared by all voices. The sequencer and arpeggiator come in
Phase 6, effects in Phase 8, the drawn cabinet in Phase 9.

* [Building](docs/BUILDING.md)
* [Architecture](docs/ARCHITECTURE.md)
* [DSP notes and measurements](docs/DSP.md)
* Phase reports: [1](docs/phases/PHASE-01.md), [2](docs/phases/PHASE-02.md), [3](docs/phases/PHASE-03.md), [4](docs/phases/PHASE-04.md), [5](docs/phases/PHASE-05.md)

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
