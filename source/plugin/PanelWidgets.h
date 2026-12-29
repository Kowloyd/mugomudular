#pragma once

#include "HostParameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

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
    juce::Font getTextButtonFont (juce::TextButton&, int height) override;
};

/** A knob, or a toggle switch if there are only two positions: then a click throws it. */
class PanelSlider final : public juce::Slider
{
public:
    [[nodiscard]] bool isSwitch() const { return juce::exactlyEqual (getInterval(), 1.0) && juce::exactlyEqual (getMaximum() - getMinimum(), 1.0); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
};

/** One labelled knob bound to one parameter. Stepped parameters use it too, as rotary switches. */
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob (juce::AudioProcessorValueTreeState&, ParamId, const juce::String& caption);
    [[nodiscard]] juce::Slider& slider() noexcept { return slider_; }
    void setCaption (const juce::String& caption) { caption_.setText (caption, juce::dontSendNotification); }
    void resized() override;

private:
    juce::Label caption_;
    PanelSlider slider_;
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

    void setCaption (std::size_t knob, const juce::String& caption) { knobs_[knob]->setCaption (caption); }
    void paint (juce::Graphics&) override;
    void resized() override;
    [[nodiscard]] int columns() const noexcept { return columns_; }

private:
    juce::String title_;
    int columns_, rows_;
    std::vector<std::unique_ptr<ParameterKnob>> knobs_;
};

} // namespace mm
