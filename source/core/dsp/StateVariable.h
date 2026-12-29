#pragma once

namespace mm
{

/** Linear two-pole state-variable filter, trapezoidal, stable under audio-rate modulation. */
class StateVariable
{
public:
    struct Result { double low, band, high; }; ///< band has unity gain at the centre

    void reset() noexcept { s1_ = s2_ = 0.0; }

    /** @param g        tan (pi * cutoff / sampleRate)
        @param damping  1 / Q */
    Result process (double in, double g, double damping) noexcept
    {
        const auto a1 = 1.0 / (1.0 + g * (g + damping));
        const auto a2 = g * a1;
        const auto v3 = in - s2_;
        const auto v1 = a1 * s1_ + a2 * v3;
        const auto v2 = s2_ + a2 * s1_ + g * a2 * v3;
        s1_ = 2.0 * v1 - s1_;
        s2_ = 2.0 * v2 - s2_;
        return { v2, damping * v1, in - damping * v1 - v2 };
    }

private:
    double s1_ = 0.0, s2_ = 0.0;
};

} // namespace mm
