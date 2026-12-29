#include "PluginEditor.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    const juce::Colour kCabinet    { 0xff17181a };
    const juce::Colour kLegend     { 0xffe4e2dc };
    const juce::Colour kTerracotta { 0xffc4694a };
    const juce::Colour kLampOn     { 0xffff9a3c };

    constexpr float kMeterFloor = -60.0f;

    // Design size; the window scales it.
    constexpr int kWidth = 1420, kHeaderHeight = 42, kRowHeight = 252, kLowRowHeight = 104,
                  kKeyboardHeight = 72, kMargin = 10, kGap = 6;
    constexpr int kHeight = kHeaderHeight + 3 * (kRowHeight + kGap) + kLowRowHeight + kGap + kKeyboardHeight + kMargin;
}

StatusDisplay::StatusDisplay (PluginProcessor& processor) : processor_ (processor) { startTimerHz (30); }

void StatusDisplay::timerCallback()
{
    const auto peakDb = static_cast<float> (gainToDecibels (static_cast<double> (processor_.engine().takePeak()), static_cast<double> (kMeterFloor)));
    const auto level  = juce::jmax (peakDb, levelDb_ - 1.2f, kMeterFloor); // fast rise, slow fall
    const auto lit    = processor_.engine().isGateOpen();
    const auto voices = processor_.engine().activeVoices();

    processor_.keyboard().mirror();

    if (! juce::approximatelyEqual (level, levelDb_) || lit != lit_ || voices != voices_)
    {
        levelDb_ = level;
        lit_     = lit;
        voices_  = voices;
        repaint();
    }
}

