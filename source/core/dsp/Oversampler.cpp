#include "dsp/Oversampler.h"

#include "base/Math.h"

namespace mm
{

/** Elliptic half-band design by elliptic nome, after Valenzuela and Constantinides,
    "Digital signal processing schemes for efficient interpolation and decimation" (1983). */
template <std::size_t NumCoeffs>
HalfBand<NumCoeffs>::HalfBand (double transition)
{
    const auto t  = std::tan ((1.0 - 2.0 * transition) * kPi / 4.0);
    const auto k  = t * t;
    const auto r  = std::pow (1.0 - k * k, 0.25);
    const auto e  = 0.5 * (1.0 - r) / (1.0 + r);
    const auto e4 = e * e * e * e;
    const auto q  = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
    const auto order = static_cast<double> (2 * NumCoeffs + 1);

    for (std::size_t i = 0; i < NumCoeffs; ++i)
    {
        const auto angle = static_cast<double> (i + 1) * kPi / order;
        double numerator = 0.0, denominator = 0.5;

        for (int m = 0; m < 12; ++m)
        {
            const double sign = m % 2 == 0 ? 1.0 : -1.0;
            numerator += sign * std::pow (q, m * (m + 1)) * std::sin ((2 * m + 1) * angle);
            if (m > 0)
                denominator += sign * std::pow (q, m * m) * std::cos (2 * m * angle);
        }

        const auto w  = std::pow (q, 0.25) * numerator / denominator;
        const auto ww = w * w;
        const auto x  = std::sqrt ((1.0 - ww * k) * (1.0 - ww / k)) / (1.0 + ww);
        coeffs_[i]    = (1.0 - x) / (1.0 + x);
    }
}

template class HalfBand<10>;
template class HalfBand<6>;
template class HalfBand<5>;

// Pass-band edge 20 kHz at 44.1 kHz for the first stage; later stages have far more room.
Oversampler::Oversampler() : first_ (0.0232), second_ (0.136), third_ (0.193) {}

void Oversampler::reset() noexcept
{
    first_.reset();
    second_.reset();
    third_.reset();
}

void Oversampler::setFactor (int factor) noexcept
{
    const int stages = factor >= 8 ? 3 : factor >= 4 ? 2 : factor >= 2 ? 1 : 0;
    if (stages != stages_)
    {
        stages_ = stages;
        reset();
    }
}

void Oversampler::up (double in, Frame& f) noexcept
{
    f[0] = in;
    if (stages_ == 0)
        return;

    double a, b;
    first_.up (in, a, b);
    if (stages_ == 1)
    {
        f[0] = a;
        f[1] = b;
        return;
    }

    Frame four {};
    second_.up (a, four[0], four[1]);
    second_.up (b, four[2], four[3]);
    if (stages_ == 2)
    {
        std::copy_n (four.begin(), 4, f.begin());
        return;
    }

    for (std::size_t i = 0; i < 4; ++i)
        third_.up (four[i], f[2 * i], f[2 * i + 1]);
}

double Oversampler::down (Frame& f) noexcept
{
    if (stages_ == 3)
        for (std::size_t i = 0; i < 4; ++i)
            f[i] = third_.down (f[2 * i], f[2 * i + 1]);
    if (stages_ >= 2)
        for (std::size_t i = 0; i < 2; ++i)
            f[i] = second_.down (f[2 * i], f[2 * i + 1]);
    return stages_ >= 1 ? first_.down (f[0], f[1]) : f[0];
}

} // namespace mm
