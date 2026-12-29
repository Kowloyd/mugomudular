# Phase 10 - Optimisation and release structure

## Done

* **The rest of section 17**: wavefolder, digital oscillator with four wave tables, quantizer with twelve scales. The random
  generator can crowd its values, change by chance, and loop with slow renewal; older patches sound as before.
* **Patch generator**: bass, lead, pad, drone, sequence and experimental, from a plain sound to a cabinet with ten added modules.
  It builds only valid patches, plays each to itself, sets the volume, and starts over if a result is silent or unsteady. On the
  preset page it works in the background and takes some tenths of a second.
* **Optimisation**, see below.
* **Manuals** in English and Serbian/Montenegrin, a changelog, a release checklist, and `cpack`, which makes a ZIP.
* Version 1.0.0, as a release candidate.

## Measured cost, 16 voices, 48 kHz, 512-sample blocks, Clang 18, share of one core of the build machine

| Patch | Phase 9 | Phase 10 |
|---|---|---|
| Two oscillators, 904A, 2x | 23.7 % | 18.7 % |
| Four oscillators and noise, 2x | 29.0 % | 25.6 % |
| As above, all filters, high resonance and drive, 2x | 36.9 % | 28.4 % |
| The same at 4x | 46.0 % | 41.3 % |

With GCC 13 the gain is smaller: from 22.7, 26.4, 32.1 and 44.1 % to 20.0, 26.3, 29.4 and 43.1 %.

The sound is the same: reference scenes differ by -82 dB or less, all of it from the drift, which wanders by the same amount but not
in the same places. Without that change the difference was below -160 dB.

## Verified locally on Linux x64

161 core tests with GCC and Clang, Debug, address + undefined-behaviour and thread sanitizers; plugin and VST3 host tests; the
plugin with its interface under Valgrind, without an error. A project saved by the first phase still loads. The generator was
tried with 72 sounds of all kinds and complexities: all valid, audible, without clipping, saved and read back unchanged.
`cpack` made an archive on Linux.

## Not verified

* **macOS and AU have never been compiled.** Windows is built and tested on GitHub (Visual Studio 2022); see below. No DAW has been used.
* Nobody has heard the new modules or the generated sounds. They have been measured.
* Dialogs and context menus have still not been opened by hand.

## Open

* The generator does not set the arrangement of the cabinet, and its last sound is replaced by the next one.
* Loading a preset cannot be undone. The matrix cannot reach the effects.
* A product name, a licence, and certificates for signing: decisions for the owner, listed in `docs/RELEASING.md`.

## Found by the first Windows build

* The plugin compiled at once. Three lines in the tests did not, because MSVC warns about conversions inside the standard library.
* The interface test held several whole plugins on the stack, which on Windows is 1 MB, and crashed at its first line. They are on
  the heap now. Loading a project used 170 kB of stack in the plugin itself, and has been cut down too.
