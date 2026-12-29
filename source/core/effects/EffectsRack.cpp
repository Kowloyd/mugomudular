#include "effects/EffectsRack.h"

#include "base/Math.h"
#include "graph/Module.h"

#include <algorithm>
#include <numeric>

namespace mm
{

void EffectsRack::prepare (double sampleRate)
{
    for (auto* s : { &input_, &output_, &mix_ })
        s->prepare (sampleRate, 0.010);
    step_ = 1.0 / (0.005 * sampleRate);
    for (auto* unit : units_)
        unit->prepare (sampleRate);
}

EffectsRack::Order EffectsRack::orderFrom (std::span<const float> values) noexcept
{
    Order order {};
    std::array<bool, kNumUnits> used {};
    std::size_t count = 0;
    for (std::size_t place = 0; place < kNumUnits; ++place)
        if (const auto unit = static_cast<std::size_t> (values[indexOf (fxPlaceParam (place))]); unit < kNumUnits && ! used[unit])
        {
            used[unit]     = true;
            order[count++] = unit;
        }
    for (std::size_t unit = 0; unit < kNumUnits; ++unit)
        if (! used[unit])
            order[count++] = unit;
    return order;
}

void EffectsRack::apply (std::span<const float> values, const EffectContext& context) noexcept
{
    const auto value = [&values] (ParamId id) { return static_cast<double> (values[indexOf (id)]); };
    wanted_          = value (ParamId::fxSwitch) >= 0.5;
    wantedOrder_     = orderFrom (values);
    input_.setTarget (decibelsToGain (value (ParamId::fxInput)));
    output_.setTarget (decibelsToGain (value (ParamId::fxOutput)));
    mix_.setTarget (value (ParamId::fxMix) / 100.0);
    for (auto* unit : units_)
        unit->apply (values, context);
}

void EffectsRack::reset() noexcept
{
    order_  = wantedOrder_;
    amount_ = wanted_ ? 1.0 : 0.0;
    dip_    = 1.0;
    for (auto* s : { &input_, &output_, &mix_ })
        s->snapTo (s->target());
    for (auto* unit : units_)
        unit->reset();
}

bool EffectsRack::isRunning() const noexcept
{
    const auto isNeutral = [] (const Smoother& s) { return s.isSettled() && s.value() == 1.0; };
    if (! wanted_ && amount_ <= 0.0)
        return false;
    return ! isNeutral (input_) || ! isNeutral (output_) || std::any_of (units_.begin(), units_.end(), [] (const auto* unit) { return unit->isRunning(); });
}

void EffectsRack::run (double* left, double* right, int numFrames) noexcept
{
    for (const auto unit : order_)
        units_[unit]->process (left, right, numFrames);
}

void EffectsRack::process (double* left, double* right, int numFrames) noexcept
{
    for (int done = 0; done < numFrames;)
    {
        // A new order takes effect at the sample where the sound has dipped to nothing.
        const bool isReordering = order_ != wantedOrder_;
        if (isReordering && dip_ <= 0.0)
        {
            order_ = wantedOrder_;
            continue;
        }
        if (! isRunning())
        {
            // Nothing in it is heard, so there is nothing to hide either.
            order_ = wantedOrder_;
            dip_   = 1.0;
            for (auto* s : { &input_, &output_, &mix_ })
                s->snapTo (s->target());
            return;
        }

        const auto untilDip = isReordering ? std::max (1, static_cast<int> (std::ceil (dip_ / step_ - 1.0e-6))) : numFrames - done;
        const auto count    = std::min (numFrames - done, untilDip);
        auto* const l       = left + done;
        auto* const r       = right + done;
        std::array<double, static_cast<std::size_t> (kMaxModuleFrames)> dryLeft, dryRight;
        std::copy_n (l, count, dryLeft.begin());
        std::copy_n (r, count, dryRight.begin());
        for (int i = 0; i < count; ++i)
        {
            const auto gain = input_.next();
            l[i] *= gain;
            r[i] *= gain;
        }

        run (l, r, count);

        for (int i = 0; i < count; ++i)
        {
            const auto k = static_cast<std::size_t> (i);
            dip_         = isReordering ? std::max (0.0, dip_ - step_) : std::min (1.0, dip_ + step_);
            amount_      = wanted_ ? std::min (1.0, amount_ + step_) : std::max (0.0, amount_ - step_);
            const auto wet = mix_.next() * amount_, gain = output_.next() * dip_;
            l[i] = dryLeft[k] + wet * (gain * l[i] - dryLeft[k]);
            r[i] = dryRight[k] + wet * (gain * r[i] - dryRight[k]);
        }

        // Switched off as a whole: forget the tails, so that they do not come back later.
        if (! wanted_ && amount_ <= 0.0)
            for (auto* unit : units_)
                unit->reset();
        done += count;
    }
}

} // namespace mm
