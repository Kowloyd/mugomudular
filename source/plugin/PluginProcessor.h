#pragma once

#include "HostParameters.h"
#include "PresetManager.h"
#include "ScreenKeyboard.h"
#include "analysis/AudioTap.h"
#include "engine/Engine.h"
#include "graph/CabinetLayout.h"

#include <bitset>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <vector>

namespace mm
{

/** Adapts the engine to JUCE: buffers, MIDI translation, host parameters and state.
    No sound is generated here. */
class PluginProcessor final : public juce::AudioProcessor
{
public:
    /** @param presetFolder  of the user's presets; only tests need another than the default */
    explicit PluginProcessor (const juce::File& presetFolder = {});

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool supportsMPE() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 40.0; } // longest reverb and release

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& hostParameters() noexcept { return hostParameters_; }
    ScreenKeyboard& keyboard() noexcept { return keyboard_; }
    Engine& engine() noexcept { return engine_; }
    PresetManager& presets() noexcept { return presets_; }

    /** Edits made by the user: they reach the audio thread, the host's "unsaved changes" mark and
        everyone listening to patchChanges(), which also reports the sequence. editPatch() returns what is wrong, if anything. */
    std::vector<std::string> editPatch (const Patch&);
    /** Steps back through the edits of the patch: cables, modules and, once per gesture, their values.
        Loading another sound starts a new history. */
    void rememberPatch(); ///< before a gesture that turns something in small steps
    bool undoPatch();
    bool redoPatch();
    [[nodiscard]] bool canUndoPatch() const noexcept { return ! undo_.empty(); }
    [[nodiscard]] bool canRedoPatch() const noexcept { return ! redo_.empty(); }

    /** Where the modules stand in the drawn cabinet. Part of the project, not of the sound. */
    [[nodiscard]] CabinetLayout cabinetLayout() const;
    void setCabinetLayout (const CabinetLayout&);

    /** What the editor remembers while it is closed. */
    struct ViewState { int page = 0; float zoom = 0.0f; juce::Point<int> position; };
    ViewState viewState;

    AudioTap& output() noexcept { return tap_; }

    void setCableGain (const Cable&, float gain);
    void setModuleValue (const std::string& module, std::size_t parameter, float value);
    void editSequence (const Sequence&);

    /** For the presets: the value of a host parameter, and changing it if it is another. */
    [[nodiscard]] float knob (ParamId) const noexcept;
    void turnKnob (ParamId, float value);
    void soundReplaced(); ///< patch and patterns are new

    juce::ChangeBroadcaster& patchChanges() noexcept { return patchChanges_; }

private:
    template <typename Sample>
    void processAny (juce::AudioBuffer<Sample>&, juce::MidiBuffer&);

    void addEvent (const NoteEvent&) noexcept;
    std::bitset<128> sentNotes_; ///< sounding at the MIDI output
    void readTransport() noexcept;
    void writePlayedNotes (juce::MidiBuffer&);
    void collectEvents (const juce::MidiBuffer&, int numFrames);

    void markChanged();

    Engine engine_;
    juce::ChangeBroadcaster patchChanges_;
    std::vector<Patch> undo_, redo_; ///< message thread only
    mutable juce::CriticalSection layoutLock_;
    CabinetLayout layout_ = CabinetLayout::standard();
    AudioTap tap_;
    ScreenKeyboard keyboard_;
    juce::AudioProcessorValueTreeState hostParameters_;
    std::array<std::atomic<float>*, kNumParams> hostValues_ {};
    std::vector<NoteEvent> events_;
    PresetManager presets_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace mm
