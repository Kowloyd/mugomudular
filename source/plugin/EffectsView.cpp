#include "EffectsView.h"

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff8a8d91 };
    const juce::Colour kAccent { 0xffc4694a };
    const juce::Colour kLamp   { 0xffff9a3c };

    constexpr int kChainHeight = 78, kGap = 6, kEndWidth = 74, kArrow = 16;

    constexpr std::array<ParamId, kNumEffects> kSwitches
        { ParamId::satSwitch, ParamId::distSwitch, ParamId::crushSwitch, ParamId::phaserSwitch, ParamId::flangerSwitch, ParamId::chorusSwitch, ParamId::delaySwitch, ParamId::reverbSwitch, ParamId::stereoSwitch };
}

EffectChain::EffectChain (juce::AudioProcessorValueTreeState& state) : state_ (state)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        values_[i] = state.getRawParameterValue (toJuce (kParameters[i].id));
    setTooltip ("Click to switch on or off, drag to change the order");
    timerCallback();
    startTimerHz (15);
}

EffectsRack::Order EffectChain::order() const
{
    std::array<float, kNumParams> values {};
    for (std::size_t place = 0; place < kNumEffects; ++place)
        values[indexOf (fxPlaceParam (place))] = values_[indexOf (fxPlaceParam (place))]->load();
    return EffectsRack::orderFrom (values);
}

bool EffectChain::isOn (std::size_t unit) const { return values_[indexOf (kSwitches[unit])]->load() >= 0.5f; }

void EffectChain::timerCallback()
{
    const auto now = order();
    std::array<bool, kNumEffects + 1> lit {};
    for (std::size_t unit = 0; unit < kNumEffects; ++unit)
        lit[unit] = isOn (unit);
    lit.back() = values_[indexOf (ParamId::fxSwitch)]->load() >= 0.5f;
    if (now != shown_ || lit != lit_)
    {
        shown_ = now;
        lit_   = lit;
        repaint();
    }
}

juce::Rectangle<int> EffectChain::tile (std::size_t place) const
{
    const auto area  = getLocalBounds().reduced (kEndWidth, 0);
    const auto count = static_cast<int> (kNumEffects), i = static_cast<int> (place);
    const auto left = area.getX() + area.getWidth() * i / count, right = area.getX() + area.getWidth() * (i + 1) / count;
    return juce::Rectangle<int> (left, 0, right - left, getHeight()).withTrimmedLeft (kArrow).reduced (0, 10);
}

std::optional<std::size_t> EffectChain::placeAt (juce::Point<int> p) const
{
    for (std::size_t place = 0; place < kNumEffects; ++place)
        if (tile (place).expanded (kArrow / 2, 10).contains (p))
            return place;
    return std::nullopt;
}

void EffectChain::paint (juce::Graphics& g)
{
    const auto middle = static_cast<float> (getHeight()) * 0.5f;
    g.setColour (kDim);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText ("VOICES", 0, 0, kEndWidth - 4, getHeight(), juce::Justification::centredLeft);
    g.drawText ("OUTPUT", getWidth() - kEndWidth + 14, 0, kEndWidth - 14, getHeight(), juce::Justification::centredRight);

    for (std::size_t place = 0; place <= kNumEffects; ++place)
    {
        const auto x = static_cast<float> (place < kNumEffects ? tile (place).getX() - 3 : tile (kNumEffects - 1).getRight() + kArrow - 3);
        g.drawArrow ({ x - 11.0f, middle, x, middle }, 1.4f, 6.0f, 6.0f);
    }

    const auto draw = [&] (std::size_t unit, juce::Rectangle<float> box, bool isLifted)
    {
        const bool on = lit_[unit] && lit_.back();
        g.setColour (juce::Colour (on ? 0xff3a3330 : 0xff25272a).withAlpha (isLifted ? 0.9f : 1.0f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (isLifted ? kLamp : on ? kAccent : juce::Colour (0xff4a4d51));
        g.drawRoundedRectangle (box.reduced (0.7f), 5.0f, 1.4f);
        g.setColour (on ? kLamp : juce::Colour (0xff4a3020));
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ box.getCentreX(), box.getY() + 15.0f }));
        g.setColour (on ? kText : kDim);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawFittedText (toJuce (specFor (fxPlaceParam (0)).choices[unit]).toUpperCase(), box.toNearestInt().withTrimmedTop (22).reduced (4, 2), juce::Justification::centred, 1);
    };
    for (std::size_t place = 0; place < kNumEffects; ++place)
        if (! (hasMoved_ && dragged_ == place))
            draw (shown_[place], tile (place).toFloat(), false);
    if (hasMoved_ && dragged_)
    {
        const auto box = tile (*dragged_);
        draw (shown_[*dragged_], box.withX (juce::jlimit (0, getWidth() - box.getWidth(), dragX_ - box.getWidth() / 2)).toFloat(), true);
        if (const auto over = placeAt ({ dragX_, getHeight() / 2 }))
        {
            g.setColour (kLamp);
            const auto target = tile (*over);
            g.fillRect (*over > *dragged_ ? target.getRight() + 2 : target.getX() - 5, target.getY(), 3, target.getHeight());
        }
    }
}

