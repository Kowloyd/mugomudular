#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Multi-stage envelope: up to three levels while the key is held, one more after release, then zero.

      0 -> L1 (T1) -> L2 (T2) -> L3 (T3), held -> [release] -> L4 (T4) -> 0 (T5)

    With Loop on, the first three stages repeat for as long as the gate is open. */
class StageEnvelopeModule final : public Module
{
public:
    enum Input : std::size_t { gateIn, triggerIn, velocityIn, numInputs };

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;

private:
    static constexpr int kStages = 5, kIdle = -1, kHold = 5;
    void enter (int stage) noexcept;

    double sampleRate_ = 44100.0;
    std::array<double, kStages> steps_ {}, decay_ {}; ///< progress per sample; factor of the curve per sample
    std::array<double, kStages> levels_ {};
    double curvature_ = 0.0, scale_ = 1.0, holdCoeff_ = 0.005, sensitivity_ = 0.0;
    bool loops_ = false, gateWasOpen_ = false;

    int stage_ = kIdle;
    double level_ = 0.0, from_ = 0.0, progress_ = 0.0, remaining_ = 1.0;
    Smoother velocity_;
};

} // namespace mm
