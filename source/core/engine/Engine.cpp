#include "engine/Engine.h"

#include "base/Math.h"
#include "base/ScopedFlushToZero.h"
#include "dsp/Saturator.h"

namespace mm
{

namespace
{
    /** Protects ears and speakers from extreme patches. Untouched up to +6 dBFS, which
        ordinary sounds never reach, and rounded off towards +12 dBFS above it. */
    double protect (double x) noexcept
    {
        constexpr double threshold = 2.0;
        const auto magnitude = std::abs (x);
        return magnitude <= threshold ? x
                                      : std::copysign (threshold + threshold * saturate ((magnitude - threshold) / threshold), x);
    }
}

void Engine::prepare (double sampleRate)
{
    masterGain_.prepare (sampleRate, 0.010);
    readParameters();
    voice_.prepare (sampleRate);
    reset();
}

void Engine::reset() noexcept
{
    readParameters();
    voice_.reset();
    masterGain_.snapTo (masterGain_.target());
    peak_.store (0.0f, std::memory_order_relaxed);
    gateOpen_.store (false, std::memory_order_relaxed);
}

void Engine::readParameters() noexcept
{
    const auto value = [this] (ParamId id) { return static_cast<double> (parameters_.get (id)); };
    const auto index = [this] (ParamId id) { return static_cast<int> (parameters_.get (id)); };

    const auto percent = [&] (ParamId id) { return value (id) / 100.0; };
    const auto isOn    = [&] (ParamId id) { return index (id) != 0; };

    // 100 % character: each oscillator stays within 8 cents, the shared drift within 3,
    // and the filter within a quarter of a semitone.
    const auto character  = percent (ParamId::analogAmount);
    const int factor      = 1 << index (ParamId::oversampling);

    MonoVoice::Settings s;

    for (std::size_t n = 0; n < kNumVcos; ++n)
    {
        const auto id = [n] (VcoParam p) { return vcoParam (n, p); };
        auto& vco = s.vcos[n];
        auto& m   = vco.module;

        constexpr int octaves[] { -7, -2, -1, 0, 1, 2 }; // LO 32' 16' 8' 4' 2'
        m.waveform   = static_cast<VcoModule::Waveform> (index (id (VcoParam::waveform)));
        m.octave     = octaves[index (id (VcoParam::range))];
        m.semitones  = index (id (VcoParam::semitone));
        m.fineCents  = value (id (VcoParam::fine));
        m.pulseWidth = percent (id (VcoParam::pulseWidth));
        m.resetPhase = std::fmod (value (id (VcoParam::phase)) / 360.0, 1.0);
        m.sync       = n < 3 ? static_cast<VcoCore::Sync> (index (static_cast<ParamId> (indexOf (ParamId::vco1Sync) + n)))
                             : VcoCore::Sync::off;

        // Squared, for fine control of vibrato at the bottom of the knob.
        const auto expFm = percent (id (VcoParam::fmExp));
        const auto linFm = percent (id (VcoParam::fmLin));
        m.expFm      = 4.0 * expFm * expFm;
        m.linFm      = 4.0 * linFm * linFm;
        m.driftCents = 8.0 * character;
        m.jitter     = isOn (ParamId::analogJitter) ? 0.02 * character : 0.0;

        vco.keyboard = isOn (id (VcoParam::keyboard));
        vco.pwmEnv   = percent (id (VcoParam::pwmEnv));
        vco.pwmOsc   = percent (id (VcoParam::pwmOsc));
        vco.pitchEnv = value (id (VcoParam::pitchEnv)) / 12.0;
        s.mixer.levels[n] = percent (id (VcoParam::level));
    }

    s.noise = { isOn (ParamId::noiseType), value (ParamId::noiseLowPass), value (ParamId::noiseHighPass) };

    const auto routing        = index (ParamId::mixerRouting);
    s.mixer.levels[4]         = percent (ParamId::noiseLevel);
    s.mixer.levels[5]         = percent (ParamId::externalLevel);
    s.mixer.ring              = percent (ParamId::ringLevel);
    s.mixer.feedback          = 1.5 * percent (ParamId::feedback);
    s.mixer.saturation        = percent (ParamId::saturation);
    s.mixer.vco4Direct        = routing == 1 || routing == 3;
    s.mixer.noiseDirect       = routing == 2 || routing == 3;
    s.mixer.oversampling      = factor;

    s.filter.mode             = static_cast<LadderFilterModule::Mode> (index (ParamId::filterMode));
    s.filter.cutoffHz         = value (ParamId::filterCutoff);
    s.filter.widthOctaves     = value (ParamId::filterWidth);
    s.filter.resonance        = percent (ParamId::filterResonance);
    s.filter.driveDb          = value (ParamId::filterDrive);
    s.filter.bass             = percent (ParamId::filterBass);
    s.filter.keyTracking      = percent (ParamId::filterTrack);
    s.filter.gainDb           = value (ParamId::filterGain);
    s.filter.toleranceVolts   = 0.25 / 12.0 * character;
    s.filter.oversampling     = factor;
    s.filterEnv               = value (ParamId::filterEnv);
    s.filterFmOsc             = 5.0 * percent (ParamId::filterFmOsc);
    s.filterFmNoise           = 5.0 * percent (ParamId::filterFmNoise);

    s.multimode = { static_cast<MultimodeFilterModule::Mode> (index (ParamId::multiMode)), value (ParamId::multiCutoff),
                    percent (ParamId::multiResonance), percent (ParamId::multiTrack) };
    s.multimodeEnv = value (ParamId::multiEnv);

    s.bank.on  = isOn (ParamId::bankSwitch);
    s.bank.mix = percent (ParamId::bankMix);
    for (std::size_t b = 0; b < kNumBankBands; ++b)
        s.bank.levels[b] = percent (bankParam (b));

    s.response      = static_cast<VcaModule::Response> (index (ParamId::ampResponse));
    s.ampModulation = percent (ParamId::ampModulation);

    for (std::size_t n = 0; n < kNumEnvelopes; ++n)
    {
        const auto id = [n] (EnvParam p) { return envParam (n, p); };
        auto& e = s.envelopes[n];
        e.attack  = value (id (EnvParam::attack)) / 1000.0;
        e.decay   = value (id (EnvParam::decay)) / 1000.0;
        e.sustain = percent (id (EnvParam::sustain));
        e.release = value (id (EnvParam::release)) / 1000.0;
        e.velocitySensitivity = percent (id (EnvParam::velocity));
        e.type    = static_cast<Envelope::Type> (index (id (EnvParam::type)));
        e.trigger = static_cast<Envelope::Trigger> (index (id (EnvParam::trigger)));
        e.curve   = static_cast<Envelope::Curve> (index (id (EnvParam::curve)));
    }

    s.glideSeconds     = value (ParamId::glideTime) / 1000.0 / 4.0; // the knob shows time to reach 98 %
    s.bendRangeVolts   = value (ParamId::pitchBendRange) / 12.0;
    s.tuneVolts        = value (ParamId::masterTune) / 1200.0;
    s.temperatureVolts = 3.0 * character / 1200.0;
    s.keyReset         = isOn (ParamId::keyReset);
    voice_.set (s);

    masterGain_.setTarget (decibelsToGain (value (ParamId::masterLevel)));
}

template <typename Sample>
void Engine::process (const Sample* const* inputs, int numInputs, Sample* const* outputs, int numChannels, int numFrames,
                      std::span<const NoteEvent> events) noexcept
{
    const ScopedFlushToZero flushDenormals;

    readParameters();

    auto next = events.begin();
    int done  = 0;
    float peak = 0.0f;

    const auto applyEventsUpTo = [&] (int position)
    {
        for (; next != events.end() && next->offset <= position; ++next)
            voice_.handle (*next);
    };

    while (done < numFrames)
    {
        applyEventsUpTo (done);

        const auto untilEvent = next != events.end() ? next->offset - done : numFrames - done;
        const auto frames     = std::min ({ kMaxModuleFrames, numFrames - done, untilEvent });

        // Copied before anything is written, because hosts reuse input memory for output.
        for (std::size_t i = 0; numInputs > 0 && i < static_cast<std::size_t> (frames); ++i)
        {
            double sum = 0.0;
            for (int channel = 0; channel < numInputs; ++channel)
                sum += static_cast<double> (inputs[channel][done + static_cast<int> (i)]);
            external_[i] = std::isfinite (sum) ? std::clamp (sum / numInputs, -4.0, 4.0) : 0.0;
        }

        voice_.render (numInputs > 0 ? external_.data() : nullptr, buffer_.data(), frames);

        bool finite = true;
        for (std::size_t i = 0; i < static_cast<std::size_t> (frames); ++i)
        {
            buffer_[i] = protect (buffer_[i] * masterGain_.next());
            finite = finite && std::isfinite (buffer_[i]);
            peak   = std::max (peak, static_cast<float> (std::abs (buffer_[i])));
        }

        // Last line of defence: never hand NaN or infinity to the host.
        if (! finite)
        {
            buffer_.fill (0.0);
            voice_.reset();
            masterGain_.snapTo (masterGain_.target());
            peak = 0.0f;
            faults_.fetch_add (1, std::memory_order_relaxed);
        }

        for (int channel = 0; channel < numChannels; ++channel)
            for (int i = 0; i < frames; ++i)
                outputs[channel][done + i] = static_cast<Sample> (buffer_[static_cast<std::size_t> (i)]);

        done += frames;
    }

    // Late or zero-length-block events are applied now rather than lost.
    for (; next != events.end(); ++next)
        voice_.handle (*next);

    if (peak > peak_.load (std::memory_order_relaxed))
        peak_.store (peak, std::memory_order_relaxed);
    gateOpen_.store (voice_.isGateOpen(), std::memory_order_relaxed);
}

template void Engine::process<float> (const float* const*, int, float* const*, int, int, std::span<const NoteEvent>) noexcept;
template void Engine::process<double> (const double* const*, int, double* const*, int, int, std::span<const NoteEvent>) noexcept;

} // namespace mm
