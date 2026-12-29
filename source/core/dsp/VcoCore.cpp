#include "dsp/VcoCore.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    double sawAt (double p) noexcept      { return 2.0 * p - 1.0; }
    double triangleAt (double p) noexcept { return 1.0 - 4.0 * std::abs (p - 0.5); }
    double triangleSlope (double p) noexcept { return p < 0.5 ? 4.0 : -4.0; }

    /** Event time 1 - v encoding must stay above zero, which means "no event". */
    double encodeEvent (double elapsed) noexcept { return std::max (1.0e-9, 1.0 - elapsed); }
}

VcoCore::VcoCore() : table_ (BlepTable::get()) {}

void VcoCore::reset (double startPhase) noexcept
{
    phase_          = startPhase - std::floor (startPhase);
    position_       = 0;
    pulseHigh_      = true;
    restartPending_ = false;
    active_.fill (false);
    for (auto& line : lines_)
        line.clear();
}

void VcoCore::step (Line& line, double elapsed, double height) noexcept
{
    const auto origin = position_ - static_cast<std::size_t> (BlepTable::kLatency);
    table_.addStep (elapsed, height, [&] (std::size_t k, double v) { line.add (origin + k, v); });
}

void VcoCore::ramp (Line& line, double elapsed, double slopeChange) noexcept
{
    const auto origin = position_ - static_cast<std::size_t> (BlepTable::kLatency);
    table_.addRamp (elapsed, slopeChange, [&] (std::size_t k, double v) { line.add (origin + k, v); });
}

void VcoCore::setPulse (bool high, double elapsed) noexcept
{
    step (lines_[pulse], elapsed, high ? 2.0 : -2.0);
    pulseHigh_ = high;
}

/** Runs the phase for `duration` of a sample, ending `tail` samples before the frame. */
void VcoCore::advance (double inc, double duration, double tail, double width) noexcept
{
    const auto distance = inc * duration;
    if (distance <= 0.0)
        return;

    const auto start = phase_;
    const auto end   = start + distance;
    const bool wraps = end >= 1.0;
    const auto now   = wraps ? end - 1.0 : end;
    const auto since = [=] (double overshoot) { return tail + std::clamp (overshoot / inc, 0.0, duration); };

    if (wraps)
        cycleStart_ = encodeEvent (since (now));

    if (active_[saw] && wraps)
        step (lines_[saw], since (now), -2.0);

    if (active_[triangle])
    {
        if (start < 0.5 && end >= 0.5)
            ramp (lines_[triangle], since (end - 0.5), -8.0 * inc);
        if (wraps)
            ramp (lines_[triangle], since (now), 8.0 * inc);
    }

    if (active_[pulse])
    {
        // Comparator edges in time order.
        if (pulseHigh_ && end >= width)
            setPulse (false, since (end - width));      // also a width swept below the phase
        if (wraps)
        {
            if (! pulseHigh_)
                setPulse (true, since (now));
            if (now >= width)
                setPulse (false, since (now - width));
        }
        else if (! pulseHigh_ && end < width)
        {
            setPulse (true, tail + duration);           // width swept above the phase
        }
    }

    phase_ = now;
}

/** Discontinuous phase change, `elapsed` samples before the frame. */
void VcoCore::jump (double target, double elapsed, double inc, double width) noexcept
{
    const auto from = phase_;
    phase_          = target;
    cycleStart_     = encodeEvent (elapsed);

    if (active_[saw])
        step (lines_[saw], elapsed, sawAt (target) - sawAt (from));

    if (active_[triangle])
    {
        step (lines_[triangle], elapsed, triangleAt (target) - triangleAt (from));
        ramp (lines_[triangle], elapsed, (triangleSlope (target) - triangleSlope (from)) * inc);
    }

    if (active_[pulse] && pulseHigh_ != (target < width))
        setPulse (target < width, elapsed);

    if (active_[sine])
    {
        step (lines_[sine], elapsed, std::sin (kTwoPi * target) - std::sin (kTwoPi * from));
        ramp (lines_[sine], elapsed, kTwoPi * inc * (std::cos (kTwoPi * target) - std::cos (kTwoPi * from)));
    }
}

void VcoCore::process (const Inputs& in, const Outputs& out, double* syncOut, int numFrames) noexcept
{
    for (std::size_t w = 0; w < numWaves; ++w)
    {
        const bool wanted = out[w] != nullptr;

        // An output that was off holds stale residuals, and the pulse comparator a stale state.
        if (wanted && ! active_[w])
        {
            lines_[w].clear();
            if (w == pulse && numFrames > 0)
                pulseHigh_ = phase_ < std::clamp (in.width[0], kMinWidth, kMaxWidth);
        }
        active_[w] = wanted;
    }

    const auto resetPhase = std::clamp (in.resetPhase, 0.0, 0.999999);

    for (int i = 0; i < numFrames; ++i)
    {
        const auto inc   = std::clamp (in.increment[i], 0.0, kMaxIncrement);
        const auto width = std::clamp (in.width[i], kMinWidth, kMaxWidth);
        const auto sync  = in.sync != nullptr && in.mode != Sync::off ? in.sync[i] : 0.0;
        cycleStart_      = 0.0;

        if (restartPending_ || (in.reset != nullptr && in.reset[i] > 0.0))
        {
            restartPending_ = false;
            jump (resetPhase, 1.0, inc, width);
        }

        if (sync > 0.0)
        {
            const auto elapsed = std::clamp (1.0 - sync, 0.0, 1.0);
            advance (inc, 1.0 - elapsed, elapsed, width);
            if (in.mode == Sync::hard || phase_ >= kSoftSyncThreshold)
                jump (resetPhase, elapsed, inc, width);
            advance (inc, elapsed, 0.0, width);
        }
        else
        {
            advance (inc, 1.0, 0.0, width);
        }

        if (active_[saw])
            lines_[saw].add (position_, sawAt (phase_));
        if (active_[triangle])
            lines_[triangle].add (position_, triangleAt (phase_));
        if (active_[pulse])
            lines_[pulse].add (position_, (pulseHigh_ ? 1.0 : -1.0) - (2.0 * width - 1.0));
        if (active_[sine])
            lines_[sine].add (position_, std::sin (kTwoPi * phase_));

        for (std::size_t w = 0; w < numWaves; ++w)
            if (active_[w])
                out[w][i] = lines_[w].take (position_);

        if (syncOut != nullptr)
            syncOut[i] = cycleStart_;

        ++position_;
    }
}

} // namespace mm
