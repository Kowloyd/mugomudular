#include "modules/VcaModule.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, VcaModule::numInputs> kInputs
    {{
        { "in",   "In",   SignalType::audio },
        { "gain", "Gain", SignalType::cv },
        { "mod",  "Mod",  SignalType::audio },
        { "level", "Level", SignalType::cv }, ///< multiplies the gain by 1 + input, no depth control
    }};

    constexpr std::array<PortInfo, VcaModule::numOutputs> kOutputs
    {{
        { "out", "Out", SignalType::audio },
    }};

    /** About 40 dB between unity and one tenth of full control. */
    constexpr double kCurve = 5.0;

    constexpr ModuleInfo kInfo { "vca", "Voltage Controlled Amplifier", kInputs, kOutputs };
}

namespace
{
    constexpr std::array<ModuleParameter, 2> kParameterList
    {{
        { "response", "Response", ParamId::ampResponse },
        { "modulation", "Modulation", ParamId::ampModulation },
    }};
}

const ModuleInfo& VcaModule::info() const noexcept { return kInfo; }

const ModuleType& VcaModule::type() noexcept
{
    static const ModuleType type { "vca", &kInfo, kParameterList,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<VcaModule>(); } };
    return type;
}

void VcaModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    response_ = static_cast<Response> (static_cast<int> (p[0]));
    modulation_.setTarget (static_cast<double> (p[1]) / 100.0);
}

bool VcaModule::isInputActive (std::size_t input) const noexcept
{
    return input != modulationIn || modulation_.target() != 0.0;
}

void VcaModule::process (const ProcessArgs& args) noexcept
{
    assert (args.inputs.size() == numInputs && args.outputs.size() == numOutputs);

    auto* const out = args.outputs[audioOut];
    if (out == nullptr)
        return;

    const auto* in   = args.inputs[audioIn];
    const auto* gain = args.inputs[gainIn];
    const auto* modulation = args.inputs[modulationIn];
    const auto* level      = args.inputs[levelIn];

    if (in == nullptr || gain == nullptr)
    {
        std::fill_n (out, args.numFrames, 0.0);
        return;
    }

    for (int i = 0; i < args.numFrames; ++i)
    {
        const auto depth = modulation_.next();
        auto g = std::max (0.0, gain[i]);
        if (response_ == Response::exponential)
            g = std::expm1 (kCurve * std::min (g, 2.0)) / std::expm1 (kCurve);
        if (modulation != nullptr)
            g *= std::max (0.0, 1.0 + depth * modulation[i]);
        if (level != nullptr)
            g *= std::max (0.0, 1.0 + level[i]);
        out[i] = in[i] * g;
    }
}

} // namespace mm
