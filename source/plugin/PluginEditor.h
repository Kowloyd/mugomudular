#pragma once

#include "EffectsView.h"
#include "ModulationView.h"
#include "PanelWidgets.h"
#include "PatchView.h"
#include "PluginProcessor.h"
#include "PresetView.h"
#include "SequencerView.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>
#include <vector>

namespace mm
{

/** Sixteen voice lamps, gate lamp and level meter. */
class StatusDisplay final : public juce::Component, private juce::Timer
{
public:
    explicit StatusDisplay (PluginProcessor&);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    PluginProcessor& processor_;
    float levelDb_ = -60.0f;
    std::uint32_t voices_ = 0;
    bool lit_ = false;
};

/** The rack's front panels, every parameter in signal order, and five more pages: presets, modulation, sequencer, effects and patch. It is laid out
    once at a design size and scaled as a whole. Phase 9 replaces it with the modular cabinet. */
class PluginEditor final : public juce::AudioProcessorEditor
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Cabinet final : public juce::Component
    {
        void paint (juce::Graphics&) override;
    };

    PanelLookAndFeel lookAndFeel_;
    Cabinet cabinet_;
    std::vector<std::vector<std::unique_ptr<ModulePanel>>> rows_;
    StatusDisplay status_;
    ModulationView modulationView_;
    SequencerView sequencerView_;
    EffectsView effectsView_;
    PatchView patchView_;
    PresetView presetView_;
    PresetStrip presetStrip_;
    juce::TextButton showPanel_ { "PANEL" }, showPresets_ { "PRESETS" }, showModulation_ { "MODULATION" }, showSequencer_ { "SEQUENCER" }, showEffects_ { "EFFECTS" }, showPatch_ { "PATCH" };
    juce::MidiKeyboardComponent keyboardView_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};

} // namespace mm
