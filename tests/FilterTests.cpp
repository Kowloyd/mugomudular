#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "dsp/NoiseSource.h"
#include "modules/FilterBankModule.h"
#include "modules/LadderFilterModule.h"
#include "modules/MultimodeFilterModule.h"

#include <iomanip>

using namespace mm;

namespace
{
    /** Runs a mono-in, mono-out module whose audio input is port 0. */
    template <typename ModuleType>
    std::vector<double> run (ModuleType& module, const std::vector<double>& in, const double* pitch = nullptr)
    {
        std::vector<double> out (in.size());
        std::vector<double> pitchCv (static_cast<std::size_t> (kMaxModuleFrames), pitch != nullptr ? *pitch : 0.0);
        for (std::size_t at = 0; at < in.size(); at += static_cast<std::size_t> (kMaxModuleFrames))
        {
            const auto frames = std::min (in.size() - at, static_cast<std::size_t> (kMaxModuleFrames));
            std::array<const double*, ModuleType::numInputs> inputs {};
            inputs[0] = in.data() + at;
            if constexpr (ModuleType::numInputs > 1)
                inputs[1] = pitch != nullptr ? pitchCv.data() : nullptr;
            const std::array<double*, ModuleType::numOutputs> outputs { out.data() + at };
            module.process ({ inputs, outputs, static_cast<int> (frames) });
        }
        return out;
    }

    /** Steady-state gain in dB for a small sine. */
    template <typename ModuleType>
    double gainDb (ModuleType& module, double hz, double rate, double amplitude = 1e-4)
    {
        module.reset();
        const auto n = static_cast<std::size_t> (rate);
        std::vector<double> in (n);
        for (std::size_t i = 0; i < n; ++i)
            in[i] = amplitude * std::sin (kTwoPi * hz * static_cast<double> (i) / rate);
        const auto out = run (module, in);
        double re = 0.0, im = 0.0;
        for (std::size_t i = n / 2; i < n; ++i)
        {
            const auto w = kTwoPi * hz * static_cast<double> (i) / rate;
            re += out[i] * std::sin (w);
            im += out[i] * std::cos (w);
        }
        return gainToDecibels (std::hypot (re, im) * 4.0 / static_cast<double> (n) / amplitude);
    }

    void setUp (LadderFilterModule& m, const LadderFilterModule::Settings& s, double rate = 48000.0)
    {
        m.set (s);
        m.prepare (rate);
    }
}

MM_TEST ("Filter", "oversampling is flat to 20 kHz and rejects images at every factor")
{
    for (const auto factor : { 2, 4, 8 })
    {
        constexpr std::size_t n = 1u << 14;
        const auto through = [&] (std::size_t bin)
        {
            Oversampler os;
            os.setFactor (factor);
            std::vector<double> high (n * static_cast<std::size_t> (factor)), low (n);
            double worstImage = 0.0;
            for (int pass = 0; pass < 2; ++pass)
                for (std::size_t i = 0; i < n; ++i)
                {
                    Oversampler::Frame f {};
                    os.up (std::sin (kTwoPi * static_cast<double> (bin * i % n) / n), f);
                    for (std::size_t k = 0; k < static_cast<std::size_t> (factor); ++k)
                        high[i * static_cast<std::size_t> (factor) + k] = f[k];
                    low[i] = os.down (f);
                }
            const auto up = mmtest::powerSpectrum (high);
            for (std::size_t i = 1; i < up.size(); ++i)
                if (i != bin)
                    worstImage = std::max (worstImage, up[i]);
            return std::pair { 10.0 * std::log10 (mmtest::powerSpectrum (low)[bin]), 10.0 * std::log10 (worstImage + 1e-30) };
        };
        for (const auto hz : { 100.0, 1000.0, 10000.0, 19000.0, 20000.0 })
        {
            const auto [gain, image] = through (static_cast<std::size_t> (hz / 44100.0 * n));
            CHECK_NEAR (gain, 0.0, 0.01);
            CHECK (image < -90.0);
        }
    }
}

