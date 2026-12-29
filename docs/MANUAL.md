# Moog Modular – user manual

A virtual modular synthesizer: VST3 in a DAW or a standalone application, and AU on macOS. ([Uputstvo na našem jeziku](UPUTSTVO.md))

## 1. First sound

1. Put the plugin on an instrument track, or open the standalone application and choose the sound card in its options.
2. Open the **PRESETS** page and click a sound.
3. Play a MIDI keyboard, or click the keys at the bottom of the window.

The arrows beside the name in the header step through the presets.

## 2. Pages

| Page | Purpose |
|---|---|
| PANEL | All standard modules in signal order |
| CABINET | The drawn cabinet: cables, adding and arranging modules |
| PRESETS | Choosing, saving and comparing sounds, macros, generator |
| MODULATION | Four LFOs and a matrix of 16 connections |
| SEQUENCER | 64-step sequencer, arpeggiator, tempo and MIDI output |
| EFFECTS | Nine effects in any order |
| SCOPE | Oscilloscope, spectrum, stereo image and meters |

## 3. How the sound is made

VCO 1–4 and noise → **MIXER** → **904 FILTER** → **MULTIMODE** → **914 FIXED FILTER BANK** → **AMPLIFIER** → effects → output.

* **VCO**: *Range* is the octave (32' is lowest), *Fine* the fine tuning, *Width* the pulse width. VCO 3 normally modulates
  VCO 1 and 2 (*Exp FM*, *Lin FM*, *PWM Osc*). *Sync* locks an oscillator to another.
* **904 FILTER**: the main filter. *Cutoff* is brightness, *Resonance* stresses the edge; near the top the filter sings by itself.
  *Env 2* sets how far the second envelope opens it.
* **Envelopes**: 1 controls loudness, 2 the 904 filter, 3 the oscillators, 4 the multimode filter.
* **CHARACTER**: *Analog* adds the small instabilities of real hardware.

If a sound is too distorted, turn down the filter's *Drive*, the mixer's *Saturation* or the oscillator levels.

## 4. Mono, poly and expression

*Mode* chooses **Mono** (one voice, with *Unison* up to eight layers) or **Poly** (up to 16 voices). *Glide* slides between notes.
The wheel, pressure and *Timbre* (CC 74) can open the filter or add vibrato: see the **EXPRESSION** panel. For an MPE
controller switch on *MPE*; *MPE Range* must match the controller.

## 5. Cabinet and cables

* **New cable**: drag from one jack to another. It turns red and says why if the connection is not possible.
* **Move it**: take a cable's end and drop it elsewhere. Let go over nothing to remove it.
* **Second cable into a taken input**: hold *Shift*. The signals add up.
* **New module**: open the drawer, then click a module or drag it to its place.
* **Arrange**: drag a module by its title. A double-click on the title folds it to its jacks.
* **Zoom**: Ctrl (Cmd) and the wheel. Drag the background to move the view.
* **Undo**: Ctrl+Z, redo with Ctrl+Shift+Z or Ctrl+Y (Cmd on macOS). *Delete* removes the selected added module.

**LIST** shows the same connections as a list, where each cable has its gain; a negative one inverts the signal.
A module marked *shared* exists once for all voices.

**Modern modules**

* **Wavefolder** folds the peaks of a wave: the more *Fold*, the more overtones. *Symmetry* adds even ones.
* **Digital Oscillator** has four tables: Harmonics, Vowels, Glass and Resonance. *Position* moves through the table.
* **Quantizer** moves a voltage to the nearest note of the chosen scale.
* **Random Generator**: *Chance* is the probability of a change, *Loop* repeats the last 1–16 values, *Renewal* slowly replaces them.

A random melody that stays in a scale: Random *Stepped* → Quantizer *In*, Quantizer *Out* → VCO *Tune*.

## 6. Presets

* The star marks favourites. The search looks at names, tags and descriptions.
* **SAVE AS** stores a new sound. Factory sounds cannot be changed; save a copy.
* **A / B** hold two sounds to compare. The slider between them morphs from one to the other, COPY copies to the other side.
* **MACROS**: eight knobs whose job each preset decides. The best things to automate in a DAW.
* **EXPORT / IMPORT** exchange presets as `.mmpreset` files.

**Patch generator.** Choose a kind (Bass, Lead, Pad, Drone, Sequence, Experimental), set *Complexity* and press **GENERATE**.
The plugin invents a sound, plays it to itself and sets its volume. The next one replaces it, so save what you like.

Loading a preset cannot be undone and does not warn about unsaved changes.

## 7. Modulation

Each row of the matrix has a source, a destination and an amount, for example `LFO 1` → `Cutoff`, 20 %. *Scale* makes the range
smaller (for vibrato, say), *Polarity* decides whether it moves both ways or one.
An LFO has its own rate or a note length in the song's tempo. *Free* runs on, *Key* starts with the key, *One Shot* passes once.

## 8. Sequencer and arpeggiator

* **Run** plays when the song starts, **Key** while a key is held. The key transposes the pattern.
* Each step has pitch, gate, velocity, probability, ratchet, glide and the lanes A, B and Cutoff.
* Eight patterns can be chained. A pattern can be randomised, copied, rotated and saved.
* The **arpeggiator** takes apart the chord you hold. *Hold* keeps it after you let go.
* *Source* chooses the tempo: the host, its own, or MIDI clock. *MIDI Out* sends the generated notes on.

## 9. Effects and output

A click on a tile switches an effect, dragging changes the order. The *Limiter* keeps the output below −1 dBFS and is on by
default. If it works all the time, turn down *Volume*.

## 10. CPU

The number of voices costs most, then *Oversampling* (2x is enough for most sounds, 4x and 8x are for strong drive), the fixed
filter bank and added modules. If it crackles, raise the sound card's buffer, lower *Polyphony*, or go back to 2x.

## 11. When something is wrong

| Problem | Check |
|---|---|
| No sound | *Volume*, the mixer levels, and the cable to the output (the CABINET page can restore the usual wiring) |
| It does not stop | *Hold* of the arpeggiator, the sequencer in Run, or a long *Release* |
| Wrong pitch | *Tune*, *Range*, *Semitone*, and cables to a *Tune* input |
| The DAW does not see it | Whether the `.vst3` is in the right folder, and a new scan |

## 12. Files

| System | User presets |
|---|---|
| Windows | `%APPDATA%\Independent\Moog Modular\Presets` |
| macOS | `~/Library/Application Support/Independent/Moog Modular/Presets` |
| Linux | `~/.config/Independent/Moog Modular/Presets` |

The DAW project also keeps the sound, the patch, the patterns and the arrangement of the cabinet.
