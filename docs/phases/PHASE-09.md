# Phase 9 - Interface

## Done

* **Cabinet.** All 25 fixed modules and every added one as front panels on aluminium rails, with their knobs, jacks and cables.
  * Drag from jack to jack, in either direction. The colour of a cable shows what flows: audio, control voltage, gate or trigger.
  * A cable's end can be pulled out and put elsewhere, dropped on another output to change the source, or let go to remove it.
    Shift starts a second cable at an input that is taken. Connections that are not possible turn red and say why.
  * Jacks and titles light up their cables under the mouse. The usual wiring is faint, the user's own bright; other views on choice.
  * Modules: add from the drawer with a click or by dragging, move within and between rows, fold to their jacks with a double-click,
    bypass, remove, and unplug.
  * Zoom with Ctrl or Cmd and the wheel, a pinch or buttons; scroll and pan. Undo and redo with a hundred steps.
  * The former list of cables is one button away.
* **Scope.** Oscilloscope with trigger, spectrum with peak hold, stereo image, level and peak meters, limiter, correlation and a lamp
  for each voice. The audio thread copies the sound only while the page is open.
* **Switches.** Everything with two positions is a toggle switch with a lamp, and a click throws it.
* Tooltips. The window remembers page, zoom and position while it is closed. A project keeps the arrangement of the cabinet.

The presets, sequencer, modulation and effects pages exist since Phases 5 to 8.

## Verified locally on Linux x64

155 core tests with GCC and Clang, Debug, address + undefined-behaviour and thread sanitizers; plugin and VST3 host tests, and
the plugin with its interface under Valgrind. The cabinet is tested with simulated mouse events: drawing, moving and dropping cables, refused connections, adding, moving, folding,
bypassing and removing modules, undo, zoom and saving. No jack covers another. All pages were checked in pictures.

## Not verified

* **Nobody has used the interface with a real mouse yet**, nor on Windows or macOS. How it feels, and how smoothly it moves on a
  real screen, is unknown.
* The context menus and file dialogs have not been opened.
* Windows, macOS and AU have still never been compiled. No GitHub build has been started. No DAW has been used.

## Open

* The arrangement belongs to the project, not to presets: modules that a preset adds are placed automatically.
* Undo covers the patch. Knobs are undone by the host, and patterns not at all.
* The matrix shows its jacks here; its knobs stay on the modulation page.
* Section 17 of the specification asks for more than the ten phases mention: a wavefolder, an additional digital oscillator,
  a quantizer and a generator of patches. They are not written yet.

## Found and fixed by the tests

* The drawer read a list that no longer existed and crashed the window.
* Deleting a preset read its name after the list that held it had been renewed (since Phase 7).
* A taken input dropped on an output lost its cable instead of changing its source.
