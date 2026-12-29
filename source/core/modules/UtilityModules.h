#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"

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
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

private:
    Smoother wheel_, pressure_;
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
    enum Input : std::size_t { mainIn, leftIn, rightIn, numInputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override {}
    void reset() noexcept override {}
    void process (const ProcessArgs&) noexcept override {}
    static const ModuleType& type() noexcept;
};

} // namespace mm
