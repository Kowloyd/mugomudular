#pragma once

#include "dsp/Smoother.h"

namespace mm
{

/** ADSR generator with exact segment times, three curve families and three contour types.
    Output is 0..1 times the velocity gain, and exactly 0 when idle. */
class Envelope
{
public:
    enum class Type { adsr, ar, loop };          ///< loop repeats attack and decay while the gate is held
    enum class Trigger { multi, single, reset }; ///< multi: every key; single: first key only; reset: from zero
    enum class Curve { exponential, linear, logarithmic };

    struct Settings
    {
        double attack = 0.005, decay = 0.3, sustain = 0.7, release = 0.2; ///< seconds, level 0..1
        double velocitySensitivity = 0.0;                                  ///< 0..1
        Type type       = Type::adsr;
        Trigger trigger = Trigger::multi;
        Curve curve     = Curve::exponential;
    };

    /** Shorter segments click, so this is the floor for every time. */
    static constexpr double kShortestSegment = 0.0003;

    /** Time silence() takes. */
    static constexpr double kSilenceSeconds = 0.0015;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void set (const Settings&) noexcept;

    /** @param legato  true if another key was already held */
    void noteOn (double velocity, bool legato) noexcept;
    void noteOff() noexcept;
    void silence() noexcept; ///< closes within about 2 ms

    double next() noexcept;

    [[nodiscard]] bool isIdle() const noexcept { return stage_ == Stage::idle; }
    [[nodiscard]] bool isSustaining() const noexcept { return stage_ == Stage::sustain; }

private:
    enum class Stage { idle, fall, attack, decay, sustain, release };

    struct Segment
    {
        double increment = 1.0, multiplier = 1.0, scale = 0.0; ///< scale 0 means linear
        void configure (double samples, double curvature) noexcept;
    };

    void enter (Stage) noexcept;
    bool run (const Segment&, double target) noexcept;

    Settings settings_;
    double sampleRate_ = 44100.0;
    Segment attack_, decay_, release_, fall_;
    Smoother velocityGain_;
    double sustainCoeff_ = 0.01;
    double level_ = 0.0, from_ = 0.0, progress_ = 0.0, remaining_ = 1.0;
    Stage stage_      = Stage::idle;
    bool attackAfterFall_ = false;
};

} // namespace mm
