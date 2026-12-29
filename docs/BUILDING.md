# Building

You need CMake 3.22 or newer, a C++20 compiler and, for the first configure, internet access: CMake
downloads JUCE 9.0.7, pinned to an exact commit. To use your own checkout, add `-DMM_JUCE_PATH=/path/to/JUCE`.

Finished products appear in `build/<preset>/source/plugin/MoogModular_artefacts/`.

## macOS (VST3, AU, Standalone; Apple Silicon and Intel in one binary)

Install Xcode, open it once, and install CMake (`brew install cmake`).

```sh
cmake --preset macos
cmake --build --preset macos
ctest --preset macos
```

To try it in a DAW, copy the bundles and check the AU:

```sh
A=build/macos/source/plugin/MoogModular_artefacts/Release
cp -R "$A/VST3/Moog Modular.vst3"     ~/Library/Audio/Plug-Ins/VST3/
cp -R "$A/AU/Moog Modular.component"  ~/Library/Audio/Plug-Ins/Components/
killall -9 AudioComponentRegistrar 2>/dev/null
auval -v aumu Mmdl Indp
```

Building for Apple Silicon only is faster: add `-DCMAKE_OSX_ARCHITECTURES=arm64` to the first command.
Giving the plugin to other people requires code signing and notarisation; see [Releasing](RELEASING.md).

## Windows (VST3, Standalone)

Visual Studio 2022 with "Desktop development with C++", in a Developer PowerShell:

```powershell
cmake --preset windows
cmake --build --preset windows
ctest --preset windows
```

Copy `VST3\Moog Modular.vst3` to `C:\Program Files\Common Files\VST3`.

## Linux (VST3, Standalone)

```sh
sudo apt install build-essential cmake ninja-build git pkg-config libasound2-dev libjack-jackd2-dev \
  libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
  libxinerama-dev libxrandr-dev libxrender-dev libxi-dev
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
```

Copy `VST3/Moog Modular.vst3` to `~/.vst3`.

## Core only

No JUCE, no download, a few seconds to build:

```sh
cmake --preset core && cmake --build --preset core && ctest --preset core
build/core/tools/mm_render demo.wav
build/core/tools/mm_render tour.wav presets   # two factory sounds of each category
build/core/tools/mm_presets                   # loudness and peak of every factory sound
build/core/tools/mm_presets generate 10       # the same for ten generated sounds of each kind
```

## Windows build on GitHub

`.github/workflows/windows.yml` builds and tests the VST3 and the standalone app. It never runs by itself: open the
repository's *Actions* tab, choose *Windows build*, then *Run workflow*. The finished files are attached to the run.

## Archive

`cpack -C Release` in the build folder makes a ZIP with the plugin, the application and the manuals.

## Options

| Option | Default | Purpose |
|---|---|---|
| `MM_BUILD_PLUGIN`, `MM_BUILD_TESTS`, `MM_BUILD_TOOLS` | ON | Choose what to build |
| `MM_PRODUCT_NAME` and the identity options beside it | | Rename the instrument in one place |
| `MM_WARNINGS_AS_ERRORS` | OFF | On in the Windows workflow |
| `MM_SANITIZE` | empty | `address,undefined` or `thread` |
| `MM_LINUX_MINIMAL_DEPS` | OFF | For machines without audio libraries. The standalone app is then silent |
