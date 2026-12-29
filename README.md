# Moog Modular

A modular synthesizer instrument in C++20 and JUCE: VST3, AU and Standalone for macOS, Windows and Linux.

**Status: Phase 1 of 10 (foundation).** It plays one band-limited oscillator, monophonically. The ladder
filter and envelopes come in Phase 2.

* [Building](docs/BUILDING.md)
* [Architecture](docs/ARCHITECTURE.md)
* [DSP notes and measurements](docs/DSP.md)
* [Phase 1 report](docs/phases/PHASE-01.md)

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
