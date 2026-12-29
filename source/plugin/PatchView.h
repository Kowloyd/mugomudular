#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace mm
{

/** Names for the user, such as "VCO 1" or "filter-904-1", and "VCO 1: Exp FM". */
[[nodiscard]] juce::String moduleTitle (const Patch&, std::string_view module);
[[nodiscard]] juce::String jackTitle (const Patch&, const Jack&, bool isOutput);

/** An added module: its knobs, bypass and removal. Right-click a knob to assign a patch control. */
class AddedModulePanel final : public juce::Component, private juce::Timer
{
public:
    AddedModulePanel (PluginProcessor&, const PatchModule&, bool isBypassed);

    static constexpr int kColumns = 6, kKnobHeight = 66, kHeader = 26;
    [[nodiscard]] int preferredHeight() const noexcept;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Knob
    {
        juce::Label caption;
        juce::Slider slider;
        int control = -1;
    };

    void timerCallback() override;
    void showControlMenu (std::size_t knob);
    juce::RangedAudioParameter* controlParameter (int slot) const;

    PluginProcessor& processor_;
    std::string id_;
    const ModuleType& type_;
    std::vector<std::unique_ptr<Knob>> knobs_;
    juce::TextButton shared_ { "SHARED" }, bypass_ { "BYPASS" }, remove_ { "REMOVE" };
};

/** Working view of the patch as lists: every cable with its gain, and every added module.
    It edits the same graph that the audio thread plays. Phase 9 adds the drawn cabinet with cables. */
class PatchView final : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener, private juce::Timer
{
public:
    explicit PatchView (PluginProcessor&);
    ~PatchView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class CableRow;

    int getNumRows() override { return static_cast<int> (shown_.size()); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
    void timerCallback() override;

    void rebuild();
    void fillJackMenus();
    void connect();
    void showBypassMenu();
    void apply (const Patch&);
    void say (const juce::String&);

    PluginProcessor& processor_;
    Patch patch_;
    std::vector<Cable> delayed_;
    std::vector<std::size_t> shown_; ///< cables that pass the filter
    std::vector<Jack> outputs_, inputs_;

    juce::ComboBox from_, to_, filter_, addModule_;
    juce::TextButton connect_ { "CONNECT" }, bypass_ { "BYPASS..." }, classic_ { "CLASSIC PATCH" };
    juce::ListBox list_ { {}, this };
    juce::Label message_;
    juce::Viewport viewport_;
    juce::Component moduleArea_;
    std::vector<std::unique_ptr<AddedModulePanel>> panels_;
    int messageTicks_ = 0;
};

} // namespace mm
