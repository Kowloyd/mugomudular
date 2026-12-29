#pragma once

#include "PatchView.h"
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
    juce::Label* createSliderTextBox (juce::Slider&) override;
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

/** One module front panel. */
class ModulePanel final : public juce::Component
{
public:
    using Items = std::vector<std::pair<ParamId, const char*>>;

    /** @param columns  knob columns
        @param rows     knob rows; unused positions stay empty so that panels line up */
    ModulePanel (juce::AudioProcessorValueTreeState&, const juce::String& title, int columns, int rows, const Items&);

    void paint (juce::Graphics&) override;
    void resized() override;
    [[nodiscard]] int columns() const noexcept { return columns_; }

private:
    juce::String title_;
    int columns_, rows_;
    std::vector<std::unique_ptr<ParameterKnob>> knobs_;
};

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

/** The rack's front panels, every parameter in signal order, and behind the PATCH button its cables. It is laid out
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
    PatchView patchView_;
    juce::TextButton showPatch_ { "PATCH" };
    juce::MidiKeyboardComponent keyboardView_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};

} // namespace mm
