#pragma once

#include "dsp/Smoother.h"
#include "dsp/StateVariable.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Clean two-pole resonant filter: 12 dB low-pass, band-pass, notch, high-pass, or bypassed.
    Low-pass and high-pass lose level as resonance rises, so the peak stays near +10 dB. */
class MultimodeFilterModule final : public Module
{
public:
    enum Input : std::size_t { audioIn, pitchIn, cutoffIn, envIn, numInputs };
    enum Output : std::size_t { audioOut, numOutputs };
    enum class Mode { off, lowPass, bandPass, notch, highPass };

    struct Settings { Mode mode = Mode::off; double cutoffHz = 1000.0, resonance = 0.0, keyTracking = 0.0, envVolts = 0.0; };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;
    void set (const Settings&) noexcept;

private:
    StateVariable filter_;
    Smoother cutoff_, damping_, tracking_, env_;
    std::array<Smoother, 5> mix_; ///< dry, low, band, high, notch
    double sampleRate_ = 44100.0;
    bool bypassed_ = false;
};

} // namespace mm
