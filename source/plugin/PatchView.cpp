#include "PatchView.h"

#include "HostParameters.h"

#include <algorithm>

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff9a9da1 };
    const juce::Colour kAccent { 0xffc4694a };
    const juce::Colour kLamp   { 0xffff9a3c };

    constexpr int kSourceOffset = 1; // combo box IDs start at 1

    juce::String upper (std::string_view s) { return toJuce (s).toUpperCase(); }
}

juce::String moduleTitle (const Patch&, std::string_view module)
{
    if (module == "filter")
        return "904 FILTER";
    if (module == "bank")
        return "914 BANK";
    if (module == "amp")
        return "AMPLIFIER";
    auto name = upper (module);
    for (const auto* prefix : { "VCO", "ENV", "LFO" })
        if (findRackModule (module) != nullptr && name.startsWith (prefix) && name.length() == 4)
            return juce::String (prefix) + " " + name.substring (3);
    return name;
}

juce::String jackTitle (const Patch& patch, const Jack& jack, bool isOutput)
{
    auto port = toJuce (jack.port);
    if (const auto* type = patch.typeOf (jack.module))
    {
        if (isOutput)
        {
            if (const auto i = findOutput (*type, jack.port))
                port = toJuce (type->info->outputs[*i].name);
        }
        else if (const auto i = findInput (*type, jack.port))
        {
            port = toJuce (type->info->inputs[*i].name);
        }
    }
    return moduleTitle (patch, jack.module) + ": " + port;
}

//==============================================================================
AddedModulePanel::AddedModulePanel (PluginProcessor& processor, const PatchModule& module, bool isBypassed)
    : processor_ (processor), id_ (module.id), type_ (*findModuleType (module.type))
{
    for (std::size_t i = 0; i < type_.parameters.size(); ++i)
    {
        const auto& spec = specOf (type_.parameters[i]);
        auto& knob       = *knobs_.emplace_back (std::make_unique<Knob>());
        knob.control     = module.controls[i];

        knob.caption.setText (toJuce (type_.parameters[i].name).toUpperCase(), juce::dontSendNotification);
        knob.caption.setJustificationType (juce::Justification::centred);
        knob.caption.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        knob.caption.setMinimumHorizontalScale (0.7f);
        knob.caption.setBorderSize ({ 0, 0, 0, 0 });
        knob.caption.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (knob.caption);

        auto& slider = knob.slider;
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 13);
        slider.setNormalisableRange ({ spec.min, spec.max,
            [&spec] (double, double, double n) { return static_cast<double> (fromNormalised (spec, static_cast<float> (n))); },
            [&spec] (double, double, double v) { return static_cast<double> (toNormalised (spec, static_cast<float> (v))); },
            [&spec] (double, double, double v) { return static_cast<double> (sanitise (spec, static_cast<float> (v))); } });
        slider.textFromValueFunction = [&spec] (double v) { return toJuce (toText (spec, static_cast<float> (v))); };
        slider.valueFromTextFunction = [&spec] (const juce::String& t) { return static_cast<double> (fromText (spec, t.toStdString())); };
        slider.setValue (static_cast<double> (module.values[i]), juce::dontSendNotification);
        slider.setDoubleClickReturnValue (true, static_cast<double> (spec.def));
        slider.setPopupMenuEnabled (false);
        slider.updateText();
        slider.addMouseListener (this, true);
        slider.onValueChange = [this, i, &spec]
        {
            const auto value = static_cast<float> (knobs_[i]->slider.getValue());
            if (auto* parameter = controlParameter (knobs_[i]->control))
                parameter->setValueNotifyingHost (toNormalised (spec, value));
            else
                processor_.setModuleValue (id_, i, value);
        };
        addAndMakeVisible (slider);
    }

    bypass_.setToggleState (isBypassed, juce::dontSendNotification);
    bypass_.setColour (juce::TextButton::buttonOnColourId, kAccent);
    bypass_.setVisible (! type_.info->inputs.empty() && ! type_.info->outputs.empty());
    bypass_.onClick = [this]
    {
        auto patch = processor_.engine().patch();
        if (patch.isBypassed (id_))
            std::erase (patch.bypassed, id_);
        else
            patch.bypassed.push_back (id_);
        (void) processor_.editPatch (patch);
    };
    shared_.setToggleState (module.shared, juce::dontSendNotification);
    shared_.setColour (juce::TextButton::buttonOnColourId, kAccent);
    shared_.setTooltip ("One module for all voices. It hears only other shared modules and the controls.");
    shared_.onClick = [this]
    {
        auto patch = processor_.engine().patch();
        if (auto* const m = patch.findModule (id_))
            m->shared = ! m->shared;
        (void) processor_.editPatch (patch);
    };
    addAndMakeVisible (shared_);
    remove_.onClick = [this]
    {
        auto patch = processor_.engine().patch();
        if (patch.removeModule (id_))
            (void) processor_.editPatch (patch);
    };
    addChildComponent (bypass_);
    addAndMakeVisible (remove_);
    startTimerHz (15);
}

