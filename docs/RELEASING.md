# Releasing

What is done by the build, and what a person has to do.

## Before the first release

1. **Name.** MOOG is a registered trademark. Choose another name, or get permission. Change it at the top of `CMakeLists.txt`.
   The manufacturer and plugin codes may never change once projects exist that use the plugin.
2. **Licence.** JUCE is available under the AGPLv3 or a commercial licence. Choose one, and add a `LICENSE` file that fits it.
3. **Listen.** Play the factory presets and the generator. They have been measured, but mostly not heard.
4. **Real hosts.** Load, play, automate, save and reopen a project in every DAW you intend to support. On macOS run `auval`,
   everywhere `pluginval --strictness-level 10`.

## For each release

1. Set the version in `CMakeLists.txt` and describe it in `CHANGELOG.md`.
2. Build and test every platform: see [BUILDING.md](BUILDING.md). Success on one proves nothing about another.
3. Make the archive: in the build folder run `cpack -C Release`. It holds the plugin, the application and the manuals.
4. Sign. Windows: `signtool`, or users see a warning. macOS: `codesign` with a Developer ID, then `notarytool` and `stapler`,
   or the plugin will not load on other people's machines. Both need paid certificates, so the build does not do it.
5. Try the archive on a machine that has no compiler.
6. Tag the commit `v<version>`.
