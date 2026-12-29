#include "params/ParameterSpec.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <locale>
#include <sstream>

namespace mm
{

float sanitise (const ParameterSpec& spec, float plain) noexcept
{
    if (std::isnan (plain))
        return spec.def;

    const auto clamped = std::clamp (plain, spec.min, spec.max);
    return spec.isStepped() ? std::round (clamped) : clamped;
}

float toNormalised (const ParameterSpec& spec, float plain) noexcept
{
    const auto clean = sanitise (spec, plain);
    if (spec.scale == ParamScale::logarithmic)
        return std::log (clean / spec.min) / std::log (spec.max / spec.min);

    const auto linear = (clean - spec.min) / (spec.max - spec.min);
    return spec.scale == ParamScale::power ? std::pow (linear, 1.0f / spec.curve) : linear;
}

float fromNormalised (const ParameterSpec& spec, float normalised) noexcept
{
    if (std::isnan (normalised))
        return spec.def;

    const auto n = std::clamp (normalised, 0.0f, 1.0f);
    if (spec.scale == ParamScale::logarithmic)
        return sanitise (spec, spec.min * std::pow (spec.max / spec.min, n));

    const auto shaped = spec.scale == ParamScale::power ? std::pow (n, spec.curve) : n;
    return sanitise (spec, spec.min + (spec.max - spec.min) * shaped);
}

std::string toText (const ParameterSpec& spec, float plain)
{
    const auto value = sanitise (spec, plain);

    if (spec.scale == ParamScale::choice)
    {
        const auto index = static_cast<std::size_t> (value);
        return index < spec.choices.size() ? std::string (spec.choices[index]) : std::string();
    }

    // The classic locale keeps "." as the decimal point whatever the host has set.
    std::ostringstream text;
    text.imbue (std::locale::classic());
    text.setf (std::ios::fixed);
    text.precision (spec.isStepped() ? 0 : spec.decimals);
    text << value;

    if (! spec.unit.empty())
        text << ' ' << spec.unit;

    return text.str();
}

namespace
{
    bool equalsIgnoringCase (std::string_view a, std::string_view b) noexcept
    {
        return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (char x, char y)
        {
            return std::tolower (static_cast<unsigned char> (x)) == std::tolower (static_cast<unsigned char> (y));
        });
    }

    std::string_view trim (std::string_view s) noexcept
    {
        const auto first = s.find_first_not_of (" \t\r\n");
        if (first == std::string_view::npos)
            return {};
        return s.substr (first, s.find_last_not_of (" \t\r\n") - first + 1);
    }
}

float fromText (const ParameterSpec& spec, std::string_view text)
{
    const auto trimmed = trim (text);

    for (std::size_t i = 0; i < spec.choices.size(); ++i)
        if (equalsIgnoringCase (trimmed, spec.choices[i]))
            return static_cast<float> (i);

    std::istringstream stream { std::string (trimmed) };
    stream.imbue (std::locale::classic());
    float value = 0.0f;

    return stream >> value ? sanitise (spec, value) : spec.def;
}

} // namespace mm
