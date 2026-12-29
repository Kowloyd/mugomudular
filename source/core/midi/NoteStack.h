#pragma once

#include <algorithm>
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
    enum class Priority { last, lowest, highest };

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

    [[nodiscard]] bool contains (std::uint8_t note) const noexcept
    {
        return std::find (notes_.begin(), end(), note) != end();
    }

    /** The key that sounds under the given priority. */
    [[nodiscard]] std::optional<std::uint8_t> current (Priority priority) const noexcept
    {
        if (size_ == 0)
            return std::nullopt;

        switch (priority)
        {
            case Priority::lowest:  return *std::min_element (notes_.begin(), end());
            case Priority::highest: return *std::max_element (notes_.begin(), end());
            case Priority::last:    break;
        }
        return notes_[size_ - 1];
    }

private:
    static constexpr std::size_t kMaxNotes = 128;
    using Notes = std::array<std::uint8_t, kMaxNotes>;

    [[nodiscard]] Notes::const_iterator end() const noexcept { return notes_.begin() + static_cast<std::ptrdiff_t> (size_); }

    Notes notes_ {};
    std::size_t size_ = 0;
};

} // namespace mm
