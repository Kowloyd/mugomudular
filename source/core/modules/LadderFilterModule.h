#pragma once

#include "dsp/Drift.h"
#include "dsp/Ladder.h"
#include "dsp/Oversampler.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

namespace mm
{

/** The 904 filter section: 904A ladder low-pass, 904B high-pass and the 904C coupler that
    joins them in series (band-pass) or in parallel (band-reject). With the coupler engaged,
    cutoff is the centre frequency and width sets the distance between the two filters. */
class LadderFilterModule final : public Module
{
public:
    enum Input : std::size_t { audioIn, pitchIn, cutoffIn, envIn, fmOscIn, fmNoiseIn, resonanceIn, driveIn, numInputs };
    enum Output : std::size_t { audioOut, numOutputs };
    enum class Mode { lowPass, highPass, bandPass, bandReject };

    struct Settings
    {
        Mode mode             = Mode::lowPass;
        double cutoffHz       = 1000.0;
        double widthOctaves   = 2.0;
        double resonance      = 0.0;  ///< 0..1; self-oscillates from about 0.87
        double driveDb        = 0.0;
        double bass           = 0.0;  ///< 0..1, restores the lows that resonance removes
        double keyTracking    = 0.0;  ///< 0..1
        double envVolts = 0.0, fmOscVolts = 0.0, fmNoiseVolts = 0.0; ///< cutoff change per unit of input
        double gainDb         = 0.0;
        double toleranceVolts = 0.0;  ///< fixed deviation of this unit
        int oversampling      = 2;
    };

    /** Feedback at full resonance. The linear loop oscillates at 4. */
    static constexpr double kMaxFeedback = 4.6;

    explicit LadderFilterModule (std::uint64_t seed = 1) : seed_ (seed) {}

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;
    void set (const Settings&) noexcept;
    void wake (std::uint64_t moment) noexcept override;

private:
    std::uint64_t seed_;
    LadderLowPass lowPass_;
    LadderHighPass highPass_;
    Oversampler oversampler_;
    Drift drift_;
    Mode mode_ = Mode::lowPass, wantedMode_ = Mode::lowPass;
    Smoother cutoff_, width_, feedback_, drive_, bass_, tracking_, gain_, tolerance_, env_, fmOsc_, fmNoise_;
    double sampleRate_ = 44100.0;
    double fade_ = 1.0, fadeStep_ = 0.01; ///< dips to zero while the mode switch turns
};

} // namespace mm
