#pragma once

#include "base/FastMath.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mm
{

inline constexpr double kPi    = std::numbers::pi;
inline constexpr double kTwoPi = 2.0 * std::numbers::pi;

/** Pitch is carried as volts, 1 V/octave, everywhere inside the engine.
    0 V is MIDI note 60 (middle C). See docs/ARCHITECTURE.md, "Signal conventions". */
inline constexpr double kZeroVoltNote = 60.0;
inline constexpr double kZeroVoltHz   = 261.625565300598634; // 440 * 2^(-9/12)

[[nodiscard]] constexpr double noteToVolts (double midiNote) noexcept
{
    return (midiNote - kZeroVoltNote) / 12.0;
}

[[nodiscard]] inline double voltsToHz (double volts) noexcept
{
    return kZeroVoltHz * fastExp2 (volts);
}

[[nodiscard]] inline double decibelsToGain (double dB) noexcept
{
    return std::pow (10.0, dB / 20.0);
}

[[nodiscard]] inline double gainToDecibels (double gain, double floorDb = -160.0) noexcept
{
    return gain > 0.0 ? std::max (floorDb, 20.0 * std::log10 (gain)) : floorDb;
}

} // namespace mm
