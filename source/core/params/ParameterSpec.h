#pragma once

#include <span>
#include <string>
#include <string_view>

namespace mm
{

enum class ParamScale
{
    linear,
    power,    ///< plain = min + (max - min) * n^curve. Allows min == 0 (times, for example).
    logarithmic, ///< equal ratios per turn; min must be above 0 (frequencies)
    choice,   ///< integer index into ParameterSpec::choices
    integer
};

/** Static description of one parameter. This is the only place a parameter's
    range, default, unit or scaling is defined; host, GUI, presets and engine
    all derive from it. */
struct ParameterSpec
{
    std::string_view id;            ///< Stable forever: written into DAW projects and presets.
    std::string_view name;
    std::string_view unit;
    float min = 0.0f;
    float max = 1.0f;
    float def = 0.0f;
    ParamScale scale = ParamScale::linear;
    float curve = 1.0f;             ///< Exponent, ParamScale::power only.
    int decimals = 2;
    bool automatable = true;
    int versionAdded = 1;           ///< Release in which the ID first appeared (AU parameter ordering).
    std::span<const std::string_view> choices {};

    [[nodiscard]] constexpr bool isStepped() const noexcept
    {
        return scale == ParamScale::choice || scale == ParamScale::integer;
    }
};

/** Clamps to range, rounds stepped parameters, and maps NaN to the default. */
[[nodiscard]] float sanitise (const ParameterSpec&, float plain) noexcept;

[[nodiscard]] float toNormalised (const ParameterSpec&, float plain) noexcept;
[[nodiscard]] float fromNormalised (const ParameterSpec&, float normalised) noexcept;

/** Display text including the unit, e.g. "-12.0 dB". */
[[nodiscard]] std::string toText (const ParameterSpec&, float plain);

/** Accepts what toText() produces, a bare number, or a choice name.
    Unparseable text returns the parameter's default. */
[[nodiscard]] float fromText (const ParameterSpec&, std::string_view text);

} // namespace mm
