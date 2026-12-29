#include "base/Math.h"
#include "engine/KeyEngines.h"

namespace mm
{

void MonoEngine::set (const Settings& s) noexcept
{
    const auto before = settings_.unison;
    settings_ = s;
    placeVoices();

    // Voices leaving the stack end now; voices joining it start with the next key.
    for (auto i = settings_.unison; i < before; ++i)
        voices_[i].release();
}

void MonoEngine::placeVoices() noexcept
{
    const auto count = settings_.unison;
    for (std::size_t i = 0; i < kMaxUnison; ++i)
    {
        // Evenly spaced from -1 to +1. The pan alternates sides so that pitch and position differ.
        const auto position = count > 1 && i < count ? 2.0 * static_cast<double> (i) / static_cast<double> (count - 1) - 1.0 : 0.0;
        const auto side     = i % 2 == 0 ? 1.0 : -1.0;
        voices_[i].setPlace (0.5 * settings_.detuneVolts * position,
                             count > 1 ? settings_.spread * side * std::abs (position) : 0.0,
                             1.0 / std::sqrt (static_cast<double> (count)));
    }
}

void MonoEngine::clear() noexcept
{
    keys_.clear();
    expression_ = {};
    gate_ = hasPlayed_ = false;
    placeVoices();
}

void MonoEngine::trigger (const NoteEvent& e, bool legato, std::uint64_t now) noexcept
{
    const auto note   = e.note;
    const auto volts  = noteToVolts (note);
    const bool glides = hasPlayed_ && (e.glideSeconds >= 0.0f ? e.glideSeconds > 0.0f : legato || ! settings_.glideOnlyLegato);
    expression_       = controllers_.noteFor (channelOf_[note & 127u], note);

    for (std::size_t i = 0; i < settings_.unison; ++i)
    {
        Voice::Start start;
        start.volts      = volts;
        start.velocity   = static_cast<double> (e.value);
        start.glideSeconds = static_cast<double> (e.glideSeconds);
        start.legato     = legato;
        start.move       = ! glides ? Voice::PitchMove::jump
                         : voices_[i].isIdle() ? Voice::PitchMove::glideFromLast : Voice::PitchMove::glideFromHere;
        start.lastVolts  = lastVolts_;
        start.expression = controllers_.combine (expression_);
        voices_[i].start (start, now);
    }

    sounding_  = note;
    lastVolts_ = volts;
    hasPlayed_ = gate_ = true;
}

void MonoEngine::close() noexcept
{
    gate_ = false;
    for (std::size_t i = 0; i < settings_.unison; ++i)
        voices_[i].release();
}

void MonoEngine::handle (const NoteEvent& e, std::uint64_t now) noexcept
{
    switch (e.type)
    {
        case NoteEvent::Type::noteOn:
        {
            const bool hadKeys = ! keys_.empty();
            channelOf_[e.note & 127u] = e.channel;
            keys_.press (e.note);

            // A key without priority is remembered but neither sounds nor triggers.
            if (hadKeys && keys_.current (settings_.priority) != e.note)
                return;
            trigger (e, gate_, now);
            break;
        }

        case NoteEvent::Type::noteOff:
        {
            if (! keys_.contains (e.note))
                return;
            keys_.release (e.note);

            if (const auto next = keys_.current (settings_.priority))
            {
                if (*next == sounding_)
                    return;
                // Falling back to a held key changes the pitch and triggers nothing.
                sounding_   = *next;
                lastVolts_  = noteToVolts (*next);
                expression_ = controllers_.noteFor (channelOf_[*next & 127u], *next);
                for (std::size_t i = 0; i < settings_.unison; ++i)
                {
                    voices_[i].moveTo (lastVolts_, true);
                    voices_[i].express (controllers_.combine (expression_));
                }
            }
            else if (! controllers_.sustain())
            {
                close();
            }
            break;
        }

        case NoteEvent::Type::allNotesOff:
            keys_.clear();
            close();
            break;

        case NoteEvent::Type::allSoundOff:
            keys_.clear();
            gate_ = false;
            for (auto& voice : voices_)
                voice.silence();
            break;

        default:
            break;
    }
}

void MonoEngine::controllersChanged() noexcept
{
    if (gate_ && keys_.empty() && ! controllers_.sustain())
        close();

    // After release only the controllers that act on everything still reach the note.
    if (! keys_.empty())
        expression_ = controllers_.noteFor (channelOf_[sounding_ & 127u], sounding_);
    for (std::size_t i = 0; i < settings_.unison; ++i)
        voices_[i].express (controllers_.combine (expression_));
}

} // namespace mm
