# Phase 5 - Modulation

## Done

* **Four LFOs**: seven waves, 0.01 to 50 Hz or thirteen note lengths, phase, depth, polarity, fade-in; free (one for all voices),
  keyed (one per voice, restarting) or one shot.
* **Matrix**: 16 slots, 17 sources, 16 destinations, amount, three scales, four polarities, four curves. Every setting is a host
  parameter. Slots change over in silence.
* **Added modules**: LFO, multi-stage envelope, random generator, sample and hold (with track mode and its own noise), slew limiter and
  lag, attenuverter, envelope follower, clock, clock divider, clock multiplier.
* **Shared modules**, for anything that all voices should do together.
* Direct inputs for pulse width, filter resonance and drive, amplifier level and pan.
* Host tempo, with a tempo control for when the host has none. Expression pedal (controller 11). A new random value per note.
* A modulation page in the plugin.

The specification's noise modulator is covered by the noise source of the matrix and by the random module; its plain attenuator by the
attenuverter and by the gain of every cable.

## Verified locally on Linux x64

102 core tests with GCC, Clang, address + undefined-behaviour and thread sanitizers; plugin state, pages and VST3 host tests. With all
modulation off, seven reference scenes are identical to Phase 4 to the last bit. Sixteen voices cost 22 to 43 % of a core with GCC 13.

## Not verified

* Windows, macOS and AU have still never been compiled. No GitHub build has been started. No DAW has been used.

## Open

* LFOs and clocks follow the host's tempo, not yet its song position. Position and start/stop arrive with the sequencer in Phase 6.
* The sequencer becomes a matrix source in Phase 6.

## Found and fixed by the tests

* The matrix, switched on in the middle of a note, appeared at full strength at once and clicked.
* The mod wheel reached shared modules one block late, by an amount that depended on the host's block size.
* The shared mark of a module was not saved.
* Free LFOs restarted with every key.
