#pragma once

#include "engine/Controllers.h"
#include "engine/Voice.h"
#include "midi/NoteStack.h"

#include <array>
#include <cstdint>
#include <span>

namespace mm
{

inline constexpr std::size_t kMaxVoices = 16;
inline constexpr std::size_t kMaxUnison = 8;

/** Classic monophonic keyboard: one note at a time with key priority, legato and glide,
    played by a stack of one to eight detuned voices. */
class MonoEngine
{
public:
    struct Settings
    {
        NoteStack::Priority priority = NoteStack::Priority::last;
        std::size_t unison    = 1;
        double detuneVolts    = 0.0; ///< between the outermost voices
        double spread         = 0.0; ///< 0..1 of the stereo field
        bool glideOnlyLegato  = false;
    };

    MonoEngine (std::span<Voice, kMaxVoices> voices, const Controllers& controllers) : voices_ (voices), controllers_ (controllers) {}

    void set (const Settings&) noexcept;
    void clear() noexcept;
    void handle (const NoteEvent&, std::uint64_t now) noexcept;
    void controllersChanged() noexcept;
    [[nodiscard]] bool isGateOpen() const noexcept { return gate_; }

private:
    void placeVoices() noexcept;
    void trigger (std::uint8_t note, double velocity, bool legato, std::uint64_t now) noexcept;
    void close() noexcept;

    std::span<Voice, kMaxVoices> voices_;
    const Controllers& controllers_;
    Settings settings_;
    NoteStack keys_;
    std::array<std::uint8_t, 128> channelOf_ {};
    Controllers::Note expression_;
    std::uint8_t sounding_ = 0;
    double lastVolts_      = 0.0;
    bool hasPlayed_ = false, gate_ = false;
};

/** Sixteen-voice polyphonic keyboard with allocation, stealing, sustain and per-note expression. */
class PolyEngine
{
public:
    enum class Allocation
    {
        roundRobin,      ///< voices take turns, so each note meets different "components"
        oldest,          ///< first free voice; steals the note that started first
        lowestPriority,  ///< low notes are kept; steals the highest, or drops a new note above them all
        highestPriority  ///< the mirror image
    };

    struct Settings
    {
        Allocation allocation = Allocation::roundRobin;
        std::size_t limit     = kMaxVoices;
        bool glideOnlyLegato  = false;
        bool glides           = false;
    };

    PolyEngine (std::span<Voice, kMaxVoices> voices, const Controllers& controllers) : voices_ (voices), controllers_ (controllers) {}

    void set (const Settings&) noexcept;
    void clear() noexcept;
    void handle (const NoteEvent&, std::uint64_t now) noexcept;
    void controllersChanged() noexcept;
    [[nodiscard]] bool isGateOpen() const noexcept;

private:
    enum class State { free, held, sustained, released };

    struct Slot
    {
        State state = State::free;
        std::uint8_t note = 0, channel = 0;
        std::uint64_t order = 0;
        Controllers::Note expression;
        [[nodiscard]] bool isDown() const noexcept { return state == State::held || state == State::sustained; }
    };

    static constexpr std::size_t kNone = kMaxVoices;

    void noteOn (const NoteEvent&, std::uint64_t now) noexcept;
    void refresh() noexcept;
    [[nodiscard]] std::size_t findFree() const noexcept;
    [[nodiscard]] std::size_t findVictim (std::uint8_t newNote) const noexcept;

    std::span<Voice, kMaxVoices> voices_;
    const Controllers& controllers_;
    Settings settings_;
    std::array<Slot, kMaxVoices> slots_ {};
    std::size_t nextVoice_  = 0;
    std::uint64_t counter_  = 0;
    double lastVolts_       = 0.0;
    bool hasPlayed_         = false;
};

} // namespace mm
