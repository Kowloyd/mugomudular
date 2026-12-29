#pragma once

#include <cstdint>

namespace mm
{

/** Small deterministic generator (SplitMix64). The same seed always gives the same sequence. */
class Random
{
public:
    explicit constexpr Random (std::uint64_t seed = 1) noexcept : state_ (seed) {}

    constexpr void seed (std::uint64_t value) noexcept { state_ = value; }

    constexpr std::uint64_t next() noexcept
    {
        state_ += 0x9e3779b97f4a7c15ull;
        auto z = state_;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    /** Uniform in [0, 1). */
    constexpr double unipolar() noexcept { return static_cast<double> (next() >> 11) * 0x1.0p-53; }

    /** Uniform in [-1, 1). */
    constexpr double bipolar() noexcept { return 2.0 * unipolar() - 1.0; }

private:
    std::uint64_t state_;
};

} // namespace mm
