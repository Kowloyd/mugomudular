#include "modules/NoiseModule.h"

#include "base/Math.h"

#include <array>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, NoiseModule::numOutputs> kOutputs
    {{
        { "out",   "Out",   SignalType::audio },
        { "white", "White", SignalType::audio },
        { "pink",  "Pink",  SignalType::audio },
    }};

    constexpr ModuleInfo kInfo { "noise", "Noise Source and Filters", {}, kOutputs };
}

namespace
{
    constexpr std::array<ModuleParameter, 3> kParameterList
    {{
        { "type", "Colour", ParamId::noiseType },
        { "lowpass", "Low Pass", ParamId::noiseLowPass },
        { "highpass", "High Pass", ParamId::noiseHighPass },
    }};
}

const ModuleInfo& NoiseModule::info() const noexcept { return kInfo; }

const ModuleType& NoiseModule::type() noexcept
{
    static const ModuleType type { "noise", &kInfo, kParameterList,
                                   [] (std::uint64_t seed) -> std::unique_ptr<Module> { return std::make_unique<NoiseModule> (seed); } };
    return type;
}

void NoiseModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    set ({ p[0] > 0.0f, static_cast<double> (p[1]), static_cast<double> (p[2]) });
}

void NoiseModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    source_.prepare (sampleRate, seed_);
    pinkMix_.prepare (sampleRate, 0.005);
    low_.prepare (sampleRate, 0.005);
    high_.prepare (sampleRate, 0.005);
    reset();
}

void NoiseModule::reset() noexcept
{
    source_.reset();
    pinkMix_.snapTo (pinkMix_.target());
    low_.snapTo (low_.target());
    high_.snapTo (high_.target());
    lowState_ = highState_ = 0.0;
}

void NoiseModule::wake (std::uint64_t moment) noexcept
{
    reset();
    source_.restart (Random (seed_ ^ moment).next());
}

void NoiseModule::set (const Settings& s) noexcept
{
    // One-pole coefficients; at the ends of the knobs the filters are fully open.
    const auto coefficient = [this] (double hz) { return -std::expm1 (-kTwoPi * hz / sampleRate_); };
    pinkMix_.setTarget (s.pink ? 1.0 : 0.0);
    low_.setTarget (s.lowPassHz >= 19999.0 ? 1.0 : coefficient (s.lowPassHz));
    high_.setTarget (s.highPassHz <= 20.001 ? 0.0 : coefficient (s.highPassHz));
}

void NoiseModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto [white, pink] = source_.next();
        const auto source = white + pinkMix_.next() * (pink - white);

        lowState_ += low_.next() * (source - lowState_);
        highState_ += high_.next() * (lowState_ - highState_);

        if (auto* out = args.outputs[filteredOut]) out[i] = lowState_ - highState_;
        if (auto* out = args.outputs[whiteOut])    out[i] = white;
        if (auto* out = args.outputs[pinkOut])     out[i] = pink;
    }
}

} // namespace mm
