#pragma once

#include "sequencer/Timeline.h"

#include <cmath>
#include <cstdint>

namespace mm
{

/** Evenly spaced steps on the timeline, every second one delayed by swing, counted from an origin. */
class StepGrid
{
public:
    /** @param swing  0.5 is straight, 2/3 a triplet feel, 0.75 the most */
    void set (double stepBeats, double swing, const Timeline& time) noexcept
    {
        const auto delay = stepBeats * (2.0 * swing - 1.0);
        if (stepBeats == length_ && delay == delay_)
            return;
        const auto nextStep = startOf (next_);
        length_ = stepBeats;
        delay_  = delay;
        // With a song the grid stays on the bars; otherwise the next step keeps its place.
        if (time.isLocked() && origin_ == 0.0)
            findNext (time);
        else
            origin_ += nextStep - startOf (next_);
    }

    /** The first step is now. */
    void startHere (const Timeline& time) noexcept
    {
        origin_ = time.beat();
        next_   = 0;
    }

    /** Steps are counted from the beginning of the song. */
    void lockToSong (const Timeline& time) noexcept
    {
        origin_ = 0.0;
        findNext (time);
    }

    [[nodiscard]] double startOf (std::int64_t index) const noexcept
    {
        return origin_ + static_cast<double> (index) * length_ + (index % 2 != 0 ? delay_ : 0.0);
    }

    [[nodiscard]] double nextStart() const noexcept { return startOf (next_); }
    [[nodiscard]] std::int64_t next() const noexcept { return next_; }
    void step() noexcept { ++next_; }

private:
    void findNext (const Timeline& time) noexcept
    {
        next_ = static_cast<std::int64_t> (std::floor (time.beat() / length_)) - 1;
        while (startOf (next_) - time.beat() < -1.0e-3 * length_)
            ++next_;
    }

    double length_ = 0.25, delay_ = 0.0, origin_ = 0.0;
    std::int64_t next_ = 0;
};

} // namespace mm
