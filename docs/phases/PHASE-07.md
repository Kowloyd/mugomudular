# Phase 7 - Preset engine

## Done

* **Format**: versioned text with every parameter, the patch, the patterns, and the macros with their names.
* **250 factory presets** in the 15 categories of the specification, 16 or 17 in each, written one by one. 46 of them add
  modules of their own to the cabinet.
* **Eight macros**, automatable by the host. Every preset decides what they move and what they are called.
* **Browser**: categories, search in names, tags and descriptions, tags, favourites, factory or user, arrows in the header.
* **User presets**: save, save as, rename, delete, import, export.
* **A/B** with copying, and **morphing** between any two sounds, including different patches.
* Projects remember both sounds, their names, changes and the morph position. Older projects load as "Untitled".

## Verified locally on Linux x64

135 core tests with GCC and Clang, Debug, address + undefined-behaviour and thread sanitizers; plugin and VST3 host tests.
The seven reference scenes are still identical to those of Phase 5 to the last bit.

For the factory presets, measured rather than heard:

* Each is read without a complaint, is audible, stays below full scale with a five-note chord, and ends after the key.
* Loudness is set to the same value within 1 dB for 209 of the 216 sounds that are not basses. The other seven, made mostly of
  short clicks, are up to 9 dB quieter, because their peaks limit them. The 34 basses are about 4 dB louder and brighter
  than that measure asks for, because small speakers leave out their fundamentals.
* No two are alike: they differ in ten or more settings, and spectra over time differ by 7 dB from the nearest neighbour
  in the median.
* Of the 2000 macros two do practically nothing (Swing of "Heartbeat Pedal", Contour of "Drawbar Jazz"). In twelve
  short sounds Release is heard only if the key is let go before the sound has ended.

## Not verified

* **Only a few of the presets have been listened to**, on a recording. The author cannot hear. That first hearing found the
  basses too quiet on small speakers and "Broken Speaker" too distorted; both are corrected. The rest need the same.
* Windows, macOS and AU have still never been compiled. No GitHub build has been started. No DAW has been used.
* The dialogs for saving, renaming, deleting, importing and exporting have not been opened; what they call is tested.

## Open

* No preset uses effects, which come in Phase 8.
* The morph position is not a host parameter and cannot be automated. The macros can.
* Loading a preset cannot be undone, and does not warn about unsaved changes. The other side of A/B can hold a sound.
* Changing which knobs a macro moves needs a text editor and an exported preset; there is no page for it yet.

## Found and fixed by the tests

* Dragging the morph control away from an end stored the blend as that end's sound.
* The compile-time check of the parameter table exceeded what Clang evaluates, once there were eight more parameters.
* Two pairs of factory sounds were too much alike, and 70 standard macros did nothing in the sound they were given to.
