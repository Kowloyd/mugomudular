#pragma once

#include <array>
#include <string_view>

namespace mm
{

/** Musical durations, shared by everything that follows the tempo. The names are parameter choices. */
inline constexpr std::array<std::string_view, 13> kNoteLengthNames
    { "4 Bars", "2 Bars", "1 Bar", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4 D", "1/8 D", "1/4 T", "1/8 T", "1/16 T" };

inline constexpr std::array<double, kNoteLengthNames.size()> kNoteLengthBeats
    { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0 };

[[nodiscard]] constexpr double noteLengthHz (std::size_t index, double beatsPerMinute) noexcept
{
    return beatsPerMinute / 60.0 / kNoteLengthBeats[index];
}

} // namespace mm
