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
    }};

    constexpr std::array<PortInfo, VcaModule::numOutputs> kOutputs
    {{
        { "out", "Out", SignalType::audio },
    }};

    /** About 40 dB between unity and one tenth of full control. */
    constexpr double kCurve = 5.0;

    constexpr ModuleInfo kInfo { "vca", "Voltage Controlled Amplifier", kInputs, kOutputs };
}

const ModuleInfo& VcaModule::info() const noexcept { return kInfo; }

void VcaModule::process (const ProcessArgs& args) noexcept
{
    assert (args.inputs.size() == numInputs && args.outputs.size() == numOutputs);

    auto* const out = args.outputs[audioOut];
    if (out == nullptr)
        return;

    const auto* in   = args.inputs[audioIn];
    const auto* gain = args.inputs[gainIn];
    const auto* modulation = args.inputs[modulationIn];

    if (in == nullptr || gain == nullptr)
    {
        std::fill_n (out, args.numFrames, 0.0);
        return;
    }

    for (int i = 0; i < args.numFrames; ++i)
    {
        auto g = std::max (0.0, gain[i]);
        if (response_ == Response::exponential)
            g = std::expm1 (kCurve * std::min (g, 2.0)) / std::expm1 (kCurve);
        if (modulation != nullptr)
            g *= std::max (0.0, 1.0 + modulation[i]);
        out[i] = in[i] * g;
    }
}

} // namespace mm
