# Phase 8 - Effects

## Done

* **A stereo rack of nine effects** behind the voices, in any order, each with its own switch and mix, and with input, output,
  mix and a switch for all of them:
  saturation (analog, tape, transformer), distortion (soft clip, hard clip, tube, transistor), bitcrusher with sample rate
  reduction, phaser (4, 8 or 12 stages), flanger, chorus, delay (stereo, ping-pong, tape; free or in time with the song),
  reverb (room, hall, plate, shimmer), and stereo field (width, pan, rotation).
* 71 new host parameters. Presets, projects, macros and morphing include them. While morphing, an effect that only one of the
  sounds has fades instead of switching.
* **223 of the 250 factory presets** now use effects, chosen one by one; all were levelled again. The usual macros gained
  *Space* and *Echo* for presets that have a reverb or a delay.
* An effects page: a chain of tiles to click and drag, and a panel for each effect.

The classic path does not need any of this: with all effects off, the sound is identical to that of earlier phases to the last
bit, and the rack costs nothing.

## Measured locally on Linux x64

150 core tests with GCC and Clang, Debug, address + undefined-behaviour and thread sanitizers; plugin and VST3 host tests.

* All nine effects together cost 3.8 % of a core at 48 kHz; the reverb alone 1.3 %.
* Distortion at 18 dB of drive: the worst alias is 86 dB below the tone for the hard clip, more for the others.
* Reverb times are within 11 % of the setting. The shimmer's octave is 25 dB above what lies beside it, and even at 30 s it dies away.
* Echoes fall on their sample. Switching, reordering and changing types under a tone make no click.
* The result is bit-identical for any block size, and the audio thread allocates nothing.

## Not verified

* The effects have not been heard by the author, only measured. The reverbs and the distortions need a person's ears.
* Windows, macOS and AU have still never been compiled. No GitHub build has been started. No DAW has been used.

## Open

* The rotation is a plain turning of the stereo image. In mono it sounds like a tremolo.
* The LFOs of chorus, phaser and flanger do not follow the song's tempo. The matrix cannot reach the effects, because it
  belongs to the voices; the macros and host automation can.
* With shimmer the reverb dies away sooner than its decay says, since the raised part soon leaves the audible range.
* The largest reverbs and delays go on for up to 40 s after the last note, which the plugin reports to the host as its tail.

## Found and fixed by the tests

* A delay that was switched on under a tone began its first echo with a click.
* The shimmer at its longest slowly grew louder.
* All Sound Off left the echoes running.
