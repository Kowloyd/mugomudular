#pragma once

#include <array>
#include <cstdint>

namespace mm
{

/** What the host says about the song at the start of a block. */
struct Transport
{
    bool known = false;    ///< the host has a transport at all
    bool playing = false;
    bool hasBeat = false;
    double tempo = 0.0;    ///< beats (quarters) per minute, 0 if unknown
    double beat  = 0.0;    ///< song position in quarters
};

/** Musical time, in beats (quarter notes), for everything that keeps time.

    Auto      the host's song position while it plays, otherwise the tempo control
    Internal  always the tempo control
    MIDI      incoming clock messages, 24 to the beat

    Time never stands still, so an arpeggiator works while the host is stopped. isRolling()
    says whether something that should run with the song may run. The position is computed from
    a starting point and a sample count, so it does not depend on how time is cut into blocks. */
class Timeline
{
public:
    enum class Source { automatic, internal, midi };

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void set (Source, double panelTempo) noexcept;

    void beginBlock (const Transport&) noexcept;
    void advance (int frames) noexcept { count_ += frames; sinceTick_ += frames; }

    void midiClock() noexcept;
    void midiStart() noexcept;
    void midiContinue() noexcept;
    void midiStop() noexcept { midiRuns_ = false; }

    [[nodiscard]] double beat() const noexcept { return origin_ + static_cast<double> (count_) * step_; }
    [[nodiscard]] double beatsPerSample() const noexcept { return step_; }
    [[nodiscard]] double tempo() const noexcept { return tempo_; }

    /** Whether the song, or whatever stands in for it, is running. */
    [[nodiscard]] bool isRolling() const noexcept { return rolling_; }

    /** Whether the position is that of a song outside, so that beat 0 is its beginning. */
    [[nodiscard]] bool isLocked() const noexcept { return locked_; }

    /** Changes whenever the position jumps. */
    [[nodiscard]] std::uint32_t relocations() const noexcept { return relocations_; }

    /** Frames until `beat` arrives, at least 1; 0 if it is already due. */
    [[nodiscard]] int framesUntil (double beat) const noexcept;
    [[nodiscard]] bool isDue (double beat) const noexcept { return beat - this->beat() <= step_ * 1.0e-3; }

private:
    void setTempo (double) noexcept;
    void jumpTo (double beat) noexcept;

    double sampleRate_ = 44100.0, panelTempo_ = 120.0, tempo_ = 120.0;
    double origin_ = 0.0, step_ = 1.0;
    std::int64_t count_ = 0;
    Source source_ = Source::automatic;
    bool rolling_ = true, locked_ = false;
    std::uint32_t relocations_ = 0;

    std::int64_t sinceTick_ = 0, ticks_ = 0;
    std::array<double, 24> intervals_ {};
    std::size_t numIntervals_ = 0, nextInterval_ = 0;
    bool midiRuns_ = false, hasTick_ = false;
};

} // namespace mm
