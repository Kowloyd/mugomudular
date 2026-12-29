#pragma once

#include "base/Random.h"
#include "dsp/Drift.h"
#include "dsp/Smoother.h"
#include "dsp/VcoCore.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Voltage-controlled oscillator, 1 V/octave, with a selected output, individual
    waveform outputs that can all be used at once, and sync in and out. */
class VcoModule final : public Module
{
public:
    enum Input : std::size_t
    {
        pitchIn,    ///< from the keyboard; obeys the keyboard switch
        tuneIn,     ///< always added to the pitch
        pitchModIn, expFmIn, linFmIn, pwmEnvIn, pwmOscIn, ///< each with its own depth control
        syncIn, resetIn,
        widthIn,    ///< added to the pulse width, no depth control
        numInputs
    };
    enum Output : std::size_t { mainOut, sawOut, triangleOut, pulseOut, sineOut, syncOut, numOutputs };
    enum class Waveform { sawtooth, square, triangle, pulse, sine };

    struct Settings
    {
        Waveform waveform    = Waveform::sawtooth;
        int octave           = 0;     ///< relative to 8'
        int semitones        = 0;
        double fineCents     = 0.0;
        double pulseWidth    = 0.25;  ///< 0..1, ignored by Waveform::square
        double resetPhase    = 0.0;   ///< 0..1
        VcoCore::Sync sync   = VcoCore::Sync::off;
        double expFm         = 0.0;   ///< octaves of deviation per unit of input
        double linFm         = 0.0;   ///< relative deviation per unit of input
        double driftCents    = 0.0;   ///< hard limit of drift plus fixed tolerance, 0 = perfectly stable
        double jitter        = 0.0;   ///< random relative frequency deviation per sample
        bool keyboard        = true;
        bool acceptsReset    = false;
        double pitchMod      = 0.0;   ///< volts per unit of input
        double pwmEnv = 0.0, pwmOsc = 0.0; ///< width per unit of input
    };

    /** Distinct seeds make the "components" of each oscillator different, repeatably. */
    explicit VcoModule (std::uint64_t seed = 1) : seed_ (seed) {}

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;

    void set (const Settings&) noexcept;
    /** Brings an oscillator that was not being computed back to life, at the phase and drift that
        a free-running one might have at this `moment`. The same moment gives the same result. */
    void wake (std::uint64_t moment) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

private:
    using Buffer = std::array<double, static_cast<std::size_t> (kMaxModuleFrames)>;

    VcoCore core_;
    Drift drift_;
    Random jitterNoise_;
    std::uint64_t seed_;
    Settings settings_;
    double sampleRate_ = 44100.0;
    double switchedVolts_ = 0.0;
    Smoother fineVolts_, width_, expFm_, linFm_, driftVolts_, pitchMod_, pwmEnv_, pwmOsc_;
    std::array<Smoother, VcoCore::numWaves> waveGain_;
    std::array<bool, VcoCore::numWaves> running_ {};
    std::array<int, VcoCore::numWaves> warmUp_ {}; ///< samples until a waveform that has just joined is valid
    std::array<Buffer, VcoCore::numWaves> waves_ {};
    Buffer increment_ {}, widths_ {};
};

} // namespace mm
