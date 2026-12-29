# Architecture

This document fixes the decisions that later phases depend on. Items marked
**[P1]** to **[P9]** exist in the code today. Everything else names the phase that builds it.

## 1. Layers

```
  Host / DAW
      |
  source/plugin     JUCE: buffers, MIDI translation, host parameters, state, GUI
      |             (one direction only: plugin knows core, core never knows plugin)
  source/core       C++20 standard library only
      engine/       Controllers, key engines, voices, output        [P1, P3]
      graph/        Module contract, registry, patches, compiler     [P1, P4]
      modules/      VCO, VCA, noise, mixer, filters [P1, P2]; utilities    P5
      dsp/          Reusable maths with no idea of ports or patches     [P1]
      midi/         Events, held-key logic                              [P1]
      params/       The single parameter table and lock-free store      [P1]
      sequencer/    Step sequencer, arpeggiator, timeline               [P6]
      presets/      Format, factory banks, library, morphing            [P7]
      effects/      Stereo rack after the voices                        [P8]
```

The core is a separate CMake target that does not link JUCE, so a stray include
fails to compile. All core tests run without JUCE, a GUI or an audio device.

## 2. Signal conventions [P1]

| Signal  | Range                 | Notes |
|---------|-----------------------|-------|
| Audio   | nominal -1..+1        | 64-bit inside; converted once, at the host buffer |
| CV      | volts                 | Pitch is 1 V/octave; 0 V = MIDI note 60 |
| Gate    | 0 or 1                | Level-sensitive |
| Trigger | 1 for one sample      | Edge-sensitive |

Pitch stays in volts until the oscillator, so glide, bend, envelopes and FM simply
add up as they do on a patch panel. A null input pointer is an unpatched jack; a
null output pointer means nothing listens, and the module skips that work.

## 3. Time

* The engine cuts each host block at every event and at 32 samples **[P1]**. Events
  therefore land on their exact sample.
* Smoothing advances per sample, never per block. Output is bit-identical for any
  host buffer size, and a test enforces it **[P1]**.
* Host automation arrives through JUCE as one value per block and is smoothed.
  Sequencer and modulation signals are ordinary audio-rate buffers, so they are
  sample-accurate by construction **[P5, P6]**.

* One `Timeline` counts beats for everything that runs in tempo **[P6]**. *Auto* follows the host: its song position
  while it plays, its tempo while it stands still. *Internal* uses the panel tempo. *MIDI clock* follows 24 ticks per
  beat with start, stop and continue.
* The sequencer and the arpeggiator derive their step from the song position instead of counting steps. Loops, jumps
  and starts in the middle of a bar therefore land on the right step. Free tempo-synced LFOs and clocks follow it too.

## 3a. From key to voice [P6]

```
keys -> arpeggiator (if on) -> sequencer (if on; keys then transpose or start it) -> key engine -> voices
```

Each stage writes to a `NoteSink`, so it does not know what comes next. What finally reaches the key engine is also
kept as the block's played notes, which the plugin sends as MIDI output if that is on. Before the route changes, every
stage ends its notes, so none is left hanging. Lanes A, B and cutoff leave through the shared `sequencer` module, and
can be patched like any other signal.

## 3b. Effects [P8]

```
voices -> dip (hides a change of patch) -> effects, in the order of nine places -> master level -> protection
```

* The rack belongs to the engine, not to the patch: there is one for all voices, and its tails go on when the patch changes.
* `EffectUnit` does what all have in common. Switching is a crossfade of 10 ms, on the way in as well as out; a change of
  type passes through the dry sound. A unit that is off is not called and starts empty.
* `DelayLine` is emptied by forgetting how much was written, so that even four seconds cost no time on the audio thread.
* Distortion and saturation run at four times the sample rate or more. Dry sound takes the same way, so that mixing the
  two cancels nothing.
* The nine places are parameters. If one effect is chosen twice, the first place counts and the missing one goes last.

## 4. Threads and realtime rules

| Data | Direction | Mechanism |
|------|-----------|-----------|
| Parameter values | host, GUI -> audio | one relaxed atomic each **[P1]** |
| Meters, gate and voice lamps, keys played | audio -> GUI | atomics **[P1, P3]** |
| Clicked keys | GUI -> audio | lock-free queue **[P3]** |
| Sequence (all patterns) | message -> audio | whole new object, lock-free handover **[P6]** |
| Macro assignments | message -> audio | whole new object, lock-free handover **[P7]** |
| Patch graph | message -> audio | immutable compiled plan, atomic pointer swap **[P4]** |
| Retired plans | audio -> message | lock-free list; freed off the audio thread **[P4]** |
| Scope and analyser data | audio -> GUI | lock-free ring, overwrites when full; only while watched **[P9]** |

