#pragma once

#include "effects/ColourEffects.h"
#include "effects/ModulationEffects.h"
#include "effects/SpaceEffects.h"

namespace mm
{

/** The stereo effects behind all voices, in any order. As long as none is on, the sound passes untouched. */
class EffectsRack
{
public:
    /** The order of the choices of the rack's places. */
    static constexpr std::size_t kNumUnits = kNumEffects;
    using Order = std::array<std::size_t, kNumUnits>;

    void prepare (double sampleRate);
    void reset() noexcept;
    void apply (std::span<const float> values, const EffectContext&) noexcept;

    /** False if process() would change nothing. */
    [[nodiscard]] bool isRunning() const noexcept;

    /** At most kMaxModuleFrames. */
    void process (double* left, double* right, int numFrames) noexcept;

    /** What the places mean if one effect is chosen twice: the first counts, and those that are missing follow at the end. */
    [[nodiscard]] static Order orderFrom (std::span<const float> values) noexcept;

private:
    void run (double* left, double* right, int numFrames) noexcept;

    Saturation saturation_;
    Distortion distortion_;
    Crusher crusher_;
    Phaser phaser_;
    Flanger flanger_;
    Chorus chorus_;
    Delay delay_;
    Reverb reverb_;
    StereoField stereo_;
    std::array<EffectUnit*, kNumUnits> units_ { &saturation_, &distortion_, &crusher_, &phaser_, &flanger_, &chorus_, &delay_, &reverb_, &stereo_ };

    Order order_ {}, wantedOrder_ {};
    Smoother input_, output_, mix_;
    bool wanted_   = true;
    double amount_ = 1.0, dip_ = 1.0, step_ = 0.01; ///< crossfade of the whole rack; gain that hides a new order
};

} // namespace mm
