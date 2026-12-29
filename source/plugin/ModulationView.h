#pragma once

#include "PanelWidgets.h"

#include <array>
#include <memory>
#include <vector>

namespace mm
{

/** The four LFOs and the sixteen slots of the modulation matrix. */
class ModulationView final : public juce::Component
{
public:
    explicit ModulationView (juce::AudioProcessorValueTreeState&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** One slot. Rows that do something are brighter than idle ones. */
    class Row final : public juce::Component
    {
    public:
        Row (juce::AudioProcessorValueTreeState&, std::size_t slot);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
        using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

        [[nodiscard]] bool isActive() const;

        std::size_t slot_;
        std::array<juce::ComboBox, 5> menus_; ///< source, destination, scale, polarity, curve
        juce::Slider amount_;
        std::vector<std::unique_ptr<ComboAttachment>> menuAttachments_;
        std::unique_ptr<SliderAttachment> amountAttachment_;
    };

    std::vector<std::unique_ptr<ModulePanel>> lfos_;
    std::vector<std::unique_ptr<Row>> rows_;
};

} // namespace mm
