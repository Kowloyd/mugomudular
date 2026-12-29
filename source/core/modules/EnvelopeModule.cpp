#include "modules/EnvelopeModule.h"

#include <array>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, EnvelopeModule::numInputs> kInputs
    {{
        { "gate",     "Gate",     SignalType::gate },
        { "trigger",  "Trigger",  SignalType::trigger },
        { "velocity", "Velocity", SignalType::cv },
    }};
    constexpr std::array<PortInfo, EnvelopeModule::numOutputs> kOutputs {{ { "out", "Out", SignalType::cv } }};
    constexpr ModuleInfo kInfo { "env", "Envelope Generator", kInputs, kOutputs };

    constexpr std::array<ModuleParameter, kEnvParams> kParameterList
    {{
        { "attack",   "Attack",   envParam (0, EnvParam::attack) },
        { "decay",    "Decay",    envParam (0, EnvParam::decay) },
        { "sustain",  "Sustain",  envParam (0, EnvParam::sustain) },
        { "release",  "Release",  envParam (0, EnvParam::release) },
        { "velocity", "Velocity", envParam (0, EnvParam::velocity) },
        { "type",     "Type",     envParam (0, EnvParam::type) },
        { "trigger",  "Trigger",  envParam (0, EnvParam::trigger) },
        { "curve",    "Curve",    envParam (0, EnvParam::curve) },
    }};
}

const ModuleInfo& EnvelopeModule::info() const noexcept { return kInfo; }

const ModuleType& EnvelopeModule::type() noexcept
{
    static const ModuleType type { "env", &kInfo, kParameterList,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<EnvelopeModule>(); } };
    return type;
}

void EnvelopeModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    const auto value = [&] (std::size_t i) { return static_cast<double> (p[i]); };
    envelope_.set ({ .attack = value (0) / 1000.0, .decay = value (1) / 1000.0, .sustain = value (2) / 100.0,
                     .release = value (3) / 1000.0, .velocitySensitivity = value (4) / 100.0,
                     .type = static_cast<Envelope::Type> (static_cast<int> (p[5])),
                     .trigger = static_cast<Envelope::Trigger> (static_cast<int> (p[6])),
                     .curve = static_cast<Envelope::Curve> (static_cast<int> (p[7])) });
}

void EnvelopeModule::reset() noexcept
{
    envelope_.reset();
    gateWasOpen_ = false;
}

void EnvelopeModule::process (const ProcessArgs& args) noexcept
{
    const auto* gate     = args.inputs[gateIn];
    const auto* trigger  = args.inputs[triggerIn];
    const auto* velocity = args.inputs[velocityIn];
    auto* const out      = args.outputs[mainOut];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const bool open      = gate != nullptr && gate[i] >= 0.5;
        const bool triggered = trigger != nullptr && trigger[i] > 0.0;

        if (triggered || (open && ! gateWasOpen_))
            envelope_.noteOn (velocity != nullptr ? velocity[i] : 1.0, gateWasOpen_ && open);
        else if (! open && (gateWasOpen_ || (gate == nullptr && envelope_.isSustaining())))
            envelope_.noteOff();
        gateWasOpen_ = open;

        const auto level = envelope_.next();
        if (out != nullptr)
            out[i] = level;
    }
}

} // namespace mm
