#pragma once

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace mm
{

/** Levels of a piece of sound by frequency, for drawing. A sine at full scale reads 0 dB. */
class Spectrum
{
public:
    static constexpr std::size_t kSize = 4096, kBins = kSize / 2 + 1;

    Spectrum() : work_ (kSize), window_ (kSize)
    {
        for (std::size_t i = 0; i < kSize; ++i)
            window_[i] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (kSize));
    }

    /** @param samples  kSize of them
        @param decibels kBins of them, not below -160 */
    void analyse (std::span<const float> samples, std::span<float> decibels)
    {
        for (std::size_t i = 0, reversed = 0; i < kSize; ++i)
        {
            work_[reversed] = window_[i] * static_cast<double> (samples[i]);
            // Add one to a number whose bits are written backwards.
            auto bit = kSize >> 1;
            for (; reversed & bit; bit >>= 1)
                reversed ^= bit;
            reversed |= bit;
        }
        for (std::size_t half = 1; half < kSize; half *= 2)
        {
            const auto step = std::polar (1.0, -std::numbers::pi / static_cast<double> (half));
            std::complex<double> turn = 1.0;
            for (std::size_t k = 0; k < half; ++k, turn *= step)
                for (std::size_t i = k; i < kSize; i += 2 * half)
                {
                    const auto t     = turn * work_[i + half];
                    work_[i + half]  = work_[i] - t;
                    work_[i]        += t;
                }
        }
        for (std::size_t b = 0; b < kBins; ++b)
            // The window halves the level, and half of it is at the negative frequency.
            decibels[b] = static_cast<float> (20.0 * std::log10 (std::abs (work_[b]) * 4.0 / static_cast<double> (kSize) + 1.0e-8));
    }

private:
    std::vector<std::complex<double>> work_;
    std::vector<double> window_;
};

} // namespace mm
