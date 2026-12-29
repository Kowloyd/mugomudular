#include "sequencer/Sequencer.h"

#include "base/Math.h"
#include "base/Random.h"

#include <limits>
#include <utility>

namespace mm
{

namespace
{
    constexpr double kNever = std::numeric_limits<double>::infinity();
}

void Sequencer::reset() noexcept
{
    isPlaying_ = triggered_ = false;
    down_.fill (false);
    numDown_      = 0;
    base_         = -1;
    sounding_     = -1;
    ratchetsLeft_ = 0;
    position_     = -1;
    output_       = {};
}

void Sequencer::setSequence (const Sequence& s) noexcept
{
    sequence_ = &s;
    buildOrder();
}

void Sequencer::buildOrder() noexcept
{
    orderLength_ = 0;
    if (sequence_ == nullptr)
        return;

    const auto addPattern = [this] (std::size_t index)
    {
        const auto& pattern = sequence_->patterns[index];
        for (std::size_t s = 0; s < static_cast<std::size_t> (pattern.length); ++s)
            if (! pattern.steps[s].skip && orderLength_ < order_.size())
                order_[orderLength_++] = static_cast<std::uint16_t> (index * Pattern::kMaxSteps + s);
    };

    if (settings_.chains && sequence_->chainLength > 0)
        for (std::size_t i = 0; i < sequence_->chainLength; ++i)
            addPattern (sequence_->chain[i]);
    else
        addPattern (static_cast<std::size_t> (settings_.pattern));
}

void Sequencer::set (const Settings& s, const Timeline& time, NoteSink& sink) noexcept
{
    const bool switched = s.mode != settings_.mode || s.playsNotes != settings_.playsNotes;
    const bool reorder  = s.pattern != settings_.pattern || s.chains != settings_.chains;
    if (switched)
    {
        endNote (sink);
        isPlaying_ = false;
        down_.fill (false);
        numDown_ = 0;
        base_    = -1;
        output_  = {};
    }
    settings_ = s;
    if (reorder)
        buildOrder();
    grid_.set (s.stepBeats, s.swing, time);
}

void Sequencer::noteOn (int note, float velocity, bool glides, NoteSink& sink) noexcept
{
    NoteEvent e;
    e.type  = NoteEvent::Type::noteOn;
    e.note  = static_cast<std::uint8_t> (note);
    e.value = velocity;
    e.glideSeconds = glides ? static_cast<float> (settings_.glideSeconds) : 0.0f;
    if (settings_.playsNotes)
        sink.play (e);
    sounding_          = note;
    triggered_         = true;
    output_.pitchVolts = noteToVolts (note);
    output_.velocity   = static_cast<double> (velocity);
    output_.gate       = true;
}

void Sequencer::noteOff (int note, NoteSink& sink) noexcept
{
    NoteEvent e;
    e.type = NoteEvent::Type::noteOff;
    e.note = static_cast<std::uint8_t> (note);
    if (settings_.playsNotes)
        sink.play (e);
}

void Sequencer::endNote (NoteSink& sink) noexcept
{
    ratchetsLeft_ = 0;
    if (sounding_ < 0)
        return;
    noteOff (std::exchange (sounding_, -1), sink);
    output_.gate = false;
}

void Sequencer::key (const NoteEvent& e, const Timeline& time, NoteSink& sink) noexcept
{
    switch (e.type)
    {
        case NoteEvent::Type::noteOn:
        {
            auto& isDown = down_[e.note & 127u];
            numDown_ += isDown ? 0 : 1;
            isDown = true;
            base_  = e.note;
            if (settings_.mode == Mode::key && ! isPlaying_)
            {
                isPlaying_ = true;
                grid_.startHere (time);
            }
            break;
        }

        case NoteEvent::Type::noteOff:
        {
            auto& isDown = down_[e.note & 127u];
            numDown_ -= isDown ? 1 : 0;
            isDown = false;
            break;
        }

        case NoteEvent::Type::allNotesOff:
        case NoteEvent::Type::allSoundOff:
            down_.fill (false);
            numDown_ = 0;
            break;

        default:
            break;
    }

    if (settings_.mode == Mode::key && numDown_ == 0 && isPlaying_)
    {
        isPlaying_ = false;
        endNote (sink);
    }
}

void Sequencer::updatePlaying (const Timeline& time, NoteSink& sink) noexcept
{
    const bool jumped = std::exchange (seenRelocations_, time.relocations()) != time.relocations();
    if (settings_.mode != Mode::run)
        return;

    if (! time.isRolling())
    {
        if (std::exchange (isPlaying_, false))
            endNote (sink);
        return;
    }
    if (isPlaying_ && ! jumped)
        return;

    endNote (sink);
    isPlaying_ = true;
    if (time.isLocked())
        grid_.lockToSong (time);
    else
        grid_.startHere (time);
}

double Sequencer::nextEvent() const noexcept
{
    auto next = isPlaying_ && orderLength_ > 0 ? grid_.nextStart() : kNever;
    if (sounding_ >= 0)
        next = std::min (next, offAt_);
    if (ratchetsLeft_ > 0)
        next = std::min (next, ratchetAt_);
    return next;
}

int Sequencer::framesUntilNext (const Timeline& time) const noexcept
{
    if (settings_.mode == Mode::off)
        return std::numeric_limits<int>::max();
    const auto next = nextEvent();
    return next == kNever ? std::numeric_limits<int>::max() : std::max (1, time.framesUntil (next));
}

void Sequencer::run (const Timeline& time, NoteSink& sink) noexcept
{
    if (settings_.mode == Mode::off || sequence_ == nullptr)
        return;
    updatePlaying (time, sink);

    for (int guard = 0; guard < 64 && time.isDue (nextEvent()); ++guard)
    {
        const auto stepAt = isPlaying_ && orderLength_ > 0 ? grid_.nextStart() : kNever;

        // A step that begins as the note before it ends takes care of that note itself, so that it can glide.
        if (time.isDue (stepAt))
        {
            playStep (stepAt, sink);
            continue;
        }
        if (sounding_ >= 0 && time.isDue (offAt_))
        {
            noteOff (std::exchange (sounding_, -1), sink);
            output_.gate = false;
            continue;
        }
        if (ratchetsLeft_ > 0 && time.isDue (ratchetAt_))
        {
            --ratchetsLeft_;
            if (sounding_ >= 0)
                noteOff (sounding_, sink);
            noteOn (ratchetNote_, ratchetVelocity_, false, sink);
            offAt_ = ratchetAt_ + ratchetLength_ * static_cast<double> (ratchetGate_);
            ratchetAt_ += ratchetLength_;
        }
    }
}

void Sequencer::playStep (double at, NoteSink& sink) noexcept
{
    const auto index = grid_.next();
    grid_.step();
    const auto length = grid_.nextStart() - at;
    const auto count  = static_cast<std::int64_t> (orderLength_);
    const auto place  = order_[static_cast<std::size_t> ((index % count + count) % count)];
    const auto& step  = sequence_->patterns[place / Pattern::kMaxSteps].steps[place % Pattern::kMaxSteps];

    position_      = place;
    ratchetsLeft_  = 0;
    output_.modA   = static_cast<double> (step.modA);
    output_.modB   = static_cast<double> (step.modB);
    output_.cutoff = static_cast<double> (step.cutoff);

    const bool plays = step.on
                    && (step.probability >= 1.0f || Random (0x5e9u ^ (static_cast<std::uint64_t> (index) * 0x9e3779b97f4a7c15ull)).unipolar() < static_cast<double> (step.probability));
    if (! plays)
    {
        endNote (sink);
        return;
    }

    const auto note     = std::clamp ((base_ >= 0 ? base_ : settings_.root) + step.pitch, 0, 127);
    const auto previous = sounding_;
    const auto slot     = length / step.ratchet;

    if (step.glide && previous == note)
    {
        // Sliding to the same note simply holds it.
        output_.velocity = static_cast<double> (step.velocity);
    }
    else if (step.glide && previous >= 0)
    {
        noteOn (note, step.velocity, true, sink);
        noteOff (previous, sink);
    }
    else
    {
        endNote (sink);
        noteOn (note, step.velocity, false, sink);
    }

    offAt_           = at + slot * static_cast<double> (step.gate);
    ratchetsLeft_    = step.ratchet - 1;
    ratchetLength_   = slot;
    ratchetAt_       = at + slot;
    ratchetGate_     = step.gate;
    ratchetVelocity_ = step.velocity;
    ratchetNote_     = note;
}

} // namespace mm
