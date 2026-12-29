#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mm
{

struct Step
{
    bool on = true;              ///< plays a note
    bool skip = false;           ///< takes no time at all: the pattern becomes shorter
    bool glide = false;          ///< slides from the note before, without a new attack
    int pitch = 0;               ///< semitones from the base note, -36..36
    int ratchet = 1;             ///< repeats within the step, 1..8
    float gate = 0.5f;           ///< share of the step, 0.01..1; 1 joins the next step
    float velocity = 0.8f;       ///< 0..1
    float probability = 1.0f;    ///< 0..1
    float modA = 0.0f, modB = 0.0f, cutoff = 0.0f; ///< -1..1

    friend bool operator== (const Step&, const Step&) = default;
};

struct Pattern
{
    static constexpr std::size_t kMaxSteps = 64;
    int length = 16; ///< 1..64
    std::array<Step, kMaxSteps> steps {};

    friend bool operator== (const Pattern&, const Pattern&) = default;
};

/** All patterns and the order in which they are chained. */
struct Sequence
{
    static constexpr std::size_t kNumPatterns = 8; ///< A to H
    static constexpr std::size_t kMaxChain    = 16;

    std::array<Pattern, kNumPatterns> patterns {};
    std::array<std::uint8_t, kMaxChain> chain {};
    std::size_t chainLength = 0;

    friend bool operator== (const Sequence&, const Sequence&) = default;
};

/** Brings every value into its range. */
void sanitise (Pattern&) noexcept;
void sanitise (Sequence&) noexcept;

/** Which lanes randomise() may change. */
struct RandomLanes { bool notes = true, rhythm = true, dynamics = true, modulation = false; };

/** Fills the pattern with a playable random phrase in a minor pentatonic scale. Equal seeds give equal phrases. */
void randomise (Pattern&, std::uint64_t seed, const RandomLanes& = {}) noexcept;

/** Moves all steps within the pattern's length to the right, or to the left if negative. */
void rotate (Pattern&, int steps) noexcept;

/** Versioned plain-text forms, like that of patches. Reading skips and reports what it does not know,
    and returns false, changing nothing, if the text is something else. */
[[nodiscard]] std::string toText (const Sequence&);
[[nodiscard]] std::string toText (const Pattern&);
bool fromText (std::string_view, Sequence&, std::vector<std::string>& problems);
bool fromText (std::string_view, Pattern&, std::vector<std::string>& problems);

/** "A A B C", as shown to the user. Unknown letters are ignored. */
[[nodiscard]] std::string chainToText (const Sequence&);
void chainFromText (std::string_view, Sequence&) noexcept;

} // namespace mm
