#pragma once

#include "midi/NoteEvent.h"

namespace mm
{

/** Receives the notes that a sequencer or arpeggiator plays, at the moment they are due. */
class NoteSink
{
public:
    virtual void play (const NoteEvent&) noexcept = 0;

protected:
    ~NoteSink() = default;
};

} // namespace mm
