#pragma once

#include "presets/PresetLibrary.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <string>

namespace mm
{

class PluginProcessor;

/** Presets in use: loads and saves them, compares two (A and B) and morphs between them.

    The position says what is heard: 0 is A, 1 is B, anything between is a blend of both. What the user changes at
    either end belongs to that sound; what is changed in between lasts until the position moves again.

    Functions that change the sound are for the message thread. A lock covers hosts that save and restore projects on
    another one; the audio thread never takes it. */
class PresetManager final : public juce::ChangeBroadcaster
{
public:
    /** @param folder  of the user's presets; a default if empty */
    PresetManager (PluginProcessor&, const juce::File& folder);

    [[nodiscard]] static juce::File defaultFolder();

    [[nodiscard]] PresetLibrary& library() noexcept { return library_; }

    /** The whole sound as it is now. */
    [[nodiscard]] Preset current() const;

    /** Of the sound that is nearer. The ID is empty if it does not come from the library. */
    [[nodiscard]] std::string name() const;
    [[nodiscard]] std::string id() const;
    [[nodiscard]] bool isModified() const;

    /** Return the reason if something went wrong. */
    std::string load (std::string_view id);
    void loadInit();
    void use (const Preset&); ///< a sound that does not come from the library
    std::string save();
    std::string saveAs (const std::string& name, const std::string& category, const std::string& tags, const std::string& description);
    std::string rename (std::string id, const std::string& name); // copies, because the ID may belong to the list that changes
    std::string remove (std::string id);

    /** The next or previous of a list of IDs, going round. */
    void step (const std::vector<std::string>& ids, int direction);

    [[nodiscard]] float position() const;
    [[nodiscard]] std::string slotName (std::size_t slot) const;

    /** While the user is still dragging, both patches stay plugged in, so that reaching an end is not heard. */
    void moveTo (float position, bool isStillDragging = false);

    /** Copies the sound that is heard to the other side. */
    void copyToOther();

    [[nodiscard]] juce::ValueTree toState() const;
    void fromState (const juce::ValueTree&); ///< after everything else has been restored

private:
    struct Slot
    {
        Preset sound;  ///< as it was when it was last heard
        Preset loaded; ///< as it is in the library
        std::string id;
    };

    [[nodiscard]] std::size_t nearer() const noexcept { return position_ < 0.5f ? 0 : 1; }
    void keepChanges();
    void put (const Preset&, const std::string& id);
    void apply (const Preset&);
    void applyPatch (const Patch&);

    PluginProcessor& processor_;
    PresetLibrary library_;
    juce::CriticalSection lock_;
    std::array<Slot, 2> slots_;
    float position_ = 0.0f;
    bool isBlend_   = false; ///< both sounds are heard, even if the position is at an end but still being dragged
};

} // namespace mm
