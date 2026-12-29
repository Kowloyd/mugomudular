#include "PluginEditor.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    const juce::Colour kCabinet    { 0xff17181a };
    const juce::Colour kPanel      { 0xff2b2d30 };
    const juce::Colour kPanelEdge  { 0xff6e7175 };
    const juce::Colour kLegend     { 0xffe4e2dc };
    const juce::Colour kTerracotta { 0xffc4694a };
    const juce::Colour kLampOn     { 0xffff9a3c };

    constexpr float kMeterFloor = -60.0f;
    constexpr int kKeyboardHeight = 84;
    constexpr int kHeaderHeight = 44;
}

PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::Label::textColourId, kLegend);
    setColour (juce::Slider::textBoxTextColourId, kLegend);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

void PanelLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position,
                                         float startAngle, float endAngle, juce::Slider& slider)
{
    const auto area   = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const auto centre = area.getCentre();
    const auto outer  = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto radius = outer * 0.74f;

    // Scale marks: one per position for switches, eleven for continuous knobs.
    const auto steps = slider.getInterval() >= 1.0
                           ? juce::roundToInt ((slider.getMaximum() - slider.getMinimum()) / slider.getInterval()) : 10;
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
    caption_.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    addAndMakeVisible (caption_);

    slider_.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider_.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 18);
    if (! spec.unit.empty())
        slider_.setTextValueSuffix (" " + toJuce (spec.unit));
    slider_.setDoubleClickReturnValue (true, spec.def);
    slider_.setTitle (toJuce (spec.name));
    addAndMakeVisible (slider_);
}

void ParameterKnob::resized()
{
    auto area = getLocalBounds();
    caption_.setBounds (area.removeFromTop (18));
    slider_.setBounds (area);
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (p), processor_ (p),
      keyboardView_ (p.keyboard(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lookAndFeel_);

    const auto addSection = [this] (const juce::String& title, std::initializer_list<std::pair<ParamId, const char*>> items)
    {
        auto& section = sections_.emplace_back();
        section.title = title;
        for (const auto& [id, caption] : items)
        {
            section.knobs.push_back (std::make_unique<ParameterKnob> (processor_.hostParameters(), id, caption));
            addAndMakeVisible (*section.knobs.back());
        }
    };

    addSection ("OSCILLATOR 1", { { ParamId::vco1Range, "RANGE" }, { ParamId::vco1Waveform, "WAVEFORM" },
                                  { ParamId::vco1PulseWidth, "WIDTH" }, { ParamId::vco1Semitone, "SEMITONE" },
                                  { ParamId::vco1Fine, "FINE" }, { ParamId::vco1Level, "LEVEL" } });
    addSection ("KEYBOARD", { { ParamId::glideTime, "GLIDE" }, { ParamId::pitchBendRange, "BEND" } });
    addSection ("OUTPUT", { { ParamId::masterTune, "TUNE" }, { ParamId::masterLevel, "VOLUME" } });

    keyboardView_.setAvailableRange (24, 96);
    keyboardView_.setOctaveForMiddleC (4);
    keyboardView_.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, kTerracotta.withAlpha (0.7f));
    addAndMakeVisible (keyboardView_);

    setResizable (true, true);
    setResizeLimits (760, 380, 1800, 800);
    setSize (900, 420);
    startTimerHz (30);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void PluginEditor::timerCallback()
{
    const auto peakDb = static_cast<float> (gainToDecibels (processor_.engine().takePeak(), kMeterFloor));
    const auto level  = juce::jmax (peakDb, meterDb_ - 1.2f, kMeterFloor); // fast rise, slow fall
    const auto lit    = processor_.engine().isGateOpen();

    if (! juce::approximatelyEqual (level, meterDb_) || lit != gateLit_)
    {
        meterDb_ = level;
        gateLit_ = lit;
        repaint (meterArea_.getUnion (lampArea_).expanded (6));
    }
}

void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (kCabinet);

    auto header = getLocalBounds().removeFromTop (kHeaderHeight).reduced (16, 0);
    g.setColour (kLegend);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.drawText (juce::String (JucePlugin_Name).toUpperCase(), header, juce::Justification::centredLeft);

    g.setColour (gateLit_ ? kLampOn : juce::Colour (0xff4a3020));
    g.fillEllipse (lampArea_.toFloat());

    g.setColour (juce::Colour (0xff0c0c0d));
    g.fillRect (meterArea_);
    const auto proportion = juce::jlimit (0.0f, 1.0f, juce::jmap (meterDb_, kMeterFloor, 6.0f, 0.0f, 1.0f));
    g.setColour (meterDb_ > 0.0f ? juce::Colour (0xffd8432b) : kLampOn);
    g.fillRect (meterArea_.withWidth (juce::roundToInt (static_cast<float> (meterArea_.getWidth()) * proportion)));

    for (const auto& section : sections_)
    {
        const auto panel = section.bounds.toFloat();
        g.setGradientFill ({ kPanel.brighter (0.10f), panel.getX(), panel.getY(), kPanel.darker (0.15f), panel.getX(), panel.getBottom(), false });
        g.fillRect (panel);

        // Brushed metal: faint horizontal grain with a fixed pattern.
        juce::Random grain (7);
        for (int y = section.bounds.getY(); y < section.bounds.getBottom(); ++y)
        {
            g.setColour (juce::Colours::white.withAlpha (grain.nextFloat() * 0.028f));
            g.fillRect (section.bounds.getX(), y, section.bounds.getWidth(), 1);
        }

        g.setColour (kPanelEdge);
        g.drawRect (panel, 1.0f);
        for (const auto corner : { panel.getTopLeft().translated (9, 9), panel.getTopRight().translated (-9, 9),
                                   panel.getBottomLeft().translated (9, -9), panel.getBottomRight().translated (-9, -9) })
        {
            g.setColour (juce::Colour (0xff9a9da1));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (corner));
            g.setColour (juce::Colour (0xff3b3d40));
            g.drawLine (corner.x - 2.5f, corner.y - 1.5f, corner.x + 2.5f, corner.y + 1.5f, 1.2f);
        }

        g.setColour (kTerracotta);
        g.fillRect (section.bounds.getX() + 20, section.bounds.getY() + 32, section.bounds.getWidth() - 40, 1);
        g.setColour (kLegend);
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText (section.title, section.bounds.withHeight (34), juce::Justification::centred);
    }
}

