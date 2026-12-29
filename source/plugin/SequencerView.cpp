#include "SequencerView.h"

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff8a8d91 };
    const juce::Colour kAccent { 0xffc4694a };
    const juce::Colour kLamp   { 0xffff9a3c };

    constexpr int kPanelHeight = 104, kToolHeight = 30, kGap = 6;

    constexpr std::array<const char*, 11> kLaneNames { "ON", "PITCH", "GATE", "VELOCITY", "CHANCE", "RATCHET", "GLIDE", "SKIP", "LANE A", "LANE B", "CUTOFF" };
    constexpr std::array<int, 11> kLaneShares { 26, 200, 68, 68, 62, 42, 26, 26, 68, 68, 68 };

    constexpr bool isSwitch (int lane) noexcept { return lane == 0 || lane == 6 || lane == 7; }
    constexpr bool isBipolar (int lane) noexcept { return lane == 1 || lane >= 8; }

    juce::String percent (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }
}

std::optional<Pattern> SequencerView::clipboard_;

//==============================================================================
void StepGridView::show (const Pattern& p)
{
    if (! (p == pattern_))
    {
        pattern_ = p;
        repaint();
    }
}

void StepGridView::setPlaying (int step)
{
    if (step != playing_)
    {
        playing_ = step;
        repaint();
    }
}

juce::Rectangle<int> StepGridView::laneArea (Lane lane) const
{
    int total = 0, before = 0;
    for (std::size_t i = 0; i < kLaneShares.size(); ++i)
    {
        before += i < static_cast<std::size_t> (lane) ? kLaneShares[i] : 0;
        total += kLaneShares[i];
    }
    const auto top = getHeight() * before / total;
    return { kLabelWidth, top, getWidth() - kLabelWidth, getHeight() * (before + kLaneShares[static_cast<std::size_t> (lane)]) / total - top - 3 };
}

juce::Rectangle<float> StepGridView::cell (Lane lane, std::size_t step) const
{
    const auto area  = laneArea (lane).toFloat();
    const auto width = area.getWidth() / static_cast<float> (Pattern::kMaxSteps);
    // A little air after every fourth step makes the beats readable.
    return { area.getX() + static_cast<float> (step) * width + 1.0f, area.getY(), width - (step % 4 == 3 ? 4.0f : 2.0f), area.getHeight() };
}

std::optional<StepGridView::Place> StepGridView::placeAt (juce::Point<int> p) const
{
    for (int i = 0; i < numLanes; ++i)
    {
        const auto lane = static_cast<Lane> (i);
        const auto area = laneArea (lane);
        if (p.y >= area.getY() && p.y < area.getBottom() + 3 && p.x >= area.getX())
        {
            const auto step = juce::jlimit (0, static_cast<int> (Pattern::kMaxSteps) - 1, (p.x - area.getX()) * static_cast<int> (Pattern::kMaxSteps) / juce::jmax (1, area.getWidth()));
            const auto height = juce::jlimit (0.0f, 1.0f, 1.0f - static_cast<float> (p.y - area.getY()) / static_cast<float> (juce::jmax (1, area.getHeight() - 1)));
            return Place { lane, static_cast<std::size_t> (step), height };
        }
    }
    return std::nullopt;
}

