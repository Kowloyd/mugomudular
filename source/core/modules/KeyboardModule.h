#pragma once

#include "dsp/Drift.h"
#include "dsp/PitchGlide.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

namespace mm
{

/** What the player's hands add to a sounding note. */
struct Expression
{
    double bendVolts = 0.0;
    double pressure = 0.0, timbre = 0.0, wheel = 0.0, pedal = 0.0; ///< 0..1
    double bend = 0.0;                                             ///< -1..1, before the bend range
};

/** The keyboard as a module: turns what a key engine decides for one voice into signals.
    `tune` carries everything that shifts all oscillators alike: bend, master tuning,
    unison detuning and the instrument's shared temperature drift. */
class KeyboardModule final : public Module
{
public:
    enum Output : std::size_t
    {
        pitchOut, tuneOut, gateOut, triggerOut, velocityOut, pressureOut, timbreOut, wheelOut,
        cutoffOut, ///< wheel, pressure and timbre scaled by their cutoff amounts
        bendOut, pedalOut,
        randomOut, ///< -1..1, a new value for every note
        numOutputs
    };

    enum class PitchMove { jump, glideFromHere, glideFromLast };

    struct Start
    {
        double volts     = 0.0;
        double velocity  = 1.0;
        bool legato      = false;
        PitchMove move   = PitchMove::jump;
        double lastVolts = 0.0; ///< for PitchMove::glideFromLast
        double glideSeconds = -1.0; ///< negative: as set on the panel
        Expression expression;
    };

    explicit KeyboardModule (std::uint64_t seed = 1) : seed_ (seed) {}

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void wake (std::uint64_t moment) noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

    /** The gate opens and the trigger fires on the next processed frame. If the note is not legato and
        the gate is still open, it first closes for one frame, so that envelopes see a new note. */
    void start (const Start&) noexcept;
    void release() noexcept;
    void close() noexcept; ///< forgets the note at once
    void moveTo (double volts, bool glide) noexcept;
    void express (const Expression&) noexcept;
    void setDetune (double volts) noexcept { detune_.setTarget (volts); }

    /** While held back, gate and trigger stay silent and a started note waits. */
    void holdBack (bool shouldHold) noexcept { held_ = shouldHold; }

    [[nodiscard]] bool isGateOpen() const noexcept { return gateOpen_ || startPending_; }

private:
    void snapControls() noexcept;

    std::uint64_t seed_;
    PitchGlide pitch_;
    PitchGlide::Type glideType_ = PitchGlide::Type::glide;
    double glideSeconds_ = 0.0;
    Drift temperature_;
    Smoother tune_, bend_, detune_, temperatureVolts_, pressure_, timbre_, wheel_, cutoff_, rawBend_, pedal_;
    Random random_;
    double randomValue_ = 0.0;
    double wheelCutoff_ = 0.0, pressureCutoff_ = 0.0, timbreCutoff_ = 0.0;
    Expression expression_;
    double velocity_ = 1.0;
    bool gateOpen_ = false, gateSent_ = false, startPending_ = false, pendingLegato_ = false, releaseQueued_ = false, held_ = false;
};

} // namespace mm
