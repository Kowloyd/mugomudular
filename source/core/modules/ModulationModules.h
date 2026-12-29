#pragma once

#include "base/Random.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Holds the input at each trigger. With nothing patched to the input it samples its own noise. */
class SampleHoldModule final : public Module
{
public:
    enum Input : std::size_t { signalIn, triggerIn, numInputs };

    explicit SampleHoldModule (std::uint64_t seed = 1) : seed_ (seed), noise_ (seed) {}
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override { reset(); }
    void reset() noexcept override { wake (0); }
    void wake (std::uint64_t moment) noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    std::uint64_t seed_;
    Random noise_;
    double held_ = 0.0;
    bool tracks_ = false, wasHigh_ = false;
};

/** Limits how fast a signal may move, separately upwards and downwards.
    Slew moves at a constant rate; Lag approaches the input like a charging capacitor. */
class SlewModule final : public Module
{
public:
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override { value_ = 0.0; first_ = true; }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    double sampleRate_ = 44100.0, up_ = 0.0, down_ = 0.0, value_ = 0.0;
    bool lag_ = false, first_ = true;
};

/** Gain from -2 to +2, with voltage control and an offset: attenuator, inverter, offset and simple ring modulator. */
class AttenuverterModule final : public Module
{
public:
    enum Input : std::size_t { signalIn, gainIn, numInputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    Smoother gain_, offset_;
};

/** Random voltages: a new value at its own rate or at each trigger, as steps and as a smooth curve. Values can crowd
    in the middle or at the edges, come only by chance, or go round in a loop that slowly rewrites itself. */
class RandomModule final : public Module
{
public:
    enum Input : std::size_t { triggerIn, rateIn, numInputs };
    enum Output : std::size_t { steppedOut, smoothOut, triggerOut, numOutputs };
    enum class Spread { even, middle, edges };
    static constexpr std::size_t kMaxLoop = 16;

    explicit RandomModule (std::uint64_t seed = 1) : seed_ (seed), random_ (seed) {}
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override { wake (0); }
    void wake (std::uint64_t moment) noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    [[nodiscard]] double draw() noexcept;

    std::uint64_t seed_;
    Random random_;
    std::array<double, kMaxLoop> loop_ {};
    std::size_t loopLength_ = 0, filled_ = 0, place_ = 0; ///< 0 = no loop; how much of it is known; where it stands
    Spread shape_ = Spread::even;
    double chance_ = 1.0, renewal_ = 0.0;
    Smoother first_, second_;
    double sampleRate_ = 44100.0, hz_ = 2.0, spread_ = 1.0, phase_ = 1.0, value_ = 0.0, smoothSeconds_ = 0.1;
};

/** Follows the loudness of a signal, and opens a gate while it is above a threshold. */
class FollowerModule final : public Module
{
public:
    enum Output : std::size_t { envelopeOut, gateOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override { sampleRate_ = sampleRate; reset(); }
    void reset() noexcept override { level_ = 0.0; open_ = false; }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    double sampleRate_ = 44100.0, attack_ = 1.0, release_ = 1.0, gain_ = 1.0, threshold_ = 0.1, level_ = 0.0;
    bool open_ = false;
};

} // namespace mm
