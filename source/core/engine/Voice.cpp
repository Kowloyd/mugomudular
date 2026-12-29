#include "engine/Voice.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    constexpr double kFadeSeconds    = 0.0015;
    constexpr double kSilenceSeconds = 0.010;
    constexpr double kSilence        = 1.0e-9;
}

void Voice::prepare (double sampleRate)
{
    left_.prepare (sampleRate, 0.005);
    right_.prepare (sampleRate, 0.005);
    fadeLength_    = std::max (1, static_cast<int> (kFadeSeconds * sampleRate));
    silenceNeeded_ = std::max (1, static_cast<int> (kSilenceSeconds * sampleRate));
}

void Voice::setProgram (PatchProgram* next, std::uint64_t now) noexcept
{
    const auto* const previous = program_;
    const bool sounding        = previous != nullptr && ! isIdle();
    program_ = next;
    keyboard().setDetune (detuneVolts_);
    if (sounding)
        next->takeOver (index_, *previous, now);
}

void Voice::reset() noexcept
{
    keyboard().reset();
    fadeLeft_       = 0;
    silentFor_      = silenceNeeded_;
    startAfterFade_ = releaseAfterStart_ = false;
    left_.snapTo (left_.target());
    right_.snapTo (right_.target());
}

void Voice::setPlace (double detuneVolts, double pan, double gain) noexcept
{
    detuneVolts_ = detuneVolts;
    keyboard().setDetune (detuneVolts);
    left_.setTarget (gain * std::min (1.0, 1.0 - pan));
    right_.setTarget (gain * std::min (1.0, 1.0 + pan));
}

/** @param at  position within the frames now being rendered, 0 between them */
void Voice::wake (std::uint64_t now, int at) noexcept
{
    program_->wake (index_, now);
    left_.snapTo (left_.target());
    right_.snapTo (right_.target());

    // Fills the oscillators' delay lines and lets the filters settle, unheard, so that even
    // the fastest attack opens onto a running signal. The gate waits until this is done.
    keyboard().holdBack (true);
    for (int i = 0; i < 2; ++i)
        program_->renderAhead (index_, at, kMaxModuleFrames);
    keyboard().holdBack (false);
}

void Voice::start (const Start& s, std::uint64_t now) noexcept
{
    if (fadeLeft_ > 0)
    {
        steal (s);
        return;
    }

    const bool wasIdle = isIdle();
    keyboard().start (s);
    silentFor_ = 0;
    if (wasIdle)
        wake (now, 0);
}

void Voice::steal (const Start& s) noexcept
{
    if (fadeLeft_ == 0)
        fadeLeft_ = fadeLength_;
    pending_           = s;
    startAfterFade_    = true;
    releaseAfterStart_ = false;
}

void Voice::release() noexcept
{
    // A note that ends before the stolen one has faded still sounds, briefly.
    if (startAfterFade_)
        releaseAfterStart_ = true;
    else
        keyboard().release();
}

void Voice::silence() noexcept
{
    if (isIdle())
        return;
    if (fadeLeft_ == 0)
        fadeLeft_ = fadeLength_;
    startAfterFade_ = releaseAfterStart_ = false;
}

void Voice::renderAdding (const double* external, double* left, double* right, int numFrames, std::uint64_t now) noexcept
{
    int done = 0;
    while (done < numFrames)
    {
        const bool fading = fadeLeft_ > 0;
        const auto frames = fading ? std::min (fadeLeft_, numFrames - done) : numFrames - done;
        program_->render (index_, external != nullptr ? external + done : nullptr, done, frames);

        const auto* const main      = program_->output (index_, OutputModule::mainIn, frames);
        const auto* const leftOnly  = program_->output (index_, OutputModule::leftIn, frames);
        const auto* const rightOnly = program_->output (index_, OutputModule::rightIn, frames);
        const auto* const pan       = program_->output (index_, OutputModule::panIn, frames);

        for (int i = 0; i < frames; ++i)
        {
            const auto fade   = fading ? static_cast<double> (fadeLeft_ - i - 1) / fadeLength_ : 1.0;
            const auto centre = main != nullptr ? main[i] : 0.0;
            const auto side   = pan != nullptr ? std::clamp (pan[i], -1.0, 1.0) : 0.0;
            const auto l      = centre * std::min (1.0, 1.0 - side) + (leftOnly != nullptr ? leftOnly[i] : 0.0);
            const auto r      = centre * std::min (1.0, 1.0 + side) + (rightOnly != nullptr ? rightOnly[i] : 0.0);
            left[done + i] += l * fade * left_.next();
            right[done + i] += r * fade * right_.next();
            silentFor_ = std::abs (l) + std::abs (r) < kSilence ? std::min (silentFor_ + 1, silenceNeeded_) : 0;
        }
        done += frames;

        if (fading && (fadeLeft_ -= frames) == 0)
        {
            keyboard().close();
            silentFor_ = silenceNeeded_;
            if (startAfterFade_)
            {
                startAfterFade_ = false;
                keyboard().start (pending_);
                silentFor_ = 0;
                wake (now + static_cast<std::uint64_t> (done), done);
                if (releaseAfterStart_)
                    keyboard().release();
                releaseAfterStart_ = false;
            }
            else
            {
                return; // silent from here on
            }
        }
    }
}

} // namespace mm
