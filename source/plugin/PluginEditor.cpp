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

    // Design size; the window scales it.
    constexpr int kWidth = 1420, kHeaderHeight = 42, kRowHeight = 252, kKeyboardHeight = 78, kMargin = 10, kGap = 6;
    constexpr int kHeight = kHeaderHeight + 3 * (kRowHeight + kGap) + kKeyboardHeight + kMargin;
}

PanelLookAndFeel::PanelLookAndFeel()
{
    setColour (juce::Label::textColourId, kLegend);
    setColour (juce::Slider::textBoxTextColourId, kLegend);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
}

juce::Label* PanelLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->setFont (juce::FontOptions (11.5f));
    label->setMinimumHorizontalScale (0.6f);
    label->setBorderSize ({ 0, 1, 0, 1 });
    return label;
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

ModulePanel::ModulePanel (juce::AudioProcessorValueTreeState& state, const juce::String& title, int columns, const Items& items)
    : title_ (title), columns_ (columns)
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
    constexpr int rows = 3;
    const auto grid = getLocalBounds().withTrimmedTop (25).withTrimmedBottom (4).reduced (4, 0);
    for (std::size_t k = 0; k < knobs_.size(); ++k)
    {
        const auto column = static_cast<int> (k) % columns_, row = static_cast<int> (k) / columns_;
        knobs_[k]->setBounds (grid.getX() + column * grid.getWidth() / columns_, grid.getY() + row * grid.getHeight() / rows,
                              grid.getWidth() / columns_, grid.getHeight() / rows - 1);
    }
}

StatusDisplay::StatusDisplay (Engine& engine) : engine_ (engine) { startTimerHz (30); }

void StatusDisplay::timerCallback()
{
    const auto peakDb = static_cast<float> (gainToDecibels (static_cast<double> (engine_.takePeak()), static_cast<double> (kMeterFloor)));
    const auto level  = juce::jmax (peakDb, levelDb_ - 1.2f, kMeterFloor); // fast rise, slow fall
    const auto lit    = engine_.isGateOpen();

    if (! juce::approximatelyEqual (level, levelDb_) || lit != lit_)
    {
        levelDb_ = level;
        lit_     = lit;
        repaint();
    }
}

void StatusDisplay::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    g.setColour (lit_ ? kLampOn : juce::Colour (0xff4a3020));
    g.fillEllipse (area.removeFromLeft (14).withSizeKeepingCentre (13, 13).toFloat());
    area.removeFromLeft (10);

    const auto meter = area.withSizeKeepingCentre (area.getWidth(), 10);
    g.setColour (juce::Colour (0xff0c0c0d));
    g.fillRect (meter);
    const auto proportion = juce::jlimit (0.0f, 1.0f, juce::jmap (levelDb_, kMeterFloor, 6.0f, 0.0f, 1.0f));
    g.setColour (levelDb_ > 0.0f ? juce::Colour (0xffd8432b) : kLampOn);
    g.fillRect (meter.withWidth (juce::roundToInt (static_cast<float> (meter.getWidth()) * proportion)));
}

