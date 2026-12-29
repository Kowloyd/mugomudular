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

const ModuleInfo& FilterBankModule::info() const noexcept { return kInfo; }

void FilterBankModule::prepare (double sampleRate)
{
    for (std::size_t b = 0; b < g_.size(); ++b)
    {
        g_[b] = std::tan (kPi * std::min (kFrequencies[b], 0.45 * sampleRate) / sampleRate);
        levels_[b].prepare (sampleRate, 0.005);
    }
    wet_.prepare (sampleRate, 0.005);
    reset();
}

void FilterBankModule::reset() noexcept
{
    for (auto& b : bands_)
        b.reset();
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
            for (std::size_t b = 1; b < last; ++b)
                y += levels_[b].next() * bands_[b].process (x, g_[b], kBandDamping).band;
            y += levels_[last].next() * (x - lowPass (highState_, x, g_[last]));
            y = x + wet * (y - x);
        }

        if (out != nullptr)
            out[i] = y;
    }
}

} // namespace mm
