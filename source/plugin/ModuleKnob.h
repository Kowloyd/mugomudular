#pragma once

#include "PanelWidgets.h"
#include "PluginProcessor.h"

namespace mm
{

/** Names for the user, such as "VCO 1" or "filter-904-1", and "VCO 1: Exp FM". */
[[nodiscard]] juce::String moduleTitle (const Patch&, std::string_view module);
[[nodiscard]] juce::String jackTitle (const Patch&, const Jack&, bool isOutput);

/** A knob of an added module. Right-click it to let a patch control, and so the host, turn it. */
class ModuleKnob final : public juce::Component
{
public:
    ModuleKnob (PluginProcessor&, const PatchModule&, std::size_t parameter);

    /** What the patch says, after an edit, an undo or while morphing. */
    void show (float value, int control);

    /** Knobs under a patch control follow the host. Call now and then. */
    void follow();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    [[nodiscard]] juce::Slider& slider() noexcept { return slider_; }

private:
    [[nodiscard]] juce::RangedAudioParameter* controlParameter (int slot) const;
    void showControlMenu();

    PluginProcessor& processor_;
    std::string module_;
    std::size_t index_;
    const ModuleParameter& parameter_;
    int control_ = -1;
    juce::Label caption_;
    PanelSlider slider_;
};

} // namespace mm
