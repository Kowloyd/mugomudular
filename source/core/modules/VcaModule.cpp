#include "modules/VcaModule.h"

#include <algorithm>
#include <array>
#include <cassert>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, VcaModule::numInputs> kInputs
    {{
        { "in",   "In",   SignalType::audio },
        { "gain", "Gain", SignalType::cv },
    }};

    constexpr std::array<PortInfo, VcaModule::numOutputs> kOutputs
    {{
        { "out", "Out", SignalType::audio },
    }};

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

    if (in == nullptr || gain == nullptr)
    {
        std::fill_n (out, args.numFrames, 0.0);
        return;
    }

    for (int i = 0; i < args.numFrames; ++i)
        out[i] = in[i] * std::max (0.0, gain[i]);
}

} // namespace mm
