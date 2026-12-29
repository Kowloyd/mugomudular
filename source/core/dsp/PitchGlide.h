#pragma once

#include "dsp/Smoother.h"

namespace mm
{

/** Moves a pitch in volts to its target, in one of two ways:

    glide       exponential, like a capacitor charging; every interval takes the same time
    portamento  a constant rate; the time is per octave, so wide intervals take longer */
class PitchGlide
{
public:
    enum class Type { glide, portamento };

    void prepare (double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;
        exponential_.prepare (sampleRate, seconds_ * kTimeConstants);
        set (type_, seconds_);
    }

    /** @param seconds  time to cover 98 % (glide) or one octave (portamento); 0 jumps */
    void set (Type type, double seconds) noexcept
    {
        type_    = type;
        seconds_ = seconds;
        exponential_.setTimeConstant (seconds * kTimeConstants);
        step_ = seconds > 0.0 ? 1.0 / (seconds * sampleRate_) : 1.0e9;
    }

    void moveTo (double volts) noexcept { exponential_.setTarget (volts); }
    void jumpTo (double volts) noexcept { exponential_.snapTo (volts); }

    double next() noexcept
    {
        if (type_ == Type::glide)
            return exponential_.next();

        const auto target   = exponential_.target();
        const auto distance = target - exponential_.value();
        if (std::abs (distance) <= step_)
            jumpTo (target);
        else
        {
            exponential_.snapTo (exponential_.value() + std::copysign (step_, distance));
            exponential_.setTarget (target);
        }
        return exponential_.value();
    }

private:
    static constexpr double kTimeConstants = 0.25;

    Smoother exponential_;
    Type type_ = Type::glide;
    double sampleRate_ = 44100.0, seconds_ = 0.0, step_ = 1.0e9;
};

} // namespace mm
