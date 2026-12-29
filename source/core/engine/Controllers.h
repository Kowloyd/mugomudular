#pragma once

#include "engine/Voice.h"
#include "midi/NoteEvent.h"

#include <algorithm>
#include <array>

namespace mm
{

/** Remembers every controller and turns them into the Expression of one note.

    In MPE mode channel 1 is the zone master and applies to all notes, while channels 2 to 16
    carry one note each with its own bend, pressure and timbre. Otherwise every channel
    counts as the master, as on an ordinary keyboard. */
class Controllers
{
public:
    struct Settings { double bendRangeVolts = 2.0 / 12.0, mpeRangeVolts = 4.0; bool mpe = false; };

    /** The part of the expression that belongs to one note alone. */
    struct Note { double bend = 0.0, pressure = 0.0, timbre = 0.0; };

    void reset() noexcept
    {
        channels_.fill ({});
        polyPressure_.fill (0.0);
        wheel_    = pedal_ = 0.0;
        sustain_  = false;
    }

    void set (const Settings& s) noexcept
    {
        if (s.mpe != settings_.mpe)
            reset();
        settings_ = s;
    }

    /** @returns true if the event was a controller */
    bool handle (const NoteEvent& e) noexcept
    {
        const auto value = static_cast<double> (e.value);
        auto& channel = channels_[channelFor (e)];

        switch (e.type)
        {
            case NoteEvent::Type::pitchBend:        channel.bend = value; return true;
            case NoteEvent::Type::channelPressure:  channel.pressure = value; return true;
            case NoteEvent::Type::timbre:           channel.timbre = value; return true;
            case NoteEvent::Type::polyPressure:     polyPressure_[e.note & 127u] = value; return true;
            case NoteEvent::Type::modWheel:         wheel_ = value; return true;
            case NoteEvent::Type::expressionPedal:  pedal_ = value; return true;
            case NoteEvent::Type::sustain:          sustain_ = value >= 0.5; return true;
            case NoteEvent::Type::resetControllers: reset(); return true;
            case NoteEvent::Type::noteOn:           polyPressure_[e.note & 127u] = 0.0; return false;
            case NoteEvent::Type::noteOff:
            case NoteEvent::Type::allNotesOff:
            case NoteEvent::Type::allSoundOff:
            case NoteEvent::Type::clockTick:
            case NoteEvent::Type::clockStart:
            case NoteEvent::Type::clockContinue:
            case NoteEvent::Type::clockStop:        break;
        }
        return false;
    }

    /** What acts on everything, without any note's own part. */
    [[nodiscard]] Expression global() const noexcept { return combine ({}); }
    [[nodiscard]] bool sustain() const noexcept { return sustain_; }

    [[nodiscard]] Note noteFor (std::uint8_t channel, std::uint8_t note) const noexcept
    {
        Note n;
        if (settings_.mpe && channel != 0)
            n = channels_[channel & 15u];
        n.pressure = std::max (n.pressure, polyPressure_[note & 127u]);
        return n;
    }

    /** Joins a note's own expression with the controllers that act on everything. */
    [[nodiscard]] Expression combine (const Note& n) const noexcept
    {
        const auto& master = channels_[0];
        return { master.bend * settings_.bendRangeVolts + n.bend * settings_.mpeRangeVolts,
                 std::max (master.pressure, n.pressure), std::max (master.timbre, n.timbre), wheel_, pedal_,
                 std::clamp (master.bend + n.bend, -1.0, 1.0) };
    }

private:
    [[nodiscard]] std::size_t channelFor (const NoteEvent& e) const noexcept { return settings_.mpe ? (e.channel & 15u) : 0u; }

    Settings settings_;
    std::array<Note, 16> channels_ {};
    std::array<double, 128> polyPressure_ {};
    double wheel_ = 0.0, pedal_ = 0.0;
    bool sustain_ = false;
};

} // namespace mm
