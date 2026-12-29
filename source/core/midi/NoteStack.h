#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mm
{

/** Held keys in the order they were pressed, for monophonic playing.
    Fixed capacity, one slot per MIDI note, so it can never overflow or allocate. */
class NoteStack
{
public:
    void press (std::uint8_t note) noexcept
    {
        if (note >= kMaxNotes)
            return;
        release (note);
        notes_[size_++] = note;
    }

    void release (std::uint8_t note) noexcept
    {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < size_; ++i)
            if (notes_[i] != note)
                notes_[kept++] = notes_[i];
        size_ = kept;
    }

    void clear() noexcept { size_ = 0; }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }

    /** Last-note priority. */
    [[nodiscard]] std::optional<std::uint8_t> current() const noexcept
    {
        if (size_ == 0)
            return std::nullopt;
        return notes_[size_ - 1];
    }

private:
    static constexpr std::size_t kMaxNotes = 128;
    std::array<std::uint8_t, kMaxNotes> notes_ {};
    std::size_t size_ = 0;
};

} // namespace mm