MM_TEST ("Filter", "904A small-signal response matches the ideal four-pole ladder")
{
    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto resonance : { 0.0, 0.5, 0.8 })
        {
            LadderFilterModule m;
            setUp (m, { .cutoffHz = 1000.0, .resonance = resonance, .oversampling = 4 }, rate);
            const auto k = resonance * LadderFilterModule::kMaxFeedback;
            for (const auto hz : { 50.0, 250.0, 1000.0, 2000.0, 4000.0, 8000.0 })
            {
                const std::complex<double> s (1.0, hz / 1000.0);
                const auto s4 = s * s * s * s;
                CHECK_NEAR (gainDb (m, hz, rate), gainToDecibels (1.0 / std::abs (s4 + k)), 0.4);
            }
        }
}

MM_TEST ("Filter", "904A falls at 24 dB per octave; resonance thins the bass and compensation restores it")
{
    LadderFilterModule open;
    setUp (open, { .cutoffHz = 200.0, .oversampling = 4 });
    CHECK_NEAR (gainDb (open, 1600.0, 48000.0) - gainDb (open, 3200.0, 48000.0), 24.0, 0.6);

    LadderFilterModule thin;
    setUp (thin, { .cutoffHz = 2000.0, .resonance = 0.8 });
    LadderFilterModule full;
    setUp (full, { .cutoffHz = 2000.0, .resonance = 0.8, .bass = 1.0 });
    CHECK_NEAR (gainDb (thin, 60.0, 48000.0), -20.0 * std::log10 (1.0 + 0.8 * LadderFilterModule::kMaxFeedback), 0.2);
    CHECK_NEAR (gainDb (full, 60.0, 48000.0), 0.0, 0.2);
}

MM_TEST ("Filter", "904A self-oscillates in tune, tracks the keyboard and is silent below the threshold")
{
    for (const auto rate : { 44100.0, 96000.0 })
        for (const auto note : { 36.0, 60.0, 84.0, 96.0 })
        {
            LadderFilterModule m;
            setUp (m, { .cutoffHz = kZeroVoltHz, .resonance = 1.0, .keyTracking = 1.0 }, rate);
            std::vector<double> kick (static_cast<std::size_t> (rate * 3.0), 0.0);
            kick[0] = 1.0;
            const auto pitch = noteToVolts (note);
            const auto out   = run (m, kick, &pitch);
            std::vector<float> tail;
            for (auto x = out.end() - static_cast<std::ptrdiff_t> (rate); x != out.end(); ++x)
                tail.push_back (static_cast<float> (*x));
            double peak = 0.0;
            for (const auto v : tail)
                peak = std::max (peak, static_cast<double> (std::abs (v)));
            const auto cents = 1200.0 * std::log2 (mmtest::measureFrequency (tail, rate) / voltsToHz (pitch));
            std::cout << "    note " << std::setprecision (0) << note << " at " << rate << " Hz: " << std::setprecision (2)
                      << cents << " cents, peak " << peak << '\n';
            CHECK (peak > 0.2 && peak < 2.0);
            CHECK_NEAR (cents, 0.0, 1.0);
        }

    LadderFilterModule quiet;
    setUp (quiet, { .cutoffHz = 500.0,   .resonance = 0.83 });
    std::vector<double> kick (96000, 0.0);
    kick[0] = 1.0;
    CHECK (std::abs (run (quiet, kick).back()) < 1e-4);
}

MM_TEST ("Filter", "904A stays bounded under full-scale noise, any setting, rate and factor")
{
    Random random (7);
    for (const auto rate : mmtest::kSampleRates)
        for (const auto factor : { 1, 2, 4, 8 })
            for (const auto mode : { LadderFilterModule::Mode::lowPass, LadderFilterModule::Mode::highPass,
                                     LadderFilterModule::Mode::bandPass, LadderFilterModule::Mode::bandReject })
            {
                LadderFilterModule m;
                setUp (m, { .mode = mode, .resonance = 1.0, .driveDb = 30.0, .bass = 1.0, .oversampling = factor }, rate);
                std::array<double, kMaxModuleFrames> in {}, cutoff {}, out {};
                double worst = 0.0;
                for (int block = 0; block < 200; ++block)
                {
                    for (std::size_t i = 0; i < in.size(); ++i)
                    {
                        in[i]     = 6.0 * random.bipolar();
                        cutoff[i] = 10.0 * random.bipolar(); // audio-rate, far past both ends
                    }
                    const std::array<const double*, LadderFilterModule::numInputs> inputs { in.data(), nullptr, cutoff.data() };
                    const std::array<double*, 1> outputs { out.data() };
                    m.process ({ inputs, outputs, kMaxModuleFrames });
                    for (const auto v : out)
                        worst = std::max (worst, std::isfinite (v) ? std::abs (v) : 1e9);
                }
                CHECK (worst < 4.0);
            }
}

