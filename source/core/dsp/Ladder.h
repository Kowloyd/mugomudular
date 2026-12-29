#pragma once

#include "dsp/Saturator.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mm
{

/** Nonlinear four-stage transistor ladder, 904A style.

    Each stage follows dv/dt = w (sat(previous) - sat(v)), with the last stage fed back to
    the input through k. Integration is trapezoidal, and the implicit loop is solved per sample
    by Newton's method, so there is no unit delay in the feedback path to detune the filter.
    The linear loop starts to oscillate at k = 4, at the cutoff frequency. */
class LadderLowPass
{
public:
    void reset() noexcept { state_.fill (0.0); v_.fill (0.0); before_.fill (0.0); }

    /** @param g  tan (pi * cutoff / sampleRate)
        @param k  feedback, 0 and up */
    double process (double in, double g, double k) noexcept
    {
        // Start where the stages are heading. That is close enough for a single step most of the time.
        for (std::size_t i = 0; i < 4; ++i)
        {
            const auto now = v_[i];
            v_[i] += std::clamp (now - before_[i], -kMaxStep, kMaxStep);
            before_[i] = now;
        }

        for (int iteration = 0; iteration < kMaxIterations; ++iteration)
        {
            const auto tu = saturate (in - k * v_[3]);
            const std::array<double, 4> t { saturate (v_[0]), saturate (v_[1]), saturate (v_[2]), saturate (v_[3]) };
            const std::array<double, 4> slope { 1.0 - t[0] * t[0], 1.0 - t[1] * t[1], 1.0 - t[2] * t[2], 1.0 - t[3] * t[3] };

            // Newton step. The Jacobian is bidiagonal plus one corner term from the feedback,
            // so every unknown is written as a + b * x3 and the system collapses to one division.
            auto inverse = 1.0 / (1.0 + g * slope[0]);
            auto a       = (state_[0] + g * (tu - t[0]) - v_[0]) * inverse;
            auto b       = -g * k * (1.0 - tu * tu) * inverse;
            const auto a0 = a, b0 = b;

            inverse = 1.0 / (1.0 + g * slope[1]);
            a       = (state_[1] + g * (t[0] - t[1]) - v_[1] + g * slope[0] * a) * inverse;
            b       = g * slope[0] * b * inverse;
            const auto a1 = a, b1 = b;

            inverse = 1.0 / (1.0 + g * slope[2]);
            a       = (state_[2] + g * (t[1] - t[2]) - v_[2] + g * slope[1] * a) * inverse;
            b       = g * slope[1] * b * inverse;

            const auto x3 = (state_[3] + g * (t[2] - t[3]) - v_[3] + g * slope[2] * a)
                          / (1.0 + g * slope[3] - g * slope[2] * b);
            const std::array<double, 4> x { a0 + b0 * x3, a1 + b1 * x3, a + b * x3, x3 };

            double largest = 0.0;
            for (std::size_t i = 0; i < 4; ++i)
            {
                v_[i] += std::clamp (x[i], -kMaxStep, kMaxStep);
                largest = std::max (largest, std::abs (x[i]));
            }
            if (largest < kTolerance)
                break;
        }

        for (std::size_t i = 0; i < 4; ++i)
            state_[i] = std::clamp (2.0 * v_[i] - state_[i], -kMaxState, kMaxState);

        return v_[3];
    }

private:
    static constexpr int kMaxIterations  = 8;
    /** Size of the last Newton step, not of the error: convergence is close to quadratic,
        so what remains after a step this small is below -140 dB. */
    static constexpr double kTolerance   = 2.0e-4;
    static constexpr double kMaxStep     = 2.0;
    static constexpr double kMaxState    = 16.0;

    std::array<double, 4> state_ {}, v_ {}, before_ {};
};

/** Four cascaded high-pass stages, 904B style: 24 dB/octave and, like the original, no resonance. */
class LadderHighPass
{
public:
    void reset() noexcept { state_.fill (0.0); }

    double process (double x, double g) noexcept
    {
        const auto gain = g / (1.0 + g);
        for (auto& s : state_)
        {
            const auto v   = (x - s) * gain;
            const auto low = v + s;
            s              = low + v;
            x -= low;
        }
        return x;
    }

private:
    std::array<double, 4> state_ {};
};

} // namespace mm
