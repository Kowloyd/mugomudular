#pragma once

#include "presets/Preset.h"

#include <span>
#include <vector>

namespace mm
{

/** What a sound measures when it is played. */
struct Audition
{
    double loudness = -120.0; ///< dB: its loudest 300 ms, weighted so that low bass counts for less
    double peak     = -180.0; ///< dBFS, without the limiter
    double average  = -120.0; ///< dB: over everything that was played
    int faults      = 0;      ///< how often the engine had to stop something that ran away
};

/** Plays the notes on an instrument of its own, faster than in real time and with nothing heard. Allocates and takes
    its time: never on the audio thread. @param recording  if given, receives the mono sum at 48 kHz */
[[nodiscard]] Audition audition (const Preset&, std::span<const int> notes, double seconds, std::vector<float>* recording = nullptr);

} // namespace mm
