#pragma once

#include "dsp/Envelope.h"
#include "graph/Module.h"

namespace mm
{

/** Envelope generator driven by gate, trigger and velocity signals.

    A trigger, or a gate that rises, starts it; a gate that falls releases it. "Single" mode ignores
    triggers that arrive while the gate was already open. With only the trigger patched, the envelope
    runs attack and decay and then releases by itself. */
class EnvelopeModule final : public Module
{
public:
    enum Input : std::size_t { gateIn, triggerIn, velocityIn, numInputs };
    enum Output : std::size_t { mainOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override { envelope_.prepare (sampleRate); }
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    Envelope envelope_;
    bool gateWasOpen_ = false;
};

} // namespace mm
