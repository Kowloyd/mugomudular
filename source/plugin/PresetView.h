#pragma once

#include "PanelWidgets.h"
#include "PluginProcessor.h"
#include "presets/PatchGenerator.h"

#include <array>
#include <future>
#include <memory>
#include <vector>

namespace mm
{

/** The preset page: categories, search, favourites, saving, comparing and morphing, and the eight macros. */
class PresetView final : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    explicit PresetView (PluginProcessor&);
    ~PresetView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    /** IDs in the order of the list, for stepping through them. */
    [[nodiscard]] std::vector<std::string> shownIds() const;

    /** Narrows the list, as typing into the search field does. */
    void search (const juce::String& words);

    /** Has a new sound invented in the background; it is loaded when it is ready. */
    void generate();

private:
    struct CategoryList final : juce::ListBoxModel
    {
        explicit CategoryList (PresetView& v) : view (v) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool isSelected) override;
        void selectedRowsChanged (int) override;
        PresetView& view;
    };

    struct PresetList final : juce::ListBoxModel
    {
        explicit PresetList (PresetView& v) : view (v) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool isSelected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void selectedRowsChanged (int row) override;
        juce::String getNameForRow (int row) override;
        PresetView& view;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void rebuild();   ///< the library may have changed
    void filter();    ///< the choice of what to show has changed
    void describe();  ///< another sound is heard
    void say (const std::string& problem, const juce::String& success = {});
    void askToSave();
    void askToRename();
    void askToDelete();
    void importFiles();
    void exportFile();
    [[nodiscard]] const PresetInfo* chosen() const;

    PluginProcessor& processor_;
    PresetManager& presets_;

    CategoryList categoryModel_ { *this };
    PresetList presetModel_ { *this };
    juce::ListBox categories_ { {}, &categoryModel_ }, list_ { {}, &presetModel_ };
    std::vector<std::pair<juce::String, int>> categoryRows_; ///< name and number of presets; the first is "All"
    std::vector<PresetInfo> rows_;
    bool isUpdating_ = false;

    juce::TextEditor search_;
    juce::TextButton all_ { "ALL" }, factory_ { "FACTORY" }, user_ { "USER" }, favourites_ { "FAVOURITES" };
    juce::ComboBox tag_;
    juce::Label count_, title_, facts_, description_, message_;
    juce::TextButton save_ { "SAVE" }, saveAs_ { "SAVE AS..." }, rename_ { "RENAME..." }, delete_ { "DELETE..." }, import_ { "IMPORT..." }, export_ { "EXPORT..." }, init_ { "INIT" }, generate_ { "GENERATE" };
    juce::ComboBox kind_;
    juce::Label complexityName_;
    juce::Slider complexity_;
    std::future<Preset> invented_; ///< its destructor waits, so that the work never outlives the plugin

    juce::TextButton a_ { "A" }, b_ { "B" }, copy_;
    juce::Label nameA_, nameB_;
    juce::Slider morph_;

    std::vector<std::unique_ptr<ModulePanel>> panels_; ///< the first holds the macros
    std::unique_ptr<juce::AlertWindow> dialog_;
    std::unique_ptr<juce::FileChooser> chooser_;
};

/** Name of the sound in the header, with arrows to the next and previous one. */
class PresetStrip final : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    /** @param ids  what the arrows step through */
    PresetStrip (PluginProcessor&, std::function<std::vector<std::string>()> ids);
    ~PresetStrip() override;
    void resized() override;

    std::function<void()> onOpen; ///< the name has been clicked

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { timerCallback(); }
    void timerCallback() override;

    PresetManager& presets_;
    juce::TextButton previous_ { "<" }, next_ { ">" }, name_;
};

} // namespace mm
