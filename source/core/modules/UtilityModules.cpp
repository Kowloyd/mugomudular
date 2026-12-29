#include "modules/UtilityModules.h"

#include <algorithm>
#include <array>

namespace mm
{

namespace
{
    template <typename ModuleClass>
    std::unique_ptr<Module> make (std::uint64_t) { return std::make_unique<ModuleClass>(); }

    constexpr std::array<PortInfo, VibratoModule::numInputs> kVibratoInputs
    {{
        { "osc",      "Osc",      SignalType::audio },
        { "wheel",    "Wheel",    SignalType::cv },
        { "pressure", "Pressure", SignalType::cv },
    }};
    constexpr std::array<PortInfo, 1> kVibratoOutputs {{ { "out", "Out", SignalType::cv } }};
    constexpr ModuleInfo kVibratoInfo { "vibrato", "Vibrato", kVibratoInputs, kVibratoOutputs };
    constexpr std::array<ModuleParameter, 2> kVibratoParameters
    {{
        { "wheel",    "Wheel",    ParamId::wheelVibrato },
        { "pressure", "Pressure", ParamId::pressureVibrato },
    }};

    constexpr std::array<PortInfo, ControlsModule::numOutputs> kControlsOutputs
    {{
        { "trigger",  "Any Key",    SignalType::trigger },
        { "gate",     "Keys Held",  SignalType::gate },
        { "wheel",    "Wheel",      SignalType::cv },
        { "pressure", "Pressure",   SignalType::cv },
        { "bend",     "Bend",       SignalType::cv },
        { "pedal",    "Expression", SignalType::cv },
    }};
    constexpr ModuleInfo kControlsInfo { "controls", "Controls", {}, kControlsOutputs };

    constexpr std::array<PortInfo, SequencerModule::numOutputs> kSequencerOutputs
    {{
        { "pitch",    "Pitch",    SignalType::cv },
        { "gate",     "Gate",     SignalType::gate },
        { "trigger",  "Trigger",  SignalType::trigger },
        { "velocity", "Velocity", SignalType::cv },
        { "a",        "Lane A",   SignalType::cv },
        { "b",        "Lane B",   SignalType::cv },
        { "cutoff",   "Cutoff",   SignalType::cv },
    }};
    constexpr ModuleInfo kSequencerInfo { "sequencer", "Sequencer", {}, kSequencerOutputs };
    constexpr std::array<ModuleParameter, 2> kSequencerParameters
    {{
        { "mode",   "Mode",   ParamId::seqMode },
        { "cutoff", "Cutoff", ParamId::seqCutoff },
    }};

    constexpr std::array<PortInfo, 1> kExternalOutputs {{ { "out", "Out", SignalType::audio } }};
    constexpr ModuleInfo kExternalInfo { "external", "External Input", {}, kExternalOutputs };

    constexpr std::array<PortInfo, OutputModule::numInputs> kOutputInputs
    {{
        { "in",    "In",    SignalType::audio },
        { "left",  "Left",  SignalType::audio },
        { "right", "Right", SignalType::audio },
        { "pan",   "Pan",   SignalType::cv }, ///< -1 left, +1 right; moves the main input
    }};
    constexpr ModuleInfo kOutputInfo { "output", "Output", kOutputInputs, {} };
}

const ModuleInfo& VibratoModule::info() const noexcept  { return kVibratoInfo; }
const ModuleInfo& ControlsModule::info() const noexcept { return kControlsInfo; }
const ModuleInfo& SequencerModule::info() const noexcept { return kSequencerInfo; }
const ModuleInfo& ExternalModule::info() const noexcept { return kExternalInfo; }
const ModuleInfo& OutputModule::info() const noexcept   { return kOutputInfo; }

const ModuleType& VibratoModule::type() noexcept
{
    static const ModuleType type { "vibrato", &kVibratoInfo, kVibratoParameters, make<VibratoModule> };
    return type;
}

const ModuleType& ControlsModule::type() noexcept
{
    static const ModuleType type { "controls", &kControlsInfo, {}, make<ControlsModule>, false };
    return type;
}

void ControlsModule::prepare (double sampleRate)
{
    for (auto& s : smoothed_)
        s.prepare (sampleRate, 0.003);
    reset();
}

void ControlsModule::reset() noexcept
{
    for (auto& s : smoothed_)
        s.snapTo (s.target());
    trigger_ = false;
}

void ControlsModule::set (bool gateOpen, double wheel, double pressure, double bend, double pedal) noexcept
{
    gate_ = gateOpen;
    smoothed_[0].setTarget (wheel);
    smoothed_[1].setTarget (pressure);
    smoothed_[2].setTarget (bend);
    smoothed_[3].setTarget (pedal);
}

void ControlsModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        if (args.outputs[triggerOut] != nullptr)
            args.outputs[triggerOut][i] = trigger_ ? 1.0 : 0.0;
        trigger_ = false;
        if (args.outputs[gateOut] != nullptr)
            args.outputs[gateOut][i] = gate_ ? 1.0 : 0.0;
        for (std::size_t s = 0; s < smoothed_.size(); ++s)
        {
            const auto value = smoothed_[s].next();
            if (args.outputs[wheelOut + s] != nullptr)
                args.outputs[wheelOut + s][i] = value;
        }
    }
}

