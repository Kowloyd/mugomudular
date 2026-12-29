#pragma once

#include "effects/DelayLine.h"
#include "effects/EffectUnit.h"

namespace mm
{

/** Three moving voices a third of a turn apart, spread over the stereo image. */
class Chorus final : public EffectUnit
{
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    std::array<DelayLine, 2> lines_;
    Smoother rate_, depth_, delay_, mix_;
    double phase_ = 0.0;
};

/** Four to twelve all-pass stages in a loop, swept around a centre frequency. */
class Phaser final : public EffectUnit
{
    static constexpr std::size_t kMaxStages = 12;

    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void setType (int t) noexcept override { stages_ = 4 * (static_cast<std::size_t> (t) + 1); }
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    struct Channel { std::array<double, kMaxStages> state {}; double fedBack = 0.0; };
    std::array<Channel, 2> channels_;
    Smoother rate_, depth_, centre_, feedback_, spread_, mix_;
    double phase_ = 0.0;
    std::size_t stages_ = 4;
};

/** A very short moving delay with feedback of either sign. */
class Flanger final : public EffectUnit
{
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    std::array<DelayLine, 2> lines_;
    Smoother rate_, depth_, delay_, feedback_, spread_, mix_;
    double phase_ = 0.0;
};

} // namespace mm
