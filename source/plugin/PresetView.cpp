#include "PresetView.h"

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff8a8d91 };
    const juce::Colour kAccent { 0xffc4694a };
    const juce::Colour kLamp   { 0xffff9a3c };
    const juce::Colour kField  { 0xff202225 };

    constexpr int kBarHeight = 30, kPanelHeight = 104, kGap = 6, kRowHeight = 23, kStarWidth = 30, kNameWidth = 250, kCategoryWidth = 140;

    juce::String text (const std::string& s) { return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size())); }

    juce::File presetFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory); }

    std::filesystem::path toPath (const juce::File& f)
    {
        const auto s = f.getFullPathName().toStdString();
        return std::filesystem::path (std::u8string (s.begin(), s.end()));
    }

    void drawStar (juce::Graphics& g, juce::Rectangle<float> area, bool filled)
    {
        juce::Path star;
        star.addStar (area.getCentre(), 5, 3.2f, 7.0f);
        g.setColour (filled ? kLamp : kDim.withAlpha (0.6f));
        if (filled)
            g.fillPath (star);
        else
            g.strokePath (star, juce::PathStrokeType (1.0f));
    }
}

//==============================================================================
int PresetView::CategoryList::getNumRows() { return static_cast<int> (view.categoryRows_.size()); }

void PresetView::CategoryList::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected)
{
    if (row < 0 || row >= getNumRows())
        return;
    const auto& [name, count] = view.categoryRows_[static_cast<std::size_t> (row)];
    if (isSelected)
        g.fillAll (kAccent);
    g.setColour (kText);
    g.setFont (juce::FontOptions (14.0f));
    g.drawText (name, 10, 0, width - 60, height, juce::Justification::centredLeft);
    g.setColour (isSelected ? kText : kDim);
    g.drawText (juce::String (count), width - 50, 0, 40, height, juce::Justification::centredRight);
}

void PresetView::CategoryList::selectedRowsChanged (int)
{
    if (! view.isUpdating_)
        view.filter();
}

int PresetView::PresetList::getNumRows() { return static_cast<int> (view.rows_.size()); }

juce::String PresetView::PresetList::getNameForRow (int row)
{
    return row >= 0 && row < getNumRows() ? text (view.rows_[static_cast<std::size_t> (row)].name) : juce::String();
}

void PresetView::PresetList::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool isSelected)
{
    if (row < 0 || row >= getNumRows())
        return;
    const auto& p = view.rows_[static_cast<std::size_t> (row)];
    g.fillAll (isSelected ? kAccent : row % 2 == 0 ? juce::Colour (0xff25272a) : kField);
    drawStar (g, juce::Rectangle<int> (0, 0, kStarWidth, height).toFloat(), p.isFavourite);
    g.setColour (kText);
    g.setFont (juce::FontOptions (14.0f, p.isFactory ? juce::Font::plain : juce::Font::bold));
    g.drawText (text (p.name), kStarWidth, 0, kNameWidth, height, juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (12.5f));
    g.setColour (isSelected ? kText : kDim);
    g.drawText (text (p.category), kStarWidth + kNameWidth, 0, kCategoryWidth, height, juce::Justification::centredLeft);
    juce::StringArray tags;
    for (const auto& tag : p.tags)
        tags.add (text (tag));
    g.drawText (tags.joinIntoString (", "), kStarWidth + kNameWidth + kCategoryWidth, 0, width - kStarWidth - kNameWidth - kCategoryWidth - 6, height, juce::Justification::centredLeft);
}

void PresetView::PresetList::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= getNumRows() || e.x >= kStarWidth)
        return;
    auto& p            = view.rows_[static_cast<std::size_t> (row)];
    const auto problem = view.presets_.library().setFavourite (p.id, ! p.isFavourite);
    view.say (problem);
    if (problem.empty())
        p.isFavourite = ! p.isFavourite;
    view.list_.repaintRow (row);
}

void PresetView::PresetList::selectedRowsChanged (int row)
{
    if (! view.isUpdating_ && row >= 0 && row < getNumRows())
        view.say (view.presets_.load (view.rows_[static_cast<std::size_t> (row)].id));
}

