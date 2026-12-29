#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"
#include "params/Parameters.h"

#include <array>

namespace mm
{

/** Fixed filter bank with the 914's bands: a low-pass, twelve band-passes half an octave
    apart from 125 Hz to 5.6 kHz, and a high-pass, each with its own level. The two outer
    filters are first-order, which keeps them in phase with their neighbours where they overlap. */
class FilterBankModule final : public Module
{
public:
    enum Input : std::size_t { audioIn, numInputs };
    enum Output : std::size_t { audioOut, numOutputs };

    struct Settings { bool on = false; double mix = 1.0; std::array<double, kNumBankBands> levels {}; };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;
    void set (const Settings&) noexcept;

private:
    using PerBand = std::array<double, kNumBankBands>;
    /** Two-pole state-variable filters, side by side with coefficients that never change.
        The first and last are unused. */
    PerBand s1_ {}, s2_ {}, a1_ {}, a2_ {}, a3_ {};
    double lowState_ = 0.0, highState_ = 0.0;
    PerBand g_ {};
    std::array<Smoother, kNumBankBands> levels_;
    Smoother wet_;
};

} // namespace mm
