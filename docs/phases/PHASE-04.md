# Phase 4 - Modular graph

## Done

* Module contract and registry: every module describes its jacks and parameters and can be created by name.
* Patch model with cables (gain from -10 to +10, so attenuation, inversion and scaling), several cables per jack, bypass,
  up to 32 added modules and 256 cables, validation, repair of damaged files, and a versioned text form.
* Compiler with loop detection and an explicit one-sample delay per loop.
* Changes while playing: no click, no restart, no allocation or lock on the audio thread.
* 64 Patch Control host parameters for automating added modules.
* The voice runs entirely on the graph. The fixed wiring of Phase 3 is gone; it is now the classic patch.
* Patch view in the plugin: cables, gains, added modules, bypass. Right-click a knob of an added module to automate it.
* Projects store the patch. Older projects open with the classic patch.

## Compared with Phase 3

The same notes and settings were rendered with both versions: seven scenes covering sync, FM, all filters, routing, unison,
poly expression and feedback. Six are identical to the last bit; the poly expression scene differs at -168 dB.
Sixteen voices cost 21 to 42 % of a core with GCC 13 (20 to 40 % before).

## Verified locally on Linux x64

87 core tests with GCC, Clang, address + undefined-behaviour and thread sanitizers, including patches changed from a second
thread during playback and text damaged at random. Plugin state and patch view tests. The VST3 in a JUCE host. A project
state saved by Phase 1 still opens.

## Not verified

* Windows, macOS and AU have still never been compiled. No GitHub build has been started. No DAW has been used.

## Open

* Modules that exist once for all voices arrive with the LFO and clock in Phase 5. Until then an added oscillator used as an
  LFO runs separately in each voice.
* The patch view is a list. Drawn cables, dragging and zoom belong to Phase 9.
* Attenuators, multiples and similar utilities are not separate modules, because every cable has a gain and every jack
  takes several cables. Slew, logic and clock tools follow in Phase 5.
