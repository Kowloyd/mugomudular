#pragma once

#include "dsp/Oversampler.h"
#include "effects/EffectUnit.h"

namespace mm
{

/** Soft clip, hard clip, tube and transistor. Dry and wet are mixed inside the oversampler, so they stay in phase. */
class Distortion final : public EffectUnit
{
public:
    enum Type { soft, hard, tube, transistor };

private:
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void setType (int t) noexcept override { type_ = t; }
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    struct Channel { Oversampler oversampler; double low = 0.0, dcIn = 0.0, dcOut = 0.0; };
    std::array<Channel, 2> channels_;
    Smoother drive_, tone_, output_, mix_;
    double dc_ = 0.999;
    int type_ = 0, factor_ = 4;
};

/** Gentler relatives: a console, tape with its head bump and dull highs, and a transformer that gives way in the bass. */
class Saturation final : public EffectUnit
{
public:
    enum Type { analog, tape, transformer };

private:
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void setType (int t) noexcept override { type_ = t; }
    void clear() noexcept override;
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    struct Channel { Oversampler oversampler, dryPath; ///< the second only delays the dry sound as the first does the wet
                     double emphasis = 0.0, deEmphasis = 0.0, bump = 0.0, bumpBand = 0.0, low = 0.0, memory = 0.0, dcIn = 0.0, dcOut = 0.0; };
    std::array<Channel, 2> channels_;
    Smoother drive_, output_, mix_;
    double dc_ = 0.999, emphasisCoeff_ = 0.1, bumpCoeff_ = 0.01, coreCoeff_ = 0.01;
    int type_ = 0, factor_ = 4;
};

/** Fewer bits and fewer samples. What folds back is the point here, so nothing is oversampled. */
class Crusher final : public EffectUnit
{
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void clear() noexcept override { phase_ = 1.0; held_ = {}; }
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    Smoother bits_, rate_, mix_;
    double phase_ = 1.0;
    std::array<double, 2> held_ {};
};

/** Width, balance and a turning stereo image. */
class StereoField final : public EffectUnit
{
    void allocate (double) override;
    Settings read (std::span<const float>, const EffectContext&) noexcept override;
    void clear() noexcept override { turned_ = 0.0; }
    void settle() noexcept override;
    void render (double*, double*, int) noexcept override;

    Smoother width_, pan_, angle_, speed_;
    double turned_ = 0.0; ///< in turns
};

} // namespace mm