const ModuleType& SequencerModule::type() noexcept
{
    static const ModuleType type { "sequencer", &kSequencerInfo, kSequencerParameters, make<SequencerModule>, false };
    return type;
}

void SequencerModule::prepare (double sampleRate)
{
    for (auto& s : lanes_)
        s.prepare (sampleRate, 0.0015);
    reset();
}

void SequencerModule::reset() noexcept
{
    for (auto& s : lanes_)
        s.snapTo (s.target());
    trigger_ = false;
}

void SequencerModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    isOn_        = p[0] > 0.0f;
    cutoffVolts_ = static_cast<double> (p[1]);
}

bool SequencerModule::isOutputActive (std::size_t output) const noexcept
{
    return isOn_ && (output != cutoffOut || cutoffVolts_ != 0.0);
}

void SequencerModule::set (double pitchVolts, bool gate, bool trigger, double velocity, double modA, double modB, double cutoff) noexcept
{
    pitch_    = pitchVolts;
    gate_     = gate;
    trigger_  = trigger_ || trigger;
    velocity_ = velocity;
    lanes_[0].setTarget (modA);
    lanes_[1].setTarget (modB);
    lanes_[2].setTarget (cutoff);
}

void SequencerModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const std::array<double, numOutputs> values { pitch_, gate_ ? 1.0 : 0.0, trigger_ ? 1.0 : 0.0, velocity_,
                                                      lanes_[0].next(), lanes_[1].next(), cutoffVolts_ * lanes_[2].next() };
        trigger_ = false;
        for (std::size_t o = 0; o < values.size(); ++o)
            if (args.outputs[o] != nullptr)
                args.outputs[o][i] = values[o];
    }
}

const ModuleType& ExternalModule::type() noexcept
{
    static const ModuleType type { "external", &kExternalInfo, {}, make<ExternalModule>, false };
    return type;
}

const ModuleType& OutputModule::type() noexcept
{
    static const ModuleType type { "output", &kOutputInfo, {}, make<OutputModule>, false };
    return type;
}

void VibratoModule::prepare (double sampleRate)
{
    wheel_.prepare (sampleRate, 0.005);
    pressure_.prepare (sampleRate, 0.005);
    reset();
}

void VibratoModule::reset() noexcept
{
    wheel_.snapTo (wheel_.target());
    pressure_.snapTo (pressure_.target());
}

void VibratoModule::joinLate() noexcept
{
    for (auto* depth : { &wheel_, &pressure_ })
    {
        const auto target = depth->target();
        depth->snapTo (0.0);
        depth->setTarget (target);
    }
}

void VibratoModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    // Squared for fine control; an octave at full scale.
    const auto depth = [&] (std::size_t i) { return static_cast<double> (p[i]) * static_cast<double> (p[i]) / 10000.0; };
    wheel_.setTarget (depth (0));
    pressure_.setTarget (depth (1));
}

bool VibratoModule::isInputActive (std::size_t input) const noexcept
{
    switch (input)
    {
        case wheelIn:    return wheel_.target() > 0.0;
        case pressureIn: return pressure_.target() > 0.0;
        default:         return wheel_.target() > 0.0 || pressure_.target() > 0.0;
    }
}

void VibratoModule::process (const ProcessArgs& args) noexcept
{
    const auto* osc      = args.inputs[oscillatorIn];
    const auto* wheel    = args.inputs[wheelIn];
    const auto* pressure = args.inputs[pressureIn];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto depth = wheel_.next() * (wheel != nullptr ? wheel[i] : 0.0) + pressure_.next() * (pressure != nullptr ? pressure[i] : 0.0);
        if (args.outputs[0] != nullptr)
            args.outputs[0][i] = osc != nullptr ? depth * osc[i] : 0.0;
    }
}

void ExternalModule::process (const ProcessArgs& args) noexcept
{
    if (args.outputs[0] == nullptr)
        return;
    if (source_ != nullptr)
        std::copy_n (source_, args.numFrames, args.outputs[0]);
    else
        std::fill_n (args.outputs[0], args.numFrames, 0.0);
}

} // namespace mm