MM_TEST ("Filter", "904B falls at 24 dB per octave; 904C couples both into band-pass and band-reject")
{
    LadderFilterModule high;
    setUp (high, { .mode = LadderFilterModule::Mode::highPass, .cutoffHz = 4000.0 });
    CHECK_NEAR (gainDb (high, 500.0, 48000.0) - gainDb (high, 250.0, 48000.0), 24.0, 0.6);
    CHECK_NEAR (gainDb (high, 16000.0, 48000.0), -1.05, 0.3);

    LadderFilterModule pass;
    setUp (pass, { .mode = LadderFilterModule::Mode::bandPass, .cutoffHz = 1000.0, .widthOctaves = 4.0 });
    CHECK (gainDb (pass, 1000.0, 48000.0) > -4.0);
    CHECK (gainDb (pass, 50.0, 48000.0) < -30.0);
    CHECK (gainDb (pass, 18000.0, 48000.0) < -30.0);

    LadderFilterModule reject;
    setUp (reject, { .mode = LadderFilterModule::Mode::bandReject, .cutoffHz = 1000.0, .widthOctaves = 4.0 });
    CHECK_NEAR (gainDb (reject, 40.0, 48000.0), 0.0, 1.0);
    CHECK_NEAR (gainDb (reject, 18000.0, 48000.0), 0.0, 1.5);
    CHECK (gainDb (reject, 1000.0, 48000.0) < -15.0);
}

MM_TEST ("Filter", "oversampling lowers the aliasing of a driven filter")
{
    // 4.9 kHz sine, hard drive. Harmonics above Nyquist fold back unless oversampled.
    constexpr std::size_t n = 1u << 14, bin = 1823;
    double previous = 100.0;
    for (const auto factor : { 1, 2, 4, 8 })
    {
        LadderFilterModule m;
        setUp (m, { .cutoffHz = 20000.0, .driveDb = 18.0, .oversampling = factor }, 44100.0);
        std::vector<double> in (n * 2);
        for (std::size_t i = 0; i < in.size(); ++i)
            in[i] = std::sin (kTwoPi * static_cast<double> (bin * i % n) / n);
        const auto out   = run (m, in);
        const auto power = mmtest::powerSpectrum ({ out.begin() + n, out.end() });
        double alias = 0.0;
        for (std::size_t i = 1; i < power.size(); ++i)
            if (i % bin != 0)
                alias = std::max (alias, power[i]);
        const auto db = 10.0 * std::log10 (alias / power[bin]);
        std::cout << "    driven +18 dB, " << factor << "x: worst alias " << std::setprecision (1) << db << " dB\n";
        CHECK (db < previous + 1.0);
        previous = db;
    }
    CHECK (previous < -65.0);
}

MM_TEST ("Filter", "multimode shapes: slopes, notch depth and bypass")
{
    using Mode = MultimodeFilterModule::Mode;
    const auto at = [] (Mode mode, double hz)
    {
        MultimodeFilterModule m;
        m.set ({ .mode = mode });
        m.prepare (96000.0);
        return gainDb (m, hz, 96000.0);
    };
    CHECK_NEAR (at (Mode::off, 3333.0), 0.0, 1e-6);
    CHECK_NEAR (at (Mode::lowPass, 1000.0), -3.0, 0.05);
    CHECK_NEAR (at (Mode::lowPass, 4000.0) - at (Mode::lowPass, 8000.0), 12.0, 0.6);
    CHECK_NEAR (at (Mode::highPass, 250.0) - at (Mode::highPass, 125.0), 12.0, 0.3);
    CHECK_NEAR (at (Mode::bandPass, 1000.0), 0.0, 0.01);
    CHECK (at (Mode::notch, 1000.0) < -60.0);
    CHECK_NEAR (at (Mode::notch, 50.0), 0.0, 0.1);
}

