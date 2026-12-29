#pragma once

#include "midi/NoteEvent.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

namespace mm
{

/** Connects the on-screen keyboard to the audio thread without locks.

    juce::MidiKeyboardState guards its data with a mutex, so the audio thread must not touch it.
    Clicked keys travel to the audio thread through a queue, and the keys being played travel
    back as a bit mask that the editor polls. */
class ScreenKeyboard final : private juce::MidiKeyboardState::Listener
{
public:
    ScreenKeyboard()           { state_.addListener (this); }
    ~ScreenKeyboard() override { state_.removeListener (this); }

    /** Message thread only. */
    juce::MidiKeyboardState& state() noexcept { return state_; }

    /** Message thread: shows what the audio thread has played since the last call. */
    void mirror()
    {
        const juce::ScopedValueSetter<bool> guard (mirroring_, true);
        for (std::size_t half = 0; half < 2; ++half)
        {
            const auto now     = played_[half].load (std::memory_order_relaxed);
            const auto changed = now ^ shown_[half];
            shown_[half]       = now;
            for (int bit = 0; changed != 0 && bit < 64; ++bit)
                if (((changed >> bit) & 1u) != 0)
                {
                    const auto note = static_cast<int> (half) * 64 + bit;
                    if (((now >> bit) & 1u) != 0)
                        state_.noteOn (1, note, 1.0f);
                    else
                        state_.noteOff (1, note, 0.0f);
                }
        }
    }

    /** Audio thread: hands over clicked keys. */
    template <typename Receive>
    void collect (Receive&& receive) noexcept
    {
        const auto scope = fifo_.read (fifo_.getNumReady());
        scope.forEach ([&] (int index) { receive (queue_[static_cast<std::size_t> (index)]); });
    }

    /** Audio thread: records what is being played. */
    void observe (const NoteEvent& e) noexcept
    {
        auto& half     = played_[(e.note >> 6) & 1u];
        const auto bit = std::uint64_t { 1 } << (e.note & 63u);
        const auto now = half.load (std::memory_order_relaxed);

        if (e.type == NoteEvent::Type::noteOn)
            half.store (now | bit, std::memory_order_relaxed);
        else if (e.type == NoteEvent::Type::noteOff)
            half.store (now & ~bit, std::memory_order_relaxed);
        else if (e.type == NoteEvent::Type::allNotesOff || e.type == NoteEvent::Type::allSoundOff)
            for (auto& h : played_)
                h.store (0, std::memory_order_relaxed);
    }

private:
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float velocity) override
    {
        push ({ 0, NoteEvent::Type::noteOn, 0, static_cast<std::uint8_t> (note), velocity });
    }

    void handleNoteOff (juce::MidiKeyboardState*, int, int note, float) override
    {
        push ({ 0, NoteEvent::Type::noteOff, 0, static_cast<std::uint8_t> (note), 0.0f });
    }

    void push (const NoteEvent& e)
    {
        if (mirroring_)
            return;
        const auto scope = fifo_.write (1);
        scope.forEach ([&] (int index) { queue_[static_cast<std::size_t> (index)] = e; });
    }

    static constexpr int kQueueSize = 256;

    juce::MidiKeyboardState state_;
    juce::AbstractFifo fifo_ { kQueueSize };
    std::array<NoteEvent, static_cast<std::size_t> (kQueueSize)> queue_ {};
    std::array<std::atomic<std::uint64_t>, 2> played_ {};
    std::array<std::uint64_t, 2> shown_ {};
    bool mirroring_ = false;
};

} // namespace mm
