#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "dsp/VcoCore.h"

#include <iomanip>

using namespace mm;

namespace
{
    constexpr std::size_t kFft = 1u << 15;

    std::vector<double> steadyWave (VcoCore::Wave wave, double increment, double width, std::size_t length = kFft)
    {
        VcoCore core;
        const auto total = length + 64; // skip the kernel's start-up
        std::vector<double> inc (total, increment), widths (total, width), out (total);
        VcoCore::Outputs outputs {};
        outputs[wave] = out.data();
        core.process (inc.data(), widths.data(), outputs, static_cast<int> (total));
        return { out.end() - static_cast<std::ptrdiff_t> (length), out.end() };
    }

    /** The loudest component below `limit` (cycles/sample) that is not a harmonic, in dB
        relative to the fundamental. `bin` is odd, so no alias can hide on a harmonic. */
    double worstAliasDb (const std::vector<double>& power, std::size_t bin, double limit)
    {
        double worst = 0.0;
        for (std::size_t i = 1; i < static_cast<std::size_t> (limit * kFft); ++i)
            if (i % bin != 0)
                worst = std::max (worst, power[i]);
        return 10.0 * std::log10 (worst / power[bin] + 1e-30);
    }

    /** Fourier amplitude of harmonic h of the ideal waveform. */
    double idealHarmonic (VcoCore::Wave wave, int h, double width)
    {
        const double n = h;
        switch (wave)
        {
            case VcoCore::saw:      return 2.0 / (kPi * n);
            case VcoCore::triangle: return h % 2 == 1 ? 8.0 / (kPi * kPi * n * n) : 0.0;
            case VcoCore::pulse:    return 4.0 / (kPi * n) * std::abs (std::sin (kPi * n * width));
            case VcoCore::sine:     return h == 1 ? 1.0 : 0.0;
            case VcoCore::numWaves: break;
        }
        return 0.0;
    }

    constexpr const char* kNames[] { "saw", "triangle", "pulse", "sine" };
}

MM_TEST ("Oscillator", "aliasing below 0.42 fs stays under -75 dB for all waveforms")
{
    // Bin 75 at 44.1 kHz is about 101 Hz; bin 3001 is about 4.04 kHz, above the top piano key.
    for (const auto bin : { std::size_t { 75 }, std::size_t { 651 }, std::size_t { 1555 }, std::size_t { 3001 } })
        for (std::size_t w = 0; w < VcoCore::numWaves; ++w)
        {
            const auto wave  = static_cast<VcoCore::Wave> (w);
            const auto power = mmtest::powerSpectrum (steadyWave (wave, static_cast<double> (bin) / kFft, 0.3));
            const auto alias = worstAliasDb (power, bin, 0.42);
            std::cout << "    " << std::setw (8) << kNames[w] << " at " << std::setw (6) << std::fixed << std::setprecision (0)
                      << static_cast<double> (bin) / kFft * 44100.0 << " Hz (44.1k): worst alias "
                      << std::setprecision (1) << alias << " dB\n";
            CHECK (alias < -75.0);
        }
}

MM_TEST ("Oscillator", "harmonics match the ideal Fourier series within 0.05 dB up to 0.40 fs")
{
    constexpr std::size_t bin = 331;
    for (std::size_t w = 0; w < VcoCore::numWaves; ++w)
    {
        const auto wave  = static_cast<VcoCore::Wave> (w);
        const auto power = mmtest::powerSpectrum (steadyWave (wave, static_cast<double> (bin) / kFft, 0.3));
        for (int h = 1; static_cast<double> (h) * bin / kFft < 0.40; ++h)
        {
            const auto ideal = idealHarmonic (wave, h, 0.3);
            const auto real  = std::sqrt (power[static_cast<std::size_t> (h) * bin]);
            if (ideal > 1e-3)
                CHECK_NEAR (gainToDecibels (real / ideal), 0.0, 0.05);
            else
                CHECK (real < 1.2e-3);
        }
    }
}

MM_TEST ("Oscillator", "output carries no DC at any pulse width")
{
    for (const auto width : { 0.03, 0.1, 0.5, 0.8, 0.97 })
    {
        const auto x = steadyWave (VcoCore::pulse, 101.0 / kFft, width);
        double mean = 0.0;
        for (const auto v : x)
            mean += v / kFft;
        CHECK_NEAR (mean, 0.0, 1e-4);
    }
}

MM_TEST ("Oscillator", "pulse stays bounded under fast width and pitch sweeps")
{
    VcoCore core;
    constexpr std::size_t length = 200000;
    std::vector<double> inc (length), width (length), saw (length), tri (length), pulse (length), sine (length);
    for (std::size_t i = 0; i < length; ++i)
    {
        const auto t = static_cast<double> (i);
        inc[i]   = 0.24 * (1.0 + std::sin (t * 0.0371));            // through zero to beyond the clamp
        width[i] = 0.5 + 0.6 * std::sin (t * 0.213);                // beyond both clamps
    }
    core.process (inc.data(), width.data(), { saw.data(), tri.data(), pulse.data(), sine.data() }, static_cast<int> (length));

    double worst = 0.0;
    for (std::size_t i = 0; i < length; ++i)
        for (const auto v : { saw[i], tri[i], pulse[i], sine[i] })
            worst = std::max (worst, std::isfinite (v) ? std::abs (v) : 1e9);
    CHECK (worst < 4.0);
}

MM_TEST ("Oscillator", "an output joining later matches one that ran from the start")
{
    VcoCore a, b;
    constexpr int length = 512;
    std::vector<double> inc (length, 0.0123), width (length, 0.3), outA (length), outB (length), scratch (length);
    VcoCore::Outputs always {}, other {};
    always[VcoCore::pulse] = outA.data();
    other[VcoCore::sine]   = scratch.data();

    a.process (inc.data(), width.data(), always, length);
    b.process (inc.data(), width.data(), other, length);
    a.process (inc.data(), width.data(), always, length);
    other[VcoCore::pulse] = outB.data();
    b.process (inc.data(), width.data(), other, length);

    for (std::size_t i = 64; i < outA.size(); ++i)
        CHECK_NEAR (outA[i], outB[i], 1e-12);
}
