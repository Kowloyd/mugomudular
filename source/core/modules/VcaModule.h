#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <cstddef>

namespace mm
{

/** Voltage-controlled amplifier: 1 V of control is unity gain, and zero or negative control
    closes it completely. An unpatched gain input leaves the amplifier closed. The modulation
    input multiplies the gain by (1 + depth x input), for tremolo and amplitude modulation. */
class VcaModule final : public Module
{
public:
    enum Input : std::size_t { audioIn, gainIn, modulationIn, levelIn, numInputs };
    enum Output : std::size_t { audioOut, numOutputs };
    enum class Response { linear, exponential };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override
    {
        modulation_.prepare (sampleRate, 0.005);
        reset();
    }
    void reset() noexcept override { modulation_.snapTo (modulation_.target()); }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

    void set (Response response, double modulationDepth = 0.0) noexcept
    {
        response_ = response;
        modulation_.setTarget (modulationDepth);
    }

private:
    Response response_ = Response::linear;
    Smoother modulation_; ///< depth of the modulation input
};

} // namespace mm
