#include "engine/Voice.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    constexpr double kKnobSmoothing       = 0.005;
    constexpr double kExpressionSmoothing = 0.003;

    /** Longer than any control needs to fade to exactly zero. */
    constexpr double kStopAfterSeconds = 0.15;

    // Any fixed values do; they only have to differ.
    constexpr std::uint64_t kNoiseSeed = 0x923, kFilterSeed = 0x904, kTemperatureSeed = 0x20c;

    std::uint64_t seedFor (std::size_t voice, std::uint64_t component) noexcept
    {
        return Random (component + 0x10000 * voice).next();
    }
}

Voice::Voice (std::size_t index)
    : vcos_ { VcoModule (seedFor (index, 0x921a)), VcoModule (seedFor (index, 0x921b)),
              VcoModule (seedFor (index, 0x921c)), VcoModule (seedFor (index, 0x921d)) },
      noise_ (seedFor (index, kNoiseSeed)),
      filter_ (seedFor (index, kFilterSeed)),
      seed_ (seedFor (index, kTemperatureSeed))
{
}

void Voice::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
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
    temperature_.prepare (sampleRate, seed_);

    pitch_.prepare (sampleRate);
    for (auto* s : { &tune_, &filterEnv_, &filterFmOsc_, &filterFmNoise_, &multimodeEnv_, &ampModulation_, &detune_, &left_, &right_ })
        s->prepare (sampleRate, kKnobSmoothing);
    for (auto* s : { &bend_, &vibrato_, &expressionCutoff_ })
        s->prepare (sampleRate, kExpressionSmoothing);
    temperatureVolts_.prepare (sampleRate, 0.05);
    for (auto* group : { &pwmEnv_, &pwmOsc_, &pitchEnv_ })
        for (auto& s : *group)
            s.prepare (sampleRate, kKnobSmoothing);

    setPlace (0.0, 0.0, 1.0);
    set (settings_, 0); // coefficients that depend on the sample rate
    reset();
}

void Voice::reset() noexcept
{
    for (auto& e : envelopes_)
        e.reset();
    pitch_.jumpTo (0.0);
    expression_     = {};
    stealCountdown_ = 0;
    releasePending_ = false;
    express (expression_);
    snapControls();
}

void Voice::snapControls() noexcept
{
    for (auto* s : { &tune_, &filterEnv_, &filterFmOsc_, &filterFmNoise_, &multimodeEnv_, &ampModulation_, &temperatureVolts_,
                     &bend_, &vibrato_, &expressionCutoff_, &detune_, &left_, &right_ })
        s->snapTo (s->target());
    for (auto* group : { &pwmEnv_, &pwmOsc_, &pitchEnv_ })
        for (auto& s : *group)
            s.snapTo (s.target());
}

void Voice::wake (std::uint64_t now) noexcept
{
    for (std::size_t i = 0; i < vcos_.size(); ++i)
    {
        vcos_[i].wake (now);
        running_[i]     = needed_[i];
        unneededFor_[i] = 0;
        audio_[i].fill (0.0);
        sync_[i].fill (0.0);
    }
    for (auto& e : envelopes_)
        e.reset(); // the slower ones may have stopped halfway through their release
    noise_.wake (now);
    mixer_.reset();
    filter_.wake (now);
    multimode_.reset();
    bank_.reset();
    temperature_.restart (Random (seed_ ^ now).next());
    feedback_ = 0.0;
    snapControls();

    // Fills the oscillators' delay lines and lets the filters settle, unheard, so that even
    // the fastest attack opens onto a running signal.
    for (int i = 0; i < 2; ++i)
        renderSection (nullptr, output_.data(), kMaxModuleFrames);
}