//==============================================================================
PresetView::PresetView (PluginProcessor& processor) : processor_ (processor), presets_ (processor.presets())
{
    setOpaque (true);

    for (auto* box : { &categories_, &list_ })
    {
        box->setRowHeight (kRowHeight);
        box->setColour (juce::ListBox::backgroundColourId, kField);
        addAndMakeVisible (*box);
    }
    list_.setTitle ("Presets");
    categories_.setTitle ("Categories");

    search_.setTextToShowWhenEmpty ("Search name, tag, description", kDim);
    search_.onTextChange = [this] { filter(); };
    search_.onEscapeKey  = [this] { search_.clear(); filter(); };
    tag_.onChange        = [this] { if (! isUpdating_) filter(); };
    for (auto* button : { &all_, &factory_, &user_, &favourites_ })
    {
        button->setClickingTogglesState (true);
        button->setRadioGroupId (1);
        button->setColour (juce::TextButton::buttonOnColourId, kAccent);
        button->onClick = [this, button] { if (button->getToggleState()) filter(); };
    }
    all_.setToggleState (true, juce::dontSendNotification);

    save_.onClick   = [this] { say (presets_.save(), "Saved"); rebuild(); };
    saveAs_.onClick = [this] { askToSave(); };
    rename_.onClick = [this] { askToRename(); };
    delete_.onClick = [this] { askToDelete(); };
    import_.onClick = [this] { importFiles(); };
    export_.onClick = [this] { exportFile(); };
    init_.onClick   = [this] { presets_.loadInit(); say ({}); };
    init_.setTooltip ("Starts from the plain sound of the panel");

    for (std::size_t i = 0; i < kPatchKinds.size(); ++i)
        kind_.addItem (juce::String (kPatchKinds[i].data(), kPatchKinds[i].size()), static_cast<int> (i) + 1);
    kind_.setSelectedId (1, juce::dontSendNotification);
    kind_.setTooltip ("What the generator is to make");
    complexityName_.setText ("Complexity", juce::dontSendNotification);
    complexityName_.setColour (juce::Label::textColourId, kDim);
    complexity_.setSliderStyle (juce::Slider::LinearHorizontal);
    complexity_.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    complexity_.setRange (0.0, 1.0);
    complexity_.setValue (0.5, juce::dontSendNotification);
    complexity_.setTitle ("Complexity");
    complexity_.setTooltip ("From two oscillators and a filter to a cabinet full of added modules and cables");
    complexity_.setColour (juce::Slider::trackColourId, kAccent);
    generate_.setColour (juce::TextButton::buttonColourId, kAccent.darker (0.3f));
    generate_.setTooltip ("Invents a new sound. Save it if you like it: the next one replaces it");
    generate_.onClick = [this] { generate(); };

    a_.onClick    = [this] { presets_.moveTo (0.0f); };
    b_.onClick    = [this] { presets_.moveTo (1.0f); };
    copy_.onClick = [this] { presets_.copyToOther(); };
    for (auto* button : { &a_, &b_ })
        button->setColour (juce::TextButton::buttonOnColourId, kAccent);
    morph_.setSliderStyle (juce::Slider::LinearHorizontal);
    morph_.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    morph_.setRange (0.0, 1.0);
    morph_.setTitle ("Morph from A to B");
    morph_.setColour (juce::Slider::trackColourId, kAccent);
    morph_.onValueChange = [this] { presets_.moveTo (static_cast<float> (morph_.getValue()), morph_.isMouseButtonDown()); };
    morph_.onDragEnd     = [this] { presets_.moveTo (static_cast<float> (morph_.getValue())); };

    title_.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    title_.setMinimumHorizontalScale (0.7f);
    facts_.setColour (juce::Label::textColourId, kDim);
    description_.setFont (juce::FontOptions (15.0f));
    description_.setJustificationType (juce::Justification::topLeft);
    description_.setMinimumHorizontalScale (1.0f); // wrap, do not squeeze
    message_.setColour (juce::Label::textColourId, kLamp);
    count_.setColour (juce::Label::textColourId, kDim);
    nameA_.setJustificationType (juce::Justification::centredRight);
    for (auto* label : { &nameA_, &nameB_, &message_ })
        label->setMinimumHorizontalScale (0.7f);

    auto& state = processor.hostParameters();
    ModulePanel::Items macros;
    for (std::size_t m = 0; m < kNumMacros; ++m)
        macros.emplace_back (macroParam (m), "");
    panels_.push_back (std::make_unique<ModulePanel> (state, "MACROS", 8, 1, macros));
    panels_.push_back (std::make_unique<ModulePanel> (state, "VOICE", 6, 1, ModulePanel::Items {
        { ParamId::voiceMode, "MODE" }, { ParamId::polyVoices, "POLYPHONY" }, { ParamId::unisonVoices, "UNISON" }, { ParamId::unisonDetune, "DETUNE" },
        { ParamId::unisonSpread, "SPREAD" }, { ParamId::glideTime, "GLIDE" } }));
    panels_.push_back (std::make_unique<ModulePanel> (state, "PERFORMANCE", 6, 1, ModulePanel::Items {
        { ParamId::pitchBendRange, "BEND RANGE" }, { ParamId::wheelVibrato, "WHEEL VIB" }, { ParamId::wheelCutoff, "WHEEL CUT" },
        { ParamId::pressureVibrato, "PRESS VIB" }, { ParamId::pressureCutoff, "PRESS CUT" }, { ParamId::masterLevel, "VOLUME" } }));
    for (auto& panel : panels_)
        addAndMakeVisible (*panel);

    for (auto* c : std::initializer_list<juce::Component*> { &search_, &all_, &factory_, &user_, &favourites_, &tag_, &count_, &title_, &facts_, &description_, &message_,
                                                            &save_, &saveAs_, &rename_, &delete_, &import_, &export_, &init_, &kind_, &complexityName_, &complexity_, &generate_, &a_, &b_, &copy_, &nameA_, &nameB_, &morph_ })
        addAndMakeVisible (c);

    presets_.addChangeListener (this);
    rebuild();
    describe();
}

