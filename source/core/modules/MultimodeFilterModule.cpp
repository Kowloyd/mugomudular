#include "modules/MultimodeFilterModule.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, MultimodeFilterModule::numInputs> kInputs
    {{
        { "in",     "In",     SignalType::audio },
        { "pitch",  "1V/Oct", SignalType::cv },
        { "cutoff", "Cutoff", SignalType::cv },
        { "env",    "Env",    SignalType::cv },
    }};
    constexpr std::array<PortInfo, MultimodeFilterModule::numOutputs> kOutputs {{ { "out", "Out", SignalType::audio } }};
    constexpr ModuleInfo kInfo { "filter.multimode", "Multimode Filter", kInputs, kOutputs };
}

namespace
{
    constexpr std::array<ModuleParameter, 5> kParameterList
    {{
        { "mode", "Type", ParamId::multiMode },
        { "cutoff", "Cutoff", ParamId::multiCutoff },
        { "resonance", "Resonance", ParamId::multiResonance },
        { "track", "Key Track", ParamId::multiTrack },
        { "env", "Env", ParamId::multiEnv },
    }};
}

const ModuleInfo& MultimodeFilterModule::info() const noexcept { return kInfo; }

const ModuleType& MultimodeFilterModule::type() noexcept
{
    static const ModuleType type { "filter.multimode", &kInfo, kParameterList,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<MultimodeFilterModule>(); } };
    return type;
}

void MultimodeFilterModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    const auto value = [&] (std::size_t i) { return static_cast<double> (p[i]); };
    set ({ static_cast<Mode> (static_cast<int> (p[0])), value (1), value (2) / 100.0, value (3) / 100.0, value (4) });
}

bool MultimodeFilterModule::isInputActive (std::size_t input) const noexcept
{
    const bool on = mix_[0].target() == 0.0;
    switch (input)
    {
        case pitchIn:  return on && tracking_.target() != 0.0;
        case envIn:    return on && env_.target() != 0.0;
        case cutoffIn: return on;
        default:       return true;
    }
}

void MultimodeFilterModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    for (auto* s : { &cutoff_, &damping_, &tracking_, &env_ })
        s->prepare (sampleRate, 0.005);
    for (auto& m : mix_)
        m.prepare (sampleRate, 0.003);
    reset();
}

void MultimodeFilterModule::reset() noexcept
{
    for (auto* s : { &cutoff_, &damping_, &tracking_, &env_ })
        s->snapTo (s->target());
    for (auto& m : mix_)
        m.snapTo (m.target());
    filter_.reset();
}

void MultimodeFilterModule::set (const Settings& s) noexcept
{
    cutoff_.setTarget (std::log2 (s.cutoffHz / kZeroVoltHz));
    damping_.setTarget (std::exp2 (0.5 - 4.5 * s.resonance)); // Q 0.71 (flat) to 16
    tracking_.setTarget (s.keyTracking);
    env_.setTarget (s.envVolts);

    const auto is = [&] (Mode m) { return s.mode == m ? 1.0 : 0.0; };
    mix_[0].setTarget (is (Mode::off));
    mix_[1].setTarget (is (Mode::lowPass));
    mix_[2].setTarget (is (Mode::bandPass));
    mix_[3].setTarget (is (Mode::highPass));
    mix_[4].setTarget (is (Mode::notch));
}

void MultimodeFilterModule::process (const ProcessArgs& args) noexcept
{
    const auto* in     = args.inputs[audioIn];
    const auto* pitch  = args.inputs[pitchIn];
    const auto* cutoff = args.inputs[cutoffIn];
    auto* const out    = args.outputs[audioOut];

    // Switched off and faded out: pass the signal on, and start afresh when it is wanted again.
    if (mix_[0].isSettled() && mix_[0].value() == 1.0)
    {
        if (in == nullptr && out != nullptr)
            std::fill_n (out, args.numFrames, 0.0);
        else if (out != nullptr && in != out)
            std::copy_n (in, args.numFrames, out);
        bypassed_ = true;
        return;
    }

    if (bypassed_)
    {
        bypassed_ = false;
        filter_.reset();
        for (auto* s : { &cutoff_, &damping_, &tracking_, &env_ })
            s->snapTo (s->target());
    }

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto x = in != nullptr ? in[i] : 0.0;
        auto volts   = cutoff_.next();
        const auto tracking = tracking_.next();
        if (pitch != nullptr)
            volts += tracking * pitch[i];
        if (cutoff != nullptr)
            volts += cutoff[i];
        const auto envDepth = env_.next();
        if (args.inputs[envIn] != nullptr)
            volts += envDepth * args.inputs[envIn][i];

        const auto hz = std::clamp (voltsToHz (volts), 10.0, std::min (20000.0, 0.45 * sampleRate_));
        const auto damping = damping_.next();
        const auto level   = std::sqrt (damping / 1.41421356); // unity without resonance
        const auto r  = filter_.process (x, fastTan (kPi * hz / sampleRate_), damping);
        const auto y  = mix_[0].next() * x + mix_[1].next() * level * r.low + mix_[2].next() * r.band
                      + mix_[3].next() * level * r.high + mix_[4].next() * (r.low + r.high);

        if (out != nullptr)
            out[i] = y;
    }
}

} // namespace mm
