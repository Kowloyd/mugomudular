#include "engine/Engine.h"

#include "base/Math.h"
#include "base/ScopedFlushToZero.h"
#include "dsp/Saturator.h"

#include <utility>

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
    : patch_ (Patch::classic()),
      voices_ { Voice (0), Voice (1), Voice (2), Voice (3), Voice (4), Voice (5), Voice (6), Voice (7),
                Voice (8), Voice (9), Voice (10), Voice (11), Voice (12), Voice (13), Voice (14), Voice (15) },
      mono_ (voices_, controllers_),
      poly_ (voices_, controllers_)
{
}

Engine::~Engine()
{
    // The newest program is either still pending or the one in use, never both.
    delete pending_.exchange (nullptr);
    delete program_;
    deleteRetired();
}

void Engine::prepare (double sampleRate)
{
    const std::scoped_lock lock (controlMutex_);
    sampleRate_ = sampleRate;
    masterGain_.prepare (sampleRate, 0.010);
    dipStep_ = 1.0 / (0.003 * sampleRate);
    for (auto& voice : voices_)
        voice.prepare (sampleRate);

    // Nothing is playing, so the program can be exchanged directly.
    delete pending_.exchange (nullptr);
    deleteRetired();
    auto next = std::make_unique<PatchProgram> (patch_, nullptr, sampleRate);
    auto* const old = program_;
    program_ = latest_ = next.release();
    clock_ = 0;
    for (auto& voice : voices_)
    {
        voice.setProgram (program_, clock_);
        voice.reset();
    }
    delete old;
    reset();
}

void Engine::reset() noexcept
{
    if (program_ == nullptr)
        return;

    clock_    = 0;
    applyAll_ = true;
    dip_      = 1.0;
    controllers_.reset();
    readParameters();
    for (auto& voice : voices_)
        voice.reset();
    if (isPoly_)
        poly_.clear();
    else
        mono_.clear();
    for (auto& voice : voices_)
        voice.reset(); // once more, now at its place in the stack
    program_->wake (kSharedInstance, clock_);
    masterGain_.snapTo (masterGain_.target());
    peak_.store (0.0f, std::memory_order_relaxed);
    gateOpen_.store (false, std::memory_order_relaxed);
    active_.store (0, std::memory_order_relaxed);
}

std::vector<std::string> Engine::setPatch (const Patch& patch)
{
    if (auto problems = validate (patch); ! problems.empty())
        return problems;

    const std::scoped_lock lock (controlMutex_);
    patch_ = patch;
    if (sampleRate_ > 0.0)
    {
        auto next = std::make_unique<PatchProgram> (patch, latest_, sampleRate_);
        latest_   = next.release();
        revision_.fetch_add (1, std::memory_order_relaxed); // module values may have changed with it
        // A program the audio thread has not fetched yet is simply replaced.
        delete pending_.exchange (latest_, std::memory_order_acq_rel);
    }
    deleteRetired();
    return {};
}

Patch Engine::patch() const
{
    const std::scoped_lock lock (controlMutex_);
    return patch_;
}

bool Engine::setCableGain (const Jack& from, const Jack& to, float gain)
{
    if (! std::isfinite (gain))
        return false;

    const std::scoped_lock lock (controlMutex_);
    gain = std::clamp (gain, -Patch::kMaxGain, Patch::kMaxGain);
    const auto found = std::find_if (patch_.cables.begin(), patch_.cables.end(), [&] (const auto& c) { return c.joins (from, to); });
    if (found == patch_.cables.end())
        return false;
    found->gain = gain;
    if (latest_ != nullptr)
        if (auto* state = latest_->findCable (from, to))
            state->gain.store (gain, std::memory_order_relaxed);
    return true;
}

bool Engine::setModuleValue (std::string_view module, std::size_t parameter, float value)
{
    const std::scoped_lock lock (controlMutex_);
    auto* const m = patch_.findModule (module);
    if (m == nullptr || parameter >= m->values.size())
        return false;
    value = sanitise (specOf (findModuleType (m->type)->parameters[parameter]), value);
    m->values[parameter] = value;
    if (latest_ != nullptr)
        if (auto* state = latest_->findNode (module))
        {
            state->values[parameter].store (value, std::memory_order_relaxed);
            revision_.fetch_add (1, std::memory_order_release);
        }
    return true;
}

std::vector<Cable> Engine::delayedCables() const
{
    const std::scoped_lock lock (controlMutex_);
    return latest_ != nullptr ? latest_->delayedCables() : std::vector<Cable> {};
}

void Engine::collectGarbage()
{
    const std::scoped_lock lock (controlMutex_);
    deleteRetired();
}