`prepare()` may allocate. Nothing reachable from `process()` may allocate, lock, block
or throw. A test replaces the global allocator and fails on a single allocation. The exception is the host's own MIDI
output buffer: JUCE reserves 2 KB for it, some 200 notes per block, and it would grow beyond that.

## 5. The patch graph [P4]

```
Patch         what is patched to what: plain data, edited and saved, checked by validate()
PatchProgram  the same, compiled: order, loops, memory for 16 voices. Immutable structure.
NodeState     one module in 16 copies, shared by successive programs, so edits do not restart it
```

**One patch, many voices.** The user edits one patch and every voice runs its own copy of the modules.

**Compiling**, on a control thread:

1. `validate()`: modules, jacks, direction, duplicates, gains and limits. An invalid patch changes nothing.
2. Loops are found as strongly connected components (Tarjan). Everything else runs in dependency order, 32 samples
   at a time.
3. In each loop a depth-first search from its first module finds the cables that lead back. These read the previous
   sample, and the loop runs one sample at a time, but only while such a cable feeds an input that is in use.
   Turning FEEDBACK to zero therefore also removes its cost.
4. All memory is allocated and the program is published with one atomic exchange.

**Changing over.** The audio thread lowers the output to zero in 3 ms, exchanges the programs, and raises it again. With
nothing sounding it exchanges at once. The old program goes onto a lock-free list and is freed on a control thread.
Cable gains and module values do not need a new program: they are atomics, smoothed per voice.

**Only what is heard is computed.** Modules report which inputs matter at the present settings. Working backwards from
the output, everything else is skipped.

**Signals between unlike jacks.** Any output may go to any input, as on hardware. A trigger input fed by another kind of
signal fires when that signal rises through one half; a gate input is open at one half and above.

**When does a voice end?** When its gate is closed and it has been silent for 10 ms, whatever the patch. A drone that
ignores the gate keeps its voice until it is stolen or all sound is switched off.

**Shared modules [P5].** A free LFO, a clock, or any added module marked *shared* exists once for all voices. Shared modules
are computed first, and the voices read their buffers. They hear only each other and the *controls* module (any key, wheel,
pressure, bend, pedal), because a signal that differs from voice to voice has no single value to give them. The matrix
works on both sides: once per voice, and once more for the shared modules it steers.

**The matrix is a module** with ordinary jacks. Its sixteen slots route sources to destinations inside it, and the classic
patch wires the jacks to what their names say. Unused slots, sources and destinations are not computed.

*Still to come:* drawn cables (P9).

## 6. Parameters

`params/Parameters.h` is the only definition of ID, range, default, unit and scaling
**[P1]**. The host layout, GUI, text conversion, store and state all derive from it.
Bad tables fail at compile time.

**Fixed host parameters and a dynamic rack conflict**, because plugin hosts do not
reliably accept parameters that come and go. The resolution:

* The standard cabinet (four VCOs, mixer, filters, envelopes, macros, effects) has
  permanent host parameters with permanent IDs.
* Modules the user adds keep their parameters in the patch. To automate one, the user
  assigns it to one of 64 generic *Patch Control* host slots **[P4]**.

IDs are append-only. A test holds the list for release 1.

## 7. Voices [P3]

```
events -> Controllers (bend, pressure, timbre, wheel, pedal; per channel in MPE)
       -> MonoEngine or PolyEngine (which note, which voice, when)
       -> Voice x 16 (sound; knows nothing of keys or MIDI)
```

* **MonoEngine** owns key priority, legato, glide and a unison stack of one to eight voices.
* **PolyEngine** owns allocation, stealing and the pedal. A free voice is always preferred, then the note that has
  been fading longest, and only then a held one, by strategy. A stolen voice fades for 1.5 ms before it restarts.
* Both share one pool of 16 voices. Changing mode ends what is sounding.

**Idle voices are not computed**, and neither are oscillators that nothing listens to. A voice that starts again wakes
with a phase and drift derived from the sample clock, as a free-running oscillator would have, and runs 64 samples
unheard so that its filters have settled. Because the clock is absolute, output still does not depend on block size.

Settings are derived only when a parameter has changed, not in every block.

## 8. Main DSP decisions

See `DSP.md` for figures and rationale.

