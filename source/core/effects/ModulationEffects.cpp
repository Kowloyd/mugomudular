#include "effects/ModulationEffects.h"

#include "base/FastMath.h"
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

    /** A sine good to a thousandth, for sweeps. `phase` in turns, any value above -1. */
    double sweep (double phase) noexcept
    {
        phase -= std::floor (phase);
        const auto x = phase < 0.5 ? 4.0 * phase - 1.0 : 3.0 - 4.0 * phase; // triangle, -1..1
        const auto s = x * x;
        return x * (1.5706268 - s * (0.6432292 - s * 0.0727102));
    }

    template <typename... S>
    void prepareAll (double sampleRate, double seconds, S&... smoothers) { (smoothers.prepare (sampleRate, seconds), ...); }

    template <typename... S>
    void settleAll (S&... smoothers) noexcept { (smoothers.snapTo (smoothers.target()), ...); }

    void turn (double& phase, double step) noexcept
    {
        phase += step;
        if (phase >= 1.0)
            phase -= 1.0;
    }
}

//==============================================================================
void Chorus::allocate (double sampleRate)
{
    for (auto& line : lines_)
        line.prepare (0.070 * sampleRate);
    prepareAll (sampleRate, 0.030, rate_, depth_, mix_);
    delay_.prepare (sampleRate, 0.100);
}

EffectUnit::Settings Chorus::read (std::span<const float> v, const EffectContext&) noexcept
{
    const auto delay = valueOf (v, ParamId::chorusDelay) / 1000.0;
    rate_.setTarget (valueOf (v, ParamId::chorusRate) / sampleRate_);
    // The detuning is the speed of the movement, so slow sweeps go further than fast ones.
    const auto reach = std::min (0.9 * delay, 0.0045 / std::max (0.25, valueOf (v, ParamId::chorusRate)));
    depth_.setTarget (valueOf (v, ParamId::chorusDepth) / 100.0 * reach * sampleRate_);
    delay_.setTarget (delay * sampleRate_);
    mix_.setTarget (valueOf (v, ParamId::chorusMix) / 100.0);
    return { isOn (v, ParamId::chorusSwitch), 0 };
}

void Chorus::clear() noexcept
{
    phase_ = 0.0;
    for (auto& line : lines_)
        line.clear();
}

void Chorus::settle() noexcept { settleAll (rate_, depth_, delay_, mix_); }

void Chorus::render (double* left, double* right, int numFrames) noexcept
{
    for (int i = 0; i < numFrames; ++i)
    {
        turn (phase_, rate_.next());
        const auto depth = depth_.next(), delay = delay_.next(), mix = mix_.next();
        lines_[0].write (left[i]);
        lines_[1].write (right[i]);

        const auto voice = [&] (std::size_t side, double at, double base) { return lines_[side].read (delay * base + depth * sweep (phase_ + at)); };
        const auto centre = 0.5 * (voice (0, 1.0 / 3.0, 1.13) + voice (1, 1.0 / 3.0, 1.13));
        const auto a = voice (0, 0.0, 1.0), b = voice (1, 2.0 / 3.0, 0.91);
        constexpr double level = 0.75;
        left[i] += mix * (level * (a + 0.7 * centre) - left[i]);
        right[i] += mix * (level * (b + 0.7 * centre) - right[i]);
    }
}

//==============================================================================
void Phaser::allocate (double sampleRate) { prepareAll (sampleRate, 0.020, rate_, depth_, centre_, feedback_, spread_, mix_); }

EffectUnit::Settings Phaser::read (std::span<const float> v, const EffectContext&) noexcept
{
    rate_.setTarget (valueOf (v, ParamId::phaserRate) / sampleRate_);
    depth_.setTarget (valueOf (v, ParamId::phaserDepth) / 100.0 * 2.5); // octaves to either side
    centre_.setTarget (std::log2 (valueOf (v, ParamId::phaserCentre)));
    feedback_.setTarget (valueOf (v, ParamId::phaserFeedback) / 100.0 * 0.95);
    spread_.setTarget (valueOf (v, ParamId::phaserSpread) / 360.0);
    mix_.setTarget (valueOf (v, ParamId::phaserMix) / 100.0);
    return { isOn (v, ParamId::phaserSwitch), static_cast<int> (valueOf (v, ParamId::phaserStages)) };
}

