#include "effects/SpaceEffects.h"

#include "dsp/NoteLength.h"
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
    double onePole (double hz, double sampleRate) noexcept { return -std::expm1 (-2.0 * std::numbers::pi * hz / sampleRate); }

    /** Half way both are at full level; below, only the effect grows, above, only the dry sound goes. */
    double wetPart (double mix) noexcept { return std::min (1.0, 2.0 * mix); }
    double dryPart (double mix) noexcept { return std::min (1.0, 2.0 - 2.0 * mix); }

    void turn (double& phase, double step) noexcept
    {
        phase += step;
        if (phase >= 1.0)
            phase -= 1.0;
    }

    double sine (double phase) noexcept { return std::sin (2.0 * std::numbers::pi * phase); }
}

//==============================================================================
void Delay::allocate (double sampleRate)
{
    for (auto& c : channels_)
        c.line.prepare ((kMaxSeconds + 0.02) * sampleRate);
    for (auto* s : { &feedback_, &lowCut_, &highCut_, &mix_ })
        s->prepare (sampleRate, 0.020);
    tapeCoeff_ = onePole (1.2, sampleRate);
    fadeStep_  = 1.0 / (0.040 * sampleRate);
}

EffectUnit::Settings Delay::read (std::span<const float> v, const EffectContext& context) noexcept
{
    auto seconds    = valueOf (v, ParamId::delayTime) / 1000.0;
    const auto sync = static_cast<std::size_t> (v[indexOf (ParamId::delaySync)]);
    if (sync > 0)
        seconds = kNoteLengthBeats[sync - 1] * 60.0 / std::max (1.0, context.tempo);
    const auto offset = 1.0 + valueOf (v, ParamId::delayOffset) / 100.0;
    // A note that is too long for the memory is halved until it fits, and so stays in time.
    while (seconds * std::max (1.0, offset) > kMaxSeconds)
        seconds *= 0.5;

    channels_[0].head.wanted = std::max (4.0, seconds * sampleRate_);
    channels_[1].head.wanted = std::max (4.0, seconds * offset * sampleRate_);
    feedback_.setTarget (valueOf (v, ParamId::delayFeedback) / 100.0);
    lowCut_.setTarget (onePole (valueOf (v, ParamId::delayLowCut), sampleRate_));
    highCut_.setTarget (onePole (valueOf (v, ParamId::delayHighCut), sampleRate_));
    mix_.setTarget (valueOf (v, ParamId::delayMix) / 100.0);
    return { isOn (v, ParamId::delaySwitch), static_cast<int> (valueOf (v, ParamId::delayType)) };
}

void Delay::clear() noexcept
{
    wow_ = flutter_ = 0.0;
    for (auto& c : channels_)
    {
        c.line.clear();
        c.low = c.high = 0.0;
    }
}

void Delay::settle() noexcept
{
    for (auto* s : { &feedback_, &lowCut_, &highCut_, &mix_ })
        s->snapTo (s->target());
    for (auto& c : channels_)
    {
        c.head.time = c.head.next = c.tapeTime = c.head.wanted;
        c.head.fade = 1.0;
    }
}

double Delay::Head::read (const DelayLine& line, double fadeStep) noexcept
{
    if (fade >= 1.0)
    {
        time = next;
        if (std::abs (wanted - time) < 0.5)
            return line.read (time - 1.0);
        next = wanted;
        fade = 0.0;
    }
    fade = std::min (1.0, fade + fadeStep);
    return (1.0 - fade) * line.read (time - 1.0) + fade * line.read (next - 1.0);
}

void Delay::render (double* left, double* right, int numFrames) noexcept
{
    const auto wowStep = 0.55 / sampleRate_, flutterStep = 6.3 / sampleRate_, wowDepth = 0.0009 * sampleRate_, flutterDepth = 0.00006 * sampleRate_;
    for (int i = 0; i < numFrames; ++i)
    {
        const auto feedback = feedback_.next(), lowCut = lowCut_.next(), highCut = highCut_.next(), mix = mix_.next();
        std::array<double, 2> echo {};

        double drift = 0.0;
        if (type_ == tape)
        {
            turn (wow_, wowStep);
            turn (flutter_, flutterStep);
            drift = wowDepth * sine (wow_) + flutterDepth * sine (flutter_);
        }

        for (std::size_t side = 0; side < 2; ++side)
        {
            auto& c = channels_[side];
            double y;
            if (type_ == tape)
            {
                // The machine changes its speed, and the pitch goes with it.
                c.tapeTime += tapeCoeff_ * (c.head.wanted - c.tapeTime);
                y = c.line.read (c.tapeTime - 1.0 + drift * std::min (1.0, c.tapeTime / (0.02 * sampleRate_)));
            }
            else
                y = c.head.read (c.line, fadeStep_);

            // Every pass loses highs and lows.
            c.high += highCut * (y - c.high);
            c.low += lowCut * (c.high - c.low);
            echo[side] = c.high - c.low;
        }

        const auto returned = [&] (std::size_t side)
        {
            const auto x = feedback * echo[side];
            // Tape gives way when it is full. The others stay clean up to a level that is never reached at less than 100 %.
            return type_ == tape ? 1.5 * saturate (x / 1.5) : 4.0 * saturate (x / 4.0);
        };

        if (type_ == pingPong)
        {
            // Everything enters on the left and is thrown from side to side; one round loses what the feedback says.
            channels_[0].line.write (0.5 * (left[i] + right[i]) + returned (1));
            channels_[1].line.write (4.0 * saturate (echo[0] / 4.0));
        }
        else
        {
            channels_[0].line.write (left[i] + returned (0));
            channels_[1].line.write (right[i] + returned (1));
        }
        left[i]  = dryPart (mix) * left[i] + wetPart (mix) * echo[0];
        right[i] = dryPart (mix) * right[i] + wetPart (mix) * echo[1];
    }
}