void StepGridView::paint (juce::Graphics& g)
{
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    for (int i = 0; i < numLanes; ++i)
    {
        const auto lane = static_cast<Lane> (i);
        const auto area = laneArea (lane);
        g.setColour (kText);
        g.drawText (kLaneNames[static_cast<std::size_t> (i)], 4, area.getY(), kLabelWidth - 10, area.getHeight(), juce::Justification::centredLeft);

        for (std::size_t s = 0; s < Pattern::kMaxSteps; ++s)
        {
            const auto& step   = pattern_.steps[s];
            const auto box     = cell (lane, s);
            const bool inside  = static_cast<int> (s) < pattern_.length;
            const bool playing = static_cast<int> (s) == playing_;
            const bool sounds  = inside && step.on && ! step.skip;

            g.setColour (playing ? juce::Colour (0xff4a4038) : (s / 4) % 2 == 0 ? juce::Colour (0xff2b2e31) : juce::Colour (0xff232528));
            if (! inside)
                g.setColour (juce::Colour (0xff1a1b1d));
            g.fillRect (box);

            const auto colour = playing ? kLamp : (sounds ? kAccent : kDim.withAlpha (0.55f)).withMultipliedAlpha (inside ? 1.0f : 0.3f);
            const auto bar    = [&] (float value) // 0..1 from the bottom, or -1..1 around the middle
            {
                g.setColour (colour);
                if (isBipolar (i))
                {
                    const auto middle = box.getCentreY();
                    const auto end    = middle - value * box.getHeight() * 0.5f;
                    g.fillRect (box.getX(), juce::jmin (middle, end) - 1.0f, box.getWidth(), std::abs (end - middle) + 2.0f);
                }
                else
                {
                    const auto height = juce::jmax (1.5f, value * box.getHeight());
                    g.fillRect (box.withTop (box.getBottom() - height));
                }
            };
            const auto lamp = [&] (bool lit)
            {
                g.setColour (lit ? colour : juce::Colour (0xff3a3d41).withMultipliedAlpha (inside ? 1.0f : 0.4f));
                g.fillRoundedRectangle (box.reduced (2.0f, 4.0f), 2.0f);
            };

            switch (lane)
            {
                case on:          lamp (step.on); break;
                case glide:       lamp (step.glide); break;
                case skip:        lamp (step.skip); break;
                case pitch:       bar (static_cast<float> (step.pitch) / 36.0f); break;
                case gate:        bar (step.gate); break;
                case velocity:    bar (step.velocity); break;
                case probability: bar (step.probability); break;
                case modA:        bar (step.modA); break;
                case modB:        bar (step.modB); break;
                case cutoff:      bar (step.cutoff); break;
                case ratchet:
                    g.setColour (colour);
                    for (int r = 0; r < step.ratchet; ++r)
                    {
                        const auto height = box.getHeight() / 8.0f;
                        g.fillRect (box.getX(), box.getBottom() - static_cast<float> (r + 1) * height + 1.0f, box.getWidth(), height - 1.0f);
                    }
                    break;
                case numLanes: break;
            }
        }

        // Octaves in the pitch lane.
        if (lane == pitch)
        {
            g.setColour (kText.withAlpha (0.10f));
            for (int octave = -2; octave <= 2; ++octave)
                g.fillRect (static_cast<float> (area.getX()), static_cast<float> (area.getCentreY()) - static_cast<float> (octave) * static_cast<float> (area.getHeight()) / 6.0f,
                            static_cast<float> (area.getWidth()), 1.0f);
        }
    }
}

void StepGridView::edit (const Place& p, bool isFirst)
{
    auto& s = pattern_.steps[p.step];
    const auto bipolar = std::abs (p.height - 0.5f) < 0.04f ? 0.0f : 2.0f * p.height - 1.0f; // zero is easy to hit
    switch (p.lane)
    {
        // The first click decides whether dragging switches on or off.
        case on:          drawsOn_ = isFirst ? ! s.on : drawsOn_;       s.on = drawsOn_; break;
        case glide:       drawsOn_ = isFirst ? ! s.glide : drawsOn_;    s.glide = drawsOn_; break;
        case skip:        drawsOn_ = isFirst ? ! s.skip : drawsOn_;     s.skip = drawsOn_; break;
        case pitch:       s.pitch = juce::roundToInt ((2.0f * p.height - 1.0f) * 36.0f); break;
        case gate:        s.gate = p.height; break;
        case velocity:    s.velocity = p.height; break;
        case probability: s.probability = p.height; break;
        case ratchet:     s.ratchet = juce::roundToInt (p.height * 7.0f) + 1; break;
        case modA:        s.modA = bipolar; break;
        case modB:        s.modB = bipolar; break;
        case cutoff:      s.cutoff = bipolar; break;
        case numLanes:    break;
    }
    sanitise (pattern_);
}

void StepGridView::mouseDown (const juce::MouseEvent& e)
{
    dragged_.reset();
    if (const auto place = placeAt (e.getPosition()))
    {
        dragged_    = place->lane;
        lastStep_   = place->step;
        lastHeight_ = place->height;
        edit (*place, true);
        describe (*place);
        repaint();
        if (onChange)
            onChange();
    }
}

