#pragma once

#include <array>
#include <cstddef>

namespace mm
{

/** Band-limiting residuals for steps (BLEP) and slope changes (BLAMP).

    The kernel is a Kaiser-windowed sinc, integrated once for the step and twice
    for the ramp. A naive waveform plus these residuals equals the same waveform
    passed through a steep low-pass before sampling. The kernel is linear phase
    and spans kTaps samples, which gives the oscillator kLatency samples of delay.

    Design (docs/DSP.md): 32 taps, about 80 dB stop-band. At 44.1 kHz the response
    is flat to roughly 18.6 kHz, and images fold back only above that. */
class BlepTable
{
public:
    static constexpr int kTaps    = 32;
    static constexpr int kLatency = kTaps / 2;
    static constexpr int kPhases  = 256;

    /** Built on first use. Call once from a non-realtime thread before processing. */
    static const BlepTable& get();

    /** Adds `height` * step residual. `elapsed` is how long before the current sample
        the step occurred, 0..1 samples. add(k, value) receives k = 0..kTaps-1, where
        k == kLatency is the current sample. */
    template <typename AddFn>
    void addStep (double elapsed, double height, AddFn&& add) const noexcept
    {
        accumulate (step_, elapsed, height, add);
    }

    /** As addStep(), for a change in slope of `slopeChange` per sample. */
    template <typename AddFn>
    void addRamp (double elapsed, double slopeChange, AddFn&& add) const noexcept
    {
        accumulate (ramp_, elapsed, slopeChange, add);
    }

private:
    using Row   = std::array<double, static_cast<std::size_t> (kTaps)>;
    using Table = std::array<Row, static_cast<std::size_t> (kPhases) + 1>;

    BlepTable();

    template <typename AddFn>
    static void accumulate (const Table& table, double elapsed, double scale, AddFn& add) noexcept
    {
        const auto position = elapsed * kPhases;
        const auto row      = static_cast<std::size_t> (position < kPhases ? position : kPhases - 1);
        const auto blend    = position - static_cast<double> (row);
        const auto& a       = table[row];
        const auto& b       = table[row + 1];

        for (std::size_t k = 0; k < a.size(); ++k)
            add (k, scale * (a[k] + blend * (b[k] - a[k])));
    }

    Table step_ {};
    Table ramp_ {};
};

} // namespace mm