void EffectChain::mouseDown (const juce::MouseEvent& e)
{
    dragged_  = placeAt (e.getPosition());
    hasMoved_ = false;
}

void EffectChain::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged_ && e.getDistanceFromDragStart() > 6)
    {
        hasMoved_ = true;
        dragX_    = e.x;
        repaint();
    }
}

void EffectChain::change (ParamId id, float value)
{
    auto* const p         = state_.getParameter (toJuce (specFor (id).id));
    const auto normalised = p->convertTo0to1 (value);
    if (juce::approximatelyEqual (p->getValue(), normalised))
        return;
    p->beginChangeGesture();
    p->setValueNotifyingHost (normalised);
    p->endChangeGesture();
}

void EffectChain::mouseUp (const juce::MouseEvent& e)
{
    const auto from = dragged_;
    const bool moved = hasMoved_;
    dragged_.reset();
    hasMoved_ = false;
    if (from && ! moved)
        change (kSwitches[shown_[*from]], isOn (shown_[*from]) ? 0.0f : 1.0f);
    else if (from)
        if (const auto to = placeAt ({ e.x, getHeight() / 2 }); to && *to != *from)
        {
            auto next       = order();
            const auto unit = next[*from];
            if (*to > *from)
                std::move (next.begin() + static_cast<std::ptrdiff_t> (*from) + 1, next.begin() + static_cast<std::ptrdiff_t> (*to) + 1, next.begin() + static_cast<std::ptrdiff_t> (*from));
            else
                std::move_backward (next.begin() + static_cast<std::ptrdiff_t> (*to), next.begin() + static_cast<std::ptrdiff_t> (*from), next.begin() + static_cast<std::ptrdiff_t> (*from) + 1);
            next[*to] = unit;
            for (std::size_t place = 0; place < kNumEffects; ++place)
                change (fxPlaceParam (place), static_cast<float> (next[place]));
        }
    timerCallback();
    repaint();
}