juce::RangedAudioParameter* AddedModulePanel::controlParameter (int slot) const
{
    if (slot < 0)
        return nullptr;
    return processor_.hostParameters().getParameter (toJuce (specFor (controlParam (static_cast<std::size_t> (slot))).id));
}

/** Knobs under a patch control follow the host. */
void AddedModulePanel::timerCallback()
{
    for (std::size_t i = 0; i < knobs_.size(); ++i)
        if (const auto* parameter = controlParameter (knobs_[i]->control))
            if (! knobs_[i]->slider.isMouseButtonDown())
                knobs_[i]->slider.setValue (static_cast<double> (fromNormalised (specOf (type_.parameters[i]), parameter->getValue())),
                                            juce::dontSendNotification);
}

void AddedModulePanel::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu())
        return;
    for (std::size_t i = 0; i < knobs_.size(); ++i)
        if (e.originalComponent == &knobs_[i]->slider || knobs_[i]->slider.isParentOf (e.originalComponent))
            showControlMenu (i);
}

void AddedModulePanel::showControlMenu (std::size_t index)
{
    const auto patch   = processor_.engine().patch();
    const auto current = knobs_[index]->control;
    juce::PopupMenu menu;
    menu.addSectionHeader ("Automate " + toJuce (type_.parameters[index].name) + " with");
    menu.addItem (1, "Nothing", true, current < 0);
    for (std::size_t slot = 0; slot < kNumPatchControls; ++slot)
    {
        juce::String user;
        for (const auto& m : patch.modules)
            for (std::size_t i = 0; i < m.controls.size(); ++i)
                if (m.controls[i] == static_cast<int> (slot))
                    user = "   (" + moduleTitle (patch, m.id) + ")";
        menu.addItem (static_cast<int> (slot) + 2, "Patch Control " + juce::String (slot + 1) + user, true, current == static_cast<int> (slot));
    }

    menu.showMenuAsync ({}, [safe = juce::Component::SafePointer<AddedModulePanel> (this), index] (int choice)
    {
        if (safe == nullptr || choice == 0)
            return;
        auto edited = safe->processor_.engine().patch();
        auto* const m = edited.findModule (safe->id_);
        if (m == nullptr)
            return;

        // The sound stays the same: the control starts at the knob's position, and the other way round.
        const auto value = static_cast<float> (safe->knobs_[index]->slider.getValue());
        const auto& spec = specOf (safe->type_.parameters[index]);
        m->controls[index] = choice - 2;
        m->values[index]   = value;
        if (auto* parameter = safe->controlParameter (choice - 2))
            parameter->setValueNotifyingHost (toNormalised (spec, value));
        (void) safe->processor_.editPatch (edited);
    });
}

int AddedModulePanel::preferredHeight() const noexcept
{
    const auto rows = (static_cast<int> (knobs_.size()) + kColumns - 1) / kColumns;
    return kHeader + rows * kKnobHeight + 6;
}

void AddedModulePanel::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff2b2d30));
    g.fillRect (getLocalBounds());
    g.setColour (juce::Colour (0xff6e7175));
    g.drawRect (getLocalBounds());
    g.setColour (kText);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawText (upper (id_) + "   " + toJuce (type_.info->name), 10, 0, getWidth() - 235, kHeader, juce::Justification::centredLeft);
    g.setColour (kAccent);
    g.fillRect (8, kHeader - 2, getWidth() - 16, 1);

    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    for (const auto& knob : knobs_)
        if (knob->control >= 0)
        {
            g.setColour (kLamp);
            g.drawText ("C" + juce::String (knob->control + 1), knob->caption.getBounds().translated (0, 12).withWidth (22), juce::Justification::centred);
        }
}

