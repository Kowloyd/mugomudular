#include "ModuleKnob.h"

namespace mm
{

namespace { juce::String upper (std::string_view s) { return toJuce (s).toUpperCase(); } }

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

ModuleKnob::ModuleKnob (PluginProcessor& processor, const PatchModule& module, std::size_t parameter)
    : processor_ (processor), module_ (module.id), index_ (parameter), parameter_ (findModuleType (module.type)->parameters[parameter])
{
    const auto& spec = specOf (parameter_);

    caption_.setText (toJuce (parameter_.name).toUpperCase(), juce::dontSendNotification);
    caption_.setJustificationType (juce::Justification::centred);
    caption_.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    caption_.setMinimumHorizontalScale (0.7f);
    caption_.setBorderSize ({ 0, 0, 0, 0 });
    caption_.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (caption_);

    slider_.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider_.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 13);
    juce::NormalisableRange<double> range { static_cast<double> (spec.min), static_cast<double> (spec.max),
        [&spec] (double, double, double n) { return static_cast<double> (fromNormalised (spec, static_cast<float> (n))); },
        [&spec] (double, double, double v) { return static_cast<double> (toNormalised (spec, static_cast<float> (v))); },
        [&spec] (double, double, double v) { return static_cast<double> (sanitise (spec, static_cast<float> (v))); } };
    range.interval = spec.isStepped() ? 1.0 : 0.0; // tells switches from knobs
    slider_.setNormalisableRange (range);
    slider_.textFromValueFunction = [&spec] (double v) { return toJuce (toText (spec, static_cast<float> (v))); };
    slider_.valueFromTextFunction = [&spec] (const juce::String& t) { return static_cast<double> (fromText (spec, t.toStdString())); };
    slider_.setDoubleClickReturnValue (true, static_cast<double> (spec.def));
    slider_.setPopupMenuEnabled (false);
    slider_.setTitle (toJuce (parameter_.name));
    slider_.addMouseListener (this, true);
    slider_.onDragStart = [this]
    {
        if (control_ < 0)
            processor_.rememberPatch();
    };
    slider_.onValueChange = [this, &spec]
    {
        const auto value = static_cast<float> (slider_.getValue());
        if (auto* p = controlParameter (control_))
            p->setValueNotifyingHost (toNormalised (spec, value));
        else
            processor_.setModuleValue (module_, index_, value);
    };
    addAndMakeVisible (slider_);
    show (module.values[parameter], module.controls[parameter]);
    slider_.updateText();
}

void ModuleKnob::show (float value, int control)
{
    if (control != control_)
        repaint();
    control_ = control;
    if (control_ < 0 && ! slider_.isMouseButtonDown())
        slider_.setValue (static_cast<double> (value), juce::dontSendNotification);
    follow();
}

void ModuleKnob::follow()
{
    if (const auto* p = controlParameter (control_); p != nullptr && ! slider_.isMouseButtonDown())
        slider_.setValue (static_cast<double> (fromNormalised (specOf (parameter_), p->getValue())), juce::dontSendNotification);
}

juce::RangedAudioParameter* ModuleKnob::controlParameter (int slot) const
{
    return slot < 0 ? nullptr : processor_.hostParameters().getParameter (toJuce (specFor (controlParam (static_cast<std::size_t> (slot))).id));
}

void ModuleKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showControlMenu();
}

void ModuleKnob::showControlMenu()
{
    const auto patch = processor_.engine().patch();
    juce::PopupMenu menu;
    menu.addSectionHeader ("Automate " + toJuce (parameter_.name) + " with");
    menu.addItem (1, "Nothing", true, control_ < 0);
    for (std::size_t slot = 0; slot < kNumPatchControls; ++slot)
    {
        juce::String user;
        for (const auto& m : patch.modules)
            for (const auto used : m.controls)
                if (used == static_cast<int> (slot))
                    user = "   (" + moduleTitle (patch, m.id) + ")";
        menu.addItem (static_cast<int> (slot) + 2, "Patch Control " + juce::String (slot + 1) + user, true, control_ == static_cast<int> (slot));
    }

    menu.showMenuAsync ({}, [safe = juce::Component::SafePointer<ModuleKnob> (this)] (int choice)
    {
        if (safe == nullptr || choice == 0)
            return;
        auto edited   = safe->processor_.engine().patch();
        auto* const m = edited.findModule (safe->module_);
        if (m == nullptr)
            return;

        // The sound stays the same: the control starts at the knob's position, and the other way round.
        const auto value          = static_cast<float> (safe->slider_.getValue());
        m->controls[safe->index_] = choice - 2;
        m->values[safe->index_]   = value;
        if (auto* p = safe->controlParameter (choice - 2))
            p->setValueNotifyingHost (toNormalised (specOf (safe->parameter_), value));
        (void) safe->processor_.editPatch (edited);
    });
}

void ModuleKnob::paint (juce::Graphics& g)
{
    if (control_ < 0)
        return;
    g.setColour (juce::Colour (0xffff9a3c));
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText ("C" + juce::String (control_ + 1), 0, 13, 22, 11, juce::Justification::centred);
}

void ModuleKnob::resized()
{
    auto area = getLocalBounds();
    caption_.setBounds (area.removeFromTop (13));
    slider_.setBounds (area);
}

} // namespace mm
