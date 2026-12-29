# Moog Modular

A modular synthesizer instrument in C++20 and JUCE: VST3, AU and Standalone for macOS, Windows and Linux.

**Status: Phase 3 of 10 (voice architecture).** A monophonic keyboard with priority, glide and unison, and a
16-voice polyphonic one with MPE, both playing the complete classic voice: four VCOs, mixer, 904 ladder filters,
914 bank, VCA and four envelopes. Free patching comes in Phase 4.

* [Building](docs/BUILDING.md)
* [Architecture](docs/ARCHITECTURE.md)
* [DSP notes and measurements](docs/DSP.md)
* Phase reports: [1](docs/phases/PHASE-01.md), [2](docs/phases/PHASE-02.md), [3](docs/phases/PHASE-03.md)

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
