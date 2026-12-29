#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mm
{

/** Copies the sound to whoever draws it. The audio thread writes and never waits; the reader takes the newest samples and
    may find a few of them overwritten meanwhile, which a picture survives. Costs nothing while nobody looks. */
class AudioTap
{
public:
    static constexpr std::size_t kSize = 1u << 15; ///< a power of two

    void setWatched (bool isWatched) noexcept { watched_.store (isWatched, std::memory_order_relaxed); }
    [[nodiscard]] bool isWatched() const noexcept { return watched_.load (std::memory_order_relaxed); }

    /** Audio thread. `right` may be the same as `left`. */
    template <typename Sample>
    void write (const Sample* left, const Sample* right, int numFrames) noexcept
    {
        if (! isWatched())
            return;
        auto position = written_.load (std::memory_order_relaxed);
        for (int i = 0; i < numFrames; ++i, ++position)
        {
            left_[position % kSize].store (static_cast<float> (left[i]), std::memory_order_relaxed);
            right_[position % kSize].store (static_cast<float> (right[i]), std::memory_order_relaxed);
        }
        written_.store (position, std::memory_order_release);
    }

    /** Samples written so far. */
    [[nodiscard]] std::uint64_t position() const noexcept { return written_.load (std::memory_order_acquire); }

    /** The samples before `end`, oldest first; what was never written is silence. */
    void read (std::uint64_t end, std::span<float> left, std::span<float> right) const noexcept
    {
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const auto age    = left.size() - i;
            const bool exists = age <= end;
            const auto at     = static_cast<std::size_t> ((end - age) % kSize);
            left[i]           = exists ? left_[at].load (std::memory_order_relaxed) : 0.0f;
            right[i]          = exists ? right_[at].load (std::memory_order_relaxed) : 0.0f;
        }
    }

private:
    std::array<std::atomic<float>, kSize> left_ {}, right_ {};
    std::atomic<std::uint64_t> written_ { 0 };
    std::atomic<bool> watched_ { false };
};

} // namespace mm