//==============================================================================
EffectsView::EffectsView (juce::AudioProcessorValueTreeState& state) : chain_ (state)
{
    setOpaque (true);
    addAndMakeVisible (chain_);

    const auto add = [&] (std::size_t row, std::optional<std::size_t> unit, const char* title, const ModulePanel::Items& items)
    {
        rows_[row].push_back (std::make_unique<ModulePanel> (state, title, static_cast<int> (items.size()), 1, items));
        addAndMakeVisible (*rows_[row].back());
        if (unit)
            units_.emplace_back (rows_[row].back().get(), *unit);
    };
    add (0, 0, "SATURATION", { { ParamId::satSwitch, "ON" }, { ParamId::satType, "TYPE" }, { ParamId::satDrive, "DRIVE" }, { ParamId::satOutput, "OUTPUT" }, { ParamId::satMix, "MIX" } });
    add (0, 1, "DISTORTION", { { ParamId::distSwitch, "ON" }, { ParamId::distType, "TYPE" }, { ParamId::distDrive, "DRIVE" }, { ParamId::distTone, "TONE" }, { ParamId::distOutput, "OUTPUT" }, { ParamId::distMix, "MIX" } });
    add (0, 2, "BITCRUSHER", { { ParamId::crushSwitch, "ON" }, { ParamId::crushBits, "BITS" }, { ParamId::crushRate, "RATE" }, { ParamId::crushMix, "MIX" } });
    add (1, 3, "PHASER", { { ParamId::phaserSwitch, "ON" }, { ParamId::phaserStages, "STAGES" }, { ParamId::phaserRate, "RATE" }, { ParamId::phaserDepth, "DEPTH" }, { ParamId::phaserCentre, "CENTRE" },
                           { ParamId::phaserFeedback, "FEEDBACK" }, { ParamId::phaserSpread, "SPREAD" }, { ParamId::phaserMix, "MIX" } });
    add (1, 4, "FLANGER", { { ParamId::flangerSwitch, "ON" }, { ParamId::flangerRate, "RATE" }, { ParamId::flangerDepth, "DEPTH" }, { ParamId::flangerDelay, "DELAY" },
                            { ParamId::flangerFeedback, "FEEDBACK" }, { ParamId::flangerSpread, "SPREAD" }, { ParamId::flangerMix, "MIX" } });
    add (2, 5, "CHORUS", { { ParamId::chorusSwitch, "ON" }, { ParamId::chorusRate, "RATE" }, { ParamId::chorusDepth, "DEPTH" }, { ParamId::chorusDelay, "DELAY" }, { ParamId::chorusMix, "MIX" } });
    add (2, 8, "STEREO FIELD", { { ParamId::stereoSwitch, "ON" }, { ParamId::stereoWidth, "WIDTH" }, { ParamId::stereoPan, "PAN" }, { ParamId::stereoRotation, "ROTATION" }, { ParamId::stereoSpeed, "SPEED" } });
    add (2, std::nullopt, "RACK", { { ParamId::fxSwitch, "ALL EFFECTS" }, { ParamId::fxInput, "INPUT" }, { ParamId::fxOutput, "OUTPUT" }, { ParamId::fxMix, "MIX" }, { ParamId::masterLimiter, "LIMITER" } });
    add (3, 6, "DELAY", { { ParamId::delaySwitch, "ON" }, { ParamId::delayType, "TYPE" }, { ParamId::delaySync, "SYNC" }, { ParamId::delayTime, "TIME" }, { ParamId::delayOffset, "RIGHT" },
                          { ParamId::delayFeedback, "FEEDBACK" }, { ParamId::delayLowCut, "LOW CUT" }, { ParamId::delayHighCut, "HIGH CUT" }, { ParamId::delayMix, "MIX" } });
    add (3, 7, "REVERB", { { ParamId::reverbSwitch, "ON" }, { ParamId::reverbType, "TYPE" }, { ParamId::reverbDecay, "DECAY" }, { ParamId::reverbSize, "SIZE" }, { ParamId::reverbPreDelay, "PRE-DELAY" },
                           { ParamId::reverbDamping, "DAMPING" }, { ParamId::reverbLowCut, "LOW CUT" }, { ParamId::reverbShimmer, "SHIMMER" }, { ParamId::reverbMix, "MIX" } });
    timerCallback();
    startTimerHz (10);
}

void EffectsView::timerCallback()
{
    for (const auto& [panel, unit] : units_)
        panel->setAlpha (chain_.isOn (unit) ? 1.0f : 0.5f);
}

void EffectsView::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff17181a)); }

void EffectsView::resized()
{
    chain_.setBounds (0, 0, getWidth(), kChainHeight);
    const auto top    = kChainHeight + kGap;
    const auto count  = static_cast<int> (rows_.size());
    const auto height = getHeight() - top + kGap;
    for (int r = 0; r < count; ++r)
    {
        const auto& row = rows_[static_cast<std::size_t> (r)];
        int total = 0, used = 0, x = 0;
        for (const auto& panel : row)
            total += panel->columns();
        const auto usable = getWidth() - kGap * (static_cast<int> (row.size()) - 1);
        for (const auto& panel : row)
        {
            const auto left = usable * used / total;
            used += panel->columns();
            const auto width = usable * used / total - left;
            panel->setBounds (x, top + height * r / count, width, height / count - kGap);
            x += width + kGap;
        }
    }
}

} // namespace mm