void Phaser::clear() noexcept
{
    phase_    = 0.0;
    channels_ = {};
}

void Phaser::settle() noexcept { settleAll (rate_, depth_, centre_, feedback_, spread_, mix_); }

void Phaser::render (double* left, double* right, int numFrames) noexcept
{
    const auto highest = 0.45 * sampleRate_;
    for (int i = 0; i < numFrames; ++i)
    {
        turn (phase_, rate_.next());
        const auto depth = depth_.next(), centre = centre_.next(), feedback = feedback_.next(), spread = spread_.next(), mix = mix_.next();
        for (std::size_t side = 0; side < 2; ++side)
        {
            auto& c      = channels_[side];
            auto& x      = side == 0 ? left[i] : right[i];
            const auto hz = std::min (highest, fastExp2 (centre + depth * sweep (phase_ + (side == 0 ? 0.0 : spread))));
            const auto g  = fastTan (std::numbers::pi * hz / sampleRate_);
            const auto a  = (g - 1.0) / (g + 1.0);

            auto y = x + feedback * c.fedBack;
            for (std::size_t s = 0; s < stages_; ++s)
            {
                const auto out = a * y + c.state[s];
                c.state[s]     = y - a * out;
                y              = out;
            }
            // Resonance grows without the loop running away.
            c.fedBack = 4.0 * saturate (0.25 * y);
            x += mix * (y - x);
        }
    }
}

//==============================================================================
void Flanger::allocate (double sampleRate)
{
    for (auto& line : lines_)
        line.prepare (0.025 * sampleRate);
    prepareAll (sampleRate, 0.030, rate_, depth_, feedback_, spread_, mix_);
    delay_.prepare (sampleRate, 0.060);
}

EffectUnit::Settings Flanger::read (std::span<const float> v, const EffectContext&) noexcept
{
    rate_.setTarget (valueOf (v, ParamId::flangerRate) / sampleRate_);
    depth_.setTarget (valueOf (v, ParamId::flangerDepth) / 100.0);
    delay_.setTarget (valueOf (v, ParamId::flangerDelay) / 1000.0 * sampleRate_);
    feedback_.setTarget (valueOf (v, ParamId::flangerFeedback) / 100.0 * 0.96);
    spread_.setTarget (valueOf (v, ParamId::flangerSpread) / 360.0);
    mix_.setTarget (valueOf (v, ParamId::flangerMix) / 100.0);
    return { isOn (v, ParamId::flangerSwitch), 0 };
}

void Flanger::clear() noexcept
{
    phase_ = 0.0;
    for (auto& line : lines_)
        line.clear();
}

void Flanger::settle() noexcept { settleAll (rate_, depth_, delay_, feedback_, spread_, mix_); }

void Flanger::render (double* left, double* right, int numFrames) noexcept
{
    for (int i = 0; i < numFrames; ++i)
    {
        turn (phase_, rate_.next());
        const auto depth = depth_.next(), delay = delay_.next(), feedback = feedback_.next(), spread = spread_.next(), mix = mix_.next();
        for (std::size_t side = 0; side < 2; ++side)
        {
            auto& x = side == 0 ? left[i] : right[i];
            // Downwards from the set delay to almost none, where the comb is widest.
            const auto position = 1.0 - 0.96 * depth * 0.5 * (1.0 + sweep (phase_ + (side == 0 ? 0.0 : spread)));
            const auto y        = lines_[side].read (delay * position); // one sample more than it says: it is read before writing
            lines_[side].write (x + 4.0 * saturate (0.25 * feedback * y));
            x += mix * (y - x);
        }
    }
}

} // namespace mm
