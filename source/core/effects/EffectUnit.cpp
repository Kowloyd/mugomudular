#include "effects/EffectUnit.h"

#include "graph/Module.h"

#include <algorithm>

namespace mm
{

void EffectUnit::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    step_       = 1.0 / (0.010 * sampleRate);
    allocate (sampleRate);
    reset();
}

void EffectUnit::apply (std::span<const float> values, const EffectContext& context) noexcept
{
    const auto settings = read (values, context);
    wanted_             = settings.on;
    wantedType_         = settings.type;
}

void EffectUnit::reset() noexcept
{
    type_ = wantedType_;
    setType (type_);
    clear();
    settle();
    amount_ = wanted_ ? 1.0 : 0.0;
}

void EffectUnit::process (double* left, double* right, int numFrames) noexcept
{
    // Each step may end within the chunk, and must do so on its exact sample.
    for (int done = 0; done < numFrames;)
    {
        const auto target = wanted_ && type_ == wantedType_ ? 1.0 : 0.0;
        if (amount_ == 0.0)
        {
            if (! wanted_)
                return;
            type_ = wantedType_;
            setType (type_);
            clear();
            settle();
            amount_ = 1.0e-9; // under way
            continue;
        }

        if (amount_ == target)
        {
            render (left + done, right + done, numFrames - done);
            return;
        }

        const auto remaining = static_cast<int> (std::ceil (std::abs (target - amount_) / step_ - 1.0e-6));
        const auto count     = std::clamp (remaining, 1, numFrames - done);
        std::array<double, static_cast<std::size_t> (kMaxModuleFrames)> dryLeft, dryRight;
        std::copy_n (left + done, count, dryLeft.begin());
        std::copy_n (right + done, count, dryRight.begin());

        // Faded on the way in too, or an echo of the moment of switching on would begin with a step.
        std::array<double, static_cast<std::size_t> (kMaxModuleFrames)> fade;
        for (int i = 0; i < count; ++i)
        {
            amount_ = target > amount_ ? std::min (target, amount_ + step_) : std::max (target, amount_ - step_);
            fade[static_cast<std::size_t> (i)] = amount_;
            left[done + i] *= amount_;
            right[done + i] *= amount_;
        }
        render (left + done, right + done, count);
        for (int i = 0; i < count; ++i)
        {
            const auto k   = static_cast<std::size_t> (i);
            left[done + i]  = (1.0 - fade[k]) * dryLeft[k] + fade[k] * left[done + i];
            right[done + i] = (1.0 - fade[k]) * dryRight[k] + fade[k] * right[done + i];
        }
        done += count;
    }
}

} // namespace mm