void AddedModulePanel::resized()
{
    remove_.setBounds (getWidth() - 72, 4, 64, 17);
    shared_.setBounds (getWidth() - 142, 4, 64, 17);
    bypass_.setBounds (getWidth() - 212, 4, 64, 17);
    const auto grid = getLocalBounds().withTrimmedTop (kHeader).reduced (4, 0);
    for (std::size_t i = 0; i < knobs_.size(); ++i)
    {
        juce::Rectangle<int> cell (grid.getX() + static_cast<int> (i) % kColumns * grid.getWidth() / kColumns,
                                   grid.getY() + static_cast<int> (i) / kColumns * kKnobHeight, grid.getWidth() / kColumns, kKnobHeight - 2);
        knobs_[i]->caption.setBounds (cell.removeFromTop (13));
        knobs_[i]->slider.setBounds (cell);
    }
}

//==============================================================================
/** One cable: where from, where to, gain and removal. */
class PatchView::CableRow final : public juce::Component
{
public:
    explicit CableRow (PatchView& owner) : owner_ (owner)
    {
        gain_.setSliderStyle (juce::Slider::LinearHorizontal);
        gain_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 18);
        gain_.setRange (-2.0, 2.0, 0.01);
        gain_.setDoubleClickReturnValue (true, 1.0);
        gain_.setColour (juce::Slider::thumbColourId, kAccent);
        gain_.onValueChange = [this]
        {
            cable_.gain = static_cast<float> (gain_.getValue());
            for (auto& c : owner_.patch_.cables)
                if (c.joins (cable_.from, cable_.to))
                    c.gain = cable_.gain; // the list draws from its own copy
            owner_.processor_.setCableGain (cable_, cable_.gain);
        };
        remove_.onClick = [this]
        {
            auto patch = owner_.processor_.engine().patch();
            std::erase_if (patch.cables, [this] (const Cable& c) { return c.joins (cable_.from, cable_.to); });
            owner_.apply (patch);
        };
        addAndMakeVisible (gain_);
        addAndMakeVisible (remove_);
    }

    void show (const Cable& cable, bool isDelayed)
    {
        cable_   = cable;
        delayed_ = isDelayed;
        // The slider covers the useful range; a cable outside it keeps its gain until touched.
        gain_.setValue (static_cast<double> (cable.gain), juce::dontSendNotification);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff232528));
        g.fillRect (getLocalBounds().withTrimmedBottom (1));
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (kText);
        g.drawText (jackTitle (owner_.patch_, cable_.from, true), 10, 0, 185, getHeight(), juce::Justification::centredLeft);
        g.setColour (kAccent);
        g.drawArrow ({ 200.0f, static_cast<float> (getHeight()) * 0.5f, 222.0f, static_cast<float> (getHeight()) * 0.5f }, 1.6f, 7.0f, 7.0f);
        g.setColour (kText);
        g.drawText (jackTitle (owner_.patch_, cable_.to, false), 232, 0, 190, getHeight(), juce::Justification::centredLeft);
        if (delayed_)
        {
            g.setColour (kLamp);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText ("LOOP", 424, 0, 36, getHeight(), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (4, 3);
        remove_.setBounds (area.removeFromRight (26));
        area.removeFromRight (6);
        gain_.setBounds (area.withTrimmedLeft (460));
    }

private:
    PatchView& owner_;
    Cable cable_;
    bool delayed_ = false;
    juce::Slider gain_;
    juce::TextButton remove_ { "X" };
};

