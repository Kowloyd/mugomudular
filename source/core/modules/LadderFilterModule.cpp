#include "modules/LadderFilterModule.h"

#include "base/Math.h"

#include <array>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, LadderFilterModule::numInputs> kInputs
    {{
        { "in",     "In",     SignalType::audio },
        { "pitch",  "1V/Oct", SignalType::cv },
        { "cutoff", "Cutoff", SignalType::cv },
        { "env",      "Env",      SignalType::cv },
        { "fm.osc",   "FM Osc",   SignalType::audio },
        { "fm.noise", "FM Noise", SignalType::audio },
        { "resonance", "Resonance", SignalType::cv }, ///< 1 is the full range of the knob
        { "drive",     "Drive",     SignalType::cv }, ///< 1 is 24 dB
    }};

    constexpr std::array<PortInfo, LadderFilterModule::numOutputs> kOutputs {{ { "out", "Out", SignalType::audio } }};
    constexpr ModuleInfo kInfo { "filter.904", "904 Filter Section", kInputs, kOutputs };

    /** Nominal audio of +/-1 sits here on the transistor curve: mostly clean, audibly warm. */
    constexpr double kOperatingLevel = 0.5;
    /** Transistor saturation flattens a self-oscillating ladder as its amplitude grows. This is the
        measured error in volts, corrected like the factory trimmer so that it plays in tune. */
    double oscillationTrim (double k) noexcept
    {
        const auto excess = std::max (0.0, k - 4.0);
        return 107.6 / 1200.0 * excess / (1.0 + 0.53 * excess);
    }

    constexpr double kLowestHz = 5.0, kHighestHz = 22000.0;
}

namespace
{
    constexpr std::array<ModuleParameter, 11> kParameterList
    {{
        { "mode", "Mode", ParamId::filterMode },
        { "cutoff", "Cutoff", ParamId::filterCutoff },
        { "width", "Width (904C)", ParamId::filterWidth },
        { "resonance", "Resonance", ParamId::filterResonance },
        { "drive", "Drive", ParamId::filterDrive },
        { "bass", "Bass", ParamId::filterBass },
        { "track", "Key Track", ParamId::filterTrack },
        { "env", "Env", ParamId::filterEnv },
        { "fmosc", "FM Osc", ParamId::filterFmOsc },
        { "fmnoise", "FM Noise", ParamId::filterFmNoise },
        { "gain", "Output", ParamId::filterGain },
    }};
}

const ModuleInfo& LadderFilterModule::info() const noexcept { return kInfo; }

const ModuleType& LadderFilterModule::type() noexcept
{
    static const ModuleType type { "filter.904", &kInfo, kParameterList,
                                   [] (std::uint64_t seed) -> std::unique_ptr<Module> { return std::make_unique<LadderFilterModule> (seed); } };
    return type;
}

void LadderFilterModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    const auto value = [&] (std::size_t i) { return static_cast<double> (p[i]); };

    Settings s;
    s.mode           = static_cast<Mode> (static_cast<int> (p[0]));
    s.cutoffHz       = value (1);
    s.widthOctaves   = value (2);
    s.resonance      = value (3) / 100.0;
    s.driveDb        = value (4);
    s.bass           = value (5) / 100.0;
    s.keyTracking    = value (6) / 100.0;
    s.envVolts       = value (7);
    s.fmOscVolts     = 5.0 * value (8) / 100.0;
    s.fmNoiseVolts   = 5.0 * value (9) / 100.0;
    s.gainDb         = value (10);
    s.toleranceVolts = 0.25 / 12.0 * context.character; // a quarter of a semitone at most
    s.oversampling   = context.oversampling;
    set (s);
}

bool LadderFilterModule::isInputActive (std::size_t input) const noexcept
{
    switch (input)
    {
        case pitchIn:   return tracking_.target() != 0.0;
        case envIn:     return env_.target() != 0.0;
        case fmOscIn:   return fmOsc_.target() != 0.0;
        case fmNoiseIn: return fmNoise_.target() != 0.0;
        default:        return true;
    }
}

void LadderFilterModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    fadeStep_   = 1.0 / (0.002 * sampleRate);
    for (auto* s : { &cutoff_, &width_, &feedback_, &drive_, &bass_, &tracking_, &gain_, &tolerance_, &env_, &fmOsc_, &fmNoise_ })
        s->prepare (sampleRate, 0.005);
    drift_.prepare (sampleRate, seed_);
    reset();
}

void LadderFilterModule::reset() noexcept
{
    for (auto* s : { &cutoff_, &width_, &feedback_, &drive_, &bass_, &tracking_, &gain_, &tolerance_, &env_, &fmOsc_, &fmNoise_ })
        s->snapTo (s->target());
    lowPass_.reset();
    highPass_.reset();
    oversampler_.reset();
    drift_.reset();
    mode_ = wantedMode_;
    fade_ = 1.0;
}

void LadderFilterModule::wake (std::uint64_t moment) noexcept
{
    reset();
    drift_.restart (Random (seed_ ^ moment).next());
}

