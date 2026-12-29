#include "modules/FilterBankModule.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, FilterBankModule::numInputs> kInputs {{ { "in", "In", SignalType::audio } }};
    constexpr std::array<PortInfo, FilterBankModule::numOutputs> kOutputs {{ { "out", "Out", SignalType::audio } }};
    constexpr ModuleInfo kInfo { "filter.914", "Fixed Filter Bank", kInputs, kOutputs };

    constexpr std::array<double, kNumBankBands> kFrequencies
        { 88.0, 125.0, 175.0, 250.0, 350.0, 500.0, 700.0, 1000.0, 1400.0, 2000.0, 2800.0, 4000.0, 5600.0, 7900.0 };

    constexpr double kBandDamping  = 0.35;  // Q 2.9: neighbours meet about 3 dB down

    /** Trapezoidal one-pole low-pass. */
    double lowPass (double& state, double x, double g) noexcept
    {
        const auto v = (x - state) * g / (1.0 + g);
        const auto y = v + state;
        state        = y + v;
        return y;
    }
}

namespace
{
    constexpr std::array<ModuleParameter, 16> kParameterList
    {{
        { "on", "Bank", ParamId::bankSwitch },
        { "mix", "Mix", ParamId::bankMix },
        { "low", "Low", bankParam (0) },
        { "125", "125", bankParam (1) },
        { "175", "175", bankParam (2) },
        { "250", "250", bankParam (3) },
        { "350", "350", bankParam (4) },
        { "500", "500", bankParam (5) },
        { "700", "700", bankParam (6) },
        { "1000", "1000", bankParam (7) },
        { "1400", "1400", bankParam (8) },
        { "2000", "2000", bankParam (9) },
        { "2800", "2800", bankParam (10) },
        { "4000", "4000", bankParam (11) },
        { "5600", "5600", bankParam (12) },
        { "high", "High", bankParam (13) },
    }};
}

const ModuleInfo& FilterBankModule::info() const noexcept { return kInfo; }

const ModuleType& FilterBankModule::type() noexcept
{
    static const ModuleType type { "filter.914", &kInfo, kParameterList,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<FilterBankModule>(); } };
    return type;
}

void FilterBankModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    Settings s;
    s.on  = p[0] > 0.0f;
    s.mix = static_cast<double> (p[1]) / 100.0;
    for (std::size_t b = 0; b < s.levels.size(); ++b)
        s.levels[b] = static_cast<double> (p[2 + b]) / 100.0;
    set (s);
}

void FilterBankModule::prepare (double sampleRate)
{
    for (std::size_t b = 0; b < g_.size(); ++b)
    {
        g_[b] = std::tan (kPi * std::min (kFrequencies[b], 0.45 * sampleRate) / sampleRate);
        a1_[b] = 1.0 / (1.0 + g_[b] * (g_[b] + kBandDamping));
        a2_[b] = g_[b] * a1_[b];
        a3_[b] = g_[b] * a2_[b];
        levels_[b].prepare (sampleRate, 0.005);
    }
    wet_.prepare (sampleRate, 0.005);
    reset();
}

void FilterBankModule::reset() noexcept
{
    s1_.fill (0.0);
    s2_.fill (0.0);
    lowState_ = highState_ = 0.0;
    for (auto& l : levels_)
        l.snapTo (l.target());
    wet_.snapTo (wet_.target());
}

void FilterBankModule::set (const Settings& s) noexcept
{
    wet_.setTarget (s.on ? s.mix : 0.0);
    for (std::size_t b = 0; b < levels_.size(); ++b)
        levels_[b].setTarget (s.levels[b]);
}

void FilterBankModule::process (const ProcessArgs& args) noexcept
{
    const auto* in  = args.inputs[audioIn];
    auto* const out = args.outputs[audioOut];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto x   = in != nullptr ? in[i] : 0.0;
        const auto wet = wet_.next();
        auto y         = x;

        if (wet > 0.0)
        {
            constexpr auto last = kNumBankBands - 1;
            y = levels_[0].next() * lowPass (lowState_, x, g_[0]);
            std::array<double, kNumBankBands> level, band;
            for (std::size_t b = 1; b < last; ++b)
                level[b] = levels_[b].next();
            for (std::size_t b = 1; b < last; ++b)
            {
                const auto rest = x - s2_[b];
                const auto v1   = a1_[b] * s1_[b] + a2_[b] * rest;
                const auto v2   = s2_[b] + a2_[b] * s1_[b] + a3_[b] * rest;
                s1_[b]  = 2.0 * v1 - s1_[b];
                s2_[b]  = 2.0 * v2 - s2_[b];
                band[b] = level[b] * v1;
            }
            double sum = 0.0;
            for (std::size_t b = 1; b < last; ++b)
                sum += band[b];
            y += kBandDamping * sum;
            y += levels_[last].next() * (x - lowPass (highState_, x, g_[last]));
            y = x + wet * (y - x);
        }

        if (out != nullptr)
            out[i] = y;
    }
}

} // namespace mm
