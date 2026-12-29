#pragma once

#include <cmath>

namespace mm
{

/** Rational approximation of tanh, within 0.0007 everywhere, reaching exactly +/-1 at
    +/-kSaturationLimit. Its slope is close enough to 1 - y^2 for a Newton solver. */
inline constexpr double kSaturationLimit = 3.6467;

[[nodiscard]] inline double saturate (double x) noexcept
{
    if (x >= kSaturationLimit)
        return 1.0;
    if (x <= -kSaturationLimit)
        return -1.0;
    const auto s = x * x;
    return x * (945.0 + s * (105.0 + s)) / (945.0 + s * (420.0 + 15.0 * s));
}

} // namespace mm
