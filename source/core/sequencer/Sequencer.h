#pragma once

#include "sequencer/NoteSink.h"
#include "sequencer/Sequence.h"
#include "sequencer/StepGrid.h"

#include <array>
#include <utility>

namespace mm
{

/** Plays the patterns of a Sequence. Runs on the audio thread: at each moment something is due the
    engine stops rendering and calls run(), so every note starts on its exact sample.

    Chance is drawn from the step number, so the same song plays the same way every time. */
class Sequencer
{
public:
    enum class Mode
    {
        off,
        run, ///< with the song, or always if there is none; keys transpose
        key  ///< while a key is held, from the first step; keys transpose
    };

    struct Settings
    {
        Mode mode = Mode::off;
        bool playsNotes = true;   ///< otherwise only the modulation lanes act, and keys play as usual
        double stepBeats = 0.25, swing = 0.5;
        int root = 48;            ///< base note until a key is pressed
        double glideSeconds = 0.06;
        int pattern = 0;
        bool chains = false;
    };

    /** The present step as signals. */
    struct Output
    {
        double pitchVolts = 0.0, velocity = 0.0, modA = 0.0, modB = 0.0, cutoff = 0.0;
        bool gate = false;
    };

    void reset() noexcept;
    void set (const Settings&, const Timeline&, NoteSink&) noexcept;

    /** The sequence must outlive its use. It takes effect with the next step. */
    void setSequence (const Sequence&) noexcept;

    [[nodiscard]] bool wantsKeys() const noexcept { return settings_.mode != Mode::off && settings_.playsNotes; }
    [[nodiscard]] bool isOn() const noexcept { return settings_.mode != Mode::off; }

    /** Note-on, note-off, or the end of all notes. In every mode but `off` all keys should be reported here. */
    void key (const NoteEvent&, const Timeline&, NoteSink&) noexcept;

    /** Plays everything that is due now. */
    void run (const Timeline&, NoteSink&) noexcept;

    /** Frames until run() has something to do, at least 1. */
    [[nodiscard]] int framesUntilNext (const Timeline&) const noexcept;

    [[nodiscard]] const Output& output() const noexcept { return output_; }

    /** True once after each new note. */
    [[nodiscard]] bool takeTrigger() noexcept { return std::exchange (triggered_, false); }

    /** Step being played, counted through all patterns (pattern * 64 + step), or -1. */
    [[nodiscard]] int position() const noexcept { return isPlaying_ ? position_ : -1; }

private:
    void buildOrder() noexcept;
    void updatePlaying (const Timeline&, NoteSink&) noexcept;
    void playStep (double at, NoteSink&) noexcept;
    void noteOn (int note, float velocity, bool glides, NoteSink&) noexcept;
    void noteOff (int note, NoteSink&) noexcept;
    void endNote (NoteSink&) noexcept;
    [[nodiscard]] double nextEvent() const noexcept;

    Settings settings_;
    const Sequence* sequence_ = nullptr;
    std::array<std::uint16_t, Sequence::kMaxChain * Pattern::kMaxSteps> order_ {}; ///< steps in playing order, without the skipped ones
    std::size_t orderLength_ = 0;

    StepGrid grid_;
    std::uint32_t seenRelocations_ = 0;
    bool isPlaying_ = false;

    std::array<bool, 128> down_ {};
    int numDown_ = 0, base_ = -1;

    int sounding_ = -1;           ///< note, or -1
    double offAt_ = 0.0;
    int ratchetsLeft_ = 0;
    double ratchetAt_ = 0.0, ratchetLength_ = 0.0;
    float ratchetGate_ = 0.5f, ratchetVelocity_ = 0.8f;
    int ratchetNote_ = 0;

    Output output_;
    int position_ = -1;
    bool triggered_ = false;
};

} // namespace mm
