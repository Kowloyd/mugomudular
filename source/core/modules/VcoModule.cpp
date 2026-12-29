#include "modules/VcoModule.h"

#include "base/Math.h"

#include <cassert>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, VcoModule::numInputs> kInputs
    {{
        { "pitch",   "1V/Oct",    SignalType::cv },
        { "tune",    "Tune",      SignalType::cv },
        { "pitch.mod", "Pitch Mod", SignalType::cv },
        { "fm.exp",  "Exp FM",    SignalType::audio },
        { "fm.lin",  "Lin FM",    SignalType::audio },
        { "pwm.env", "PWM Env",   SignalType::cv },
        { "pwm.osc", "PWM Osc",   SignalType::audio },
        { "sync",    "Sync",      SignalType::trigger },
        { "reset",   "Reset",     SignalType::trigger },
        { "width",   "Width",     SignalType::cv },
    }};

    constexpr std::array<PortInfo, VcoModule::numOutputs> kOutputs
    {{
        { "out",      "Out",      SignalType::audio },
        { "saw",      "Sawtooth", SignalType::audio },
        { "triangle", "Triangle", SignalType::audio },
        { "pulse",    "Pulse",    SignalType::audio },
        { "sine",     "Sine",     SignalType::audio },
        { "sync",     "Sync",     SignalType::trigger },
    }};

    constexpr ModuleInfo kInfo { "vco", "Voltage Controlled Oscillator", kInputs, kOutputs };

    constexpr double kKnobSmoothing   = 0.005;
    constexpr double kSwitchCrossfade = 0.002;

    constexpr VcoCore::Wave coreWaveFor (VcoModule::Waveform w) noexcept
    {
        switch (w)
        {
            case VcoModule::Waveform::sawtooth: return VcoCore::saw;
            case VcoModule::Waveform::square:
            case VcoModule::Waveform::pulse:    return VcoCore::pulse;
            case VcoModule::Waveform::triangle: return VcoCore::triangle;
            case VcoModule::Waveform::sine:     return VcoCore::sine;
        }
        return VcoCore::saw;
    }
}

namespace
{
    constexpr std::array<ModuleParameter, 13> kParameterList
    {{
        { "waveform",   "Waveform",    vcoParam (0, VcoParam::waveform) },
        { "range",      "Range",       vcoParam (0, VcoParam::range) },
        { "semitone",   "Semitone",    vcoParam (0, VcoParam::semitone) },
        { "fine",       "Fine",        vcoParam (0, VcoParam::fine) },
        { "pulsewidth", "Width",       vcoParam (0, VcoParam::pulseWidth) },
        { "phase",      "Reset Phase", vcoParam (0, VcoParam::phase) },
        { "keyboard",   "Keyboard",    vcoParam (0, VcoParam::keyboard) },
        { "fmexp",      "Exp FM",      vcoParam (0, VcoParam::fmExp) },
        { "fmlin",      "Lin FM",      vcoParam (0, VcoParam::fmLin) },
        { "pwmenv",     "PWM Env",     vcoParam (0, VcoParam::pwmEnv) },
        { "pwmosc",     "PWM Osc",     vcoParam (0, VcoParam::pwmOsc) },
        { "pitchenv",   "Pitch Mod",   vcoParam (0, VcoParam::pitchEnv) },
        { "sync",       "Sync",        ParamId::vco1Sync },
    }};
}

const ModuleInfo& VcoModule::info() const noexcept { return kInfo; }

const ModuleType& VcoModule::type() noexcept
{
    static const ModuleType type { "vco", &kInfo, kParameterList,
                                   [] (std::uint64_t seed) -> std::unique_ptr<Module> { return std::make_unique<VcoModule> (seed); } };
    return type;
}

void VcoModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    const auto value   = [&] (std::size_t i) { return static_cast<double> (p[i]); };
    const auto squared = [&] (std::size_t i) { return value (i) * value (i) / 10000.0; }; // fine control at the bottom of the knob
    constexpr std::array<int, 6> octaves { -7, -2, -1, 0, 1, 2 };                          // LO 32' 16' 8' 4' 2'

    Settings s;
    s.waveform     = static_cast<Waveform> (static_cast<int> (p[0]));
    s.octave       = octaves[static_cast<std::size_t> (p[1])];
    s.semitones    = static_cast<int> (p[2]);
    s.fineCents    = value (3);
    s.pulseWidth   = value (4) / 100.0;
    s.resetPhase   = std::fmod (value (5) / 360.0, 1.0);
    s.keyboard     = p[6] > 0.0f;
    s.expFm        = 4.0 * squared (7);
    s.linFm        = 4.0 * squared (8);
    s.pwmEnv       = 0.5 * value (9) / 100.0;
    s.pwmOsc       = 0.5 * value (10) / 100.0;
    s.pitchMod     = value (11) / 12.0;
    s.sync         = static_cast<VcoCore::Sync> (static_cast<int> (p[12]));
    s.acceptsReset = context.keyReset;
    s.driftCents   = 8.0 * context.character;
    s.jitter       = context.jitter ? 0.02 * context.character : 0.0;
    set (s);
}

