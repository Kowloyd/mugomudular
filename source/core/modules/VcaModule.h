#pragma once

#include "graph/Module.h"

#include <cstddef>

namespace mm
{

/** Voltage-controlled amplifier: 1 V of control is unity gain, and zero or negative control
    closes it completely. An unpatched gain input leaves the amplifier closed. The modulation
    input multiplies the gain by (1 + input), for tremolo and amplitude modulation. */
class VcaModule final : public Module
{
public:
    enum Input : std::size_t { audioIn, gainIn, modulationIn, numInputs };
    enum Output : std::size_t { audioOut, numOutputs };
    enum class Response { linear, exponential };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override {}
    void reset() noexcept override {}
    void process (const ProcessArgs&) noexcept override;

    void set (Response response) noexcept { response_ = response; }

private:
    Response response_ = Response::linear;
};

} // namespace mm
