#include "engine/MonoVoice.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    constexpr double kKnobSmoothing = 0.005;
    constexpr double kBendSmoothing = 0.003;

    // Any fixed values do; they only have to differ.
    constexpr std::uint64_t kNoiseSeed = 0x923, kFilterSeed = 0x904, kTemperatureSeed = 0x20c;
}

MonoVoice::MonoVoice()
    : vcos_ { VcoModule (0x921a), VcoModule (0x921b), VcoModule (0x921c), VcoModule (0x921d) },
      noise_ (kNoiseSeed), filter_ (kFilterSeed)
{
}

void MonoVoice::prepare (double sampleRate)
{
    for (auto& vco : vcos_)
        vco.prepare (sampleRate);
    noise_.prepare (sampleRate);
    mixer_.prepare (sampleRate);
    filter_.prepare (sampleRate);
    multimode_.prepare (sampleRate);
    bank_.prepare (sampleRate);
    vca_.prepare (sampleRate);
    for (auto& e : envelopes_)
        e.prepare (sampleRate);
    temperature_.prepare (sampleRate, kTemperatureSeed);

    pitch_.prepare (sampleRate, settings_.glideSeconds);
    bend_.prepare (sampleRate, kBendSmoothing);
    for (auto* s : { &tune_, &filterEnv_, &filterFmOsc_, &filterFmNoise_, &multimodeEnv_, &ampModulation_ })
        s->prepare (sampleRate, kKnobSmoothing);
    temperatureVolts_.prepare (sampleRate, 0.05);
    for (auto* group : { &pwmEnv_, &pwmOsc_, &pitchEnv_ })
        for (auto& s : *group)
            s.prepare (sampleRate, kKnobSmoothing);

    set (settings_); // coefficients that depend on the sample rate
    reset();
}

void MonoVoice::reset() noexcept
{
    for (auto& vco : vcos_)
        vco.reset();
    noise_.reset();
    mixer_.reset();
    filter_.reset();
    multimode_.reset();
    bank_.reset();
    vca_.reset();
    for (auto& e : envelopes_)
        e.reset();
    temperature_.reset();
    keys_.clear();
    bendPosition_ = 0.0;
    feedback_     = 0.0;
    hasPlayed_    = false;
    pitch_.snapTo (0.0);
    bend_.snapTo (0.0);
    for (auto* s : { &tune_, &filterEnv_, &filterFmOsc_, &filterFmNoise_, &multimodeEnv_, &ampModulation_, &temperatureVolts_ })
        s->snapTo (s->target());
    for (auto* group : { &pwmEnv_, &pwmOsc_, &pitchEnv_ })
        for (auto& s : *group)
            s.snapTo (s.target());
}

void MonoVoice::set (const Settings& s) noexcept
{
    settings_ = s;
    for (std::size_t i = 0; i < vcos_.size(); ++i)
    {
        vcos_[i].set (s.vcos[i].module);
        pwmEnv_[i].setTarget (0.5 * s.vcos[i].pwmEnv);
        pwmOsc_[i].setTarget (0.5 * s.vcos[i].pwmOsc);
        pitchEnv_[i].setTarget (s.vcos[i].pitchEnv);
    }
    noise_.set (s.noise);
    mixer_.set (s.mixer);
    filter_.set (s.filter);
    multimode_.set (s.multimode);
    bank_.set (s.bank);
    vca_.set (s.response);
    for (std::size_t i = 0; i < envelopes_.size(); ++i)
        envelopes_[i].set (s.envelopes[i]);

    filterEnv_.setTarget (s.filterEnv);
    filterFmOsc_.setTarget (s.filterFmOsc);
    filterFmNoise_.setTarget (s.filterFmNoise);
    multimodeEnv_.setTarget (s.multimodeEnv);
    ampModulation_.setTarget (s.ampModulation);
    temperatureVolts_.setTarget (s.temperatureVolts);
    pitch_.setTimeConstant (s.glideSeconds);
    bend_.setTarget (bendPosition_ * s.bendRangeVolts);
    tune_.setTarget (s.tuneVolts);
}

void MonoVoice::handle (const NoteEvent& e) noexcept
{
    switch (e.type)
    {
        case NoteEvent::Type::noteOn:
        {
            const bool legato = ! keys_.empty();
            keys_.press (e.note);
            follow (true, static_cast<double> (e.value), legato);
            break;
        }

        case NoteEvent::Type::noteOff:
            keys_.release (e.note);
            follow (false, 0.0, false);
            break;

        case NoteEvent::Type::pitchBend:
            bendPosition_ = static_cast<double> (e.value);
            bend_.setTarget (bendPosition_ * settings_.bendRangeVolts);
            break;

        case NoteEvent::Type::allNotesOff:
            keys_.clear();
            follow (false, 0.0, false);
            break;

        case NoteEvent::Type::allSoundOff:
            keys_.clear();
            for (auto& envelope : envelopes_)
                envelope.silence();
            break;
    }
}

