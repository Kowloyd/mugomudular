#include "modules/VcoModule.h"

#include "base/Math.h"

#include <cassert>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, VcoModule::numInputs> kInputs
    {{
        { "pitch", "1V/Oct", SignalType::cv },
    }};

    constexpr std::array<PortInfo, VcoModule::numOutputs> kOutputs
    {{
        { "out",      "Out",      SignalType::audio },
        { "saw",      "Sawtooth", SignalType::audio },
        { "triangle", "Triangle", SignalType::audio },
        { "pulse",    "Pulse",    SignalType::audio },
        { "sine",     "Sine",     SignalType::audio },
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
    level_.prepare (sampleRate, kKnobSmoothing);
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
    level_.snapTo (level_.target());
    for (auto& gain : waveGain_)
        gain.snapTo (gain.target());
}

void VcoModule::set (const Settings& s) noexcept
{
    // Range and semitone are switches on the panel: they jump, as the hardware does.
    switchedVolts_ = s.octave + s.semitones / 12.0;
    fineVolts_.setTarget (s.fineCents / 1200.0);
    width_.setTarget (s.waveform == Waveform::square ? 0.5 : s.pulseWidth);
    level_.setTarget (s.level);

    const auto selected = coreWaveFor (s.waveform);
    for (std::size_t w = 0; w < waveGain_.size(); ++w)
        waveGain_[w].setTarget (w == selected ? 1.0 : 0.0);
}

void VcoModule::process (const ProcessArgs& args) noexcept
{
    assert (args.numFrames <= kMaxModuleFrames);
    assert (args.inputs.size() == numInputs && args.outputs.size() == numOutputs);

    const auto frames  = static_cast<std::size_t> (args.numFrames);
    const auto* pitch  = args.inputs[pitchIn];
    auto* const main   = args.outputs[mainOut];

    for (std::size_t i = 0; i < frames; ++i)
    {
        const auto volts = switchedVolts_ + fineVolts_.next() + (pitch != nullptr ? pitch[i] : 0.0);
        increment_[i]    = voltsToHz (volts) / sampleRate_;
        widths_[i]       = width_.next();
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

    core_.process (increment_.data(), widths_.data(), coreOut, args.numFrames);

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

    for (std::size_t i = 0; i < frames; ++i)
    {
        const auto level = level_.next();
        if (main != nullptr)
            main[i] *= level;
    }
}

} // namespace mm
