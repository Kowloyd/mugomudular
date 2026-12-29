#pragma once

#include "base/Random.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"

namespace mm
{

/** Low-frequency oscillator.

    Free      one oscillator for all voices, running through whether or not anything is played
    Key       each voice has its own, which starts again with every note
    One Shot  like Key, but stops after one cycle

    Fade works per note and so belongs to the two keyed modes. */
class LfoModule final : public Module
{
public:
    enum Input : std::size_t { rateIn, resetIn, depthIn, numInputs };
    enum Output : std::size_t { mainOut, triggerOut, numOutputs };
    enum class Wave { sine, triangle, saw, reverseSaw, square, random, sampleHold };
    enum class Mode { free, key, oneShot };

    explicit LfoModule (std::uint64_t seed = 1) : seed_ (seed) {}

    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override { restart (0); }
    void wake (std::uint64_t moment) noexcept override { restart (moment); }
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    void followSong (double beat) noexcept override;
    [[nodiscard]] bool isShared() const noexcept override { return mode_ == Mode::free; }
    static const ModuleType& type() noexcept;

private:
    void restart (std::uint64_t moment) noexcept;
    void beginCycle() noexcept;
    [[nodiscard]] double shape (double phase) const noexcept;

    std::uint64_t seed_;
    Random random_;
    double sampleRate_ = 44100.0;
    double hz_ = 1.0, beats_ = 0.0, phaseOffset_ = 0.0, fadeStep_ = 1.0;
    Smoother depth_, unipolar_;
    Wave wave_ = Wave::sine;
    Mode mode_ = Mode::free;
    double phase_ = 0.0, fade_ = 1.0, previousRandom_ = 0.0, nextRandom_ = 0.0;
    bool finished_ = false, started_ = false;
};

} // namespace mm
