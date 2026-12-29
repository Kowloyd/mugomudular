#pragma once

#include <cmath>

namespace mm
{

/** One-pole smoother advanced once per sample, so its output does not depend on
    how the host divides time into blocks. */
class Smoother
{
public:
    void prepare (double sampleRate, double timeConstantSeconds) noexcept
    {
        sampleRate_ = sampleRate;
        seconds_    = -1.0; // force the coefficient to be recomputed for the new rate
        setTimeConstant (timeConstantSeconds);
    }

    /** Zero means "jump immediately". */
    void setTimeConstant (double seconds) noexcept
    {
        if (seconds == seconds_)
            return;
        seconds_ = seconds;
        coeff_   = seconds > 0.0 ? -std::expm1 (-1.0 / (seconds * sampleRate_)) : 1.0;
    }

    void setTarget (double target) noexcept { target_ = target; }
    void snapTo (double value) noexcept { target_ = value_ = value; }

    double next() noexcept
    {
        if (value_ == target_)
            return value_;

        const auto delta = target_ - value_;

        // Land exactly on the target instead of crawling towards it for ever.
        if (std::abs (delta) < kSettled)
            value_ = target_;
        else
            value_ += coeff_ * delta;

        return value_;
    }

    [[nodiscard]] double value() const noexcept { return value_; }
    [[nodiscard]] double target() const noexcept { return target_; }
    [[nodiscard]] bool isSettled() const noexcept { return value_ == target_; }

private:
    static constexpr double kSettled = 1.0e-9;

    double sampleRate_ = 44100.0;
    double seconds_    = -1.0;
    double coeff_      = 1.0;
    double value_      = 0.0;
    double target_     = 0.0;
};

} // namespace mm