PresetView::~PresetView()
{
    presets_.removeChangeListener (this);
}

void PresetView::visibilityChanged()
{
    if (! isVisible())
    {
        stopTimer();
        return;
    }
    presets_.library().refresh(); // another instance may have saved something
    rebuild();
    describe();
    list_.scrollToEnsureRowIsOnscreen (juce::jmax (0, list_.getSelectedRow()));
    startTimerHz (4);
}

void PresetView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (presets_.library().all().size() != static_cast<std::size_t> (categoryRows_.empty() ? 0 : categoryRows_[0].second))
        rebuild();
    describe();
}

void PresetView::timerCallback()
{
    // Turning a knob changes the sound without a message.
    if (invented_.valid() && invented_.wait_for (std::chrono::seconds (0)) == std::future_status::ready)
    {
        presets_.use (invented_.get());
        generate_.setEnabled (true);
        say ({}, "A new sound");
        startTimerHz (4);
    }
    save_.setEnabled (presets_.isModified() && presets_.id().starts_with ("user/"));
}

const PresetInfo* PresetView::chosen() const { return presets_.library().find (presets_.id()); }

std::vector<std::string> PresetView::shownIds() const
{
    std::vector<std::string> ids;
    for (const auto& p : rows_)
        ids.push_back (p.id);
    return ids;
}

void PresetView::search (const juce::String& words) { search_.setText (words); }

void PresetView::generate()
{
    if (invented_.valid())
        return;
    generate_.setEnabled (false);
    say ({}, "Inventing...");
    invented_ = std::async (std::launch::async, [kind = static_cast<PatchKind> (juce::jmax (0, kind_.getSelectedItemIndex())), complexity = complexity_.getValue(),
                                                 seed = static_cast<std::uint64_t> (juce::Random::getSystemRandom().nextInt64())] { return generatePreset (kind, complexity, seed); });
    startTimerHz (20);
}

