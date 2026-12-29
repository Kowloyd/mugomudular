#pragma once

#include "base/Random.h"
#include "dsp/Drift.h"
#include "dsp/Oversampler.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <array>
#include <cstdint>

namespace mm
{

/** Folds the peaks of a wave back instead of cutting them off, which adds overtones that move with the level.
    Oversampled with the rest of the instrument, and each step is averaged along the curve, so that the many
    corners do not turn into whistling. */
class WavefolderModule final : public Module
{
public:
    enum Input : std::size_t { signalIn, foldIn, symmetryIn, numInputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    [[nodiscard]] double value (double) const noexcept;
    [[nodiscard]] double area (double) const noexcept; ///< integral of value()
    [[nodiscard]] double shape (double) noexcept;

    Oversampler oversampler_;
    Smoother fold_, symmetry_, mix_;
    bool rounded_ = true;
    double last_ = 0.0, lastArea_ = 0.0;                 ///< where the curve was read last, and its integral there
    double standing_ = 0.0, block_ = 0.0;            ///< the DC that asymmetry makes, taken out again
};

/** Oscillator that reads single-cycle waves from tables and glides between neighbours. Every table exists once per
    octave with only the harmonics that fit, so that it stays clean up to the top of the keyboard. */
class DigitalOscillatorModule final : public Module
{
public:
    enum Input : std::size_t { pitchIn, tuneIn, positionIn, phaseIn, numInputs };

    explicit DigitalOscillatorModule (std::uint64_t seed = 1);
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void wake (std::uint64_t moment) noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

    static constexpr std::size_t kBanks = 4, kFrames = 8;

private:
    class Tables;
    const Tables& tables_;
    Drift drift_;
    std::uint64_t seed_;
    double sampleRate_ = 44100.0, phase_ = 0.0, switchedVolts_ = 0.0;
    std::size_t bank_ = 0;
    bool keyboard_ = true, modulated_ = false;
    Smoother fine_, position_, depth_, driftVolts_;
};

/** Moves a voltage to the nearest note of a scale. With a trigger patched it only looks at the triggers. */
class QuantizerModule final : public Module
{
public:
    enum Input : std::size_t { signalIn, triggerIn, numInputs };
    enum Output : std::size_t { pitchOut, triggerOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override { reset(); }
    void reset() noexcept override { first_ = true; note_ = 0; }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    [[nodiscard]] bool allows (int note) const noexcept;
    [[nodiscard]] int nearest (double semitones) const noexcept;

    unsigned scale_ = 0xfff; ///< bit n: the note n semitones above the root belongs to the scale
    int root_ = 0, note_ = 0;
    double transpose_ = 0.0;
    bool first_ = true;
};

} // namespace mm
