#pragma once

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>
#include <vector>

namespace mm
{

/** Black knob with a white pointer on a brushed panel. */
class PanelLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PanelLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position,
                           float startAngle, float endAngle, juce::Slider&) override;
};

/** One labelled knob bound to one parameter. Stepped parameters use it too, as rotary switches. */
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob (juce::AudioProcessorValueTreeState&, ParamId, const juce::String& caption);
    void resized() override;

private:
    juce::Label caption_;
    juce::Slider slider_;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment_;
};

/** Phase 1 panel: every parameter that exists, a gate lamp, a level meter and a keyboard.
    Phase 9 replaces it with the modular cabinet. */
class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Section
    {
        juce::String title;
        juce::Rectangle<int> bounds;
        std::vector<std::unique_ptr<ParameterKnob>> knobs;
    };

    void timerCallback() override;

    PluginProcessor& processor_;
    PanelLookAndFeel lookAndFeel_;
    std::vector<Section> sections_;
    juce::MidiKeyboardComponent keyboardView_;
    juce::Rectangle<int> meterArea_, lampArea_;
    float meterDb_ = -60.0f;
    bool gateLit_  = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};

} // namespace mm