void PluginEditor::Cabinet::paint (juce::Graphics& g)
{
    g.setColour (kLegend);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.drawText (juce::String (JucePlugin_Name).toUpperCase(), kMargin + 4, 0, 500, kHeaderHeight, juce::Justification::centredLeft);
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (p), status_ (p.engine()),
      keyboardView_ (p.keyboard(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lookAndFeel_);
    auto& state = p.hostParameters();
    rows_.resize (3);

    const auto add = [&] (std::size_t row, const juce::String& title, int columns, const ModulePanel::Items& items)
    {
        rows_[row].push_back (std::make_unique<ModulePanel> (state, title, columns, items));
        cabinet_.addAndMakeVisible (*rows_[row].back());
    };

    for (std::size_t n = 0; n < kNumVcos; ++n)
    {
        const auto id = [n] (VcoParam q) { return vcoParam (n, q); };
        ModulePanel::Items items {
            { id (VcoParam::range), "RANGE" },       { id (VcoParam::semitone), "SEMITONE" }, { id (VcoParam::fine), "FINE" },
            { id (VcoParam::waveform), "WAVEFORM" }, { id (VcoParam::pulseWidth), "WIDTH" },
            { id (VcoParam::fmExp), "EXP FM" },      { id (VcoParam::fmLin), "LIN FM" },      { id (VcoParam::pwmOsc), "PWM OSC" },
            { id (VcoParam::pwmEnv), "PWM ENV 3" },  { id (VcoParam::pitchEnv), "PITCH ENV 3" },
            { id (VcoParam::keyboard), "KEYBOARD" }, { id (VcoParam::phase), "RESET PHASE" } };
        constexpr const char* modulators[] { "VCO 3", "VCO 3", "VCO 4", "NOISE" };
        constexpr const char* syncNames[] { "SYNC TO 3", "SYNC TO 1", "SYNC TO 4" };
        if (n < 3)
            items.emplace_back (static_cast<ParamId> (indexOf (ParamId::vco1Sync) + n), syncNames[n]);
        add (0, "VCO " + juce::String (n + 1) + "   (FM: " + modulators[n] + ")", 5, items);
    }

    add (1, "NOISE", 1, { { ParamId::noiseType, "COLOUR" }, { ParamId::noiseLowPass, "LOW PASS" }, { ParamId::noiseHighPass, "HIGH PASS" } });
    add (1, "MIXER", 4, { { vcoParam (0, VcoParam::level), "VCO 1" }, { vcoParam (1, VcoParam::level), "VCO 2" },
                          { vcoParam (2, VcoParam::level), "VCO 3" }, { vcoParam (3, VcoParam::level), "VCO 4" },
                          { ParamId::noiseLevel, "NOISE" }, { ParamId::ringLevel, "RING 1 x 2" }, { ParamId::externalLevel, "EXTERNAL" },
                          { ParamId::feedback, "FEEDBACK" }, { ParamId::saturation, "SATURATION" }, { ParamId::mixerRouting, "ROUTING" } });
    add (1, "904 FILTER", 4, { { ParamId::filterMode, "MODE" }, { ParamId::filterCutoff, "CUTOFF" }, { ParamId::filterResonance, "RESONANCE" },
                               { ParamId::filterDrive, "DRIVE" }, { ParamId::filterEnv, "ENV 2" }, { ParamId::filterTrack, "KEY TRACK" },
                               { ParamId::filterWidth, "WIDTH (904C)" }, { ParamId::filterBass, "BASS" }, { ParamId::filterFmOsc, "FM VCO 3" },
                               { ParamId::filterFmNoise, "FM NOISE" }, { ParamId::filterGain, "OUTPUT" }, { ParamId::oversampling, "OVERSAMPL." } });
    add (1, "MULTIMODE", 2, { { ParamId::multiMode, "TYPE" }, { ParamId::multiCutoff, "CUTOFF" }, { ParamId::multiResonance, "RESONANCE" },
                              { ParamId::multiTrack, "KEY TRACK" }, { ParamId::multiEnv, "ENV 4" } });

    ModulePanel::Items bank { { ParamId::bankSwitch, "BANK" }, { ParamId::bankMix, "MIX" } };
    constexpr const char* bands[] { "LOW", "125", "175", "250", "350", "500", "700", "1000", "1400", "2000", "2800", "4000", "5600", "HIGH" };
    for (std::size_t b = 0; b < kNumBankBands; ++b)
        bank.emplace_back (bankParam (b), bands[b]);
    add (1, "914 FIXED FILTER BANK", 6, bank);

    constexpr const char* targets[] { "AMPLIFIER", "904 FILTER", "OSCILLATORS", "MULTIMODE" };
    for (std::size_t n = 0; n < kNumEnvelopes; ++n)
    {
        const auto id = [n] (EnvParam q) { return envParam (n, q); };
        add (2, "ENVELOPE " + juce::String (n + 1) + "   " + targets[n], 3,
             { { id (EnvParam::attack), "ATTACK" }, { id (EnvParam::decay), "DECAY" }, { id (EnvParam::sustain), "SUSTAIN" },
               { id (EnvParam::release), "RELEASE" }, { id (EnvParam::velocity), "VELOCITY" }, { id (EnvParam::type), "TYPE" },
               { id (EnvParam::trigger), "TRIGGER" }, { id (EnvParam::curve), "CURVE" } });
    }
    add (2, "KEYBOARD AND CHARACTER", 2, { { ParamId::glideTime, "GLIDE" }, { ParamId::pitchBendRange, "BEND RANGE" }, { ParamId::keyReset, "KEY RESET" },
                                           { ParamId::analogAmount, "ANALOG" }, { ParamId::analogJitter, "JITTER" }, { ParamId::masterTune, "TUNE" } });
    add (2, "AMPLIFIER", 1, { { ParamId::masterLevel, "VOLUME" }, { ParamId::ampResponse, "RESPONSE" }, { ParamId::ampModulation, "AM VCO 3" } });

    keyboardView_.setAvailableRange (24, 96);
    keyboardView_.setOctaveForMiddleC (4);
    keyboardView_.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, kTerracotta.withAlpha (0.7f));
    cabinet_.addAndMakeVisible (keyboardView_);
    cabinet_.addAndMakeVisible (status_);
    addAndMakeVisible (cabinet_);

    cabinet_.setSize (kWidth, kHeight);
    status_.setBounds (kWidth - 220 - kMargin, 0, 220, kHeaderHeight);
    keyboardView_.setBounds (kMargin, kHeight - kKeyboardHeight - kMargin, kWidth - 2 * kMargin, kKeyboardHeight);
    keyboardView_.setKeyWidth (static_cast<float> (kWidth - 2 * kMargin) / 43.0f);

    // Each row fills the cabinet; panels share it in proportion to their knob columns.
    for (std::size_t r = 0; r < rows_.size(); ++r)
    {
        int total = 0, used = 0;
        for (const auto& panel : rows_[r])
            total += panel->columns();
        const auto usable = kWidth - 2 * kMargin - kGap * (static_cast<int> (rows_[r].size()) - 1);
        int x = kMargin;
        for (const auto& panel : rows_[r])
        {
            const auto left = usable * used / total;
            used += panel->columns();
            const auto width = usable * used / total - left;
            panel->setBounds (x, kHeaderHeight + static_cast<int> (r) * (kRowHeight + kGap), width, kRowHeight);
            x += width + kGap;
        }
    }

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kWidth) / kHeight);
    setResizeLimits (kWidth * 6 / 10, kHeight * 6 / 10, kWidth * 2, kHeight * 2);
    setSize (kWidth * 85 / 100, kHeight * 85 / 100);
}

PluginEditor::~PluginEditor()
{
    setLookAndFeel (nullptr);
}

void PluginEditor::paint (juce::Graphics& g)
{
    g.fillAll (kCabinet);
}

void PluginEditor::resized()
{
    cabinet_.setTransform (juce::AffineTransform::scale (static_cast<float> (getWidth()) / static_cast<float> (kWidth)));
}

} // namespace mm