PatchView::PatchView (PluginProcessor& processor) : processor_ (processor)
{
    setOpaque (true);
    from_.setTextWhenNothingSelected ("From output...");
    to_.setTextWhenNothingSelected ("To input...");
    addModule_.setTextWhenNothingSelected ("Add module...");
    connect_.onClick = [this] { connect(); };
    bypass_.onClick  = [this] { showBypassMenu(); };
    classic_.onClick = [this] { apply (Patch::classic()); };
    filter_.onChange = [this] { rebuild(); };

    int item = 1;
    for (const auto* type : moduleTypes())
    {
        if (type->canBeAdded)
            addModule_.addItem (toJuce (type->info->name), item);
        ++item;
    }
    addModule_.onChange = [this]
    {
        const auto chosen = addModule_.getSelectedId();
        addModule_.setSelectedId (0, juce::dontSendNotification);
        if (chosen == 0)
            return;
        auto patch = processor_.engine().patch();
        if (const auto* added = patch.addModule (moduleTypes()[static_cast<std::size_t> (chosen - 1)]->id))
        {
            const auto title = upper (added->id);
            apply (patch);
            say (title + " added. Connect it with the menus at the top.");
        }
        else
        {
            say ("The cabinet is full.");
        }
    };

    list_.setRowHeight (26);
    list_.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff17181a));
    for (auto* bar : { &list_.getViewport()->getVerticalScrollBar(), &viewport_.getVerticalScrollBar() })
        bar->setColour (juce::ScrollBar::thumbColourId, kAccent.withAlpha (0.8f));
    message_.setColour (juce::Label::textColourId, kLamp);
    viewport_.setViewedComponent (&moduleArea_, false);
    viewport_.setScrollBarsShown (true, false);

    for (auto* c : std::initializer_list<juce::Component*> { &from_, &to_, &filter_, &addModule_, &connect_, &bypass_, &classic_, &list_, &message_, &viewport_ })
        addAndMakeVisible (c);

    processor_.patchChanges().addChangeListener (this);
    rebuild();
    startTimerHz (4);
}

PatchView::~PatchView()
{
    processor_.patchChanges().removeChangeListener (this);
}

void PatchView::timerCallback()
{
    processor_.engine().collectGarbage();
    if (messageTicks_ > 0 && --messageTicks_ == 0)
        message_.setText ({}, juce::dontSendNotification);
}

void PatchView::say (const juce::String& text)
{
    message_.setText (text, juce::dontSendNotification);
    messageTicks_ = 32;
}

void PatchView::apply (const Patch& patch)
{
    const auto problems = processor_.editPatch (patch);
    if (! problems.empty())
        say (juce::String (problems.front()));
}

void PatchView::fillJackMenus()
{
    outputs_.clear();
    inputs_.clear();
    from_.clear (juce::dontSendNotification);
    to_.clear (juce::dontSendNotification);

    const auto selected = filter_.getText();
    filter_.clear (juce::dontSendNotification);
    filter_.addItem ("Show all cables", 1);

    const auto addModule = [&] (std::string_view id, const ModuleType& type)
    {
        const auto title = moduleTitle (patch_, id);
        filter_.addItem (title, filter_.getNumItems() + 1);
        const auto fill = [&] (juce::ComboBox& box, std::vector<Jack>& jacks, std::span<const PortInfo> ports)
        {
            if (ports.empty())
                return;
            juce::PopupMenu menu;
            for (const auto& port : ports)
            {
                jacks.push_back ({ std::string (id), std::string (port.id) });
                menu.addItem (static_cast<int> (jacks.size()) - 1 + kSourceOffset, title + ": " + toJuce (port.name));
            }
            box.getRootMenu()->addSubMenu (title, menu);
        };
        fill (from_, outputs_, type.info->outputs);
        fill (to_, inputs_, type.info->inputs);
    };

    for (const auto& rack : rackModules())
        addModule (rack.id, *rack.type);
    for (const auto& m : patch_.modules)
        addModule (m.id, *findModuleType (m.type));

    int chosen = 1;
    for (int i = 0; i < filter_.getNumItems(); ++i)
        if (filter_.getItemText (i) == selected)
            chosen = filter_.getItemId (i);
    filter_.setSelectedId (chosen, juce::dontSendNotification);
}

