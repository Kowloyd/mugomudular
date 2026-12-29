#include "dsp/VcoCore.h"

#include "base/Math.h"

namespace mm
{

VcoCore::VcoCore() : table_ (BlepTable::get()) {}

void VcoCore::reset (double startPhase) noexcept
{
    phase_     = startPhase - std::floor (startPhase);
    position_  = 0;
    pulseHigh_ = true;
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

void VcoCore::process (const double* increment, const double* width, const Outputs& out, int numFrames) noexcept
{
    for (std::size_t w = 0; w < numWaves; ++w)
    {
        const bool wanted = out[w] != nullptr;

        // An output that was off holds stale residuals, and the pulse comparator a stale state.
        if (wanted && ! active_[w])
        {
            lines_[w].clear();
            if (w == pulse)
                pulseHigh_ = phase_ < std::clamp (width[0], kMinWidth, kMaxWidth);
        }
        active_[w] = wanted;
    }

    for (int i = 0; i < numFrames; ++i)
    {
        const auto inc   = std::clamp (increment[i], 0.0, kMaxIncrement);
        const auto start = phase_;
        const auto end   = start + inc;
        const bool wraps = end >= 1.0;
        const auto now   = wraps ? end - 1.0 : end;

        // Time since the phase crossed `threshold`, in samples. Only called when
        // the crossing lies within this sample, so inc > 0.
        const auto since = [inc] (double overshoot) { return std::clamp (overshoot / inc, 0.0, 1.0); };

        if (active_[saw])
        {
            if (wraps)
                step (lines_[saw], since (now), -2.0);
            lines_[saw].add (position_, 2.0 * now - 1.0);
        }

        if (active_[triangle])
        {
            // Rises from -1 at phase 0 to +1 at phase 0.5, then falls.
            if (start < 0.5 && end >= 0.5)
                ramp (lines_[triangle], since (end - 0.5), -8.0 * inc);
            if (wraps)
            {
                ramp (lines_[triangle], since (now), 8.0 * inc);
                if (now >= 0.5) // cannot happen while kMaxIncrement < 0.5, kept for safety
                    ramp (lines_[triangle], since (now - 0.5), -8.0 * inc);
            }
            lines_[triangle].add (position_, 1.0 - 4.0 * std::abs (now - 0.5));
        }

        if (active_[pulse])
        {
            auto& line   = lines_[pulse];
            const auto w = std::clamp (width[i], kMinWidth, kMaxWidth);

            const auto flip = [&] (bool high, double elapsed)
            {
                step (line, elapsed, high ? 2.0 : -2.0);
                pulseHigh_ = high;
            };

            // Comparator edges, in time order, within this sample.
            if (inc > 0.0)
            {
                if (pulseHigh_ && end >= w)
                    flip (false, since (end - w)); // also covers a width swept below the phase
                if (wraps)
                {
                    if (! pulseHigh_)
                        flip (true, since (now));
                    if (now >= w)
                        flip (false, since (now - w));
                }
                else if (! pulseHigh_ && end < w)
                {
                    flip (true, 1.0);              // width swept above the phase
                }
            }

            line.add (position_, (pulseHigh_ ? 1.0 : -1.0) - (2.0 * w - 1.0));
        }

        if (active_[sine])
            lines_[sine].add (position_, std::sin (kTwoPi * now));

        for (std::size_t w = 0; w < numWaves; ++w)
            if (active_[w])
                out[w][i] = lines_[w].take (position_);

        phase_ = now;
        ++position_;
    }
}

} // namespace mm