//==============================================================================
namespace
{
    struct ReverbShape
    {
        std::array<double, 8> lines;     ///< milliseconds at size 100 %
        std::array<double, 4> diffusers; ///< milliseconds
        double diffusion;                ///< 0..1
        double early;                    ///< level of the first echoes
        double movement;                 ///< milliseconds
    };

    // Lengths without common factors, so that the echoes never line up.
    constexpr std::array<ReverbShape, 4> kShapes
    {{
        { { 13.31, 17.47, 19.93, 22.79, 26.11, 29.03, 31.37, 34.63 }, { 2.31, 3.79, 5.13, 7.41 }, 0.55, 0.55, 0.06 },
        { { 41.33, 47.17, 53.89, 59.71, 66.47, 73.39, 79.87, 87.13 }, { 5.71, 8.93, 13.17, 18.61 }, 0.65, 0.25, 0.25 },
        { { 21.17, 25.39, 29.83, 33.71, 38.09, 41.93, 46.61, 51.37 }, { 4.77, 3.59, 12.73, 9.31 }, 0.72, 0.0, 0.12 },
        { { 47.11, 53.47, 61.73, 68.21, 76.19, 83.77, 91.03, 99.41 }, { 6.89, 11.03, 15.79, 21.37 }, 0.68, 0.0, 0.30 },
    }};

    constexpr std::array<double, 6> kEchoTimes { 4.3, 7.9, 11.7, 17.1, 23.9, 31.3 }, kEchoLevels { 0.84, 0.71, 0.62, 0.49, 0.38, 0.29 };
    constexpr double kMaxSize = 1.6, kPreMs = 200.0, kWindowMs = 90.0;
}

void Reverb::allocate (double sampleRate)
{
    const auto ms = sampleRate / 1000.0;
    for (auto& line : preDelay_)
        line.prepare ((kPreMs + kMaxSize * 32.0 + 5.0) * ms);
    for (auto& side : diffusers_)
        for (auto& line : side)
            line.prepare (26.0 * ms);
    for (auto& line : lines_)
        line.prepare ((100.0 * kMaxSize + 3.0) * ms);
    for (auto& octave : octaves_)
        octave.line.prepare ((kWindowMs + 2.0) * ms);
    for (auto* s : { &damping_, &lowCut_, &shimmer_, &mix_ })
        s->prepare (sampleRate, 0.020);
    size_.prepare (sampleRate, 0.200);
    preTime_.prepare (sampleRate, 0.100);
}

EffectUnit::Settings Reverb::read (std::span<const float> v, const EffectContext&) noexcept
{
    seconds_ = valueOf (v, ParamId::reverbDecay);
    size_.setTarget (valueOf (v, ParamId::reverbSize) / 100.0);
    preTime_.setTarget (valueOf (v, ParamId::reverbPreDelay) / 1000.0 * sampleRate_);
    damping_.setTarget (onePole (valueOf (v, ParamId::reverbDamping), sampleRate_));
    lowCut_.setTarget (onePole (valueOf (v, ParamId::reverbLowCut), sampleRate_));
    shimmer_.setTarget (valueOf (v, ParamId::reverbShimmer) / 100.0);
    mix_.setTarget (valueOf (v, ParamId::reverbMix) / 100.0);
    gainSize_ = -1.0;
    return { isOn (v, ParamId::reverbSwitch), static_cast<int> (valueOf (v, ParamId::reverbType)) };
}

void Reverb::setType (int t) noexcept
{
    type_     = t;
    gainSize_ = -1.0;
    for (std::size_t i = 0; i < kLines; ++i)
        lengths_[i] = kShapes[static_cast<std::size_t> (t)].lines[i] / 1000.0 * sampleRate_;
}

void Reverb::clear() noexcept
{
    phase_       = 0.0;
    damped_      = {};
    out_         = {};
    lowCutState_ = {};
    for (auto& line : preDelay_)
        line.clear();
    for (auto& side : diffusers_)
        for (auto& line : side)
            line.clear();
    for (auto& line : lines_)
        line.clear();
    for (auto& octave : octaves_)
    {
        octave.line.clear();
        octave.phase = 0.0;
    }
}