void PresetView::rebuild()
{
    const juce::ScopedValueSetter<bool> guard (isUpdating_, true);
    const auto row    = categories_.getSelectedRow();
    const auto before = row > 0 && row < static_cast<int> (categoryRows_.size()) ? categoryRows_[static_cast<std::size_t> (row)].first : juce::String();
    const auto& all   = presets_.library().all();

    categoryRows_ = { { "All", static_cast<int> (all.size()) } };
    for (const auto& name : presets_.library().categories())
        categoryRows_.emplace_back (text (name), static_cast<int> (std::count_if (all.begin(), all.end(), [&name] (const auto& p) { return p.category == name; })));
    categories_.updateContent();
    const auto same = std::find_if (categoryRows_.begin(), categoryRows_.end(), [&before] (const auto& c) { return c.first == before; });
    categories_.selectRow (same != categoryRows_.end() ? static_cast<int> (same - categoryRows_.begin()) : 0);
    categories_.repaint();

    const auto tagBefore = tag_.getSelectedId() > 1 ? tag_.getText() : juce::String();
    juce::StringArray tags;
    for (const auto& p : all)
        for (const auto& t : p.tags)
            tags.addIfNotAlreadyThere (text (t));
    tags.sort (true);
    tag_.clear (juce::dontSendNotification);
    tag_.addItem ("Any tag", 1);
    tag_.addSeparator();
    for (int i = 0; i < tags.size(); ++i)
        tag_.addItem (tags[i], i + 2);
    tag_.setSelectedId (tags.contains (tagBefore) ? tags.indexOf (tagBefore) + 2 : 1, juce::dontSendNotification);
    filter();
}

void PresetView::filter()
{
    const juce::ScopedValueSetter<bool> guard (isUpdating_, true);
    PresetLibrary::Filter wanted;
    wanted.words = search_.getText().toStdString();
    if (const auto row = categories_.getSelectedRow(); row > 0 && row < static_cast<int> (categoryRows_.size()))
        wanted.category = categoryRows_[static_cast<std::size_t> (row)].first.toStdString();
    if (tag_.getSelectedId() > 1)
        wanted.tag = tag_.getText().toStdString();
    wanted.favouritesOnly = favourites_.getToggleState();
    wanted.from           = factory_.getToggleState() ? PresetLibrary::Filter::From::factory : user_.getToggleState() ? PresetLibrary::Filter::From::user : PresetLibrary::Filter::From::all;

    rows_.clear();
    for (const auto* p : presets_.library().search (wanted))
        rows_.push_back (*p);
    list_.updateContent();
    list_.repaint();
    count_.setText (juce::String (rows_.size()) + (rows_.size() == 1 ? " preset" : " presets"), juce::dontSendNotification);
    describe();
}

void PresetView::describe()
{
    const juce::ScopedValueSetter<bool> guard (isUpdating_, true);
    const auto id    = presets_.id();
    const auto found = std::find_if (rows_.begin(), rows_.end(), [&id] (const auto& p) { return p.id == id; });
    if (found != rows_.end() && ! id.empty())
        list_.selectRow (static_cast<int> (found - rows_.begin()));
    else
        list_.deselectAllRows();

    const auto sound = presets_.current();
    title_.setText (text (sound.name), juce::dontSendNotification);
    juce::StringArray facts;
    for (const auto& s : { sound.category, sound.author })
        if (! s.empty())
            facts.add (text (s));
    for (const auto& tag : sound.tags)
        facts.add (text (tag));
    facts_.setText (facts.joinIntoString ("  /  "), juce::dontSendNotification);
    description_.setText (text (sound.description), juce::dontSendNotification);
    for (std::size_t m = 0; m < kNumMacros; ++m)
        panels_[0]->setCaption (m, text (sound.macroNames[m]).toUpperCase());

    const auto position = presets_.position();
    if (! morph_.isMouseButtonDown())
        morph_.setValue (static_cast<double> (position), juce::dontSendNotification);
    a_.setToggleState (position <= 0.0f, juce::dontSendNotification);
    b_.setToggleState (position >= 1.0f, juce::dontSendNotification);
    copy_.setButtonText (position < 0.5f ? "COPY TO B" : "COPY TO A");
    nameA_.setText (text (presets_.slotName (0)), juce::dontSendNotification);
    nameB_.setText (text (presets_.slotName (1)), juce::dontSendNotification);

    const bool isOwn = id.starts_with ("user/");
    rename_.setEnabled (isOwn);
    delete_.setEnabled (isOwn);
    timerCallback();
}

void PresetView::say (const std::string& problem, const juce::String& success)
{
    message_.setText (problem.empty() ? success : text (problem), juce::dontSendNotification);
}