void Voice::set (const Settings& s, std::uint64_t now) noexcept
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
    pitch_.set (s.glideType, s.glideSeconds);
    tune_.setTarget (s.tuneVolts);
    express (expression_);

    // Which oscillators does anything listen to? Follow the wiring backwards.
    const auto modulated = [&] (std::size_t n, VcoCore::Sync sync)
    {
        const auto& vco = s.vcos[n];
        return needed_[n] && (vco.module.expFm > 0.0 || vco.module.linFm > 0.0 || vco.pwmOsc > 0.0 || sync != VcoCore::Sync::off);
    };
    const auto& level = s.mixer.levels;
    needed_[1] = level[1] > 0.0 || s.mixer.ring > 0.0;
    needed_[0] = level[0] > 0.0 || s.mixer.ring > 0.0 || (needed_[1] && s.vcos[1].module.sync != VcoCore::Sync::off);
    needed_[2] = level[2] > 0.0 || s.filterFmOsc > 0.0 || s.ampModulation > 0.0 || s.wheelVibrato > 0.0 || s.pressureVibrato > 0.0
              || modulated (0, s.vcos[0].module.sync) || modulated (1, VcoCore::Sync::off);
    needed_[3] = level[3] > 0.0 || modulated (2, s.vcos[2].module.sync);

    for (std::size_t i = 0; i < vcos_.size(); ++i)
        if (needed_[i])
        {
            unneededFor_[i] = 0;
            if (! running_[i])
            {
                running_[i] = true;
                vcos_[i].wake (now);
            }
        }
}

void Voice::setPlace (double detuneVolts, double pan, double gain) noexcept
{
    detune_.setTarget (detuneVolts);
    left_.setTarget (gain * std::min (1.0, 1.0 - pan));
    right_.setTarget (gain * std::min (1.0, 1.0 + pan));
}

void Voice::express (const Expression& e) noexcept
{
    expression_ = e;
    bend_.setTarget (e.bendVolts);
    vibrato_.setTarget (e.wheel * settings_.wheelVibrato + e.pressure * settings_.pressureVibrato);
    expressionCutoff_.setTarget (e.wheel * settings_.wheelCutoff + e.pressure * settings_.pressureCutoff + e.timbre * settings_.timbreCutoff);
}

void Voice::moveTo (double volts, bool glide) noexcept
{
    if (glide)
        pitch_.moveTo (volts);
    else
        pitch_.jumpTo (volts);
}

void Voice::begin (const Start& s) noexcept
{
    if (s.move == PitchMove::glideFromLast)
        pitch_.jumpTo (s.lastVolts);
    moveTo (s.volts, s.move != PitchMove::jump);
    express (s.expression);
}

void Voice::start (const Start& s, std::uint64_t now) noexcept
{
    begin (s);
    if (isIdle())
        wake (now);
    stealCountdown_ = 0;
    releasePending_ = false;

    for (auto& envelope : envelopes_)
        envelope.noteOn (s.velocity, s.legato);
    if (settings_.keyReset)
        for (auto& vco : vcos_)
            vco.restartPhase();
}

void Voice::steal (const Start& s) noexcept
{
    if (stealCountdown_ == 0)
    {
        for (auto& envelope : envelopes_)
            envelope.silence();
        stealCountdown_ = static_cast<int> (Envelope::kSilenceSeconds * sampleRate_) + 2;
    }
    pending_        = s;
    releasePending_ = false;
}

void Voice::release() noexcept
{
    // A note that ends before the stolen one has faded still sounds, briefly.
    if (stealCountdown_ > 0)
        releasePending_ = true;
    else
        for (auto& envelope : envelopes_)
            envelope.noteOff();
}

void Voice::silence() noexcept
{
    stealCountdown_ = 0;
    releasePending_ = false;
    for (auto& envelope : envelopes_)
        envelope.silence();
}

void Voice::renderVco (std::size_t index, const double* modulator, const double* sync, int numFrames) noexcept
{
    if (! needed_[index])
    {
        if (! running_[index])
            return;
        unneededFor_[index] += numFrames;
        if (unneededFor_[index] > static_cast<int> (kStopAfterSeconds * sampleRate_))
        {
            running_[index] = false;
            audio_[index].fill (0.0);
            sync_[index].fill (0.0);
            return;
        }
    }

    const auto& base = settings_.vcos[index].keyboard ? keyCv_ : freeCv_;
    const auto& env  = env_[2];
    const bool hasVibrato = index < 2;

    for (std::size_t i = 0; i < static_cast<std::size_t> (numFrames); ++i)
    {
        vcoPitch_[i] = base[i] + pitchEnv_[index].next() * env[i] + (hasVibrato ? vibratoCv_[i] : 0.0);
        vcoWidth_[i] = pwmEnv_[index].next() * env[i] + pwmOsc_[index].next() * modulator[i];
    }

    const std::array<const double*, VcoModule::numInputs> in { vcoPitch_.data(), modulator, modulator, vcoWidth_.data(), sync };
    const std::array<double*, VcoModule::numOutputs> out { audio_[index].data(), nullptr, nullptr, nullptr, nullptr, sync_[index].data() };
    vcos_[index].process ({ in, out, numFrames });
}

