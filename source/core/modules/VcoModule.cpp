#include "modules/VcoModule.h"

#include "base/Math.h"

#include <cassert>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, VcoModule::numInputs> kInputs
    {{
        { "pitch",  "1V/Oct", SignalType::cv },
        { "fm.exp", "Exp FM", SignalType::audio },
        { "fm.lin", "Lin FM", SignalType::audio },
        { "pwm",    "PWM",    SignalType::cv },
        { "sync",   "Sync",   SignalType::trigger },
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

const ModuleInfo& VcoModule::info() const noexcept { return kInfo; }

void VcoModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    fineVolts_.prepare (sampleRate, kKnobSmoothing);
    width_.prepare (sampleRate, kKnobSmoothing);
    expFm_.prepare (sampleRate, kKnobSmoothing);
    linFm_.prepare (sampleRate, kKnobSmoothing);
    driftVolts_.prepare (sampleRate, 0.05);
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

    const auto selected = coreWaveFor (s.waveform);
    for (std::size_t w = 0; w < waveGain_.size(); ++w)
        waveGain_[w].setTarget (w == selected ? 1.0 : 0.0);
}

void VcoModule::process (const ProcessArgs& args) noexcept
{
    assert (args.numFrames <= kMaxModuleFrames);
    assert (args.inputs.size() == numInputs && args.outputs.size() == numOutputs);

    const auto frames   = static_cast<std::size_t> (args.numFrames);
    const auto* pitch   = args.inputs[pitchIn];
    const auto* expFm   = args.inputs[expFmIn];
    const auto* linFm   = args.inputs[linFmIn];
    const auto* pwm     = args.inputs[pwmIn];
    auto* const main    = args.outputs[mainOut];

    for (std::size_t i = 0; i < frames; ++i)
    {
        // Half fixed tolerance, half slow wandering: the sum can never exceed driftCents.
        const auto wander = drift_.next();
        const auto drift  = driftVolts_.next() * 0.5 * (drift_.tolerance() + wander);
        const auto depth  = expFm_.next();
        const auto linear = linFm_.next();

        auto volts = switchedVolts_ + fineVolts_.next() + drift;
        if (pitch != nullptr)
            volts += pitch[i];
        if (expFm != nullptr)
            volts += depth * expFm[i];

        auto increment = voltsToHz (volts) / sampleRate_;
        if (linFm != nullptr)
            increment *= std::max (0.0, 1.0 + linear * linFm[i]);
        if (settings_.jitter > 0.0)
            increment *= 1.0 + settings_.jitter * jitterNoise_.bipolar();

        increment_[i] = increment;
        widths_[i]    = width_.next() + (pwm != nullptr ? pwm[i] : 0.0);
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

    core_.process ({ increment_.data(), widths_.data(), args.inputs[syncIn], settings_.sync, settings_.resetPhase },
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
