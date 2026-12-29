#pragma once

#include "effects/DelayLine.h"
#include "effects/EffectUnit.h"

namespace mm
{

/** Stereo, ping-pong and tape echo, free or in time with the song. */
class Delay final : public EffectUnit
{
public:
    enum Type { stereo, pingPong, tape };
    static constexpr double kMaxSeconds = 4.0;

private:
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void setType (int t) noexcept override { type_ = t; }
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    /** Reads at a time that changes by crossfading, so that the pitch stays. */
    struct Head
    {
        double time = 1.0, next = 1.0, wanted = 1.0, fade = 1.0;
        double read (const DelayLine&, double fadeStep) noexcept;
    };

    struct Channel { DelayLine line; Head head; double low = 0.0, high = 0.0, tapeTime = 1.0; };
    std::array<Channel, 2> channels_;
    Smoother feedback_, lowCut_, highCut_, mix_;
    double wow_ = 0.0, flutter_ = 0.0, tapeCoeff_ = 0.001, fadeStep_ = 0.001;
    int type_ = 0;
};

/** Room, hall, plate and shimmer: early echoes, diffusers and a network of eight delays that feed each other. */
class Reverb final : public EffectUnit
{
public:
    enum Type { room, hall, plate, shimmer };

private:
    static constexpr std::size_t kLines = 8, kDiffusers = 4, kEchoes = 6;

    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void setType (int) noexcept override;
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;
    void setDecay() noexcept;

    /** Raises what passes through it by an octave: two reading heads that run at double speed and take turns. */
    struct Octave
    {
        DelayLine line;
        double phase = 0.0;
        double process (double x, double window) noexcept;
    };

    std::array<DelayLine, 2> preDelay_;
    std::array<std::array<DelayLine, kDiffusers>, 2> diffusers_;
    std::array<DelayLine, kLines> lines_;
    std::array<Octave, 4> octaves_;
    std::array<double, kLines> lengths_ {}, gains_ {}, damped_ {}, out_ {};
    std::array<double, 2> lowCutState_ {};
    Smoother size_, preTime_, damping_, lowCut_, shimmer_, mix_;
    double seconds_ = 2.0, gainSize_ = -1.0, phase_ = 0.0;
    int type_ = 0;
};

} // namespace mm