void MonoVoice::follow (bool newKey, double velocity, bool legato) noexcept
{
    const auto note = keys_.current();

    if (! note)
    {
        for (auto& envelope : envelopes_)
            envelope.noteOff();
        return;
    }

    const auto volts = noteToVolts (*note);

    // The very first note has nothing to glide from.
    if (hasPlayed_)
        pitch_.setTarget (volts);
    else
        pitch_.snapTo (volts);
    hasPlayed_ = true;

    // Falling back to a key that is still held changes the pitch but triggers nothing.
    if (! newKey)
        return;

    for (auto& envelope : envelopes_)
        envelope.noteOn (velocity, legato);

    if (settings_.keyReset)
        for (auto& vco : vcos_)
            vco.restartPhase();
}

void MonoVoice::renderVco (std::size_t index, const double* modulator, const double* sync, int numFrames) noexcept
{
    const auto& base = settings_.vcos[index].keyboard ? keyCv_ : freeCv_;
    const auto& env  = env_[2];

    for (std::size_t i = 0; i < static_cast<std::size_t> (numFrames); ++i)
    {
        vcoPitch_[i] = base[i] + pitchEnv_[index].next() * env[i];
        vcoWidth_[i] = pwmEnv_[index].next() * env[i] + pwmOsc_[index].next() * modulator[i];
    }

    const std::array<const double*, VcoModule::numInputs> in { vcoPitch_.data(), modulator, modulator, vcoWidth_.data(), sync };
    const std::array<double*, VcoModule::numOutputs> out { audio_[index].data(), nullptr, nullptr, nullptr, nullptr, sync_[index].data() };
    vcos_[index].process ({ in, out, numFrames });
}

/** Mixer to VCA. With feedback in use this runs one frame at a time, so the loop delay is
    exactly one sample plus the oversampling filters. */
void MonoVoice::renderChain (const double* external, double* out, std::size_t at, int numFrames) noexcept
{
    const std::array<const double*, MixerModule::numInputs> mixerIn {
        audio_[0].data() + at, audio_[1].data() + at, audio_[2].data() + at, audio_[3].data() + at,
        noiseAudio_.data() + at, external != nullptr ? external + at : nullptr, numFrames == 1 ? &feedback_ : nullptr };
    const std::array<double*, MixerModule::numOutputs> mixerOut { mix_.data() + at, direct_.data() + at };
    mixer_.process ({ mixerIn, mixerOut, numFrames });

    const std::array<double*, 1> work { work_.data() + at };

    const std::array<const double*, LadderFilterModule::numInputs> filterIn { mix_.data() + at, keyCv_.data() + at, filterCv_.data() + at };
    filter_.process ({ filterIn, work, numFrames });

    const std::array<const double*, MultimodeFilterModule::numInputs> multimodeIn { work_.data() + at, keyCv_.data() + at, multimodeCv_.data() + at };
    multimode_.process ({ multimodeIn, work, numFrames });

    const std::array<const double*, FilterBankModule::numInputs> bankIn { work_.data() + at };
    bank_.process ({ bankIn, work, numFrames });

    for (std::size_t i = at; i < at + static_cast<std::size_t> (numFrames); ++i)
        work_[i] += direct_[i];

    const std::array<const double*, VcaModule::numInputs> vcaIn { work_.data() + at, env_[0].data() + at, ampMod_.data() + at };
    const std::array<double*, VcaModule::numOutputs> vcaOut { out + at };
    vca_.process ({ vcaIn, vcaOut, numFrames });
}

void MonoVoice::render (const double* external, double* out, int numFrames) noexcept
{
    const auto frames = static_cast<std::size_t> (numFrames);

    for (std::size_t i = 0; i < frames; ++i)
    {
        freeCv_[i] = bend_.next() + tune_.next() + temperatureVolts_.next() * temperature_.next();
        keyCv_[i]  = pitch_.next() + freeCv_[i];
        for (std::size_t e = 0; e < envelopes_.size(); ++e)
            env_[e][i] = envelopes_[e].next();
    }

    const std::array<double*, NoiseModule::numOutputs> noiseOut { noiseAudio_.data(), nullptr, nullptr };
    noise_.process ({ {}, noiseOut, numFrames });

    // The oscillators run even while the gate is closed, as in the hardware:
    // each note picks up the waveform wherever its phase happens to be.
    renderVco (3, noiseAudio_.data(), nullptr, numFrames);
    renderVco (2, audio_[3].data(), sync_[3].data(), numFrames);
    renderVco (0, audio_[2].data(), sync_[2].data(), numFrames);
    renderVco (1, audio_[2].data(), sync_[0].data(), numFrames);

    for (std::size_t i = 0; i < frames; ++i)
    {
        filterCv_[i]    = filterEnv_.next() * env_[1][i] + filterFmOsc_.next() * audio_[2][i] + filterFmNoise_.next() * noiseAudio_[i];
        multimodeCv_[i] = multimodeEnv_.next() * env_[3][i];
        ampMod_[i]      = ampModulation_.next() * audio_[2][i];
    }

    if (! mixer_.usesFeedback())
    {
        renderChain (external, out, 0, numFrames);
        feedback_ = out[frames - 1];
        return;
    }

    for (std::size_t i = 0; i < frames; ++i)
    {
        renderChain (external, out, i, 1);
        feedback_ = out[i];
    }
}

} // namespace mm
