#include "PanelWidgets.h"

namespace mm
{

namespace
{
    const juce::Colour kPanel      { 0xff2b2d30 };
    const juce::Colour kPanelEdge  { 0xff6e7175 };
    const juce::Colour kLegend     { 0xffe4e2dc };
    const juce::Colour kTerracotta { 0xffc4694a };
}

PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::Label::textColourId, kLegend);
    setColour (juce::Slider::textBoxTextColourId, kLegend);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::thumbColourId, kLegend);
    setColour (juce::ScrollBar::thumbColourId, kPanelEdge);
    setColour (juce::TextEditor::highlightColourId, kTerracotta);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, kTerracotta);
}

juce::Label* PanelLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (juce::FontOptions (11.5f));
    label->setMinimumHorizontalScale (0.6f);
    label->setBorderSize ({ 0, 1, 0, 1 });
    return label;
}

juce::Font PanelLookAndFeel::getTextButtonFont (juce::TextButton&, int height)
{
    return juce::FontOptions (juce::jmin (13.0f, static_cast<float> (height) * 0.58f));
}

void PanelSlider::mouseDown (const juce::MouseEvent& e)
{
    if (! isSwitch() || e.mods.isPopupMenu())
        juce::Slider::mouseDown (e);
    else if (isEnabled())
    {
        // As one gesture, so that the host records and undoes it as such.
        const juce::Slider::ScopedDragNotification gesture (*this);
        setValue (getValue() < 0.5 * (getMinimum() + getMaximum()) ? getMaximum() : getMinimum(), juce::sendNotificationSync);
    }
}

void PanelSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! isSwitch())
        juce::Slider::mouseDrag (e);
}

void PanelSlider::mouseUp (const juce::MouseEvent& e)
{
    if (! isSwitch())
        juce::Slider::mouseUp (e);
}

void PanelLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area   = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const auto centre = area.getCentre();
    const auto outer  = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto radius = outer * 0.74f;

    if (const auto* panelSlider = dynamic_cast<PanelSlider*> (&slider); panelSlider != nullptr && panelSlider->isSwitch())
    {
        // A bat-handle switch with a lamp above it.
        const bool on    = position > 0.5f;
        const auto unit  = juce::jmin (outer, 26.0f) / 26.0f;
        const auto plate = juce::Rectangle<float> (24.0f, 34.0f) * unit;
        const auto body  = plate.withCentre (centre.translated (0.0f, 4.0f * unit));
        g.setGradientFill ({ juce::Colour (0xffa4a7aa), body.getX(), body.getY(), juce::Colour (0xff6c6f73), body.getX(), body.getBottom(), false });
        g.fillRoundedRectangle (body, 3.0f * unit);
        g.setColour (juce::Colour (0xff17181a));
        g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre ({}).transformedBy (juce::AffineTransform::scale (unit)).translated (body.getCentreX(), body.getCentreY()));
        const auto tip = body.getCentre().translated (0.0f, (on ? -13.0f : 13.0f) * unit);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawLine ({ body.getCentre().translated (1.5f, 2.0f), tip.translated (1.5f, 2.0f) }, 7.0f * unit);
        g.setColour (juce::Colour (0xffd8dadc));
        g.drawLine ({ body.getCentre(), tip }, 6.0f * unit);
        g.setColour (slider.hasKeyboardFocus (true) ? kTerracotta : juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (10.0f * unit, 10.0f * unit).withCentre (tip));
        const auto lamp = juce::Rectangle<float> (7.0f * unit, 7.0f * unit).withCentre ({ body.getCentreX(), body.getY() - 6.0f * unit });
        if (on)
        {
            g.setColour (juce::Colour (0x40ff9a3c));
            g.fillEllipse (lamp.expanded (3.0f * unit));
        }
        g.setColour (juce::Colour (on ? 0xffff9a3c : 0xff4a3020));
        g.fillEllipse (lamp);
        return;
    }

    // Scale marks: one per position for switches, eleven for everything else.
    const auto positions = slider.getInterval() >= 1.0
                               ? juce::roundToInt ((slider.getMaximum() - slider.getMinimum()) / slider.getInterval()) : 0;
    const auto steps = positions >= 1 && positions <= 24 ? positions : 10;
    g.setColour (kLegend.withAlpha (0.65f));
    for (int i = 0; i <= steps; ++i)
    {
        const auto angle = startAngle + (endAngle - startAngle) * static_cast<float> (i) / static_cast<float> (steps);
        g.drawLine ({ centre.getPointOnCircumference (outer * 0.86f, angle), centre.getPointOnCircumference (outer, angle) }, 1.2f);
    }

    const auto angle = startAngle + position * (endAngle - startAngle);
    const auto body  = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (body.translated (0.0f, 3.0f));
    g.setGradientFill ({ juce::Colour (0xff3a3b3d), centre.x, body.getY(), juce::Colour (0xff0b0b0c), centre.x, body.getBottom(), false });
    g.fillEllipse (body);
    g.setGradientFill ({ juce::Colour (0xff1a1a1c), centre.x, body.getY(), juce::Colour (0xff2c2d2f), centre.x, body.getBottom(), false });
    g.fillEllipse (body.reduced (radius * 0.22f));

    g.setColour (slider.hasKeyboardFocus (true) ? kTerracotta : juce::Colours::white);
    g.drawLine ({ centre.getPointOnCircumference (radius * 0.30f, angle), centre.getPointOnCircumference (radius * 0.95f, angle) }, 2.6f);
}

