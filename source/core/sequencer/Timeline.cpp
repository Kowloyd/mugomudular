#include "sequencer/Timeline.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace mm
{

namespace
{
    /** Hosts round their positions. A smaller difference than this is not a jump. */
    constexpr double kJumpInBeats = 1.0e-3;
    constexpr double kTicksPerBeat = 24.0;
}

void Timeline::prepare (double sampleRate) noexcept
{
    sampleRate_ = sampleRate;
    reset();
}

void Timeline::reset() noexcept
{
    origin_ = 0.0;
    count_  = 0;
    numIntervals_ = nextInterval_ = 0;
    midiRuns_ = hasTick_ = false;
    rolling_ = source_ != Source::midi;
    locked_  = false;
    tempo_   = 0.0;
    setTempo (panelTempo_);
    ++relocations_;
}

void Timeline::setTempo (double tempo) noexcept
{
    if (tempo == tempo_)
        return;
    origin_ = beat();
    count_  = 0;
    tempo_  = tempo;
    step_   = tempo / 60.0 / sampleRate_;
}

void Timeline::jumpTo (double beat) noexcept
{
    origin_ = beat;
    count_  = 0;
    ++relocations_;
}

void Timeline::set (Source source, double panelTempo) noexcept
{
    panelTempo_ = panelTempo;
    if (source != source_)
    {
        source_ = source;
        midiRuns_ = hasTick_ = false;
        numIntervals_ = nextInterval_ = 0;
        ++relocations_;
    }
}

void Timeline::beginBlock (const Transport& host) noexcept
{
    if (source_ == Source::midi)
    {
        if (numIntervals_ == 0)
            setTempo (panelTempo_);
        rolling_ = locked_ = midiRuns_;
        return;
    }

    const bool follows = source_ == Source::automatic && host.known;
    const bool tempoIsSane = host.tempo >= 1.0 && host.tempo <= 1000.0;
    setTempo (source_ == Source::automatic && tempoIsSane ? host.tempo : panelTempo_);

    const bool rolls = ! follows || host.playing;
    const bool locks = follows && host.playing && host.hasBeat && std::isfinite (host.beat);
    if (locks && (! locked_ || std::abs (host.beat - beat()) > kJumpInBeats))
        jumpTo (host.beat);
    else if (rolls && ! rolling_)
        ++relocations_;
    rolling_ = rolls;
    locked_  = locks;
}

void Timeline::midiStart() noexcept
{
    midiRuns_ = true;
    ticks_    = -1; // the next clock message is beat 0
    if (source_ == Source::midi)
    {
        rolling_ = locked_ = true;
        jumpTo (0.0);
    }
}

void Timeline::midiContinue() noexcept
{
    midiRuns_ = true;
    if (source_ == Source::midi)
    {
        rolling_ = locked_ = true;
        jumpTo (static_cast<double> (ticks_ + 1) / kTicksPerBeat);
    }
}

void Timeline::midiClock() noexcept
{
    if (hasTick_ && static_cast<double> (sinceTick_) < sampleRate_) // slower than 2.5 BPM is a pause, not a tempo
    {
        intervals_[nextInterval_] = static_cast<double> (sinceTick_);
        nextInterval_ = (nextInterval_ + 1) % intervals_.size();
        numIntervals_ = std::min (numIntervals_ + 1, intervals_.size());
    }
    else
    {
        numIntervals_ = nextInterval_ = 0;
    }
    hasTick_   = true;
    sinceTick_ = 0;
    if (midiRuns_)
        ++ticks_;
    if (source_ != Source::midi)
        return;

    if (numIntervals_ > 0)
    {
        const auto mean = std::accumulate (intervals_.begin(), intervals_.begin() + static_cast<std::ptrdiff_t> (numIntervals_), 0.0)
                        / static_cast<double> (numIntervals_);
        if (mean > 0.0)
            setTempo (std::round (600.0 * sampleRate_ / (mean * kTicksPerBeat)) / 10.0); // to 0.1 BPM, so that it holds still
    }
    if (midiRuns_)
    {
        // Each message corrects the position. Steps are counted, so a small step back repeats nothing.
        origin_ = static_cast<double> (ticks_) / kTicksPerBeat;
        count_  = 0;
    }
}

int Timeline::framesUntil (double target) const noexcept
{
    if (isDue (target))
        return 0;
    const auto frames = std::ceil ((target - beat()) / step_ - 1.0e-3);
    return static_cast<int> (std::clamp (frames, 1.0, 1.0e9));
}

} // namespace mm
