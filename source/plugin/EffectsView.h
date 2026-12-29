#pragma once

#include "PanelWidgets.h"

#include "effects/EffectsRack.h"

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace mm
{

/** The effects in the order in which the sound passes them. A click switches one on or off, dragging moves it. */
class EffectChain final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit EffectChain (juce::AudioProcessorValueTreeState&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    [[nodiscard]] EffectsRack::Order order() const;
    [[nodiscard]] bool isOn (std::size_t unit) const;

private:
    void timerCallback() override;
    [[nodiscard]] juce::Rectangle<int> tile (std::size_t place) const;
    [[nodiscard]] std::optional<std::size_t> placeAt (juce::Point<int>) const;
    void change (ParamId, float value);

    juce::AudioProcessorValueTreeState& state_;
    std::array<std::atomic<float>*, kNumParams> values_ {};
    EffectsRack::Order shown_ {};
    std::array<bool, kNumEffects + 1> lit_ {};
    std::optional<std::size_t> dragged_; ///< place it came from
    int dragX_ = 0;
    bool hasMoved_ = false;
};

/** The effects page. Panels of effects that are off are dimmed, but can be set. */
class EffectsView final : public juce::Component, private juce::Timer
{
public:
    explicit EffectsView (juce::AudioProcessorValueTreeState&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    EffectChain chain_;
    std::array<std::vector<std::unique_ptr<ModulePanel>>, 4> rows_;
    std::vector<std::pair<ModulePanel*, std::size_t>> units_; ///< panel and the effect that it belongs to
};

} // namespace mm