void StepGridView::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragged_)
        return;

    // Stay in the lane where the drag began, and fill in the steps that a fast mouse jumps over.
    const auto area = laneArea (*dragged_);
    const auto to   = placeAt ({ juce::jmax (area.getX(), e.x), juce::jlimit (area.getY(), area.getBottom() - 1, e.y) });
    if (! to)
        return;
    const auto from  = static_cast<int> (lastStep_), target = static_cast<int> (to->step);
    const auto count = std::abs (target - from);
    for (int i = count == 0 ? 0 : 1; i <= count; ++i)
    {
        const auto t = count == 0 ? 1.0f : static_cast<float> (i) / static_cast<float> (count);
        edit ({ *dragged_, static_cast<std::size_t> (from + (target > from ? i : -i)), lastHeight_ + t * (to->height - lastHeight_) }, false);
    }
    lastStep_   = to->step;
    lastHeight_ = to->height;
    describe ({ *dragged_, to->step, to->height });
    repaint();
    if (onChange)
        onChange();
}

void StepGridView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto place = placeAt (e.getPosition());
    if (! place || isSwitch (place->lane))
        return;
    const Step fresh;
    auto& s = pattern_.steps[place->step];
    switch (place->lane)
    {
        case pitch:       s.pitch = fresh.pitch; break;
        case gate:        s.gate = fresh.gate; break;
        case velocity:    s.velocity = fresh.velocity; break;
        case probability: s.probability = fresh.probability; break;
        case ratchet:     s.ratchet = fresh.ratchet; break;
        case modA:        s.modA = fresh.modA; break;
        case modB:        s.modB = fresh.modB; break;
        case cutoff:      s.cutoff = fresh.cutoff; break;
        case on:
        case glide:
        case skip:
        case numLanes:    break;
    }
    describe (*place);
    repaint();
    if (onChange)
        onChange();
}

void StepGridView::mouseMove (const juce::MouseEvent& e)
{
    if (const auto place = placeAt (e.getPosition()))
        describe (*place);
}

juce::String StepGridView::valueText (Lane lane, const Step& s) const
{
    switch (lane)
    {
        case on:          return s.on ? "on" : "off";
        case glide:       return s.glide ? "on" : "off";
        case skip:        return s.skip ? "on" : "off";
        case pitch:       return (s.pitch > 0 ? "+" : "") + juce::String (s.pitch) + " semitones";
        case gate:        return s.gate >= 0.995f ? "joined to the next step" : percent (s.gate);
        case velocity:    return percent (s.velocity);
        case probability: return percent (s.probability);
        case ratchet:     return "x " + juce::String (s.ratchet);
        case modA:        return percent (s.modA);
        case modB:        return percent (s.modB);
        case cutoff:      return percent (s.cutoff);
        case numLanes:    break;
    }
    return {};
}

void StepGridView::describe (const Place& p)
{
    if (onDescribe)
        onDescribe ("Step " + juce::String (p.step + 1) + "   " + juce::String (kLaneNames[static_cast<std::size_t> (p.lane)]).toLowerCase() + "   "
                    + valueText (p.lane, pattern_.steps[p.step]));
}