ParameterKnob::ParameterKnob (juce::AudioProcessorValueTreeState& state, ParamId id, const juce::String& caption)
    : attachment_ (state, toJuce (specFor (id).id), slider_)
{
    const auto& spec = specFor (id);

    caption_.setText (caption, juce::dontSendNotification);
    caption_.setJustificationType (juce::Justification::centred);
    caption_.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    caption_.setMinimumHorizontalScale (0.7f);
    caption_.setBorderSize ({ 0, 0, 0, 0 });
    caption_.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (caption_);

    slider_.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider_.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 14);
    if (! spec.unit.empty())
        slider_.setTextValueSuffix (" " + toJuce (spec.unit));
    slider_.setDoubleClickReturnValue (true, spec.def);
    slider_.setTitle (toJuce (spec.name));
    addAndMakeVisible (slider_);
}

void ParameterKnob::resized()
{
    auto area = getLocalBounds();
    caption_.setBounds (area.removeFromTop (13));
    slider_.setBounds (area);
}

ModulePanel::ModulePanel (juce::AudioProcessorValueTreeState& state, const juce::String& title, int columns, int rows, const Items& items)
    : title_ (title), columns_ (columns), rows_ (rows)
{
    for (const auto& [id, caption] : items)
    {
        knobs_.push_back (std::make_unique<ParameterKnob> (state, id, caption));
        addAndMakeVisible (*knobs_.back());
    }
}

void ModulePanel::paint (juce::Graphics& g)
{
    const auto panel = getLocalBounds().toFloat();
    g.setGradientFill ({ kPanel.brighter (0.10f), 0.0f, 0.0f, kPanel.darker (0.15f), 0.0f, panel.getBottom(), false });
    g.fillRect (panel);

    // Brushed metal: faint horizontal grain with a fixed pattern.
    juce::Random grain (7);
    for (int y = 0; y < getHeight(); ++y)
    {
        g.setColour (juce::Colours::white.withAlpha (grain.nextFloat() * 0.028f));
        g.fillRect (0, y, getWidth(), 1);
    }

    g.setColour (kPanelEdge);
    g.drawRect (panel, 1.0f);
    for (const auto corner : { panel.getTopLeft().translated (8, 8), panel.getTopRight().translated (-8, 8),
                               panel.getBottomLeft().translated (8, -8), panel.getBottomRight().translated (-8, -8) })
    {
        g.setColour (juce::Colour (0xff9a9da1));
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (corner));
        g.setColour (juce::Colour (0xff3b3d40));
        g.drawLine (corner.x - 2.0f, corner.y - 1.2f, corner.x + 2.0f, corner.y + 1.2f, 1.1f);
    }

    g.setColour (kTerracotta);
    g.fillRect (16, 21, getWidth() - 32, 1);
    g.setColour (kLegend);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawFittedText (title_, getLocalBounds().withHeight (21).reduced (14, 0), juce::Justification::centred, 1);
}

void ModulePanel::resized()
{
    const auto grid = getLocalBounds().withTrimmedTop (25).withTrimmedBottom (4).reduced (4, 0);
    for (std::size_t k = 0; k < knobs_.size(); ++k)
    {
        const auto column = static_cast<int> (k) % columns_, row = static_cast<int> (k) / columns_;
        knobs_[k]->setBounds (grid.getX() + column * grid.getWidth() / columns_, grid.getY() + row * grid.getHeight() / rows_,
                              grid.getWidth() / columns_, grid.getHeight() / rows_ - 1);
    }
}

} // namespace mm