bool VcoModule::isInputActive (std::size_t input) const noexcept
{
    switch (input)
    {
        case pitchIn:    return settings_.keyboard;
        case pitchModIn: return settings_.pitchMod != 0.0;
        case expFmIn:    return settings_.expFm > 0.0;
        case linFmIn:    return settings_.linFm > 0.0;
        case pwmEnvIn:   return settings_.pwmEnv != 0.0;
        case pwmOscIn:   return settings_.pwmOsc != 0.0;
        case syncIn:     return settings_.sync != VcoCore::Sync::off;
        case resetIn:    return settings_.acceptsReset;
        default:         return true;
    }
}

void VcoModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    fineVolts_.prepare (sampleRate, kKnobSmoothing);
    width_.prepare (sampleRate, kKnobSmoothing);
    expFm_.prepare (sampleRate, kKnobSmoothing);
    linFm_.prepare (sampleRate, kKnobSmoothing);
    driftVolts_.prepare (sampleRate, 0.05);
    for (auto* s : { &pitchMod_, &pwmEnv_, &pwmOsc_ })
        s->prepare (sampleRate, kKnobSmoothing);
    drift_.prepare (sampleRate, seed_);
    for (auto& gain : waveGain_)
        gain.prepare (sampleRate, kSwitchCrossfade);
    reset();
}

void VcoModule::reset() noexcept
{
    core_.reset();
    running_.fill (false);
    warmUp_.fill (0);
    fineVolts_.snapTo (fineVolts_.target());
    width_.snapTo (width_.target());
    expFm_.snapTo (expFm_.target());
    linFm_.snapTo (linFm_.target());
    driftVolts_.snapTo (driftVolts_.target());
    for (auto* s : { &pitchMod_, &pwmEnv_, &pwmOsc_ })
        s->snapTo (s->target());
    drift_.reset();
    jitterNoise_.seed (seed_ + 1000);
    for (auto& gain : waveGain_)
        gain.snapTo (gain.target());
}

void VcoModule::wake (std::uint64_t moment) noexcept
{
    reset();
    Random random (seed_ ^ moment);
    core_.reset (random.unipolar());
    drift_.restart (random.next());
    jitterNoise_.seed (random.next());

    // Fill the delay line with the waveform standing still at its starting phase,
    // so that the output begins there instead of stepping up from zero.
    VcoCore::Outputs outputs {};
    for (std::size_t w = 0; w < waves_.size(); ++w)
        if (waveGain_[w].target() > 0.0)
        {
            outputs[w]  = waves_[w].data();
            running_[w] = true;
        }
    constexpr int frames = BlepTable::kLatency;
    static_assert (frames <= kMaxModuleFrames);
    std::fill_n (increment_.begin(), frames, 0.0);
    std::fill_n (widths_.begin(), frames, width_.target());
    core_.process ({ increment_.data(), widths_.data() }, outputs, nullptr, frames);
}

void VcoModule::set (const Settings& s) noexcept
{
    settings_ = s;

    // Range and semitone are switches on the panel: they jump, as the hardware does.
    switchedVolts_ = s.octave + s.semitones / 12.0;
    fineVolts_.setTarget (s.fineCents / 1200.0);
    width_.setTarget (s.waveform == Waveform::square ? 0.5 : s.pulseWidth);
    expFm_.setTarget (s.expFm);
    linFm_.setTarget (s.linFm);
    driftVolts_.setTarget (s.driftCents / 1200.0);
    pitchMod_.setTarget (s.pitchMod);
    pwmEnv_.setTarget (s.pwmEnv);
    pwmOsc_.setTarget (s.pwmOsc);

    const auto selected = coreWaveFor (s.waveform);
    for (std::size_t w = 0; w < waveGain_.size(); ++w)
        waveGain_[w].setTarget (w == selected ? 1.0 : 0.0);
}