//==============================================================================
SequencerView::SequencerView (PluginProcessor& processor) : processor_ (processor)
{
    setOpaque (true);
    auto& state = processor.hostParameters();
    panels_.push_back (std::make_unique<ModulePanel> (state, "SEQUENCER", 9, 1, ModulePanel::Items {
        { ParamId::seqMode, "MODE" }, { ParamId::seqNotes, "NOTES" }, { ParamId::seqPattern, "PATTERN" }, { ParamId::seqChain, "CHAIN" }, { ParamId::seqRate, "RATE" },
        { ParamId::seqSwing, "SWING" }, { ParamId::seqRoot, "ROOT" }, { ParamId::seqGlide, "GLIDE" }, { ParamId::seqCutoff, "CUTOFF" } }));
    panels_.push_back (std::make_unique<ModulePanel> (state, "ARPEGGIATOR", 8, 1, ModulePanel::Items {
        { ParamId::arpSwitch, "ARP" }, { ParamId::arpMode, "MODE" }, { ParamId::arpOctaves, "OCTAVES" }, { ParamId::arpRate, "RATE" }, { ParamId::arpSwing, "SWING" },
        { ParamId::arpGate, "GATE" }, { ParamId::arpHold, "HOLD" }, { ParamId::arpRetrigger, "RETRIGGER" } }));
    panels_.push_back (std::make_unique<ModulePanel> (state, "CLOCK", 3, 1, ModulePanel::Items {
        { ParamId::clockSource, "SOURCE" }, { ParamId::tempo, "TEMPO" }, { ParamId::midiOutput, "MIDI OUT" } }));
    for (auto& panel : panels_)
        addAndMakeVisible (*panel);

    for (std::size_t i = 0; i < patternButtons_.size(); ++i)
    {
        auto& button = patternButtons_[i];
        button.setButtonText (juce::String::charToString (static_cast<juce::juce_wchar> ('A' + i)));
        button.setColour (juce::TextButton::buttonOnColourId, kAccent);
        button.onClick = [this, i] { choosePattern (i); };
        addAndMakeVisible (button);
    }

    for (const auto steps : { 4, 8, 12, 16, 24, 32, 48, 64 })
        length_.addItem (juce::String (steps) + " steps", steps);
    length_.onChange = [this]
    {
        auto p   = grid_.pattern();
        p.length = length_.getSelectedId();
        store (p);
    };

    copy_.onClick  = [this] { clipboard_ = grid_.pattern(); paste_.setEnabled (true); };
    paste_.onClick = [this] { if (clipboard_) store (*clipboard_); };
    clear_.onClick = [this] { Pattern p; p.length = grid_.pattern().length; store (p); };
    left_.onClick  = [this] { auto p = grid_.pattern(); rotate (p, -1); store (p); };
    right_.onClick = [this] { auto p = grid_.pattern(); rotate (p, 1); store (p); };
    random_.onClick = [this] { showRandomMenu(); };
    save_.onClick   = [this] { save(); };
    load_.onClick   = [this] { load(); };
    paste_.setEnabled (clipboard_.has_value());

    chainLabel_.setColour (juce::Label::textColourId, kText);
    chainLabel_.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    chain_.setTextToShowWhenEmpty ("A A B C", kDim);
    chain_.setInputRestrictions (32, "ABCDEFGHabcdefgh ");
    const auto takeChain = [this]
    {
        auto s = processor_.engine().sequence();
        const auto before = chainToText (s);
        chainFromText (chain_.getText().toStdString(), s);
        if (chainToText (s) != before)
            processor_.editSequence (s);
        refresh();
    };
    chain_.onReturnKey = takeChain;
    chain_.onFocusLost = takeChain;

    info_.setColour (juce::Label::textColourId, kLamp);
    info_.setJustificationType (juce::Justification::centredRight);
    info_.setMinimumHorizontalScale (0.8f);
    grid_.onChange   = [this] { store (grid_.pattern()); };
    grid_.onDescribe = [this] (const juce::String& text) { info_.setText (text, juce::dontSendNotification); };

    for (auto* c : std::initializer_list<juce::Component*> { &length_, &copy_, &paste_, &clear_, &random_, &left_, &right_, &save_, &load_, &chainLabel_, &chain_, &info_, &grid_ })
        addAndMakeVisible (c);

    processor_.patchChanges().addChangeListener (this);
    if (const auto* chosen = state.getRawParameterValue (toJuce (specFor (ParamId::seqPattern).id)))
        edited_ = static_cast<std::size_t> (chosen->load());
    refresh();
    startTimerHz (30);
}

SequencerView::~SequencerView()
{
    processor_.patchChanges().removeChangeListener (this);
}

void SequencerView::choosePattern (std::size_t index)
{
    edited_ = index;
    if (auto* p = processor_.hostParameters().getParameter (toJuce (specFor (ParamId::seqPattern).id)))
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (index)));
    refresh();
}

void SequencerView::store (const Pattern& p)
{
    auto s = processor_.engine().sequence();
    s.patterns[edited_] = p;
    processor_.editSequence (s);
    refresh();
}

void SequencerView::refresh()
{
    const auto s = processor_.engine().sequence();
    grid_.show (s.patterns[edited_]);
    length_.setSelectedId (s.patterns[edited_].length, juce::dontSendNotification);
    if (length_.getSelectedId() == 0)
        length_.setText (juce::String (s.patterns[edited_].length) + " steps", juce::dontSendNotification);
    for (std::size_t i = 0; i < patternButtons_.size(); ++i)
        patternButtons_[i].setToggleState (i == edited_, juce::dontSendNotification);
    if (! chain_.hasKeyboardFocus (true))
        chain_.setText (chainToText (s), juce::dontSendNotification);
}

