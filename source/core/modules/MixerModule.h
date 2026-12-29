#pragma once

#include "dsp/Oversampler.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Six-input mixer with ring modulator, a saturating output stage and a feedback return.
    VCO 4 and noise can be routed past the filter to the direct output.

    The feedback return is AC-coupled and saturated, so whatever comes back cannot exceed
    unity before its level control: the loop can howl, but it cannot run away. */
class MixerModule final : public Module
{
public:
    enum Input : std::size_t { vco1In, vco2In, vco3In, vco4In, noiseIn, externalIn, feedbackIn, numInputs };
    enum Output : std::size_t { mainOut, directOut, numOutputs };

    struct Settings
    {
        std::array<double, 6> levels {}; ///< vco1..vco4, noise, external
        double ring = 0.0, feedback = 0.0;
        double saturation = 0.0;         ///< 0..1
        bool vco4Direct = false, noiseDirect = false;
        int oversampling = 2;
    };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;
    void set (const Settings&) noexcept;

    [[nodiscard]] bool usesFeedback() const noexcept { return feedback_.value() > 0.0 || feedback_.target() > 0.0; }

private:
    std::array<Smoother, 6> levels_;
    Smoother ring_, feedback_, drive_, vco4Direct_, noiseDirect_;
    Oversampler oversampler_;
    double dcCoeff_ = 0.0, dcState_ = 0.0;
};

} // namespace mm
