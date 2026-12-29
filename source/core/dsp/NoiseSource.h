#pragma once

#include "base/Random.h"

#include <array>

namespace mm
{

/** White and pink noise. Loudness and colour do not depend on the sample rate, and the same
    seed always gives the same sequence. */
class NoiseSource
{
public:
    void prepare (double sampleRate, std::uint64_t seed) noexcept;
    void reset() noexcept { restart (seed_); }
    void restart (std::uint64_t seed) noexcept;

    struct Sample { double white, pink; };
    Sample next() noexcept;

private:
    /** One pole-zero pair. Six of them, spaced two octaves apart, approximate -3 dB/octave. */
    struct Shelf { double b0 = 1.0, b1 = 0.0, a1 = 0.0, x = 0.0, y = 0.0; };

    Random random_;
    std::uint64_t seed_ = 1;
    std::array<Shelf, 6> shelves_ {};
    double whiteGain_ = 1.0, pinkGain_ = 1.0;
};

} // namespace mm
