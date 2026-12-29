#pragma once

#include "dsp/BlepTable.h"

#include <array>
#include <cstddef>

namespace mm
{

/** Band-limited oscillator core with simultaneous outputs, like the hardware:
    every waveform is derived from one phase accumulator. A null output is not computed.

    Output range is -1..+1. The pulse output is DC-compensated for its width.

    Sync signals carry sub-sample timing: 0 means "nothing", and a value v in (0, 1] means
    "the event happened 1 - v samples before this one". A plain one-sample trigger of 1.0
    therefore works as a sync source too. */
class VcoCore
{
public:
    enum Wave : std::size_t { saw, triangle, pulse, sine, numWaves };
    enum class Sync { off, hard, soft };

    using Outputs = std::array<double*, numWaves>;

    struct Inputs
    {
        const double* increment = nullptr; ///< cycles per sample, per frame
        const double* width     = nullptr; ///< pulse width 0..1, per frame
        const double* sync      = nullptr; ///< optional
        Sync mode               = Sync::off;
        double resetPhase       = 0.0;     ///< where sync, reset and restart() send the phase, 0..1
        const double* reset     = nullptr; ///< optional triggers that act whatever the sync mode
    };

    /** Highest allowed phase increment, in cycles per sample. */
    static constexpr double kMaxIncrement = 0.48;
    static constexpr double kMinWidth     = 0.03;
    static constexpr double kMaxWidth     = 0.97;

    /** Soft sync only catches a cycle that is at least this far along, so the
        oscillator locks to nearby ratios instead of being forced. */
    static constexpr double kSoftSyncThreshold = 0.75;

    VcoCore();

    void reset (double startPhase = 0.0) noexcept;

    /** Sends the phase to Inputs::resetPhase at the start of the next frame, band-limited. */
    void restart() noexcept { restartPending_ = true; }

    /** @param syncOut  optional; receives this oscillator's own cycle starts */
    void process (const Inputs&, const Outputs&, double* syncOut, int numFrames) noexcept;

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
    void advance (double inc, double duration, double tail, double width) noexcept;
    void jump (double target, double elapsed, double inc, double width) noexcept;
    void setPulse (bool high, double elapsed) noexcept;

    const BlepTable& table_;
    std::array<Line, numWaves> lines_;
    std::array<bool, numWaves> active_ {};
    std::size_t position_ = 0;
    double phase_         = 0.0;
    double cycleStart_    = 0.0; ///< sync output for the current frame
    bool pulseHigh_       = true;
    bool restartPending_  = false;
};

} // namespace mm