MM_TEST ("Filter", "914 bank: single bands sit on their marks, all bands together are nearly flat")
{
    constexpr double centres[] { 125, 175, 250, 350, 500, 700, 1000, 1400, 2000, 2800, 4000, 5600 };
    for (std::size_t b = 0; b < std::size (centres); ++b)
    {
        FilterBankModule m;
        FilterBankModule::Settings s { true, 1.0, {} };
        s.levels[b + 1] = 1.0;
        m.set (s);
        m.prepare (48000.0);
        CHECK_NEAR (gainDb (m, centres[b], 48000.0), 0.0, 0.05);
        CHECK (gainDb (m, centres[b] * 4.0 > 20000.0 ? centres[b] / 4.0 : centres[b] * 4.0, 48000.0) < -18.0);
    }

    FilterBankModule all;
    FilterBankModule::Settings s { true, 1.0, {} };
    s.levels.fill (1.0);
    all.set (s);
    all.prepare (48000.0);
    double lowest = 100.0, highest = -100.0;
    for (double hz = 40.0; hz < 16000.0; hz *= 1.12)
    {
        const auto g = gainDb (all, hz, 48000.0);
        lowest  = std::min (lowest, g);
        highest = std::max (highest, g);
    }
    std::cout << "    all bands up: " << std::setprecision (1) << lowest << " to " << highest << " dB\n";
    CHECK (lowest > -6.0 && highest < 6.0);
}

MM_TEST ("Noise", "white is flat, pink falls 3 dB per octave, loudness is independent of sample rate")
{
    const auto spectrum = [] (double rate, bool pink)
    {
        NoiseSource source;
        source.prepare (rate, 42);
        constexpr std::size_t n = 1u << 14;
        std::vector<double> sum (n / 2 + 1, 0.0), x (n);
        for (int pass = 0; pass < 64; ++pass)
        {
            for (auto& v : x)
            {
                const auto s = source.next();
                v = pink ? s.pink : s.white;
            }
            const auto p = mmtest::powerSpectrum (x);
            for (std::size_t i = 0; i < sum.size(); ++i)
                sum[i] += p[i] / 64.0 * n / rate; // power per hertz
        }
        return [=] (double from, double to)
        {
            double total = 0.0;
            int count = 0;
            for (auto i = static_cast<std::size_t> (from / rate * n); i <= static_cast<std::size_t> (to / rate * n); ++i, ++count)
                total += sum[i];
            return 10.0 * std::log10 (total / count);
        };
    };

    const auto reference = spectrum (48000.0, false);
    for (const auto rate : mmtest::kSampleRates)
    {
        const auto white = spectrum (rate, false), pink = spectrum (rate, true);
        CHECK_NEAR (white (200.0, 400.0), white (6400.0, 12800.0), 0.7);
        CHECK_NEAR (white (1000.0, 8000.0), reference (1000.0, 8000.0), 0.3);
        for (double hz = 100.0; hz < 9000.0; hz *= 2.0)
        {
            const auto top     = std::min (20000.0, 4.0 * hz);
            const auto density = [] (double from, double to) { return std::log (to / from) / (to - from); }; // mean of 1/f
            const auto ideal   = 10.0 * std::log10 (density (hz, 2.0 * hz) / density (2.0 * hz, top));
            CHECK_NEAR (pink (hz, 2.0 * hz) - pink (2.0 * hz, top), ideal, 0.8);
        }
    }
}

MM_TEST ("Noise", "the same seed gives the same sequence after reset")
{
    NoiseSource a;
    a.prepare (48000.0, 5);
    std::vector<double> first;
    for (int i = 0; i < 500; ++i)
        first.push_back (a.next().pink);
    a.reset();
    for (const auto v : first)
        CHECK (a.next().pink == v);
}