| Topic | Decision | Phase |
|-------|----------|-------|
| Oscillator | Event-driven 32-tap BLEP/BLAMP with simultaneous outputs | **[P1]** |
| Hard and soft sync, audio-rate FM | Same event mechanism; sync signals carry sub-sample timing | **[P2]** |
| Ladder filter (904A) | Four trapezoidal stages, zero-delay feedback, `tanh` per stage, bounded Newton iteration | **[P2]** |
| Oversampling | Per nonlinear module: 1x, 2x, 4x, 8x; polyphase half-band; default 2x | **[P2]** |
| Analogue variation | Seeded per voice and per component, bounded in cents, a single amount control, exactly zero when off | **[P2]** |
| CPU | Structure-of-arrays, four voices per SIMD lane, after correctness is proven by scalar reference | P10 |

## 9. State and presets

State carries a version number **[P1]**. Loading migrates one version at a time; unknown
parameters are ignored and missing ones take defaults, so projects open in both older and
newer releases. Damaged data leaves the current sound untouched **[P1]**. The patch is stored
beside the parameters as versioned text, one statement per line **[P4]**, and so are the patterns **[P6]**; statements from newer versions are skipped.

### Presets [P7]

* A preset is text: all parameters, patch, patterns, macros and their names. Settings of the studio (tuning,
  oversampling, clock source, MIDI output, MPE) are not part of it and are not changed by loading one.
* **Factory sounds** are written by hand in a shorthand (`source/core/presets/factory`, described in `Bank.h`), checked
  and compiled in. A typing error fails a test.
* **User presets** are files in the user's application data folder. Files are written whole or not at all. Instances
  share the folder and never trust a file name or an ID from a project.
* **Macros** add to the knobs instead of turning them, so that a preset with its macros at zero is exactly what its knobs
  say. The sum is made on the audio thread, when something changes.
* **Morphing** works in one engine, not two. Knobs travel along their scales. The patches of both sounds are plugged in
  together and their cables fade in opposite directions. Switches change over half way. A matrix slot that does something
  else in the other sound fades out and in around that point. If both patches do not fit into the cabinet together, the
  patch changes over half way.
* A and B are the two ends of that one control. A project stores both, and the position.

### The cabinet [P9]

* `CabinetLayout` (core) says which module stands where: rows without gaps, so that panels never overlap. It has no influence on
  the sound, is saved with the project, and adapts itself to any patch.
* `CabinetCanvas` handles the mouse for all panels, because cables and moving modules cross their borders. A connection is tried
  with `validate()` before it is offered. Every edit is a whole new `Patch`, given to the engine and to the undo history.
* Panels are kept as pictures and redrawn only when they change; cables lie on a transparent sheet in front of them.

### Patch generator [P10]

`presets/PatchGenerator` writes a sound in the shorthand of the factory banks: a foundation for the kind, then ideas drawn from a
list until the complexity is used up. An idea names what it occupies (an oscillator, a place in the signal path, an LFO), so that
two never fight over the same thing. The text is read by the same reader as the factory sounds, played by `audition()` on an engine
of its own, and levelled. Up to twelve attempts, the last ones simpler. The preset page runs it with `std::async`; the future's
destructor waits, so the work never outlives the plugin.

## 10. Points in the specification that need care

1. **904C.** The specification calls it a filter bank. The original 904-C is a *filter
   coupler*: it joins a 904A and a 904B for band-pass or band-reject. The fixed filter banks
   were the 907 and 914. The 904C is implemented as a coupler, **and** there is a separate
   914-style bank, so both functions exist **[P2]**.
2. **MIDI clock sync.** Most hosts keep MIDI clock away from plugins. Clock sync works where
   the clock arrives, mainly in the standalone app; plugins follow host tempo and transport **[P6]**.
3. **MIDI output from AU.** Support varies by host. VST3 and standalone are the dependable routes. It exists since
   Phase 6 but has only been tested through the plugin's own buffers.
4. **External audio input.** This adds an input bus and so changes the plugin's bus layout. It
   arrived with the mixer in Phase 2, before any public release, and must not change afterwards.
5. **250 factory presets.** These need filter, envelopes, modulation, sequencer and effects, so
   the 250 of Phase 7 did without effects; Phase 8 added them to 223 **[P8]**. Each needs
   listening by a person; automated tests can prove only that a preset is valid, audible and distinct.
6. **"Faithful" sound.** Models can be checked against published circuit behaviour. A claim of
   authenticity needs comparison with recordings of real hardware.