/** Mixer to VCA. With feedback in use this runs one frame at a time, so the loop delay is
    exactly one sample plus the oversampling filters. */
void Voice::renderChain (const double* external, double* out, std::size_t at, int numFrames, bool withFeedback) noexcept
{
    const std::array<const double*, MixerModule::numInputs> mixerIn {
        audio_[0].data() + at, audio_[1].data() + at, audio_[2].data() + at, audio_[3].data() + at,
        noiseAudio_.data() + at, external != nullptr ? external + at : nullptr, withFeedback ? &feedback_ : nullptr };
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

void Voice::renderSection (const double* external, double* out, int numFrames) noexcept
{
    const auto frames = static_cast<std::size_t> (numFrames);

    for (std::size_t i = 0; i < frames; ++i)
    {
        freeCv_[i] = bend_.next() + tune_.next() + detune_.next() + temperatureVolts_.next() * temperature_.next();
        keyCv_[i]  = pitch_.next() + freeCv_[i];
        for (std::size_t e = 0; e < envelopes_.size(); ++e)
            env_[e][i] = envelopes_[e].next();
    }

    const std::array<double*, NoiseModule::numOutputs> noiseOut { noiseAudio_.data(), nullptr, nullptr };
    noise_.process ({ {}, noiseOut, numFrames });

    renderVco (3, noiseAudio_.data(), nullptr, numFrames);
    renderVco (2, audio_[3].data(), sync_[3].data(), numFrames);
    for (std::size_t i = 0; i < frames; ++i)
        vibratoCv_[i] = vibrato_.next() * audio_[2][i];
    renderVco (0, audio_[2].data(), sync_[2].data(), numFrames);
    renderVco (1, audio_[2].data(), sync_[0].data(), numFrames);

    for (std::size_t i = 0; i < frames; ++i)
    {
        filterCv_[i]    = filterEnv_.next() * env_[1][i] + filterFmOsc_.next() * audio_[2][i] + filterFmNoise_.next() * noiseAudio_[i]
                        + expressionCutoff_.next();
        multimodeCv_[i] = multimodeEnv_.next() * env_[3][i];
        ampMod_[i]      = ampModulation_.next() * audio_[2][i];
    }

    if (! mixer_.usesFeedback())
    {
        renderChain (external, out, 0, numFrames, false);
        feedback_ = out[frames - 1];
        return;
    }

    for (std::size_t i = 0; i < frames; ++i)
    {
        renderChain (external, out, i, 1, true);
        feedback_ = out[i];
    }
}

void Voice::renderAdding (const double* external, double* left, double* right, int numFrames) noexcept
{
    int done = 0;
    while (done < numFrames)
    {
        const auto frames = stealCountdown_ > 0 ? std::min (stealCountdown_, numFrames - done) : numFrames - done;
        renderSection (external != nullptr ? external + done : nullptr, output_.data(), frames);

        for (std::size_t i = 0; i < static_cast<std::size_t> (frames); ++i)
        {
            left[static_cast<std::size_t> (done) + i] += output_[i] * left_.next();
            right[static_cast<std::size_t> (done) + i] += output_[i] * right_.next();
        }
        done += frames;

        if (stealCountdown_ > 0 && (stealCountdown_ -= frames) == 0)
        {
            const bool releaseAtOnce = releasePending_;
            releasePending_ = false;
            begin (pending_);
            for (auto& envelope : envelopes_)
            {
                envelope.noteOn (pending_.velocity, false);
                if (releaseAtOnce)
                    envelope.noteOff();
            }
            if (settings_.keyReset)
                for (auto& vco : vcos_)
                    vco.restartPhase();
        }
    }
}

} // namespace mm