void PatchView::rebuild()
{
    const auto next = processor_.engine().patch();
    const bool sameModules = next.modules.size() == patch_.modules.size() && filter_.getNumItems() > 0
                          && std::equal (next.modules.begin(), next.modules.end(), patch_.modules.begin(),
                                         [] (const auto& a, const auto& b) { return a.id == b.id && a.type == b.type; });
    const bool samePanels = sameModules && next.modules == patch_.modules && next.bypassed == patch_.bypassed;
    patch_   = next;
    delayed_ = processor_.engine().delayedCables();
    if (! sameModules)
        fillJackMenus();

    shown_.clear();
    const auto wanted = filter_.getSelectedId() > 1 ? filter_.getText() : juce::String();
    for (std::size_t i = 0; i < patch_.cables.size(); ++i)
    {
        const auto& c = patch_.cables[i];
        if (wanted.isEmpty() || moduleTitle (patch_, c.from.module) == wanted || moduleTitle (patch_, c.to.module) == wanted)
            shown_.push_back (i);
    }

    // The user's own cables come first; the normal wiring follows.
    const auto classic = Patch::classic();
    std::stable_partition (shown_.begin(), shown_.end(), [&] (std::size_t i)
    {
        return std::none_of (classic.cables.begin(), classic.cables.end(),
                             [&] (const Cable& c) { return c.joins (patch_.cables[i].from, patch_.cables[i].to); });
    });
    list_.updateContent();
    list_.repaint();

    if (! samePanels)
    {
        panels_.clear();
        for (const auto& m : patch_.modules)
        {
            panels_.push_back (std::make_unique<AddedModulePanel> (processor_, m, patch_.isBypassed (m.id)));
            moduleArea_.addAndMakeVisible (*panels_.back());
        }
        resized();
    }
    repaint();
}

juce::Component* PatchView::refreshComponentForRow (int row, bool, juce::Component* existing)
{
    if (row < 0 || row >= getNumRows())
    {
        delete existing;
        return nullptr;
    }
    auto* const view  = existing != nullptr ? static_cast<CableRow*> (existing) : new CableRow (*this);
    const auto& cable = patch_.cables[shown_[static_cast<std::size_t> (row)]];
    view->show (cable, std::any_of (delayed_.begin(), delayed_.end(), [&] (const Cable& c) { return c.joins (cable.from, cable.to); }));
    return view;
}

void PatchView::connect()
{
    const auto source = from_.getSelectedId() - kSourceOffset, target = to_.getSelectedId() - kSourceOffset;
    if (source < 0 || target < 0)
    {
        say ("Choose an output and an input first.");
        return;
    }
    auto patch = processor_.engine().patch();
    patch.cables.push_back ({ outputs_[static_cast<std::size_t> (source)], inputs_[static_cast<std::size_t> (target)], 1.0f });
    apply (patch);
}

void PatchView::showBypassMenu()
{
    juce::PopupMenu menu;
    std::vector<std::string> ids;
    for (const auto& rack : rackModules())
        if (! rack.type->info->inputs.empty() && ! rack.type->info->outputs.empty())
        {
            ids.emplace_back (rack.id);
            menu.addItem (static_cast<int> (ids.size()), moduleTitle (patch_, rack.id), true, patch_.isBypassed (rack.id));
        }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (bypass_),
                        [safe = juce::Component::SafePointer<PatchView> (this), ids] (int choice)
    {
        if (safe == nullptr || choice == 0)
            return;
        auto patch     = safe->processor_.engine().patch();
        const auto& id = ids[static_cast<std::size_t> (choice - 1)];
        if (patch.isBypassed (id))
            std::erase (patch.bypassed, id);
        else
            patch.bypassed.push_back (id);
        safe->apply (patch);
    });
}

void PatchView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1d1f21));
    g.setColour (kDim);
    g.setFont (juce::FontOptions (12.0f));
    if (panels_.empty())
        g.drawFittedText ("No modules added.\n\nThe cabinet's own modules are always there; their knobs are on the panel.\n"
                          "Added modules appear here with their own knobs.",
                          viewport_.getBounds().reduced (30), juce::Justification::centred, 6);
}

void PatchView::resized()
{
    auto area = getLocalBounds().reduced (10, 8);
    auto top  = area.removeFromTop (28);
    const auto place = [&top] (juce::Component& c, int width) { c.setBounds (top.removeFromLeft (width)); top.removeFromLeft (8); };
    place (from_, 220);
    place (to_, 220);
    place (connect_, 90);
    place (filter_, 160);
    place (addModule_, 220);
    place (bypass_, 90);
    place (classic_, 120);

    message_.setBounds (area.removeFromBottom (22));
    area.removeFromTop (8);
    list_.setBounds (area.removeFromLeft (area.getWidth() * 55 / 100));
    area.removeFromLeft (10);
    viewport_.setBounds (area);

    int y = 0;
    const auto width = area.getWidth() - viewport_.getScrollBarThickness() - 2;
    for (const auto& panel : panels_)
    {
        panel->setBounds (0, y, width, panel->preferredHeight());
        y += panel->preferredHeight() + 6;
    }
    moduleArea_.setSize (width, std::max (1, y));
}

} // namespace mm