//==============================================================================
void PresetView::askToSave()
{
    const auto sound = presets_.current();
    juce::StringArray names, tags;
    for (const auto& name : presets_.library().categories())
        names.add (text (name));
    for (const auto& tag : sound.tags)
        tags.add (text (tag));

    dialog_ = std::make_unique<juce::AlertWindow> ("Save preset", juce::String(), juce::MessageBoxIconType::NoIcon, this);
    dialog_->addTextEditor ("name", text (sound.name), "Name");
    dialog_->addComboBox ("category", names, "Category");
    dialog_->getComboBoxComponent ("category")->setSelectedItemIndex (juce::jmax (0, names.indexOf (text (sound.category))));
    dialog_->addTextEditor ("tags", tags.joinIntoString (" "), "Tags");
    dialog_->addTextEditor ("description", text (sound.description), "Description");
    dialog_->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog_->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog_->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<PresetView> (this)] (int answer)
    {
        if (safe == nullptr || safe->dialog_ == nullptr)
            return;
        const auto window = std::move (safe->dialog_);
        if (answer == 1)
        {
            const auto field = [&window] (const char* id) { return window->getTextEditorContents (id).toStdString(); };
            safe->say (safe->presets_.saveAs (field ("name"), window->getComboBoxComponent ("category")->getText().toStdString(), field ("tags"), field ("description")), "Saved");
            safe->rebuild();
        }
    }));
}

void PresetView::askToRename()
{
    const auto* info = chosen();
    if (info == nullptr || info->isFactory)
        return;
    dialog_ = std::make_unique<juce::AlertWindow> ("Rename preset", juce::String(), juce::MessageBoxIconType::NoIcon, this);
    dialog_->addTextEditor ("name", text (info->name), "Name");
    dialog_->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog_->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog_->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<PresetView> (this), id = info->id] (int answer)
    {
        if (safe == nullptr || safe->dialog_ == nullptr)
            return;
        const auto window = std::move (safe->dialog_);
        if (answer == 1)
        {
            safe->say (safe->presets_.rename (id, window->getTextEditorContents ("name").trim().toStdString()), "Renamed");
            safe->rebuild();
        }
    }));
}

void PresetView::askToDelete()
{
    const auto* info = chosen();
    if (info == nullptr || info->isFactory)
        return;
    dialog_ = std::make_unique<juce::AlertWindow> ("Delete \"" + text (info->name) + "\"?", "The file is removed for good. The sound stays as it is until you load another.",
                                                   juce::MessageBoxIconType::WarningIcon, this);
    dialog_->addButton ("Delete", 1);
    dialog_->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    dialog_->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<PresetView> (this), id = info->id] (int answer)
    {
        if (safe == nullptr || safe->dialog_ == nullptr)
            return;
        const auto window = std::move (safe->dialog_);
        if (answer == 1)
        {
            safe->say (safe->presets_.remove (id), "Deleted");
            safe->rebuild();
        }
    }));
}

void PresetView::importFiles()
{
    chooser_ = std::make_unique<juce::FileChooser> ("Import presets", presetFolder(), "*.mmpreset");
    chooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                           [safe = juce::Component::SafePointer<PresetView> (this)] (const juce::FileChooser& chooser)
    {
        if (safe == nullptr || chooser.getResults().isEmpty())
            return;
        int count = 0;
        std::string problem;
        for (const auto& file : chooser.getResults())
        {
            std::string id;
            const auto reason = safe->presets_.library().importFile (toPath (file), id);
            count += reason.empty() ? 1 : 0;
            problem = reason.empty() ? problem : reason;
        }
        safe->say (problem, juce::String (count) + " imported");
        safe->rebuild();
    });
}

void PresetView::exportFile()
{
    // What is heard, including changes that have not been saved.
    const auto sound = presets_.current();
    chooser_ = std::make_unique<juce::FileChooser> ("Export preset", presetFolder().getChildFile (juce::File::createLegalFileName (text (sound.name)) + PresetLibrary::kExtension), "*.mmpreset");
    chooser_->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                           [safe = juce::Component::SafePointer<PresetView> (this), sound] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (safe == nullptr || file == juce::File())
            return;
        const bool done = file.withFileExtension ("mmpreset").replaceWithText (juce::String::fromUTF8 (toText (sound).c_str()), false, false, "\n");
        safe->say (done ? std::string() : "could not write " + file.getFullPathName().toStdString(), "Exported");
    });
}

