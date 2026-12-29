#pragma once

#include "PanelWidgets.h"
#include "PluginProcessor.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>

namespace mm
{

/** All 64 steps of one pattern as lanes. Click or drag to draw; double-click resets a value. */
class StepGridView final : public juce::Component
{
public:
    std::function<void()> onChange;                       ///< the user has edited pattern()
    std::function<void (const juce::String&)> onDescribe; ///< text about the step under the mouse

    [[nodiscard]] const Pattern& pattern() const noexcept { return pattern_; }
    void show (const Pattern&);
    void setPlaying (int step); ///< -1 for none

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    enum Lane { on, pitch, gate, velocity, probability, ratchet, glide, skip, modA, modB, cutoff, numLanes };
    struct Place { Lane lane; std::size_t step; float height; }; ///< height: 1 at the top of the lane, 0 at the bottom

    static constexpr int kLabelWidth = 92;

    [[nodiscard]] juce::Rectangle<int> laneArea (Lane) const;
    [[nodiscard]] juce::Rectangle<float> cell (Lane, std::size_t step) const;
    [[nodiscard]] std::optional<Place> placeAt (juce::Point<int>) const;
    void edit (const Place&, bool isFirst);
    void describe (const Place&);
    [[nodiscard]] juce::String valueText (Lane, const Step&) const;

    Pattern pattern_;
    int playing_ = -1;
    std::optional<Lane> dragged_;
    std::size_t lastStep_ = 0;
    float lastHeight_ = 0.0f;
    bool drawsOn_ = true;
};

/** Sequencer and arpeggiator: controls, pattern tools and the step grid. */
class SequencerView final : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit SequencerView (PluginProcessor&);
    ~SequencerView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh();
    void choosePattern (std::size_t);
    void store (const Pattern&);
    void showRandomMenu();
    void save();
    void load();

    PluginProcessor& processor_;
    std::vector<std::unique_ptr<ModulePanel>> panels_;
    std::array<juce::TextButton, Sequence::kNumPatterns> patternButtons_;
    juce::ComboBox length_;
    juce::TextButton copy_ { "COPY" }, paste_ { "PASTE" }, clear_ { "CLEAR" }, random_ { "RANDOM..." }, left_ { "<" }, right_ { ">" }, save_ { "SAVE" }, load_ { "LOAD" };
    juce::Label chainLabel_ { {}, "CHAIN" }, info_;
    juce::TextEditor chain_;
    StepGridView grid_;
    std::unique_ptr<juce::FileChooser> chooser_;

    std::size_t edited_ = 0;
    static std::optional<Pattern> clipboard_; ///< shared by all open instances
};

} // namespace mm
