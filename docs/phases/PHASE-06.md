# Phase 6 - Sequencer and arpeggiator

## Done

* **Timeline**: one beat position for everything in tempo. Host, internal or MIDI clock.
* **Sequencer**: eight patterns of 1 to 64 steps. Each step has on, skip, glide, pitch, gate, velocity, probability,
  ratchet (1 to 8), lanes A and B, and cutoff. Swing, chains of up to 16 patterns, randomise by lane, copy, paste, rotate,
  save and load. It runs freely, with the song, or only while a key is held; keys transpose it. It can also leave the
  notes to the keys and only modulate.
* **Arpeggiator**: Up, Down, Up/Down, Random, As Played, Chord; one to four octaves, rate, swing, gate, hold, retrigger.
  With the sequencer on as well, the arpeggio transposes the sequence.
* **Patching**: the lanes are outputs of a new shared `sequencer` module and two new sources in the matrix. Older patches
  get its cables when they are loaded.
* **MIDI output** of the generated notes, off by default.
* Free tempo-synced LFOs and clocks now follow the song position (left open in Phase 5).
* A sequencer page in the plugin. Patterns are part of the project's state; projects from earlier phases still load.

## Verified locally on Linux x64

121 core tests with GCC and Clang, Debug, address + undefined-behaviour and thread sanitizers; plugin state, pages, MIDI
output and VST3 host tests. With sequencer and arpeggiator off, seven reference scenes are identical to Phase 5 to the last
bit. Sixteen voices cost 22 to 43 % of a core with GCC 13, as before.

## Not verified

* Windows, macOS and AU have still never been compiled. No GitHub build has been started.
* No DAW has been used. Following the song, loops and MIDI output are tested with a simulated transport only.
* MIDI clock is tested with generated messages, not with a real device.
* The page was checked in pictures and with simulated mouse events, never by hand. The dialogs for saving and loading a
  pattern have not been opened at all.

## Open

* Edits to patterns are not yet covered by an undo step. Parameters are undone by the host.
* The arpeggiator has no page display of its own beyond its controls. The Phase 9 cabinet will show both.
* MIDI output uses channel 1 only.

## Found and fixed by the tests

* Notes stayed on in the MIDI output when the sequencer was switched on under a sounding arpeggio.
* The same happened when the MIDI output was switched off in the middle of a note.
* A tempo change on the panel took effect one host block late.
