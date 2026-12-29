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

Engine::Engine()
    : voices_ { Voice (0), Voice (1), Voice (2), Voice (3), Voice (4), Voice (5), Voice (6), Voice (7),
                Voice (8), Voice (9), Voice (10), Voice (11), Voice (12), Voice (13), Voice (14), Voice (15) },
      mono_ (voices_, controllers_),
      poly_ (voices_, controllers_)
{
}

void Engine::prepare (double sampleRate)
{
    masterGain_.prepare (sampleRate, 0.010);
    for (auto& voice : voices_)
        voice.prepare (sampleRate);
    reset();
}

void Engine::reset() noexcept
{
    clock_    = 0;
    applyAll_ = true;
    controllers_.reset();
    readParameters();
    mono_.clear();
    poly_.clear();
    if (! isPoly_)
        mono_.clear(); // last word on the voices' places in the stack
    for (auto& voice : voices_)
        voice.reset();
    masterGain_.snapTo (masterGain_.target());
    peak_.store (0.0f, std::memory_order_relaxed);
    gateOpen_.store (false, std::memory_order_relaxed);
    active_.store (0, std::memory_order_relaxed);
}

/** Deriving all settings costs far more than comparing the values, which rarely change. */
void Engine::readParameters() noexcept
{
    bool changed = applyAll_;
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        const auto now = parameters_.get (static_cast<ParamId> (i));
        changed        = changed || now != applied_[i];
        applied_[i]    = now;
    }
    applyAll_ = false;
    if (changed)
        applyParameters();
}

void Engine::applyParameters() noexcept
{
    const auto value = [this] (ParamId id) { return static_cast<double> (applied_[indexOf (id)]); };
    const auto index = [this] (ParamId id) { return static_cast<int> (applied_[indexOf (id)]); };

    const auto percent = [&] (ParamId id) { return value (id) / 100.0; };
    const auto isOn    = [&] (ParamId id) { return index (id) != 0; };

    // 100 % character: each oscillator stays within 8 cents, the shared drift within 3,
    // and the filter within a quarter of a semitone.
    const auto character  = percent (ParamId::analogAmount);
    const int factor      = 1 << index (ParamId::oversampling);

    Voice::Settings s;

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

    const auto squared = [&] (ParamId id) { return percent (id) * percent (id); };
    s.glideType        = static_cast<PitchGlide::Type> (index (ParamId::glideType));
    s.glideSeconds     = value (ParamId::glideTime) / 1000.0;
    s.tuneVolts        = value (ParamId::masterTune) / 1200.0;
    s.temperatureVolts = 3.0 * character / 1200.0;
    s.keyReset         = isOn (ParamId::keyReset);
    s.wheelVibrato     = squared (ParamId::wheelVibrato); // up to an octave
    s.pressureVibrato  = squared (ParamId::pressureVibrato);
    s.wheelCutoff      = value (ParamId::wheelCutoff);
    s.pressureCutoff   = value (ParamId::pressureCutoff);
    s.timbreCutoff     = value (ParamId::timbreCutoff);
    for (auto& voice : voices_)
        voice.set (s, clock_);

    controllers_.set ({ value (ParamId::pitchBendRange) / 12.0, value (ParamId::mpeBendRange) / 12.0, isOn (ParamId::mpeSwitch) });

    const bool wantsPoly = isOn (ParamId::voiceMode);
    if (wantsPoly != isPoly_)
    {
        // The two keyboards share the voices, so changing over ends whatever is sounding.
        isPoly_ = wantsPoly;
        for (auto& voice : voices_)
            voice.silence();
        if (isPoly_)
            poly_.clear();
        else
            mono_.clear();
    }

    const bool legatoGlide = isOn (ParamId::glideMode);
    if (isPoly_)
        poly_.set ({ static_cast<PolyEngine::Allocation> (index (ParamId::polyAllocation)),
                     static_cast<std::size_t> (index (ParamId::polyVoices)), legatoGlide, s.glideSeconds > 0.0 });
    else
        mono_.set ({ static_cast<NoteStack::Priority> (index (ParamId::monoPriority)),
                     static_cast<std::size_t> (index (ParamId::unisonVoices)), value (ParamId::unisonDetune) / 1200.0,
                     percent (ParamId::unisonSpread), legatoGlide });

    // Bend ranges and expression depths may have changed under held notes.
    if (isPoly_)
        poly_.controllersChanged();
    else
        mono_.controllersChanged();

    masterGain_.setTarget (decibelsToGain (value (ParamId::masterLevel)));
}

