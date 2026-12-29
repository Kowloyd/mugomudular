#pragma once

#include "params/Parameters.h"

#include <algorithm>
#include <array>

namespace mm
{

/** What the eight macros move. Moving a macro leaves the knobs where they are: it adds to them, so that
    a preset with all macros at zero sounds exactly as its knobs say. */
struct MacroMap
{
    struct Route
    {
        std::size_t macro = 0;
        ParamId target    = ParamId::filterCutoff;
        float amount      = 0.0f; ///< share of the target's knob travel, -1..1, that a full macro adds
        friend bool operator== (const Route&, const Route&) = default;
    };

    static constexpr std::size_t kMaxRoutes = 48;
    std::array<Route, kMaxRoutes> routes {};
    std::size_t count = 0;

    /** Returns false if there is no room or the target may not be moved. */
    bool add (std::size_t macro, ParamId target, float amount) noexcept;

    /** Writes `base` with all macros applied to `result`. No allocation. */
    void apply (const std::array<float, kNumParams>& base, std::array<float, kNumParams>& result) const noexcept;

    friend bool operator== (const MacroMap& a, const MacroMap& b) noexcept
    {
        return a.count == b.count && std::equal (a.routes.begin(), a.routes.begin() + static_cast<std::ptrdiff_t> (a.count), b.routes.begin());
    }
};

} // namespace mm