void PluginEditor::resized()
{
    auto area   = getLocalBounds();
    auto header = area.removeFromTop (kHeaderHeight).reduced (16, 0);
    meterArea_  = header.removeFromRight (170).withSizeKeepingCentre (170, 10);
    header.removeFromRight (12);
    lampArea_   = header.removeFromRight (14).withSizeKeepingCentre (14, 14);

    auto keys = area.removeFromBottom (kKeyboardHeight).reduced (12, 0).withTrimmedBottom (10);
    keyboardView_.setBounds (keys);
    keyboardView_.setKeyWidth (static_cast<float> (keys.getWidth()) / 43.0f); // white keys from C1 to C7

    area = area.reduced (12, 0).withTrimmedBottom (12);

    // Panel width follows the number of knob columns; the oscillator uses two rows of three.
    constexpr int columnsTotal = 5, gap = 8;
    const auto unit = (area.getWidth() - gap * 2) / columnsTotal;

    for (std::size_t i = 0; i < sections_.size(); ++i)
    {
        auto& section      = sections_[i];
        const bool isLast  = i + 1 == sections_.size();
        const int columns  = i == 0 ? 3 : 1;
        section.bounds     = isLast ? area : area.removeFromLeft (unit * columns);
        area.removeFromLeft (gap);

        const auto grid = section.bounds.withTrimmedTop (38).reduced (8, 4);
        for (std::size_t k = 0; k < section.knobs.size(); ++k)
        {
            const auto column = static_cast<int> (k) % columns;
            const auto row    = static_cast<int> (k) / columns;
            section.knobs[k]->setBounds (grid.getX() + column * grid.getWidth() / columns, grid.getY() + row * grid.getHeight() / 2,
                                         grid.getWidth() / columns, grid.getHeight() / 2);
        }
    }
}

} // namespace mm