void SequencerView::timerCallback()
{
    const auto position = processor_.engine().sequencerPosition();
    const auto steps    = static_cast<int> (Pattern::kMaxSteps);
    grid_.setPlaying (position >= 0 && position / steps == static_cast<int> (edited_) ? position % steps : -1);
    for (std::size_t i = 0; i < patternButtons_.size(); ++i)
        patternButtons_[i].setColour (juce::TextButton::textColourOffId, position >= 0 && position / steps == static_cast<int> (i) ? kLamp : kText);
}

void SequencerView::showRandomMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Notes, rhythm and dynamics");
    menu.addItem (2, "Notes only");
    menu.addItem (3, "Rhythm only");
    menu.addItem (4, "Dynamics only");
    menu.addItem (5, "Modulation lanes only");
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (random_), [safe = juce::Component::SafePointer<SequencerView> (this)] (int choice)
    {
        if (safe == nullptr || choice == 0)
            return;
        auto p = safe->grid_.pattern();
        randomise (p, static_cast<std::uint64_t> (juce::Random::getSystemRandom().nextInt64()),
                   { choice <= 2, choice == 1 || choice == 3, choice == 1 || choice == 4, choice == 5 });
        safe->store (p);
    });
}

void SequencerView::save()
{
    chooser_ = std::make_unique<juce::FileChooser> ("Save pattern", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Pattern.mmpattern"), "*.mmpattern");
    chooser_->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                           [safe = juce::Component::SafePointer<SequencerView> (this), text = toText (grid_.pattern())] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (safe == nullptr || file == juce::File())
            return;
        const bool done = file.withFileExtension ("mmpattern").replaceWithText (juce::String (text));
        safe->info_.setText (done ? "Saved " + file.getFileNameWithoutExtension() : "Could not write " + file.getFullPathName(), juce::dontSendNotification);
    });
}

void SequencerView::load()
{
    chooser_ = std::make_unique<juce::FileChooser> ("Load pattern", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mmpattern");
    chooser_->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                           [safe = juce::Component::SafePointer<SequencerView> (this)] (const juce::FileChooser& chooser)
    {
        const auto file = chooser.getResult();
        if (safe == nullptr || file == juce::File())
            return;
        Pattern p;
        std::vector<std::string> problems;
        if (file.getSize() < 100000 && fromText (file.loadFileAsString().toStdString(), p, problems))
        {
            safe->store (p);
            safe->info_.setText ("Loaded " + file.getFileNameWithoutExtension(), juce::dontSendNotification);
        }
        else
        {
            safe->info_.setText (file.getFileName() + " is not a pattern", juce::dontSendNotification);
        }
    });
}

void SequencerView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17181a));
}

void SequencerView::resized()
{
    auto area = getLocalBounds();
    auto top  = area.removeFromTop (kPanelHeight);
    int total = 0, used = 0;
    for (const auto& panel : panels_)
        total += panel->columns();
    const auto usable = top.getWidth() - kGap * (static_cast<int> (panels_.size()) - 1);
    int x = 0;
    for (const auto& panel : panels_)
    {
        const auto left = usable * used / total;
        used += panel->columns();
        const auto width = usable * used / total - left;
        panel->setBounds (x, 0, width, kPanelHeight);
        x += width + kGap;
    }

    area.removeFromTop (kGap);
    auto tools = area.removeFromTop (kToolHeight).reduced (0, 2);
    const auto place = [&tools] (juce::Component& c, int width, int gap = 4) { c.setBounds (tools.removeFromLeft (width)); tools.removeFromLeft (gap); };
    for (auto& button : patternButtons_)
        place (button, 30, 2);
    tools.removeFromLeft (10);
    place (length_, 100, 10);
    place (copy_, 60);
    place (paste_, 60);
    place (clear_, 60);
    place (random_, 90);
    place (left_, 28, 2);
    place (right_, 28, 10);
    place (save_, 54);
    place (load_, 54, 12);
    place (chainLabel_, 50, 0);
    place (chain_, 170, 10);
    info_.setBounds (tools);

    area.removeFromTop (kGap);
    grid_.setBounds (area);
}

} // namespace mm