void Reverb::settle() noexcept
{
    for (auto* s : { &size_, &preTime_, &damping_, &lowCut_, &shimmer_, &mix_ })
        s->snapTo (s->target());
}

void Reverb::setDecay() noexcept
{
    // Each line loses what makes the whole fall by 60 dB in the chosen time.
    gainSize_ = size_.value();
    for (std::size_t i = 0; i < kLines; ++i)
        gains_[i] = std::pow (10.0, -3.0 * lengths_[i] * gainSize_ / (seconds_ * sampleRate_));
}

double Reverb::Octave::process (double x, double window) noexcept
{
    line.write (x);
    // Reading twice as fast as writing uses up one sample of the window per sample.
    phase += 1.0 / window;
    if (phase >= 1.0)
        phase -= 1.0;
    const auto head = [&] (double p)
    {
        const auto fade = std::sin (std::numbers::pi * p);
        return fade * fade * line.read (1.0 + (1.0 - p) * window);
    };
    return head (phase) + head (phase < 0.5 ? phase + 0.5 : phase - 0.5);
}

void Reverb::render (double* left, double* right, int numFrames) noexcept
{
    const auto& shape   = kShapes[static_cast<std::size_t> (type_)];
    const auto ms       = sampleRate_ / 1000.0;
    const auto movement = shape.movement * ms;
    const auto window   = kWindowMs * ms;
    const auto moveStep = 0.43 / sampleRate_;

    for (int i = 0; i < numFrames; ++i)
    {
        const auto size = size_.next(), pre = preTime_.next(), damping = damping_.next(), lowCut = lowCut_.next(), shimmerAmount = shimmer_.next(), mix = mix_.next();
        if (size != gainSize_)
            setDecay();

        preDelay_[0].write (left[i]);
        preDelay_[1].write (right[i]);
        std::array<double, 2> in {}, early {};
        for (std::size_t side = 0; side < 2; ++side)
        {
            in[side] = preDelay_[side].read (1.0 + pre);
            if (shape.early > 0.0)
                for (std::size_t e = 0; e < kEchoes; ++e)
                    // Odd ones from the other wall.
                    early[side] += kEchoLevels[e] * preDelay_[e % 2 == 0 ? side : 1 - side].read (1.0 + pre + (kEchoTimes[e] * (side == 0 ? 1.0 : 1.07)) * size * ms);

            for (std::size_t d = 0; d < kDiffusers; ++d)
            {
                auto& line         = diffusers_[side][d];
                const auto length  = shape.diffusers[d] * (side == 0 ? 1.0 : 1.09) * ms;
                const auto delayed = line.read (length - 1.0);
                const auto v       = in[side] - shape.diffusion * delayed;
                line.write (v);
                in[side] = delayed + shape.diffusion * v;
            }
        }

        // Slow and different movement in two of the lines blurs the resonances.
        turn (phase_, moveStep);
        const auto move = movement * (1.0 + sine (phase_)), counter = movement * (1.0 - sine (phase_));

        std::array<double, kLines> x {};
        double sum = 0.0;
        for (std::size_t n = 0; n < kLines; ++n)
        {
            const auto extra = n == 1 || n == 6 ? move : n == 3 || n == 4 ? counter : 0.0;
            const auto y     = lines_[n].read (lengths_[n] * size - 1.0 + extra);
            damped_[n] += damping * (y - damped_[n]);
            out_[n] = damped_[n];
            x[n]    = gains_[n] * damped_[n];
            sum += x[n];
        }

        // Householder reflection: every line feeds all others, and no energy is made.
        const auto common = sum * (2.0 / static_cast<double> (kLines));
        for (auto& v : x)
            v -= common;

        if (type_ == shimmer && shimmerAmount > 0.0)
            for (std::size_t o = 0; o < octaves_.size(); ++o)
            {
                // Half of the lines come back an octave higher. Each is replaced by itself, so no energy is added.
                auto& v = x[o < 2 ? o : o + 3];
                v       = (1.0 - shimmerAmount) * v + shimmerAmount * octaves_[o].process (v, window);
            }

        for (std::size_t n = 0; n < kLines; ++n)
            lines_[n].write (x[n] + (n % 2 == 0 ? in[0] : in[1]) * (n % 4 < 2 ? 0.35 : -0.35));

        std::array<double, 2> wet { 0.55 * (out_[0] - out_[2] + out_[4] - out_[6]) + shape.early * early[0], 0.55 * (out_[1] - out_[3] + out_[5] - out_[7]) + shape.early * early[1] };
        for (std::size_t side = 0; side < 2; ++side)
        {
            lowCutState_[side] += lowCut * (wet[side] - lowCutState_[side]);
            wet[side] -= lowCutState_[side];
        }
        left[i]  = dryPart (mix) * left[i] + wetPart (mix) * wet[0];
        right[i] = dryPart (mix) * right[i] + wetPart (mix) * wet[1];
    }
}

} // namespace mm
