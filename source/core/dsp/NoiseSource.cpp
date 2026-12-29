#include "dsp/NoiseSource.h"

#include "base/Math.h"

#include <complex>

namespace mm
{

void NoiseSource::prepare (double sampleRate, std::uint64_t seed) noexcept
{
    seed_ = seed;

    // Constant power per hertz, whatever the rate.
    whiteGain_ = 0.7 * std::sqrt (sampleRate / 48000.0);

    double pole = 10.0;
    for (auto& s : shelves_)
    {
        // The pole is mapped with exp(-wT); the zero is then solved so that the magnitude equals the
        // analogue one at a second frequency. Neither the bilinear transform (null at Nyquist) nor
        // plain exp(-wT) for both keeps the slope right in the top octave at 44.1 kHz.
        const auto p     = std::exp (-kTwoPi * pole / sampleRate);
        const auto hz    = std::min (4.0 * pole, 15000.0);
        const auto c     = std::cos (kTwoPi * hz / sampleRate);
        const auto ratio = hz / pole;
        const auto wanted = (1.0 + 0.25 * ratio * ratio) / (1.0 + ratio * ratio);
        const auto m     = wanted * (1.0 - 2.0 * p * c + p * p) / ((1.0 - p) * (1.0 - p)); // zero's power gain re DC
        const auto root  = std::sqrt (std::max (0.0, (2.0 * m - c - 1.0) * (1.0 - c)));
        const auto z     = std::abs (m - 1.0) < 1.0e-9 ? 0.0 : (m - c - root) / (m - 1.0);
        s.b0 = (1.0 - p) / (1.0 - z); // unity gain at DC
        s.b1 = -z * s.b0;
        s.a1 = -p;
        pole *= 4.0;
    }

    // Match the audible power of white noise: average |H|^2 from 20 Hz to 20 kHz.
    double power = 0.0;
    constexpr int points = 2000;
    for (int i = 0; i < points; ++i)
    {
        const auto w = kTwoPi * (20.0 + 19980.0 * (i + 0.5) / points) / sampleRate;
        const auto zInverse = std::polar (1.0, -w);
        std::complex<double> h = 1.0;
        for (const auto& s : shelves_)
            h *= (s.b0 + s.b1 * zInverse) / (1.0 + s.a1 * zInverse);
        power += std::norm (h) / points;
    }
    pinkGain_ = 1.0 / std::sqrt (power);
    reset();
}

void NoiseSource::restart (std::uint64_t seed) noexcept
{
    random_.seed (seed);
    for (auto& s : shelves_)
        s.x = s.y = 0.0;
}

NoiseSource::Sample NoiseSource::next() noexcept
{
    const auto white = random_.bipolar() * whiteGain_;
    auto pink        = white;
    for (auto& s : shelves_)
    {
        const auto y = s.b0 * pink + s.b1 * s.x - s.a1 * s.y;
        s.x  = pink;
        s.y  = y;
        pink = y;
    }
    return { white, pink * pinkGain_ };
}

} // namespace mm
