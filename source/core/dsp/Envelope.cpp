#include "dsp/Envelope.h"

#include <algorithm>
#include <cmath>

namespace mm
{

void Envelope::Segment::configure (double samples, double curvature) noexcept
{
    increment  = 1.0 / std::max (1.0, samples);
    multiplier = std::exp (-curvature * increment);
    scale      = curvature == 0.0 ? 0.0 : 1.0 / (1.0 - std::exp (-curvature));
}

void Envelope::prepare (double sampleRate) noexcept
{
    sampleRate_ = sampleRate;
    velocityGain_.prepare (sampleRate, 0.001);
    sustainCoeff_ = -std::expm1 (-1.0 / (0.005 * sampleRate));
    fall_.configure (kSilenceSeconds * sampleRate, 0.0);
    set (settings_);
    reset();
}

void Envelope::reset() noexcept
{
    level_ = 0.0;
    velocityGain_.snapTo (1.0);
    attackAfterFall_ = false;
    enter (Stage::idle);
}

void Envelope::set (const Settings& s) noexcept
{
    settings_ = s;

    // Curvature c: the segment follows (1 - e^-cx) / (1 - e^-c). Positive starts fast, like a
    // capacitor; negative starts slowly. The attack is flatter because the hardware cuts it
    // off well before the capacitor is full.
    double attackCurve = 0.0, fallCurve = 0.0;
    switch (s.curve)
    {
        case Curve::exponential: attackCurve = 1.6;  fallCurve = 5.0;  break;
        case Curve::linear:                                            break;
        case Curve::logarithmic: attackCurve = -3.0; fallCurve = -3.0; break;
    }

    const auto samples = [this] (double seconds) { return std::max (kShortestSegment, seconds) * sampleRate_; };
    attack_.configure (samples (s.attack), attackCurve);
    decay_.configure (samples (s.decay), fallCurve);
    release_.configure (samples (s.release), fallCurve);
}

void Envelope::enter (Stage stage) noexcept
{
    stage_     = stage;
    from_      = level_;
    progress_  = 0.0;
    remaining_ = 1.0;
}

void Envelope::noteOn (double velocity, bool legato) noexcept
{
    if (settings_.trigger == Trigger::single && legato && stage_ != Stage::idle && stage_ != Stage::release)
        return;

    const auto gain = 1.0 - settings_.velocitySensitivity * (1.0 - std::clamp (velocity, 0.0, 1.0));
    if (stage_ == Stage::idle)
        velocityGain_.snapTo (gain);
    else
        velocityGain_.setTarget (gain);

    attackAfterFall_ = settings_.trigger == Trigger::reset && level_ > 0.0;
    enter (attackAfterFall_ ? Stage::fall : Stage::attack);
}

void Envelope::noteOff() noexcept
{
    if (stage_ != Stage::idle && stage_ != Stage::release)
    {
        attackAfterFall_ = false;
        enter (Stage::release);
    }
}

void Envelope::silence() noexcept
{
    if (stage_ != Stage::idle)
    {
        attackAfterFall_ = false;
        enter (Stage::fall);
    }
}

bool Envelope::run (const Segment& segment, double target) noexcept
{
    progress_ += segment.increment;
    if (progress_ >= 1.0 - 1.0e-9) // the sum of increments may land a hair short of 1
    {
        level_ = target;
        return true;
    }

    remaining_ *= segment.multiplier;
    const auto shape = segment.scale == 0.0 ? progress_ : (1.0 - remaining_) * segment.scale;
    level_           = from_ + (target - from_) * shape;
    return false;
}

double Envelope::next() noexcept
{
    const auto sustain = settings_.type == Type::ar ? 1.0 : settings_.sustain;

    switch (stage_)
    {
        case Stage::idle:
            return 0.0;

        case Stage::fall:
            if (run (fall_, 0.0))
                enter (attackAfterFall_ ? Stage::attack : Stage::idle);
            break;

        case Stage::attack:
            if (run (attack_, 1.0))
                enter (settings_.type == Type::ar ? Stage::sustain : Stage::decay);
            break;

        case Stage::decay:
            if (run (decay_, sustain))
                enter (settings_.type == Type::loop ? Stage::attack : Stage::sustain);
            break;

        case Stage::sustain:
            level_ += sustainCoeff_ * (sustain - level_); // follows the knob without steps
            break;

        case Stage::release:
            if (run (release_, 0.0))
                enter (Stage::idle);
            break;
    }

    return level_ * velocityGain_.next();
}

} // namespace mm
