#pragma once

#include "dsp/BlepTable.h"

#include <array>
#include <cstddef>

namespace mm
{

/** Band-limited oscillator core with simultaneous outputs, like the hardware:
    every waveform is derived from one phase accumulator. A null output is not computed.

    Output range is -1..+1. The pulse output is DC-compensated for its width. */
class VcoCore
{
public:
    enum Wave : std::size_t { saw, triangle, pulse, sine, numWaves };

    using Outputs = std::array<double*, numWaves>;

    /** Highest allowed phase increment, in cycles per sample. */
    static constexpr double kMaxIncrement = 0.48;
    static constexpr double kMinWidth     = 0.03;
    static constexpr double kMaxWidth     = 0.97;

    VcoCore();

    void reset (double startPhase = 0.0) noexcept;

    /** @param increment  cycles per sample, one value per frame
        @param width      pulse width 0..1, one value per frame */
    void process (const double* increment, const double* width, const Outputs& out, int numFrames) noexcept;

    [[nodiscard]] double phase() const noexcept { return phase_; }

private:
    /** Delays the naive waveform by the kernel latency and collects residuals around it. */
    class Line
    {
    public:
        void clear() noexcept { data_.fill (0.0); }

        void add (std::size_t position, double value) noexcept { data_[position & kMask] += value; }

        /** Returns the finished sample and frees its slot. */
        double take (std::size_t position) noexcept
        {
            auto& slot       = data_[(position - BlepTable::kLatency) & kMask];
            const auto value = slot;
            slot             = 0.0;
            return value;
        }

    private:
        static constexpr std::size_t kSize = 64;
        static constexpr std::size_t kMask = kSize - 1;
        static_assert (kSize >= 2 * BlepTable::kTaps);
        std::array<double, kSize> data_ {};
    };

    void step (Line&, double elapsed, double height) noexcept;
    void ramp (Line&, double elapsed, double slopeChange) noexcept;

    const BlepTable& table_;
    std::array<Line, numWaves> lines_;
    std::array<bool, numWaves> active_ {};
    std::size_t position_ = 0;
    double phase_         = 0.0;
    bool pulseHigh_       = true;
};

} // namespace mm
