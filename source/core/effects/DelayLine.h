#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace mm
{

/** A ring of samples that can be read between two of them. Emptying it takes no time, however long it is. */
class DelayLine
{
public:
    /** Allocates room for delays of up to `maxDelay` samples. */
    void prepare (double maxDelay)
    {
        std::size_t size = 16;
        while (size < static_cast<std::size_t> (maxDelay) + 8)
            size *= 2;
        data_.assign (size, 0.0f);
        mask_ = size - 1;
        longest_ = static_cast<double> (size - 6);
        clear();
    }

    void clear() noexcept { filled_ = 0; }

    void write (double x) noexcept
    {
        position_        = (position_ + 1) & mask_;
        data_[position_] = static_cast<float> (x);
        filled_          = std::min (filled_ + 1, mask_ + 1);
    }

    /** @param delay  in samples; 0 is the one written last. Cubic interpolation, for which it must be at least 1. */
    [[nodiscard]] double read (double delay) const noexcept
    {
        delay            = std::clamp (delay, 1.0, longest_);
        const auto whole = static_cast<std::size_t> (delay);
        const auto t     = delay - static_cast<double> (whole);
        const auto a = at (whole - 1), b = at (whole), c = at (whole + 1), d = at (whole + 2);
        return b + 0.5 * t * (c - a + t * (2.0 * a - 5.0 * b + 4.0 * c - d + t * (3.0 * (b - c) + d - a)));
    }

    [[nodiscard]] double at (std::size_t delay) const noexcept
    {
        return delay < filled_ ? static_cast<double> (data_[(position_ - delay) & mask_]) : 0.0;
    }

private:
    std::vector<float> data_ = std::vector<float> (16);
    std::size_t mask_ = 15, position_ = 0, filled_ = 0;
    double longest_ = 10.0;
};

} // namespace mm