void StatusDisplay::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    for (int i = 0; i < static_cast<int> (kMaxVoices); ++i)
    {
        g.setColour (((voices_ >> i) & 1u) != 0 ? kLampOn : juce::Colour (0xff3a2a20));
        g.fillRect (area.removeFromLeft (10).withSizeKeepingCentre (7, 7));
    }
    area.removeFromLeft (14);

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
    : AudioProcessorEditor (p), status_ (p), modulationView_ (p.hostParameters()), sequencerView_ (p), effectsView_ (p.hostParameters()), cabinetView_ (p), scopeView_ (p), presetView_ (p),
      presetStrip_ (p, [this] { return presetView_.shownIds(); }),
      keyboardView_ (p.keyboard().state(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lookAndFeel_);
    auto& state = p.hostParameters();
    rows_.resize (4);

    const auto add = [&] (std::size_t row, const juce::String& title, int columns, const ModulePanel::Items& items)
    {
        rows_[row].push_back (std::make_unique<ModulePanel> (state, title, columns, row == 3 ? 1 : 3, items));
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
    add (2, "CHARACTER", 1, { { ParamId::analogAmount, "ANALOG" }, { ParamId::analogJitter, "JITTER" }, { ParamId::keyReset, "KEY RESET" } });
    add (2, "AMPLIFIER", 1, { { ParamId::ampResponse, "RESPONSE" }, { ParamId::ampModulation, "AM VCO 3" } });
    add (2, "MASTER", 1, { { ParamId::masterLevel, "VOLUME" }, { ParamId::masterTune, "TUNE" }, { ParamId::tempo, "TEMPO" } });

    add (3, "VOICES", 7, { { ParamId::voiceMode, "MODE" }, { ParamId::polyVoices, "POLYPHONY" }, { ParamId::polyAllocation, "ALLOCATION" },
                           { ParamId::monoPriority, "MONO PRIO" }, { ParamId::unisonVoices, "UNISON" }, { ParamId::unisonDetune, "DETUNE" },
                           { ParamId::unisonSpread, "SPREAD" } });
    add (3, "GLIDE", 3, { { ParamId::glideTime, "TIME" }, { ParamId::glideType, "TYPE" }, { ParamId::glideMode, "WHEN" } });
    add (3, "EXPRESSION", 8, { { ParamId::pitchBendRange, "BEND RANGE" }, { ParamId::wheelVibrato, "WHEEL VIB" }, { ParamId::wheelCutoff, "WHEEL CUT" },
                               { ParamId::pressureVibrato, "PRESS VIB" }, { ParamId::pressureCutoff, "PRESS CUT" },
                               { ParamId::timbreCutoff, "TIMBRE CUT" }, { ParamId::mpeSwitch, "MPE" }, { ParamId::mpeBendRange, "MPE RANGE" } });

    keyboardView_.setAvailableRange (24, 96);
    keyboardView_.setOctaveForMiddleC (4);
    keyboardView_.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, kTerracotta.withAlpha (0.7f));
    cabinet_.addAndMakeVisible (keyboardView_);
    cabinet_.addAndMakeVisible (status_);
    cabinet_.addChildComponent (modulationView_);
    cabinet_.addChildComponent (sequencerView_);
    cabinet_.addChildComponent (effectsView_);
    cabinet_.addChildComponent (cabinetView_);
    cabinet_.addChildComponent (scopeView_);
    cabinet_.addChildComponent (presetView_);
    cabinet_.addAndMakeVisible (presetStrip_);
    presetStrip_.onOpen = [this] { showPresets_.setToggleState (true, juce::sendNotificationSync); };

    // Seven pages, one of them always chosen. The panel lies underneath the others.
    for (auto* button : { &showPanel_, &showCabinet_, &showPresets_, &showModulation_, &showSequencer_, &showEffects_, &showScope_ })
    {
        button->setClickingTogglesState (true);
        button->setRadioGroupId (1);
        button->setColour (juce::TextButton::buttonOnColourId, kTerracotta);
        button->onClick = [this, button, &p]
        {
            if (button->getToggleState())
                p.viewState.page = pageNumber (*button);
            presetView_.setVisible (showPresets_.getToggleState());
            modulationView_.setVisible (showModulation_.getToggleState());
            sequencerView_.setVisible (showSequencer_.getToggleState());
            effectsView_.setVisible (showEffects_.getToggleState());
            cabinetView_.setVisible (showCabinet_.getToggleState());
            scopeView_.setVisible (showScope_.getToggleState());
        };
        cabinet_.addAndMakeVisible (*button);
    }
    addAndMakeVisible (cabinet_);

    cabinet_.setSize (kWidth, kHeight);
    presetStrip_.setBounds (180, 9, 250, kHeaderHeight - 18);
    int buttonX = 440;
    for (auto* button : { &showPanel_, &showCabinet_, &showPresets_, &showModulation_, &showSequencer_, &showEffects_, &showScope_ })
    {
        button->setBounds (buttonX, 9, 82, kHeaderHeight - 18);
        buttonX += 85;
    }
    for (auto* page : std::initializer_list<juce::Component*> { &presetView_, &modulationView_, &sequencerView_, &effectsView_, &cabinetView_, &scopeView_ })
        page->setBounds (kMargin, kHeaderHeight, kWidth - 2 * kMargin, 3 * (kRowHeight + kGap) + kLowRowHeight);
    status_.setBounds (kWidth - 370 - kMargin, 0, 370, kHeaderHeight);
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
            panel->setBounds (x, kHeaderHeight + static_cast<int> (r) * (kRowHeight + kGap), width, r == 3 ? kLowRowHeight : kRowHeight);
            x += width + kGap;
        }
    }

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (static_cast<double> (kWidth) / kHeight);
    setResizeLimits (kWidth * 55 / 100, kHeight * 55 / 100, kWidth * 2, kHeight * 2);
    setSize (kWidth * 80 / 100, kHeight * 80 / 100);

    // Where the user was when the window was closed. Last, because the cabinet fits itself into its space.
    for (auto* button : { &showPanel_, &showCabinet_, &showPresets_, &showModulation_, &showSequencer_, &showEffects_, &showScope_ })
        if (pageNumber (*button) == p.viewState.page)
            button->setToggleState (true, juce::sendNotificationSync);
}

int PluginEditor::pageNumber (const juce::TextButton& button) const
{
    const std::array<const juce::TextButton*, 7> pages { &showPanel_, &showCabinet_, &showPresets_, &showModulation_, &showSequencer_, &showEffects_, &showScope_ };
    return static_cast<int> (std::find (pages.begin(), pages.end(), &button) - pages.begin());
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
