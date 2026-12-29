#include "modules/MixerModule.h"

#include "base/Math.h"
#include "dsp/Saturator.h"

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, MixerModule::numInputs> kInputs
    {{
        { "vco1",     "VCO 1",    SignalType::audio },
        { "vco2",     "VCO 2",    SignalType::audio },
        { "vco3",     "VCO 3",    SignalType::audio },
        { "vco4",     "VCO 4",    SignalType::audio },
        { "noise",    "Noise",    SignalType::audio },
        { "external", "External", SignalType::audio },
        { "feedback", "Feedback", SignalType::audio },
    }};

    constexpr std::array<PortInfo, MixerModule::numOutputs> kOutputs
    {{
        { "out",    "Out",    SignalType::audio },
        { "direct", "Direct", SignalType::audio },
    }};

    constexpr ModuleInfo kInfo { "mixer", "Mixer", kInputs, kOutputs };

    constexpr double kMaxDrive = 5.0;
}

namespace
{
    constexpr std::array<ModuleParameter, 10> kParameterList
    {{
        { "vco1", "VCO 1", vcoParam (0, VcoParam::level) },
        { "vco2", "VCO 2", vcoParam (1, VcoParam::level) },
        { "vco3", "VCO 3", vcoParam (2, VcoParam::level) },
        { "vco4", "VCO 4", vcoParam (3, VcoParam::level) },
        { "noise", "Noise", ParamId::noiseLevel },
        { "external", "External", ParamId::externalLevel },
        { "ring", "Ring 1 x 2", ParamId::ringLevel },
        { "feedback", "Feedback", ParamId::feedback },
        { "saturation", "Saturation", ParamId::saturation },
        { "routing", "Routing", ParamId::mixerRouting },
    }};
}

const ModuleInfo& MixerModule::info() const noexcept { return kInfo; }

const ModuleType& MixerModule::type() noexcept
{
    static const ModuleType type { "mixer", &kInfo, kParameterList,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<MixerModule>(); } };
    return type;
}

void MixerModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    const auto percent = [&] (std::size_t i) { return static_cast<double> (p[i]) / 100.0; };
    const auto routing = static_cast<int> (p[9]);

    Settings s;
    for (std::size_t i = 0; i < s.levels.size(); ++i)
        s.levels[i] = percent (i);
    s.ring         = percent (6);
    s.feedback     = 1.5 * percent (7);
    s.saturation   = percent (8);
    s.vco4Direct   = routing == 1 || routing == 3;
    s.noiseDirect  = routing == 2 || routing == 3;
    s.oversampling = context.oversampling;
    set (s);
}

bool MixerModule::isInputActive (std::size_t input) const noexcept
{
    switch (input)
    {
        case vco1In:
        case vco2In:     return levels_[input].target() > 0.0 || ring_.target() > 0.0;
        case feedbackIn: return usesFeedback();
        default:         return input >= levels_.size() || levels_[input].target() > 0.0;
    }
}

void MixerModule::prepare (double sampleRate)
{
    for (auto& level : levels_)
        level.prepare (sampleRate, 0.005);
    for (auto* s : { &ring_, &feedback_, &drive_, &vco4Direct_, &noiseDirect_ })
        s->prepare (sampleRate, 0.005);
    dcCoeff_ = -std::expm1 (-kTwoPi * 10.0 / sampleRate);
    reset();
}

void MixerModule::reset() noexcept
{
    for (auto& level : levels_)
        level.snapTo (level.target());
    for (auto* s : { &ring_, &feedback_, &drive_, &vco4Direct_, &noiseDirect_ })
        s->snapTo (s->target());
    oversampler_.reset();
    dcState_ = 0.0;
}

void MixerModule::set (const Settings& s) noexcept
{
    for (std::size_t i = 0; i < levels_.size(); ++i)
        levels_[i].setTarget (s.levels[i]);
    ring_.setTarget (s.ring);
    feedback_.setTarget (s.feedback);
    drive_.setTarget (s.saturation * kMaxDrive);
    vco4Direct_.setTarget (s.vco4Direct ? 1.0 : 0.0);
    noiseDirect_.setTarget (s.noiseDirect ? 1.0 : 0.0);
    oversampler_.setFactor (s.oversampling);
}

void MixerModule::process (const ProcessArgs& args) noexcept
{
    auto* const main   = args.outputs[mainOut];
    auto* const direct = args.outputs[directOut];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto input = [&] (std::size_t port) { return args.inputs[port] != nullptr ? args.inputs[port][i] : 0.0; };

        std::array<double, 6> in {};
        for (std::size_t c = 0; c < in.size(); ++c)
            in[c] = input (c) * levels_[c].next();

        const auto vco4Split  = vco4Direct_.next();
        const auto noiseSplit = noiseDirect_.next();
        const auto returned   = input (feedbackIn);
        dcState_ += dcCoeff_ * (returned - dcState_);

        auto sum = in[vco1In] + in[vco2In] + in[vco3In] + in[externalIn]
                 + in[vco4In] * (1.0 - vco4Split) + in[noiseIn] * (1.0 - noiseSplit)
                 + ring_.next() * input (vco1In) * input (vco2In)
                 + feedback_.next() * saturate (returned - dcState_);

        // tanh(d x) / tanh(d): exactly linear at d = 0, and full scale stays full scale.
        const auto drive = drive_.next();
        Oversampler::Frame frame {};
        oversampler_.up (sum, frame);
        if (drive > 1.0e-6)
        {
            const auto makeUp = 1.0 / saturate (drive);
            for (std::size_t k = 0; k < static_cast<std::size_t> (oversampler_.factor()); ++k)
                frame[k] = saturate (drive * frame[k]) * makeUp;
        }
        sum = oversampler_.down (frame);

        if (main != nullptr)
            main[i] = sum;
        if (direct != nullptr)
            direct[i] = in[vco4In] * vco4Split + in[noiseIn] * noiseSplit;
    }
}

} // namespace mm