void LadderFilterModule::set (const Settings& s) noexcept
{
    wantedMode_ = s.mode;
    cutoff_.setTarget (std::log2 (s.cutoffHz / kZeroVoltHz));
    width_.setTarget (s.widthOctaves);
    feedback_.setTarget (s.resonance * kMaxFeedback);
    drive_.setTarget (decibelsToGain (s.driveDb));
    bass_.setTarget (s.bass);
    tracking_.setTarget (s.keyTracking);
    gain_.setTarget (decibelsToGain (s.gainDb));
    tolerance_.setTarget (s.toleranceVolts);
    env_.setTarget (s.envVolts);
    fmOsc_.setTarget (s.fmOscVolts);
    fmNoise_.setTarget (s.fmNoiseVolts);
    oversampler_.setFactor (s.oversampling);
}

void LadderFilterModule::process (const ProcessArgs& args) noexcept
{
    const auto* in     = args.inputs[audioIn];
    const auto* pitch  = args.inputs[pitchIn];
    const auto* cutoff = args.inputs[cutoffIn];
    auto* const out    = args.outputs[audioOut];

    const auto depth = [] (Smoother& amount, const double* source, std::size_t i)
    {
        const auto scale = amount.next();
        return source != nullptr ? scale * source[i] : 0.0;
    };

    const auto factor    = static_cast<std::size_t> (oversampler_.factor());
    const auto innerRate = sampleRate_ * static_cast<double> (factor);
    const auto highest   = std::min (kHighestHz, 0.45 * innerRate);
    // Above a quarter of the inner rate, fast modulation of a trapezoidal high-pass overshoots badly.
    const auto highestHighPass = std::min (kHighestHz, 0.25 * innerRate);
    const auto warp = [=] (double volts, double limit)
    {
        return fastTan (kPi * std::clamp (voltsToHz (volts), kLowestHz, limit) / innerRate);
    };

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        if (mode_ != wantedMode_)
        {
            fade_ -= fadeStep_;
            if (fade_ <= 0.0)
            {
                fade_ = 0.0;
                mode_ = wantedMode_;
            }
        }
        else if (fade_ < 1.0)
        {
            fade_ = std::min (1.0, fade_ + fadeStep_);
        }

        auto volts = cutoff_.next() + tolerance_.next() * 0.5 * (drift_.tolerance() + drift_.next());
        const auto tracking = tracking_.next();
        if (pitch != nullptr)
            volts += tracking * pitch[i];
        if (cutoff != nullptr)
            volts += cutoff[i];
        volts += depth (env_, args.inputs[envIn], i) + depth (fmOsc_, args.inputs[fmOscIn], i) + depth (fmNoise_, args.inputs[fmNoiseIn], i);

        const auto half  = 0.5 * width_.next();
        auto k           = feedback_.next();
        if (args.inputs[resonanceIn] != nullptr)
            k = std::clamp (k + kMaxFeedback * args.inputs[resonanceIn][i], 0.0, kMaxFeedback);
        const auto trim  = oscillationTrim (k);
        auto drive       = drive_.next();
        if (args.inputs[driveIn] != nullptr)
            drive *= fastExp2 (std::clamp (args.inputs[driveIn][i], -2.0, 2.0) * 4.0); // 24 dB is four octaves of gain
        const auto level = kOperatingLevel * drive * (1.0 + bass_.next() * k);
        // Half of the drive (in decibels) is taken back at the output.
        const auto post  = gain_.next() * fade_ / (kOperatingLevel * std::sqrt (drive));
        const auto x     = in != nullptr ? in[i] * level : 0.0;

        Oversampler::Frame frame {};
        oversampler_.up (x, frame);

        switch (mode_)
        {
            case Mode::lowPass:
            {
                const auto g = warp (volts + trim, highest);
                for (std::size_t n = 0; n < factor; ++n)
                    frame[n] = saturate (lowPass_.process (frame[n], g, k));
                break;
            }
            case Mode::highPass:
            {
                const auto g = warp (volts, highestHighPass);
                for (std::size_t n = 0; n < factor; ++n)
                    frame[n] = highPass_.process (saturate (frame[n]), g);
                break;
            }
            case Mode::bandPass:
            {
                const auto lower = warp (volts - half, highestHighPass), upper = warp (volts + half + trim, highest);
                for (std::size_t n = 0; n < factor; ++n)
                    frame[n] = saturate (lowPass_.process (highPass_.process (frame[n], lower), upper, k));
                break;
            }
            case Mode::bandReject:
            {
                const auto lower = warp (volts - half + trim, highest), upper = warp (volts + half, highestHighPass);
                for (std::size_t n = 0; n < factor; ++n)
                    frame[n] = saturate (lowPass_.process (frame[n], lower, k)) + highPass_.process (saturate (frame[n]), upper);
                break;
            }
        }

        const auto y = oversampler_.down (frame) * post;
        if (out != nullptr)
            out[i] = y;
    }
}

} // namespace mm
