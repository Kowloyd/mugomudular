#pragma once

#include "presets/Preset.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mm
{

enum class PatchKind : std::size_t { bass, lead, pad, drone, sequence, experimental };
inline constexpr std::array<std::string_view, 6> kPatchKinds { "Bass", "Lead", "Pad", "Drone", "Sequence", "Experimental" };

/** Invents a sound of the wanted kind. It chooses a fitting foundation and adds the more ideas, modules and cables
    the higher the `complexity` (0..1) is. Then it plays the result to itself, sets the volume by what it measures and
    starts over if that is silent or unsteady. The sound is an ordinary preset, to be played, changed and saved.

    Equal arguments give equal sounds. Takes some tenths of a second and allocates: never on the audio thread.
    @param problems  for the tests: lines of its own that it could not read */
[[nodiscard]] Preset generatePreset (PatchKind, double complexity, std::uint64_t seed, std::vector<std::string>* problems = nullptr);

} // namespace mm
