#pragma once

#include "base/Random.h"
#include "dsp/Smoother.h"

namespace mm
{

/** Slow, bounded wandering in the manner of a warming circuit: random targets every
    half to two seconds, rounded off by two one-pole stages. Output stays within -1..+1,
    so whoever scales it sets a hard limit on the detuning it can cause. */
class Drift
{
public:
    void prepare (double sampleRate, std::uint64_t seed) noexcept
    {
        sampleRate_ = sampleRate;
        seed_       = seed;
        first_.prepare (sampleRate, 0.6);
        second_.prepare (sampleRate, 0.6);
        reset();
    }

    void reset() noexcept
    {
        random_.seed (seed_);
        offset_ = random_.bipolar();
        first_.snapTo (random_.bipolar());
        second_.snapTo (first_.value());
        countdown_ = 0;
    }

    /** Starts a new stretch of wandering. The component's own tolerance stays as it is. */
    void restart (std::uint64_t seed) noexcept
    {
        random_.seed (seed);
        first_.snapTo (random_.bipolar());
        second_.snapTo (first_.value());
        countdown_ = 0;
    }

    double next() noexcept
    {
        if (--countdown_ <= 0)
        {
            first_.setTarget (random_.bipolar());
            countdown_ = static_cast<int> (sampleRate_ * (0.5 + 1.5 * random_.unipolar()));
        }
        second_.setTarget (first_.next());
        return second_.next();
    }

    /** Fixed deviation of this particular "component", -1..+1. */
    [[nodiscard]] double tolerance() const noexcept { return offset_; }

private:
    Random random_;
    std::uint64_t seed_ = 1;
    Smoother first_, second_;
    double sampleRate_ = 44100.0;
    double offset_     = 0.0;
    int countdown_     = 0;
};

} // namespace mm
