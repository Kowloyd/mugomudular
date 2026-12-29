#include "base/Math.h"
#include "engine/KeyEngines.h"

namespace mm
{

void PolyEngine::set (const Settings& s) noexcept
{
    settings_ = s;
    for (auto i = settings_.limit; i < kMaxVoices; ++i)
        if (slots_[i].isDown())
        {
            slots_[i].state = State::released;
            voices_[i].release();
        }
}

void PolyEngine::clear() noexcept
{
    slots_.fill ({});
    nextVoice_ = 0;
    counter_   = 0;
    hasPlayed_ = false;
    for (auto& voice : voices_)
        voice.setPlace (0.0, 0.0, 1.0);
}

bool PolyEngine::isGateOpen() const noexcept
{
    return std::any_of (slots_.begin(), slots_.end(), [] (const Slot& s) { return s.isDown(); });
}

/** Notices voices that have finished their release. */
void PolyEngine::refresh() noexcept
{
    for (std::size_t i = 0; i < kMaxVoices; ++i)
        if (slots_[i].state == State::released && voices_[i].isIdle())
            slots_[i].state = State::free;
}

std::size_t PolyEngine::findFree() const noexcept
{
    const auto first = settings_.allocation == Allocation::roundRobin ? nextVoice_ : 0;
    for (std::size_t k = 0; k < settings_.limit; ++k)
    {
        const auto i = (first + k) % settings_.limit;
        if (slots_[i].state == State::free)
            return i;
    }
    return kNone;
}

std::size_t PolyEngine::findVictim (std::uint8_t newNote) const noexcept
{
    // A note that is only fading out is always the least loss; take the one that has faded longest.
    auto victim = kNone;
    for (std::size_t i = 0; i < settings_.limit; ++i)
        if (slots_[i].state == State::released && (victim == kNone || slots_[i].order < slots_[victim].order))
            victim = i;
    if (victim != kNone)
        return victim;

    if (settings_.allocation == Allocation::roundRobin)
        return nextVoice_ % settings_.limit;

    const auto better = [this] (std::size_t a, std::size_t b)
    {
        switch (settings_.allocation)
        {
            case Allocation::lowestPriority:  return slots_[a].note > slots_[b].note;
            case Allocation::highestPriority: return slots_[a].note < slots_[b].note;
            case Allocation::roundRobin:
            case Allocation::oldest:          break;
        }
        return slots_[a].order < slots_[b].order;
    };

    victim = 0;
    for (std::size_t i = 1; i < settings_.limit; ++i)
        if (better (i, victim))
            victim = i;

    if ((settings_.allocation == Allocation::lowestPriority && newNote > slots_[victim].note)
        || (settings_.allocation == Allocation::highestPriority && newNote < slots_[victim].note))
        return kNone;
    return victim;
}

void PolyEngine::noteOn (const NoteEvent& e, std::uint64_t now) noexcept
{
    refresh();

    // The same key again continues in the voice that is still sounding it.
    auto index = kNone;
    for (std::size_t i = 0; i < settings_.limit; ++i)
        if (slots_[i].state != State::free && slots_[i].note == e.note && slots_[i].channel == e.channel)
            index = i;
    const bool sameKey = index != kNone;

    if (! sameKey)
        index = findFree();
    const bool stolen = index == kNone;
    if (stolen)
        index = findVictim (e.note);
    if (index == kNone)
        return; // lost to notes with higher priority

    auto& slot = slots_[index];
    const bool othersHeld = isGateOpen();
    const auto volts      = noteToVolts (e.note);
    const bool glides     = hasPlayed_ && (e.glideSeconds >= 0.0f ? e.glideSeconds > 0.0f
                                                                 : settings_.glides && (othersHeld || ! settings_.glideOnlyLegato));

    slot = { State::held, e.note, e.channel, ++counter_, controllers_.noteFor (e.channel, e.note) };

    Voice::Start start;
    start.volts      = volts;
    start.velocity   = static_cast<double> (e.value);
    start.move       = glides ? Voice::PitchMove::glideFromLast : Voice::PitchMove::jump;
    start.lastVolts  = lastVolts_;
    start.glideSeconds = static_cast<double> (e.glideSeconds);
    start.expression = controllers_.combine (slot.expression);

    if (stolen)
        voices_[index].steal (start);
    else
        voices_[index].start (start, now);

    lastVolts_ = volts;
    hasPlayed_ = true;
    nextVoice_ = (index + 1) % settings_.limit;
}

void PolyEngine::handle (const NoteEvent& e, std::uint64_t now) noexcept
{
    switch (e.type)
    {
        case NoteEvent::Type::noteOn:
            noteOn (e, now);
            break;

        case NoteEvent::Type::noteOff:
            for (std::size_t i = 0; i < kMaxVoices; ++i)
                if (slots_[i].state == State::held && slots_[i].note == e.note && slots_[i].channel == e.channel)
                {
                    if (controllers_.sustain())
                    {
                        slots_[i].state = State::sustained;
                    }
                    else
                    {
                        slots_[i].state = State::released;
                        voices_[i].release();
                    }
                }
            break;

        case NoteEvent::Type::allNotesOff:
        case NoteEvent::Type::allSoundOff:
            for (std::size_t i = 0; i < kMaxVoices; ++i)
            {
                if (e.type == NoteEvent::Type::allSoundOff)
                    voices_[i].silence();
                else if (slots_[i].isDown())
                    voices_[i].release();
                if (slots_[i].state != State::free)
                    slots_[i].state = State::released;
            }
            break;

        default:
            break;
    }
}

void PolyEngine::controllersChanged() noexcept
{
    for (std::size_t i = 0; i < kMaxVoices; ++i)
    {
        auto& slot = slots_[i];
        if (slot.state == State::free)
            continue;

        if (slot.state == State::sustained && ! controllers_.sustain())
        {
            slot.state = State::released;
            voices_[i].release();
        }

        // A released note keeps its own last expression: in MPE its channel may already belong to another note.
        if (slot.isDown())
            slot.expression = controllers_.noteFor (slot.channel, slot.note);
        voices_[i].express (controllers_.combine (slot.expression));
    }
}

} // namespace mm
