#pragma once

#include "engine/Engine.h"

#include <complex>
#include <vector>

namespace mmtest
{

inline constexpr double kSampleRates[] { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

/** Power spectrum of a periodic signal, bins 0..N/2, scaled so a full-scale sine reads 1.0.
    N must be a power of two. No window: callers use bin-centred frequencies. */
std::vector<double> powerSpectrum (const std::vector<double>& signal);

/** Renders `numFrames` through the engine in host blocks of `blockSize`.
    Event offsets are absolute positions in the whole render. */
std::vector<float> render (mm::Engine&, int numFrames, int blockSize, const std::vector<mm::NoteEvent>&);

inline mm::NoteEvent noteOn (int offset, int note)
{
    return { offset, mm::NoteEvent::Type::noteOn, 0, static_cast<std::uint8_t> (note), 1.0f };
}

inline mm::NoteEvent noteOff (int offset, int note)
{
    return { offset, mm::NoteEvent::Type::noteOff, 0, static_cast<std::uint8_t> (note), 0.0f };
}

/** Reduces the default sound to one perfectly stable oscillator with the filter open. */
void makeBare (mm::Engine&);

/** Shorthand for a parameter found by its persistent ID. */
void set (mm::Engine&, const char* id, float plain);

/** Counts heap allocations made by this thread while in scope. */
class AllocationCounter
{
public:
    AllocationCounter();
    ~AllocationCounter();
    [[nodiscard]] int count() const;
};

/** Frequency from the spacing of rising zero crossings, with linear interpolation. */
double measureFrequency (const std::vector<float>&, double sampleRate);

} // namespace mmtest
