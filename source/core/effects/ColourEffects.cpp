#include "effects/ColourEffects.h"

#include "base/FastMath.h"
#include "base/Math.h"
#include "dsp/Saturator.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mm
{

namespace
{
    double valueOf (std::span<const float> values, ParamId id) noexcept { return static_cast<double> (values[indexOf (id)]); }
    bool isOn (std::span<const float> values, ParamId id) noexcept { return values[indexOf (id)] >= 0.5f; }
    int choiceOf (std::span<const float> values, ParamId id) noexcept { return static_cast<int> (values[indexOf (id)]); }

    /** Coefficient of a one-pole low-pass. */
    double onePole (double hz, double sampleRate) noexcept { return -std::expm1 (-2.0 * std::numbers::pi * hz / sampleRate); }

    /** Loud settings would otherwise be mostly louder. Half of the drive, in dB, is taken back. */
    double makeUp (double drive) noexcept { return 1.0 / std::sqrt (std::max (drive, 1.0)); }

    double shape (int type, double x) noexcept
    {
        switch (type)
        {
            case Distortion::hard:
                return std::clamp (x, -1.0, 1.0);

            case Distortion::tube:
            {
                // The working point lies off centre: one half is squeezed long before the other, which gives even harmonics.
                constexpr double bias = 0.42, atRest = 0.39691; // tanh (bias)
                constexpr double slope = 1.0 - atRest * atRest;
                return (saturate (x + bias) - atRest) / slope;
            }

            case Distortion::transistor:
            {
                // Nearly straight, then a tight knee, a little earlier on one side.
                const auto y = x > 0.0 ? x : 1.25 * x;
                const auto s = y * y;
                const auto z = y / std::sqrt (std::sqrt (1.0 + s * s));
                return x > 0.0 ? z : 0.8 * z;
            }

            default:
                return saturate (x);
        }
    }

    double blockDc (double x, double& in, double& out, double coeff) noexcept
    {
        out = x - in + coeff * out;
        in  = x;
        return out;
    }
}

//==============================================================================
void Distortion::allocate (double sampleRate)
{
    for (auto* s : { &drive_, &tone_, &output_, &mix_ })
        s->prepare (sampleRate, 0.010);
    dc_ = std::exp (-2.0 * std::numbers::pi * 8.0 / sampleRate);
}

EffectUnit::Settings Distortion::read (std::span<const float> v, const EffectContext& context) noexcept
{
    drive_.setTarget (decibelsToGain (valueOf (v, ParamId::distDrive)));
    // At the top of its range the control opens completely.
    const auto tone = valueOf (v, ParamId::distTone);
    tone_.setTarget (tone >= 19999.0 ? 1.0 : onePole (tone, sampleRate_));
    output_.setTarget (decibelsToGain (valueOf (v, ParamId::distOutput)));
    mix_.setTarget (valueOf (v, ParamId::distMix) / 100.0);
    factor_ = std::max (4, context.oversampling);
    return { isOn (v, ParamId::distSwitch), choiceOf (v, ParamId::distType) };
}

void Distortion::clear() noexcept
{
    for (auto& c : channels_)
    {
        c.oversampler.reset();
        c.low = c.dcIn = c.dcOut = 0.0;
    }
}

void Distortion::settle() noexcept
{
    for (auto* s : { &drive_, &tone_, &output_, &mix_ })
        s->snapTo (s->target());
}

void Distortion::render (double* left, double* right, int numFrames) noexcept
{
    for (auto& c : channels_)
        c.oversampler.setFactor (factor_);
    for (int i = 0; i < numFrames; ++i)
    {
        const auto drive = drive_.next(), tone = tone_.next(), out = output_.next(), mix = mix_.next();
        const auto level = out * makeUp (drive);
        for (std::size_t side = 0; side < 2; ++side)
        {
            auto& c = channels_[side];
            auto& x = side == 0 ? left[i] : right[i];
            Oversampler::Frame wet {}, dry {};
            c.oversampler.up (x, wet);
            dry = wet;
            for (std::size_t k = 0; k < static_cast<std::size_t> (c.oversampler.factor()); ++k)
                wet[k] = (1.0 - mix) * dry[k] + mix * level * shape (type_, drive * dry[k]);
            auto y = blockDc (c.oversampler.down (wet), c.dcIn, c.dcOut, dc_);
            c.low += tone * (y - c.low);
            // The tone control works on the wet part only as far as the mix goes.
            x = y + mix * (c.low - y);
        }
    }
}

//==============================================================================
void Saturation::allocate (double sampleRate)
{
    for (auto* s : { &drive_, &output_, &mix_ })
        s->prepare (sampleRate, 0.010);
    dc_             = std::exp (-2.0 * std::numbers::pi * 8.0 / sampleRate);
    emphasisCoeff_  = onePole (3200.0, sampleRate);
    bumpCoeff_      = 2.0 * std::sin (std::numbers::pi * 75.0 / sampleRate);
    coreCoeff_      = onePole (140.0, sampleRate);
}

EffectUnit::Settings Saturation::read (std::span<const float> v, const EffectContext& context) noexcept
{
    drive_.setTarget (decibelsToGain (valueOf (v, ParamId::satDrive)));
    output_.setTarget (decibelsToGain (valueOf (v, ParamId::satOutput)));
    mix_.setTarget (valueOf (v, ParamId::satMix) / 100.0);
    factor_ = std::max (4, context.oversampling);
    return { isOn (v, ParamId::satSwitch), choiceOf (v, ParamId::satType) };
}

void Saturation::clear() noexcept
{
    for (auto& c : channels_)
    {
        c.oversampler.reset();
        c.dryPath.reset();
        c.emphasis = c.deEmphasis = c.bump = c.bumpBand = c.low = c.memory = c.dcIn = c.dcOut = 0.0;
    }
}

void Saturation::settle() noexcept
{
    for (auto* s : { &drive_, &output_, &mix_ })
        s->snapTo (s->target());
}

void Saturation::render (double* left, double* right, int numFrames) noexcept
{
    for (auto& c : channels_)
    {
        c.oversampler.setFactor (factor_);
        c.dryPath.setFactor (factor_);
    }
    for (int i = 0; i < numFrames; ++i)
    {
        const auto drive = drive_.next(), out = output_.next(), mix = mix_.next();
        const auto level = out * makeUp (drive);
        for (std::size_t side = 0; side < 2; ++side)
        {
            auto& c      = channels_[side];
            auto& x      = side == 0 ? left[i] : right[i];
            const auto n = static_cast<std::size_t> (c.oversampler.factor());
            Oversampler::Frame frame {};
            c.dryPath.up (x, frame);
            const auto dry = c.dryPath.down (frame);
            auto wet       = 0.0;

            if (type_ == tape)
            {
                // Highs are recorded hotter and played back quieter, so they saturate first.
                c.emphasis += emphasisCoeff_ * (x - c.emphasis);
                c.oversampler.up (x + 1.4 * (x - c.emphasis), frame);
                for (std::size_t k = 0; k < n; ++k)
                {
                    // The medium remembers a little of where it was.
                    c.memory = saturate (drive * frame[k] + 0.18 * c.memory);
                    frame[k] = c.memory * 0.82;
                }
                const auto y = c.oversampler.down (frame);
                // The exact inverse of the emphasis: y = low + 2.4 (y' - low).
                c.deEmphasis += emphasisCoeff_ / (2.4 - 1.4 * emphasisCoeff_) * (y - c.deEmphasis);
                auto played = c.deEmphasis + (y - c.deEmphasis) / 2.4;
                // Head bump: a little more at 75 Hz.
                const auto high = played - c.bump - 1.3 * c.bumpBand;
                c.bumpBand += bumpCoeff_ * high;
                c.bump += bumpCoeff_ * c.bumpBand;
                wet = level * (played + 0.35 * 1.3 * c.bumpBand);
            }
            else if (type_ == transformer)
            {
                // The core fills up with slow signals; fast ones pass almost unharmed.
                c.oversampler.up (x, frame);
                const auto coeff = coreCoeff_ / static_cast<double> (n);
                for (std::size_t k = 0; k < n; ++k)
                {
                    c.low += coeff * (frame[k] - c.low);
                    const auto flux = 2.0 * drive * c.low + 0.12;
                    const auto core = (saturate (flux) - 0.119428) / (2.0 * 0.985736);
                    frame[k]        = core + saturate (0.5 * drive * (frame[k] - c.low)) * 2.0;
                }
                wet = level * c.oversampler.down (frame);
            }
            else
            {
                c.oversampler.up (x, frame);
                for (std::size_t k = 0; k < n; ++k)
                    frame[k] = saturate (drive * frame[k] + 0.08 * drive * drive * frame[k] * frame[k] / (1.0 + drive * drive * frame[k] * frame[k]));
                wet = level * c.oversampler.down (frame);
            }

            x = dry + mix * (blockDc (wet, c.dcIn, c.dcOut, dc_) - dry);
        }
    }
}

//==============================================================================
void Crusher::allocate (double sampleRate)
{
    for (auto* s : { &bits_, &rate_, &mix_ })
        s->prepare (sampleRate, 0.010);
}

EffectUnit::Settings Crusher::read (std::span<const float> v, const EffectContext&) noexcept
{
    bits_.setTarget (valueOf (v, ParamId::crushBits));
    rate_.setTarget (std::min (1.0, valueOf (v, ParamId::crushRate) / sampleRate_));
    mix_.setTarget (valueOf (v, ParamId::crushMix) / 100.0);
    return { isOn (v, ParamId::crushSwitch), 0 };
}

void Crusher::settle() noexcept
{
    for (auto* s : { &bits_, &rate_, &mix_ })
        s->snapTo (s->target());
}

void Crusher::render (double* left, double* right, int numFrames) noexcept
{
    for (int i = 0; i < numFrames; ++i)
    {
        const auto step = fastExp2 (1.0 - bits_.next()), mix = mix_.next();
        phase_ += rate_.next();
        if (phase_ >= 1.0)
        {
            phase_ -= std::floor (phase_);
            held_ = { left[i], right[i] };
        }
        const auto quantise = [step] (double x) { return step * std::floor (std::clamp (x, -4.0, 4.0) / step + 0.5); };
        left[i] += mix * (quantise (held_[0]) - left[i]);
        right[i] += mix * (quantise (held_[1]) - right[i]);
    }
}

//==============================================================================
void StereoField::allocate (double sampleRate)
{
    for (auto* s : { &width_, &pan_, &angle_, &speed_ })
        s->prepare (sampleRate, 0.020);
}

EffectUnit::Settings StereoField::read (std::span<const float> v, const EffectContext&) noexcept
{
    width_.setTarget (valueOf (v, ParamId::stereoWidth) / 100.0);
    pan_.setTarget (valueOf (v, ParamId::stereoPan) / 100.0);
    angle_.setTarget (valueOf (v, ParamId::stereoRotation) / 360.0);
    speed_.setTarget (valueOf (v, ParamId::stereoSpeed) / sampleRate_);
    return { isOn (v, ParamId::stereoSwitch), 0 };
}

void StereoField::settle() noexcept
{
    for (auto* s : { &width_, &pan_, &angle_, &speed_ })
        s->snapTo (s->target());
}

void StereoField::render (double* left, double* right, int numFrames) noexcept
{
    constexpr auto pi = std::numbers::pi;
    for (int i = 0; i < numFrames; ++i)
    {
        const auto mid = 0.5 * (left[i] + right[i]), side = 0.5 * width_.next() * (left[i] - right[i]);
        auto l = mid + side, r = mid - side;

        turned_ += speed_.next();
        turned_ -= std::floor (turned_);
        const auto turn = angle_.next() + turned_;
        if (turn != 0.0)
        {
            const auto c = std::cos (2.0 * pi * turn), s = std::sin (2.0 * pi * turn);
            const auto rotated = c * l - s * r;
            r = s * l + c * r;
            l = rotated;
        }

        const auto pan = pan_.next();
        left[i]  = l * (pan <= 0.0 ? 1.0 : std::cos (0.5 * pi * pan));
        right[i] = r * (pan >= 0.0 ? 1.0 : std::cos (0.5 * pi * pan));
    }
}

} // namespace mm
