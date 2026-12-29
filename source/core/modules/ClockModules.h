#pragma once

#include "graph/Module.h"

#include <array>

namespace mm
{

/** Steady triggers and gates in musical note lengths, at the host's tempo or its own. */
class ClockModule final : public Module
{
public:
    enum Output : std::size_t { triggerOut, gateOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override { sampleRate_ = sampleRate; reset(); }
    void reset() noexcept override { phase_ = 0.0; starts_ = true; }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    void followSong (double beat) noexcept override;
    static const ModuleType& type() noexcept;

private:
    double sampleRate_ = 44100.0, hz_ = 2.0, beats_ = 0.25, width_ = 0.5, phase_ = 0.0;
    bool starts_ = true;
};

/** Passes every n-th trigger, starting with the first, with fixed halves and quarters of that beside it. */
class ClockDividerModule final : public Module
{
public:
    enum Input : std::size_t { clockIn, resetIn, numInputs };
    static constexpr std::size_t kOutputs = 4;

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override { reset(); }
    void reset() noexcept override { count_ = 0; }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float> p, const ModuleContext&) noexcept override { divide_ = static_cast<std::uint32_t> (p[0]); }
    static const ModuleType& type() noexcept;

private:
    std::uint32_t divide_ = 2, count_ = 0;
};

/** Puts n - 1 extra triggers between incoming ones, spaced by the last interval it measured. */
class ClockMultiplierModule final : public Module
{
public:
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override { reset(); }
    void reset() noexcept override { sinceLast_ = 0; interval_ = 0; sent_ = 0; running_ = false; }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float> p, const ModuleContext&) noexcept override { multiply_ = static_cast<int> (p[0]); }
    static const ModuleType& type() noexcept;

private:
    int multiply_ = 2, sent_ = 0;
    std::int64_t sinceLast_ = 0, interval_ = 0;
    bool running_ = false;
};

} // namespace mm
