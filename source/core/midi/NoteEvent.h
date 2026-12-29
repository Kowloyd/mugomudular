#pragma once

#include <cstdint>

namespace mm
{

/** Host-independent performance event. The plugin layer translates MIDI into these;
    the engine never sees a raw MIDI byte. */
struct NoteEvent
{
    enum class Type : std::uint8_t
    {
        noteOn,
        noteOff,
        pitchBend,        ///< value: -1..+1, scaled by a bend range parameter
        channelPressure,  ///< value: 0..1
        polyPressure,     ///< value: 0..1, for `note`
        timbre,           ///< value: 0..1, controller 74, MPE's third dimension
        modWheel,         ///< value: 0..1
        expressionPedal,  ///< value: 0..1, controller 11
        sustain,          ///< value: 0 or 1
        resetControllers,
        clockTick, clockStart, clockContinue, clockStop, ///< MIDI clock
        allNotesOff,      ///< release held notes normally
        allSoundOff       ///< silence quickly, click-free
    };

    int offset = 0;             ///< Sample position within the current host block.
    Type type = Type::noteOn;
    std::uint8_t channel = 0;   ///< 0..15
    std::uint8_t note = 0;
    float value = 0.0f;         ///< Velocity 0..1, or as described above.
    float glideSeconds = -1.0f; ///< Note-on from a sequencer: 0 jumps, more glides, negative leaves it to the panel.
};

} // namespace mm
