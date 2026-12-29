#pragma once

#include "graph/Patch.h"
#include "params/MacroMap.h"
#include "sequencer/Sequence.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace mm
{

/** One complete sound: knobs, patch, patterns and macros, with what a person wants to know about it. */
struct Preset
{
    std::string name = "Init", category, author, description;
    std::vector<std::string> tags;

    std::array<float, kNumParams> values; ///< plain values
    std::array<std::string, kNumMacros> macroNames;
    MacroMap macros;
    Patch patch = Patch::classic();
    Sequence sequence;

    /** The panel's defaults with the usual eight macros. */
    Preset();

    /** Whether it sounds the same; names, texts and settings that belong to the studio do not count,
        nor do differences as small as the rounding of a host. */
    [[nodiscard]] bool soundsLike (const Preset&) const;
};

/** Gives macros without a name the usual jobs that no other macro has yet. */
void fillMacros (Preset&);

/** Versioned plain text, for files and projects alike. Contains every value, so that a sound does not change
    if a default does. */
[[nodiscard]] std::string toText (const Preset&);

/** Reads toText() output. What it does not know is skipped and reported; a newer or damaged file still gives
    the part that can be understood. Returns false, changing nothing, if the text is not a preset at all. */
bool fromText (std::string_view text, Preset&, std::vector<std::string>& problems);

/** The sound at `position` (0..1) on the way from one preset to the other. Knobs travel along their scales, cables
    fade, and switches change over half way. At 0 and 1 the result sounds exactly like the presets themselves. */
[[nodiscard]] Preset morph (const Preset& a, const Preset& b, float position);

} // namespace mm