void VcoModule::process (const ProcessArgs& args) noexcept
{
    assert (args.numFrames <= kMaxModuleFrames);
    assert (args.inputs.size() == numInputs && args.outputs.size() == numOutputs);

    const auto frames   = static_cast<std::size_t> (args.numFrames);
    const auto* pitch   = settings_.keyboard ? args.inputs[pitchIn] : nullptr;
    const auto* tune    = args.inputs[tuneIn];
    const auto* bend    = args.inputs[pitchModIn];
    const auto* expFm   = args.inputs[expFmIn];
    const auto* linFm   = args.inputs[linFmIn];
    const auto* pwmEnv  = args.inputs[pwmEnvIn];
    const auto* pwmOsc  = args.inputs[pwmOscIn];
    const auto* widthCv = args.inputs[widthIn];
    auto* const main    = args.outputs[mainOut];

    // Knobs stand still most of the time, and then there is nothing to smooth.
    bool rests = true;
    for (const auto* s : { &fineVolts_, &width_, &expFm_, &linFm_, &driftVolts_, &pitchMod_, &pwmEnv_, &pwmOsc_ })
        rests = rests && s->isSettled();
    const auto turn = [rests] (Smoother& s) { return rests ? s.value() : s.next(); };

    for (std::size_t i = 0; i < frames; ++i)
    {
        // Half fixed tolerance, half slow wandering: the sum can never exceed driftCents.
        const auto wander = drift_.next();
        const auto drift  = turn (driftVolts_) * 0.5 * (drift_.tolerance() + wander);
        const auto depth  = turn (expFm_);
        const auto linear = turn (linFm_);

        auto volts = switchedVolts_ + turn (fineVolts_) + drift;
        if (pitch != nullptr)
            volts += pitch[i];
        if (tune != nullptr)
            volts += tune[i];
        const auto bendDepth = turn (pitchMod_);
        if (bend != nullptr)
            volts += bendDepth * bend[i];
        if (expFm != nullptr)
            volts += depth * expFm[i];

        auto increment = voltsToHz (volts) / sampleRate_;
        if (linFm != nullptr)
            increment *= std::max (0.0, 1.0 + linear * linFm[i]);
        if (settings_.jitter > 0.0)
            increment *= 1.0 + settings_.jitter * jitterNoise_.bipolar();

        increment_[i] = increment;
        const auto envDepth = turn (pwmEnv_);
        const auto oscDepth = turn (pwmOsc_);
        widths_[i]    = turn (width_) + (pwmEnv != nullptr ? envDepth * pwmEnv[i] : 0.0)
                                      + (pwmOsc != nullptr ? oscDepth * pwmOsc[i] : 0.0)
                                      + (widthCv != nullptr ? widthCv[i] : 0.0);
    }

    VcoCore::Outputs coreOut {};
    std::array<bool, VcoCore::numWaves> inMain {};

    for (std::size_t w = 0; w < waves_.size(); ++w)
    {
        auto* const direct = args.outputs[w + sawOut];
        inMain[w]          = waveGain_[w].value() > 0.0 || waveGain_[w].target() > 0.0;

        if (direct != nullptr || (main != nullptr && inMain[w]))
            coreOut[w] = waves_[w].data();

        // The core needs its latency to fill before a new waveform is valid. Hold the
        // fade until then, or it would enter with a step partway up the crossfade.
        const bool runs = coreOut[w] != nullptr;
        if (runs && ! running_[w])
            warmUp_[w] = BlepTable::kLatency;
        running_[w] = runs;
    }

    core_.process ({ increment_.data(), widths_.data(), args.inputs[syncIn], settings_.sync, settings_.resetPhase,
                     settings_.acceptsReset ? args.inputs[resetIn] : nullptr },
                   coreOut, args.outputs[syncOut], args.numFrames);

    if (main != nullptr)
        std::fill_n (main, frames, 0.0);

    for (std::size_t w = 0; w < waves_.size(); ++w)
    {
        if (inMain[w])
            for (std::size_t i = 0; i < frames; ++i)
            {
                const auto gain = warmUp_[w] > 0 ? (--warmUp_[w], waveGain_[w].value()) : waveGain_[w].next();
                if (main != nullptr)
                    main[i] += gain * waves_[w][i];
            }

        if (auto* const direct = args.outputs[w + sawOut])
            std::copy_n (waves_[w].begin(), frames, direct);
    }
}

} // namespace mm