void Engine::deleteRetired()
{
    for (auto* p = retired_.exchange (nullptr, std::memory_order_acquire); p != nullptr;)
        delete std::exchange (p, p->nextRetired);
}

bool Engine::isAnyVoiceActive() const noexcept
{
    return std::any_of (voices_.begin(), voices_.end(), [] (const Voice& v) { return ! v.isIdle(); });
}

/** Audio thread: takes the new program if there is one, and hands the old one back to be freed. */
void Engine::adoptPendingProgram() noexcept
{
    auto* const next = pending_.exchange (nullptr, std::memory_order_acq_rel);
    if (next == nullptr)
        return;

    auto* const old = program_;
    program_ = next;
    program_->apply (applied_, context_);
    for (auto& voice : voices_)
        voice.setProgram (program_, clock_);
    program_->takeOver (kSharedInstance, *old, clock_);

    old->nextRetired = retired_.load (std::memory_order_relaxed);
    while (! retired_.compare_exchange_weak (old->nextRetired, old, std::memory_order_release, std::memory_order_relaxed))
    {
    }
}

void Engine::setHostTempo (double beatsPerMinute) noexcept
{
    const auto tempo = beatsPerMinute >= 1.0 && beatsPerMinute <= 1000.0 ? beatsPerMinute : 0.0;
    applyAll_  = applyAll_ || tempo != hostTempo_;
    hostTempo_ = tempo;
}

/** Deriving all settings costs far more than comparing the values, which rarely change. */
void Engine::readParameters() noexcept
{
    const auto revision = revision_.load (std::memory_order_acquire);
    bool changed = applyAll_ || revision != appliedRevision_;
    appliedRevision_ = revision;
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

    const auto isOn = [&] (ParamId id) { return index (id) != 0; };

    context_.character    = value (ParamId::analogAmount) / 100.0;
    context_.jitter       = isOn (ParamId::analogJitter);
    context_.keyReset     = isOn (ParamId::keyReset);
    context_.tempo        = hostTempo_ > 0.0 ? hostTempo_ : value (ParamId::tempo);
    context_.oversampling = 1 << index (ParamId::oversampling);
    program_->apply (applied_, context_);
    for (std::size_t i = 0; i < kMaxVoices; ++i)
        if (! voices_[i].isIdle())
            program_->wakeNeeded (i, clock_);
    program_->wakeNeeded (kSharedInstance, clock_);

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
                     static_cast<std::size_t> (index (ParamId::polyVoices)), legatoGlide, value (ParamId::glideTime) > 0.0 });
    else
        mono_.set ({ static_cast<NoteStack::Priority> (index (ParamId::monoPriority)),
                     static_cast<std::size_t> (index (ParamId::unisonVoices)), value (ParamId::unisonDetune) / 1200.0,
                     value (ParamId::unisonSpread) / 100.0, legatoGlide });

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

    const auto shared = controllers_.global();
    program_->controls().set (isPoly_ ? poly_.isGateOpen() : mono_.isGateOpen(), shared.wheel, shared.pressure, shared.bend, shared.pedal);
    if (e.type == NoteEvent::Type::noteOn)
        program_->controls().noteStarted();
}

template <typename Sample>
void Engine::process (const Sample* const* inputs, int numInputs, Sample* const* outputs, int numChannels, int numFrames,
                      std::span<const NoteEvent> events) noexcept
{
    const ScopedFlushToZero flushDenormals;

    if (program_ == nullptr) // not prepared
    {
        for (int channel = 0; channel < numChannels; ++channel)
            std::fill_n (outputs[channel], std::max (0, numFrames), Sample {});
        return;
    }

    if (pending_.load (std::memory_order_relaxed) != nullptr && ! isAnyVoiceActive())
        adoptPendingProgram();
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

        // A new patch waits until the dip has reached zero, or until there is nothing to hear.
        const bool isWaiting = pending_.load (std::memory_order_relaxed) != nullptr;
        if (isWaiting && (dip_ <= 0.0 || ! isAnyVoiceActive()))
            adoptPendingProgram();
        const auto dipTarget = isWaiting && dip_ > 0.0 ? 0.0 : 1.0;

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
        program_->renderShared (frames);
        for (auto& voice : voices_)
            if (! voice.isIdle())
                voice.renderAdding (numInputs > 0 ? external_.data() : nullptr, left_.data(), right_.data(), frames, clock_);
        program_->finishShared();

        bool finite = true;
        for (std::size_t i = 0; i < count; ++i)
        {
            dip_ += std::clamp (dipTarget - dip_, -dipStep_, dipStep_);
            const auto gain = masterGain_.next() * dip_;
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
