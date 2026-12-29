#include "sequencer/Arpeggiator.h"

#include "base/Random.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace mm
{

void Arpeggiator::reset() noexcept
{
    numKeys_ = numSounding_ = 0;
    figure_    = 0;
    pedalDown_ = false;
}

void Arpeggiator::set (const Settings& s, const Timeline& time, NoteSink& sink) noexcept
{
    const bool switchedOff = settings_.on && ! s.on;
    settings_ = s;
    grid_.set (s.stepBeats, s.swing, time);
    if (switchedOff)
    {
        silence (sink);
        numKeys_ = 0;
    }
    else if (! holds())
    {
        dropReleased (sink);
    }
}

void Arpeggiator::silence (NoteSink& sink) noexcept
{
    for (std::size_t i = 0; i < numSounding_; ++i)
    {
        NoteEvent e;
        e.type = NoteEvent::Type::noteOff;
        e.note = sounding_[i];
        sink.play (e);
    }
    numSounding_ = 0;
}

void Arpeggiator::dropReleased (NoteSink& sink) noexcept
{
    numKeys_ = static_cast<std::size_t> (std::remove_if (keys_.begin(), keys_.begin() + static_cast<std::ptrdiff_t> (numKeys_),
                                                         [] (const Key& k) { return ! k.isDown; }) - keys_.begin());
    if (numKeys_ == 0)
        silence (sink);
}

void Arpeggiator::pedal (bool down, NoteSink& sink) noexcept
{
    pedalDown_ = down;
    if (! holds())
        dropReleased (sink);
}

void Arpeggiator::key (const NoteEvent& e, const Timeline& time, NoteSink& sink) noexcept
{
    const auto end = [this] { return keys_.begin() + static_cast<std::ptrdiff_t> (numKeys_); };

    switch (e.type)
    {
        case NoteEvent::Type::noteOn:
        {
            // With everything released, the next key begins a new chord.
            if (std::none_of (keys_.begin(), end(), [] (const Key& k) { return k.isDown; }))
            {
                const bool wasSilent = numKeys_ == 0;
                numKeys_ = 0;
                if (wasSilent || settings_.retrigger)
                    figure_ = 0;
                if (wasSilent)
                {
                    if (settings_.retrigger || ! time.isLocked())
                        grid_.startHere (time);
                    else
                        grid_.lockToSong (time);
                }
            }

            const auto known = std::find_if (keys_.begin(), end(), [&] (const Key& k) { return k.note == e.note; });
            if (known != end())
                *known = { e.note, e.value, true };
            else if (numKeys_ < kMaxKeys)
                keys_[numKeys_++] = { e.note, e.value, true };
            break;
        }

        case NoteEvent::Type::noteOff:
            for (auto k = keys_.begin(); k != end(); ++k)
                if (k->note == e.note)
                    k->isDown = false;
            if (! holds())
                dropReleased (sink);
            break;

        case NoteEvent::Type::allNotesOff:
        case NoteEvent::Type::allSoundOff:
            numKeys_ = 0;
            silence (sink);
            break;

        default:
            break;
    }
}

int Arpeggiator::framesUntilNext (const Timeline& time) const noexcept
{
    if (! settings_.on || (numKeys_ == 0 && numSounding_ == 0))
        return std::numeric_limits<int>::max();
    auto next = numKeys_ > 0 ? grid_.nextStart() : std::numeric_limits<double>::infinity();
    if (numSounding_ > 0)
        next = std::min (next, offAt_);
    return std::max (1, time.framesUntil (next));
}

void Arpeggiator::run (const Timeline& time, NoteSink& sink) noexcept
{
    if (std::exchange (seenRelocations_, time.relocations()) != time.relocations() && numKeys_ > 0)
    {
        silence (sink);
        if (time.isLocked() && ! settings_.retrigger)
            grid_.lockToSong (time);
        else
            grid_.startHere (time);
    }
    if (! settings_.on)
        return;

    for (int guard = 0; guard < 8; ++guard)
    {
        if (numKeys_ > 0 && time.isDue (grid_.nextStart()))
        {
            playStep (grid_.nextStart(), sink);
            continue;
        }
        if (numSounding_ > 0 && time.isDue (offAt_))
        {
            silence (sink);
            continue;
        }
        break;
    }
}

void Arpeggiator::start (const Key& key, int octave, NoteSink& sink) noexcept
{
    const auto note = key.note + 12 * octave;
    if (note > 127 || numSounding_ >= sounding_.size())
        return;
    NoteEvent e;
    e.type  = NoteEvent::Type::noteOn;
    e.note  = static_cast<std::uint8_t> (note);
    e.value = key.velocity;
    sink.play (e);
    sounding_[numSounding_++] = e.note;
}

void Arpeggiator::playStep (double at, NoteSink& sink) noexcept
{
    const auto index = grid_.next();
    grid_.step();
    silence (sink);

    auto order = keys_;
    if (settings_.mode != Mode::asPlayed)
        std::sort (order.begin(), order.begin() + static_cast<std::ptrdiff_t> (numKeys_), [] (const Key& a, const Key& b) { return a.note < b.note; });

    const auto step    = figure_++;
    const auto keys    = static_cast<std::int64_t> (numKeys_);
    const auto octaves = static_cast<std::int64_t> (settings_.octaves);
    const auto total   = keys * octaves;

    if (settings_.mode == Mode::chord)
    {
        for (std::size_t i = 0; i < numKeys_; ++i)
            start (order[i], static_cast<int> (step % octaves), sink);
    }
    else
    {
        std::int64_t place = step % total;
        if (settings_.mode == Mode::down)
            place = total - 1 - place;
        else if (settings_.mode == Mode::upDown && total > 1)
        {
            // Neither end is played twice.
            const auto period = 2 * total - 2;
            place = step % period;
            place = place < total ? place : period - place;
        }
        else if (settings_.mode == Mode::random)
            place = static_cast<std::int64_t> (Random (0xa49u ^ (static_cast<std::uint64_t> (index) * 0x9e3779b97f4a7c15ull)).next() % static_cast<std::uint64_t> (total));
        start (order[static_cast<std::size_t> (place % keys)], static_cast<int> (place / keys), sink);
    }
    offAt_ = at + (grid_.nextStart() - at) * settings_.gate;
}

} // namespace mm