void Engine::handle (const NoteEvent& e, std::uint64_t now) noexcept
{
    const bool isController = controllers_.handle (e);
    const auto pass = [&] (auto& engine)
    {
        if (isController)
            engine.controllersChanged();
        else
            engine.handle (e, now);
    };

    if (isPoly_)
        pass (poly_);
    else
        pass (mono_);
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
            handle (*next, clock_);
    };

    while (done < numFrames)
    {
        applyEventsUpTo (done);

        const auto untilEvent = next != events.end() ? next->offset - done : numFrames - done;
        const auto frames     = std::min ({ kMaxModuleFrames, numFrames - done, untilEvent });
        const auto count      = static_cast<std::size_t> (frames);

        // Copied before anything is written, because hosts reuse input memory for output.
        for (std::size_t i = 0; numInputs > 0 && i < count; ++i)
        {
            double sum = 0.0;
            for (int channel = 0; channel < numInputs; ++channel)
                sum += static_cast<double> (inputs[channel][done + static_cast<int> (i)]);
            external_[i] = std::isfinite (sum) ? std::clamp (sum / numInputs, -4.0, 4.0) : 0.0;
        }

        std::fill_n (left_.begin(), count, 0.0);
        std::fill_n (right_.begin(), count, 0.0);
        for (auto& voice : voices_)
            if (! voice.isIdle())
                voice.renderAdding (numInputs > 0 ? external_.data() : nullptr, left_.data(), right_.data(), frames);

        bool finite = true;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto gain = masterGain_.next();
            if (numChannels == 1)
                left_[i] = right_[i] = 0.5 * (left_[i] + right_[i]);
            left_[i]  = protect (left_[i] * gain);
            right_[i] = protect (right_[i] * gain);
            finite = finite && std::isfinite (left_[i]) && std::isfinite (right_[i]);
            peak   = std::max (peak, static_cast<float> (std::max (std::abs (left_[i]), std::abs (right_[i]))));
        }

        // Last line of defence: never hand NaN or infinity to the host.
        if (! finite)
        {
            left_.fill (0.0);
            right_.fill (0.0);
            const auto position = clock_;
            reset();
            clock_ = position;
            peak   = 0.0f;
            faults_.fetch_add (1, std::memory_order_relaxed);
        }

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto& side = channel % 2 == 0 ? left_ : right_;
            for (int i = 0; i < frames; ++i)
                outputs[channel][done + i] = static_cast<Sample> (side[static_cast<std::size_t> (i)]);
        }

        done += frames;
        clock_ += count;
    }

    // Late or zero-length-block events are applied now rather than lost.
    for (; next != events.end(); ++next)
        handle (*next, clock_);

    std::uint32_t active = 0;
    for (std::size_t i = 0; i < kMaxVoices; ++i)
        active |= voices_[i].isIdle() ? 0u : 1u << i;

    if (peak > peak_.load (std::memory_order_relaxed))
        peak_.store (peak, std::memory_order_relaxed);
    gateOpen_.store (isPoly_ ? poly_.isGateOpen() : mono_.isGateOpen(), std::memory_order_relaxed);
    active_.store (active, std::memory_order_relaxed);
}

template void Engine::process<float> (const float* const*, int, float* const*, int, int, std::span<const NoteEvent>) noexcept;
template void Engine::process<double> (const double* const*, int, double* const*, int, int, std::span<const NoteEvent>) noexcept;

} // namespace mm
