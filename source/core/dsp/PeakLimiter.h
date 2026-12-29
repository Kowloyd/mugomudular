#pragma once

#include <algorithm>
#include <cmath>

namespace mm
{

/** Keeps a stereo signal below a ceiling by turning it down, not by cutting it off, and without delay. Below the
    ceiling the sound passes untouched. The gain falls at once, waits for longer than a wave of the lowest bass
    lasts, and then recovers slowly, so that it does not follow the waveform itself. */
class PeakLimiter
{
public:
    static constexpr double kCeiling = 0.891; // -1 dBFS

    void prepare (double sampleRate) noexcept
    {
        hold_    = static_cast<int> (0.040 * sampleRate);
        recover_ = -std::expm1 (-1.0 / (0.150 * sampleRate));
        reset();
    }

    void reset() noexcept { gain_ = 1.0; waiting_ = 0; }

    void process (double& left, double& right) noexcept
    {
        const auto peak   = std::max (std::abs (left), std::abs (right));
        const auto wanted = peak > kCeiling ? kCeiling / peak : 1.0;
        if (wanted < 1.0 && wanted <= 1.03 * gain_)
        {
            // Peaks that are nearly as high keep it waiting, or it would breathe under a steady tone.
            gain_    = std::min (gain_, wanted);
            waiting_ = hold_;
        }
        else if (waiting_ > 0)
            --waiting_;
        else if ((gain_ += recover_ * (1.0 - gain_)) > 0.99999)
            gain_ = 1.0;

        if (gain_ < 1.0)
        {
            const auto g = std::min (gain_, wanted);
            left *= g;
            right *= g;
        }
    }

    [[nodiscard]] double gain() const noexcept { return gain_; }

private:
    double gain_ = 1.0, recover_ = 0.001;
    int hold_ = 0, waiting_ = 0;
};

} // namespace mm
