#pragma once

#include "sequencer/NoteSink.h"
#include "sequencer/StepGrid.h"

#include <array>

namespace mm
{

/** Turns held keys into a running figure. */
class Arpeggiator
{
public:
    enum class Mode { up, down, upDown, random, asPlayed, chord };

    struct Settings
    {
        bool on = false;
        Mode mode = Mode::up;
        int octaves = 1;
        double stepBeats = 0.25, swing = 0.5;
        double gate = 0.5;       ///< share of a step
        bool hold = false;       ///< keeps playing until the next chord
        bool retrigger = true;   ///< begins at once with the first key; otherwise waits for the song's next step
    };

    static constexpr std::size_t kMaxKeys = 32;

    void reset() noexcept;
    void set (const Settings&, const Timeline&, NoteSink&) noexcept;
    [[nodiscard]] bool isOn() const noexcept { return settings_.on; }

    void key (const NoteEvent&, const Timeline&, NoteSink&) noexcept;
    void pedal (bool down, NoteSink&) noexcept; ///< holds like Settings::hold

    /** Ends the notes now sounding; the figure goes on with its next step. */
    void silence (NoteSink&) noexcept;

    void run (const Timeline&, NoteSink&) noexcept;
    [[nodiscard]] int framesUntilNext (const Timeline&) const noexcept;

private:
    struct Key { std::uint8_t note = 0; float velocity = 0.0f; bool isDown = false; };

    [[nodiscard]] bool holds() const noexcept { return settings_.hold || pedalDown_; }
    void dropReleased (NoteSink&) noexcept;
    void playStep (double at, NoteSink&) noexcept;
    void start (const Key&, int octave, NoteSink&) noexcept;

    Settings settings_;
    StepGrid grid_;
    std::uint32_t seenRelocations_ = 0;
    std::array<Key, kMaxKeys> keys_ {}; ///< in the order they were pressed
    std::size_t numKeys_ = 0;
    std::int64_t figure_ = 0;           ///< steps since the figure began
    std::array<std::uint8_t, kMaxKeys> sounding_ {};
    std::size_t numSounding_ = 0;
    double offAt_ = 0.0;
    bool pedalDown_ = false;
};

} // namespace mm
