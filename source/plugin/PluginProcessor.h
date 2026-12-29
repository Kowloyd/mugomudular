#pragma once

#include "HostParameters.h"
#include "ScreenKeyboard.h"
#include "engine/Engine.h"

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
    PluginProcessor();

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
    double getTailLengthSeconds() const override { return 10.0; } // longest release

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

    /** Edits made by the user: they reach the audio thread, the host's "unsaved changes" mark and
        everyone listening to patchChanges(), which also reports the sequence. editPatch() returns what is wrong, if anything. */
    std::vector<std::string> editPatch (const Patch&);
    void setCableGain (const Cable&, float gain);
    void setModuleValue (const std::string& module, std::size_t parameter, float value);
    void editSequence (const Sequence&);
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
    ScreenKeyboard keyboard_;
    juce::AudioProcessorValueTreeState hostParameters_;
    std::array<std::atomic<float>*, kNumParams> hostValues_ {};
    std::vector<NoteEvent> events_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace mm
