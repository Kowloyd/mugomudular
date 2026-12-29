#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Scales an oscillator by mod wheel and pressure, for vibrato: one output, in volts. */
class VibratoModule final : public Module
{
public:
    enum Input : std::size_t { oscillatorIn, wheelIn, pressureIn, numInputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void joinLate() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

private:
    Smoother wheel_, pressure_;
};

/** The player's controls that belong to no single note. It exists once for all voices, so that shared
    modules have something to respond to. */
class ControlsModule final : public Module
{
public:
    enum Output : std::size_t { triggerOut, gateOut, wheelOut, pressureOut, bendOut, pedalOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    [[nodiscard]] bool isShared() const noexcept override { return true; }
    static const ModuleType& type() noexcept;

    void noteStarted() noexcept { trigger_ = true; }
    void set (bool gateOpen, double wheel, double pressure, double bend, double pedal) noexcept;

private:
    bool trigger_ = false, gate_ = false;
    std::array<Smoother, 4> smoothed_; ///< wheel, pressure, bend, pedal
};

/** The step sequencer's present step as signals, once for all voices. */
class SequencerModule final : public Module
{
public:
    enum Output : std::size_t { pitchOut, gateOut, triggerOut, velocityOut, modAOut, modBOut, cutoffOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isShared() const noexcept override { return true; }
    [[nodiscard]] bool isOutputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

    void set (double pitchVolts, bool gate, bool trigger, double velocity, double modA, double modB, double cutoff) noexcept;

private:
    bool isOn_ = false, gate_ = false, trigger_ = false;
    double pitch_ = 0.0, velocity_ = 0.0, cutoffVolts_ = 0.0;
    std::array<Smoother, 3> lanes_; ///< just enough rounding to take the click out of a step
};

/** The instrument's external audio input as a source of cables. */
class ExternalModule final : public Module
{
public:
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override {}
    void reset() noexcept override {}
    void process (const ProcessArgs&) noexcept override;
    void setSource (const double* audio) noexcept { source_ = audio; }
    static const ModuleType& type() noexcept;

private:
    const double* source_ = nullptr;
};

/** Where a voice leaves the patch. The voice reads the inputs itself, so there is nothing to compute. */
class OutputModule final : public Module
{
public:
    enum Input : std::size_t { mainIn, leftIn, rightIn, panIn, numInputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override {}
    void reset() noexcept override {}
    void process (const ProcessArgs&) noexcept override {}
    static const ModuleType& type() noexcept;
};

} // namespace mm
