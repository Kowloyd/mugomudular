#include "dsp/BlepTable.h"

#include "base/Math.h"

#include <vector>

namespace mm
{

namespace
{
    double besselI0 (double x) noexcept
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 64; ++k)
        {
            const auto f = x / (2.0 * k);
            term *= f * f;
            sum += term;
            if (term < sum * 1.0e-17)
                break;
        }
        return sum;
    }
}

const BlepTable& BlepTable::get()
{
    static const BlepTable table;
    return table;
}

BlepTable::BlepTable()
{
    constexpr double kaiserBeta = 7.857;  // about 80 dB stop-band
    constexpr double halfSpan   = kTaps / 2.0;
    constexpr int subSteps      = 8;      // integration steps per table phase
    constexpr int stepsPerTap   = kPhases * subSteps;
    constexpr int totalSteps    = kTaps * stepsPerTap;
    constexpr double dt         = 1.0 / stepsPerTap;

    const auto kernel = [&] (double t)
    {
        const auto r = t / halfSpan;
        if (std::abs (r) >= 1.0)
            return 0.0;
        const auto window = besselI0 (kaiserBeta * std::sqrt (1.0 - r * r)) / besselI0 (kaiserBeta);
        const auto x      = kPi * t;
        return window * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x);
    };

    // First integral (step) then second integral (ramp), trapezoidal rule.
    std::vector<double> step (static_cast<std::size_t> (totalSteps) + 1, 0.0);
    std::vector<double> ramp (step.size(), 0.0);

    double previous = kernel (-halfSpan);
    for (std::size_t i = 1; i < step.size(); ++i)
    {
        const auto current = kernel (-halfSpan + static_cast<double> (i) * dt);
        step[i]  = step[i - 1] + 0.5 * dt * (previous + current);
        previous = current;
    }

    const auto normalise = 1.0 / step.back();
    for (auto& s : step)
        s *= normalise;

    for (std::size_t i = 1; i < ramp.size(); ++i)
        ramp[i] = ramp[i - 1] + 0.5 * dt * (step[i - 1] + step[i]);

    for (std::size_t phase = 0; phase < step_.size(); ++phase)
    {
        for (std::size_t k = 0; k < step_[phase].size(); ++k)
        {
            // Time after the event: t = (k - kLatency) + phase / kPhases.
            const auto index  = k * static_cast<std::size_t> (stepsPerTap) + phase * static_cast<std::size_t> (subSteps);
            const auto t      = static_cast<double> (index) * dt - halfSpan;
            const bool passed = k >= static_cast<std::size_t> (kLatency);

            step_[phase][k] = step[index] - (passed ? 1.0 : 0.0);
            ramp_[phase][k] = ramp[index] - (passed ? t : 0.0);
        }
    }
}

} // namespace mm
