#pragma once

#include <bit>
#include <cstdint>

namespace mm
{

/** 2^x, relative error below 1e-9 (a millionth of a cent) for |x| < 1000. Much cheaper than
    std::exp2 and identical on every platform. */
[[nodiscard]] inline double fastExp2 (double x) noexcept
{
    const auto shifted = x + 0.5;
    auto whole = static_cast<std::int64_t> (shifted);
    whole -= static_cast<double> (whole) > shifted ? 1 : 0; // floor
    const auto f = (x - static_cast<double> (whole)) * 0.693147180559945309; // within +/-0.347

    const auto fraction = 1.0 + f * (1.0 + f * (1.0 / 2 + f * (1.0 / 6 + f * (1.0 / 24 + f * (1.0 / 120
                        + f * (1.0 / 720 + f * (1.0 / 5040 + f * (1.0 / 40320))))))));
    return fraction * std::bit_cast<double> (static_cast<std::uint64_t> (whole + 1023) << 52);
}

/** tan(x) for 0 <= x <= 0.45 pi, for filter coefficients. Relative error below 1e-4 at the
    top of the range and below 1e-9 up to pi/4. */
[[nodiscard]] inline double fastTan (double x) noexcept
{
    const auto s = x * x;
    return x * (135135.0 - s * (17325.0 - s * (378.0 - s))) / (135135.0 - s * (62370.0 - s * (3150.0 - 28.0 * s)));
}

} // namespace mm
