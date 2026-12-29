#pragma once

#include "graph/Module.h"

#include <cstddef>

namespace mm
{

/** Linear voltage-controlled amplifier: 1 V of control is unity gain, and negative
    control closes it. An unpatched gain input leaves the amplifier closed. */
class VcaModule final : public Module
{
public:
    enum Input : std::size_t { audioIn, gainIn, numInputs };
    enum Output : std::size_t { audioOut, numOutputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double) override {}
    void reset() noexcept override {}
    void process (const ProcessArgs&) noexcept override;
};

} // namespace mm