//==============================================================================
void PresetView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17181a));
    g.setColour (kField);
    g.fillRect (title_.getBounds().getUnion (generate_.getBounds()).getUnion (message_.getBounds()).expanded (10, 8));
}

void PresetView::resized()
{
    auto area         = getLocalBounds();
    const auto placed = [] (juce::Rectangle<int>& row, juce::Component& c, int width, int gap = 4) { c.setBounds (row.removeFromLeft (width)); row.removeFromLeft (gap); };

    // From the bottom: performance, macros, comparison.
    auto low = area.removeFromBottom (kPanelHeight);
    panels_[1]->setBounds (low.removeFromLeft ((low.getWidth() - kGap) / 2));
    low.removeFromLeft (kGap);
    panels_[2]->setBounds (low);
    area.removeFromBottom (kGap);
    panels_[0]->setBounds (area.removeFromBottom (kPanelHeight));
    area.removeFromBottom (kGap);

    auto compare = area.removeFromBottom (kBarHeight).reduced (0, 2);
    copy_.setBounds (compare.removeFromRight (110));
    compare.removeFromRight (10);
    const auto side = compare.getWidth() / 4;
    nameA_.setBounds (compare.removeFromLeft (side));
    placed (compare, a_, 44, 8);
    nameB_.setBounds (compare.removeFromRight (side));
    b_.setBounds (compare.removeFromRight (44));
    compare.removeFromRight (8);
    morph_.setBounds (compare);
    area.removeFromBottom (kGap);

    auto bar = area.removeFromTop (kBarHeight).reduced (0, 2);
    placed (bar, search_, 300, 10);
    placed (bar, all_, 70, 2);
    placed (bar, factory_, 90, 2);
    placed (bar, user_, 70, 2);
    placed (bar, favourites_, 110, 10);
    placed (bar, tag_, 150, 10);
    placed (bar, count_, 120);
    area.removeFromTop (kGap);

    categories_.setBounds (area.removeFromLeft (200));
    area.removeFromLeft (kGap);
    auto details = area.removeFromRight (400).reduced (12, 10);
    area.removeFromRight (kGap);
    list_.setBounds (area);

    title_.setBounds (details.removeFromTop (32));
    facts_.setBounds (details.removeFromTop (40));
    message_.setBounds (details.removeFromBottom (24));
    details.removeFromBottom (4);
    const auto grid = [&] (std::initializer_list<juce::Component*> row)
    {
        auto line        = details.removeFromBottom (30);
        const auto width = (line.getWidth() - 6 * (static_cast<int> (row.size()) - 1)) / static_cast<int> (row.size());
        for (auto* c : row)
            placed (line, *c, width, 6);
        details.removeFromBottom (6);
    };
    grid ({ &kind_, &generate_ });
    auto line = details.removeFromBottom (24);
    complexityName_.setBounds (line.removeFromLeft (90));
    complexity_.setBounds (line);
    details.removeFromBottom (10);
    grid ({ &init_ });
    grid ({ &import_, &export_ });
    grid ({ &rename_, &delete_ });
    grid ({ &save_, &saveAs_ });
    description_.setBounds (details);
}

//==============================================================================
PresetStrip::PresetStrip (PluginProcessor& processor, std::function<std::vector<std::string>()> ids) : presets_ (processor.presets())
{
    previous_.onClick = [this, ids] { presets_.step (ids(), -1); };
    next_.onClick     = [this, ids] { presets_.step (ids(), 1); };
    name_.onClick     = [this] { if (onOpen) onOpen(); };
    previous_.setTooltip ("Previous preset");
    next_.setTooltip ("Next preset");
    for (auto* button : { &previous_, &name_, &next_ })
        addAndMakeVisible (*button);
    presets_.addChangeListener (this);
    timerCallback();
    startTimerHz (4);
}

PresetStrip::~PresetStrip() { presets_.removeChangeListener (this); }

void PresetStrip::timerCallback()
{
    name_.setButtonText (text (presets_.name()) + (presets_.isModified() ? " *" : ""));
}

void PresetStrip::resized()
{
    auto area = getLocalBounds();
    previous_.setBounds (area.removeFromLeft (26));
    next_.setBounds (area.removeFromRight (26));
    name_.setBounds (area.reduced (2, 0));
}

} // namespace mm
