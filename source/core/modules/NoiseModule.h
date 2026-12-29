#pragma once

#include "dsp/NoiseSource.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

namespace mm
{

/** White and pink noise, plus an output shaped by one-pole low-pass and high-pass filters. */
class NoiseModule final : public Module
{
public:
    enum Output : std::size_t { filteredOut, whiteOut, pinkOut, numOutputs };

    struct Settings { bool pink = false; double lowPassHz = 20000.0, highPassHz = 20.0; };

    explicit NoiseModule (std::uint64_t seed = 1) : seed_ (seed) {}

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    static const ModuleType& type() noexcept;
    void set (const Settings&) noexcept;

    /** As reset(), with a different stretch of noise. */
    void wake (std::uint64_t moment) noexcept override;

private:
    std::uint64_t seed_;
    NoiseSource source_;
    Smoother pinkMix_, low_, high_;
    double sampleRate_ = 44100.0, lowState_ = 0.0, highState_ = 0.0;
};

} // namespace mm
