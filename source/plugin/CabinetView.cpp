#include "CabinetView.h"

#include <algorithm>

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff8a8d91 };
    const juce::Colour kAccent { 0xffc4694a };
    const juce::Colour kLamp   { 0xffff9a3c };
    const juce::Colour kPanel  { 0xff2f3134 };

    constexpr int kKnobRows = 3, kJackRows = 3, kTallJackRows = 8, kInset = 6;
    constexpr int kJackTop = ModuleView::kTitle + kKnobRows * ModuleView::kKnobHeight + 6;
    constexpr std::size_t kMaxKnobs = 24; ///< the matrix has its own page
    constexpr float kSmallest = 0.3f, kLargest = 1.6f;

    /** By what flows through it. */
    juce::Colour colourOf (SignalType type)
    {
        switch (type)
        {
            case SignalType::audio:   return juce::Colour (0xffcf6a48);
            case SignalType::cv:      return juce::Colour (0xff7fa3b0);
            case SignalType::gate:    return juce::Colour (0xffd9a441);
            case SignalType::trigger: return juce::Colour (0xffb8b49a);
        }
        return kText;
    }

    const char* nameOf (SignalType type)
    {
        switch (type)
        {
            case SignalType::audio:   return "audio";
            case SignalType::cv:      return "control voltage";
            case SignalType::gate:    return "gate";
            case SignalType::trigger: return "trigger";
        }
        return "";
    }

    bool isUsual (const Cable& c)
    {
        static const auto classic = Patch::classic();
        return std::any_of (classic.cables.begin(), classic.cables.end(), [&c] (const auto& o) { return o == c; });
    }
}

//==============================================================================
std::vector<std::size_t> ModuleView::shownParameters (const ModuleType& type, const RackModule* rack, bool isCompact)
{
    std::vector<std::size_t> shown;
    if (isCompact || type.parameters.size() > kMaxKnobs)
        return shown;
    for (std::size_t i = 0; i < type.parameters.size(); ++i)
        if (rack == nullptr || rackParameter (*rack, i))
            shown.push_back (i);
    return shown;
}

int ModuleView::widthOf (const ModuleType& type, const RackModule* rack, bool isCompact)
{
    const auto knobs = static_cast<int> (shownParameters (type, rack, isCompact).size());
    const auto jacks = static_cast<int> (type.info->inputs.size() + type.info->outputs.size());
    const auto rows  = knobs > 0 ? kJackRows : kTallJackRows;
    return 2 * kInset + std::max ({ (knobs + kKnobRows - 1) / kKnobRows * kKnobWidth, (jacks + rows - 1) / rows * kJackWidth, isCompact ? 92 : 112 });
}

ModuleView::ModuleView (CabinetCanvas& canvas, PluginProcessor& processor, const Patch& patch, const std::string& id, bool isCompact)
    : canvas_ (canvas), id_ (id), rack_ (findRackModule (id)), type_ (*patch.typeOf (id)), compact_ (isCompact),
      title_ (moduleTitle (patch, id)), parameters_ (shownParameters (type_, rack_, isCompact))
{
    setBufferedToImage (true); // nearly all of what is redrawn while a cable moves has not changed
    for (const auto i : parameters_)
        if (rack_ != nullptr)
        {
            rackKnobs_.push_back (std::make_unique<ParameterKnob> (processor.hostParameters(), *rackParameter (*rack_, i), toJuce (type_.parameters[i].name).toUpperCase()));
            rackKnobs_.back()->slider().setScrollWheelEnabled (false); // the wheel moves the cabinet
            addAndMakeVisible (*rackKnobs_.back());
        }
        else
        {
            ownKnobs_.push_back (std::make_unique<ModuleKnob> (processor, *patch.findModule (id), i));
            ownKnobs_.back()->slider().setScrollWheelEnabled (false);
            addAndMakeVisible (*ownKnobs_.back());
        }

    // Inputs from the top left, outputs up to the bottom right.
    const auto width   = widthOf (type_, rack_, compact_);
    const auto numIn   = static_cast<int> (type_.info->inputs.size()), numOut = static_cast<int> (type_.info->outputs.size());
    const bool isTall  = parameters_.empty();
    const auto columns = std::max (1, (width - 2 * kInset) / kJackWidth);
    const auto rows    = std::min (isTall ? kTallJackRows : kJackRows, (numIn + numOut + columns - 1) / columns + (isTall ? 1 : kJackRows));
    const auto top     = isTall ? kTitle + 6 : kJackTop;
    const auto cellAt  = [&] (int n) { return juce::Rectangle<int> (kInset + n % columns * (width - 2 * kInset) / columns, top + n / columns * kJackHeight, (width - 2 * kInset) / columns, kJackHeight); };
    for (int i = 0; i < numIn; ++i)
    {
        const auto& port = type_.info->inputs[static_cast<std::size_t> (i)];
        sockets_.push_back ({ { id, std::string (port.id) }, false, port.type, toJuce (port.name), cellAt (i) });
    }
    for (int i = 0; i < numOut; ++i)
    {
        const auto& port = type_.info->outputs[static_cast<std::size_t> (i)];
        sockets_.push_back ({ { id, std::string (port.id) }, true, port.type, toJuce (port.name), cellAt (rows * columns - numOut + i) });
    }
    setSize (width, kHeight);
    show (patch);
}

void ModuleView::show (const Patch& patch)
{
    const auto* own     = patch.findModule (id_);
    const bool bypassed = patch.isBypassed (id_), shared = own != nullptr && own->shared;
    if (bypassed != bypassed_ || shared != shared_)
        repaint();
    bypassed_ = bypassed;
    shared_   = shared;
    if (own != nullptr)
        for (std::size_t k = 0; k < ownKnobs_.size(); ++k)
            ownKnobs_[k]->show (own->values[parameters_[k]], own->controls[parameters_[k]]);
}

void ModuleView::follow()
{
    for (auto& knob : ownKnobs_)
        knob->follow();
}

const ModuleView::Socket* ModuleView::socketAt (juce::Point<int> p) const
{
    for (const auto& s : sockets_)
        if (s.cell.contains (p))
            return &s;
    return nullptr;
}

ModuleView::Part ModuleView::partAt (juce::Point<int> p) const
{
    if (p.y >= kTitle)
        return Part::body;
    return canBypass() && p.x < 22 ? Part::lamp : ! isRack() && p.x >= getWidth() - 22 ? Part::remove : Part::title;
}

void ModuleView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    g.setGradientFill ({ kPanel.brighter (0.12f), 0.0f, 0.0f, kPanel.darker (0.12f), 0.0f, area.getBottom(), false });
    g.fillRect (area);
    juce::Random grain (11);
    for (int y = 0; y < getHeight(); y += 1)
    {
        g.setColour (juce::Colours::white.withAlpha (grain.nextFloat() * 0.026f));
        g.fillRect (0, y, getWidth(), 1);
    }

    // The engraved title.
    g.setColour (juce::Colour (isRack() ? 0xff3b3e42 : 0xff433933));
    g.fillRect (1, 1, getWidth() - 2, kTitle - 3);
    g.setColour (kAccent);
    g.fillRect (1, kTitle - 2, getWidth() - 2, 1);
    g.setColour (kText);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawFittedText (title_, 20, 0, getWidth() - 40, kTitle - 2, juce::Justification::centred, 1);
    if (canBypass())
    {
        g.setColour (juce::Colour (bypassed_ ? 0xff4a3020 : 0xffff9a3c));
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ 12.0f, 12.0f }));
    }
    if (! isRack())
    {
        g.setColour (kDim);
        const auto c = juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ static_cast<float> (getWidth()) - 12.0f, 12.0f });
        g.drawLine ({ c.getTopLeft(), c.getBottomRight() }, 1.6f);
        g.drawLine ({ c.getTopRight(), c.getBottomLeft() }, 1.6f);
    }

    // Outputs stand on a light plate, as on the original.
    for (const auto& s : sockets_)
    {
        if (s.isOutput)
        {
            g.setColour (juce::Colour (0xff9da0a3));
            g.fillRoundedRectangle (s.cell.toFloat().reduced (1.5f), 3.0f);
        }
        const auto c = s.centre().toFloat();
        g.setColour (juce::Colour (0xffc9cbcd));
        g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (c));
        g.setColour (colourOf (s.type));
        g.drawEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (c), 1.8f);
        g.setColour (juce::Colour (0xff0c0c0d));
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (c));
        g.setColour (s.isOutput ? juce::Colour (0xff17181a) : kText);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawFittedText (s.name, s.cell.withTrimmedTop (24).reduced (1, 0), juce::Justification::centredTop, 1, 0.6f);
    }

    if (parameters_.empty() && ! compact_ && type_.parameters.size() > kMaxKnobs)
    {
        g.setColour (kDim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Knobs: page MODULATION", 0, kHeight - 16, getWidth(), 14, juce::Justification::centred);
    }
    if (shared_)
    {
        g.setColour (kLamp);
        g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
        g.drawText ("SHARED", 6, kHeight - 12, getWidth() - 12, 11, juce::Justification::centredLeft);
    }

    for (const auto corner : { area.getTopLeft().translated (6, 34), area.getTopRight().translated (-6, 34), area.getBottomLeft().translated (6, -20), area.getBottomRight().translated (-6, -20) })
    {
        g.setColour (juce::Colour (0x809a9da1));
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (corner));
    }
    g.setColour (juce::Colour (0xff6e7175));
    g.drawRect (area, 1.0f);
    if (bypassed_)
    {
        g.setColour (juce::Colour (0x90101112));
        g.fillRect (getLocalBounds().withTrimmedTop (kTitle));
    }
}

void ModuleView::resized()
{
    const auto count   = parameters_.size();
    const auto columns = std::max (1, (static_cast<int> (count) + kKnobRows - 1) / kKnobRows);
    const auto width   = (getWidth() - 2 * kInset) / columns;
    for (std::size_t k = 0; k < count; ++k)
    {
        const juce::Rectangle<int> cell (kInset + static_cast<int> (k) % columns * width, kTitle + 3 + static_cast<int> (k) / columns * kKnobHeight, width, kKnobHeight - 2);
        if (rack_ != nullptr)
            rackKnobs_[k]->setBounds (cell);
        else
            ownKnobs_[k]->setBounds (cell);
    }
}

void ModuleView::mouseDown (const juce::MouseEvent& e) { canvas_.press (e.getEventRelativeTo (&canvas_), this); }
void ModuleView::mouseDrag (const juce::MouseEvent& e) { canvas_.drag (e.getEventRelativeTo (&canvas_)); }
void ModuleView::mouseUp (const juce::MouseEvent& e)   { canvas_.release (e.getEventRelativeTo (&canvas_)); }
void ModuleView::mouseMove (const juce::MouseEvent& e) { canvas_.hover (e.getEventRelativeTo (&canvas_).getPosition()); }
void ModuleView::mouseExit (const juce::MouseEvent&)   { canvas_.hoverEnds(); }

void ModuleView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (partAt (e.getPosition()) == Part::title)
        canvas_.toggleCompact (id_);
}

juce::String ModuleView::getTooltip()
{
    const auto p = getMouseXYRelative();
    if (const auto* s = socketAt (p))
        return title_ + ": " + s->name + (s->isOutput ? "  (output, " : "  (input, ") + nameOf (s->type) + ")";
    switch (partAt (p))
    {
        case Part::lamp:   return bypassed_ ? "Bypassed: the first input goes straight to the output" : "Bypass this module";
        case Part::remove: return "Remove this module";
        case Part::title:  return toJuce (type_.info->name) + ". Drag to move, double-click to fold, right-click for more";
        case Part::body:   break;
    }
    return {};
}

//==============================================================================
CabinetCanvas::CabinetCanvas (PluginProcessor& processor) : processor_ (processor)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (front_);
}

int CabinetCanvas::widthOf (const std::string& id) const
{
    const auto* type = patch_.typeOf (id);
    return type != nullptr ? ModuleView::widthOf (*type, findRackModule (id), layout_.compact.count (id) != 0) : 0;
}

ModuleView* CabinetCanvas::view (std::string_view id) const
{
    const auto found = views_.find (id);
    return found != views_.end() ? found->second.get() : nullptr;
}

void CabinetCanvas::changed()
{
    if (onChange)
        onChange();
}

void CabinetCanvas::say (const juce::String& text)
{
    if (onSay)
        onSay (text);
}

void CabinetCanvas::refresh()
{
    // What is being dragged may no longer exist.
    cableDrag_.reset();
    moduleDrag_.reset();

    const auto next = processor_.engine().patch();
    // A panel is kept as long as its module is the same, because making one is slow.
    std::erase_if (views_, [&next, this] (const auto& entry) { return next.typeOf (entry.first) != patch_.typeOf (entry.first); });
    patch_  = next;
    loops_  = processor_.engine().delayedCables();
    layout_ = processor_.cabinetLayout();
    layout_.adapt (patch_, [this] (const auto& id) { return widthOf (id); }, kUsualWidth);
    processor_.setCabinetLayout (layout_);

    for (const auto& row : layout_.rows)
        for (const auto& id : row)
        {
            const bool isCompact = layout_.compact.count (id) != 0;
            auto& panel          = views_[id];
            if (panel == nullptr || panel->isCompact() != isCompact)
            {
                panel = std::make_unique<ModuleView> (*this, processor_, patch_, id, isCompact);
                addAndMakeVisible (*panel);
            }
            else
                panel->show (patch_);
        }

    if (selected_ && selected() == nullptr)
        selected_.reset();
    hovered_.reset();
    hoveredModule_.clear();
    layOut();
    changed();
}

void CabinetCanvas::follow()
{
    for (auto& [id, panel] : views_)
        panel->follow();
}

void CabinetCanvas::layOut()
{
    int widest = kUsualWidth;
    for (std::size_t r = 0; r < layout_.rows.size(); ++r)
    {
        int x = kMargin;
        for (const auto& id : layout_.rows[r])
        {
            auto* const panel = view (id);
            panel->setTopLeftPosition (x, static_cast<int> (r) * kPitch + kRail);
            x += panel->getWidth();
        }
        widest = std::max (widest, x - kMargin);
    }
    setSize (widest + 2 * kMargin, static_cast<int> (layout_.rows.size() + 1) * kPitch); // and an empty row to put something in
    front_.setBounds (getLocalBounds());
    front_.toFront (false);
    drawCables();
    repaint();
}

int CabinetCanvas::usedHeight() const { return static_cast<int> (layout_.rows.size()) * kPitch; }

void CabinetCanvas::resized() { front_.setBounds (getLocalBounds()); }

std::optional<juce::Point<int>> CabinetCanvas::socketPosition (const Jack& jack, bool isOutput) const
{
    if (const auto* panel = view (jack.module))
        for (const auto& s : panel->sockets())
            if (s.isOutput == isOutput && s.jack.port == jack.port)
                return s.centre() + panel->getPosition();
    return std::nullopt;
}

const ModuleView::Socket* CabinetCanvas::socketAt (juce::Point<int> p) const
{
    for (const auto& [id, panel] : views_)
        if (panel->getBounds().contains (p))
            return panel->socketAt (p - panel->getPosition());
    return nullptr;
}

juce::Path CabinetCanvas::hang (juce::Point<int> from, juce::Point<int> to)
{
    const auto a = from.toFloat(), b = to.toFloat();
    const auto sag = juce::jlimit (24.0f, 150.0f, 18.0f + 0.22f * a.getDistanceFrom (b));
    juce::Path path;
    path.startNewSubPath (a);
    path.cubicTo (a + (b - a) * 0.2f + juce::Point<float> (0.0f, sag), a + (b - a) * 0.8f + juce::Point<float> (0.0f, sag), b);
    return path;
}

void CabinetCanvas::drawCables()
{
    drawn_.clear();
    for (std::size_t i = 0; i < patch_.cables.size(); ++i)
    {
        const auto& c = patch_.cables[i];
        const auto from = socketPosition (c.from, true), to = socketPosition (c.to, false);
        if (! from || ! to)
            continue;
        auto type = SignalType::audio;
        if (const auto* source = patch_.typeOf (c.from.module))
            if (const auto port = findOutput (*source, c.from.port))
                type = source->info->outputs[*port].type;
        drawn_.push_back ({ i, hang (*from, *to), colourOf (type), isUsual (c) });
    }
    // The user's own cables lie on top.
    std::stable_partition (drawn_.begin(), drawn_.end(), [] (const auto& d) { return d.isUsual; });
    front_.repaint();
}

void CabinetCanvas::setCables (Cables mode)
{
    mode_ = mode;
    front_.repaint();
}

bool CabinetCanvas::isTouched (const Cable& c) const
{
    if (selected_ && c.joins (selected_->first, selected_->second))
        return true;
    if (hovered_)
        return hovered_->second ? c.from == hovered_->first : c.to == hovered_->first;
    return ! hoveredModule_.empty() && (c.from.module == hoveredModule_ || c.to.module == hoveredModule_);
}

bool CabinetCanvas::isShown (const Drawn& d) const
{
    switch (mode_)
    {
        case Cables::all:
        case Cables::own:     return true; // the usual ones are faint in the second
        case Cables::touched: return isTouched (patch_.cables[d.cable]);
        case Cables::none:    return selected_ && isTouched (patch_.cables[d.cable]);
    }
    return true;
}

void CabinetCanvas::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff121314));
    const auto clip = g.getClipBounds();
    for (std::size_t r = 0; r <= layout_.rows.size(); ++r)
    {
        const auto top = static_cast<int> (r) * kPitch;
        if (top > clip.getBottom() || top + kPitch < clip.getY())
            continue;
        for (const auto y : { top, top + kPitch - kRail })
        {
            // Aluminium rails with their threaded holes.
            const auto rail = juce::Rectangle<int> (0, y + 1, getWidth(), kRail - 2).toFloat();
            g.setGradientFill ({ juce::Colour (0xffa9acaf), 0.0f, rail.getY(), juce::Colour (0xff63666a), 0.0f, rail.getBottom(), false });
            g.fillRect (rail);
            g.setColour (juce::Colour (0xff2a2c2e));
            for (int x = kMargin / 2; x < getWidth(); x += 31)
                g.fillEllipse (static_cast<float> (x) - 2.0f, rail.getCentreY() - 2.0f, 4.0f, 4.0f);
        }
        if (r == layout_.rows.size())
        {
            g.setColour (kDim.withAlpha (0.7f));
            g.setFont (juce::FontOptions (17.0f));
            g.drawText ("Drag a module here for another row", 0, top + kRail, getWidth(), ModuleView::kHeight, juce::Justification::centred);
        }
    }
}

void CabinetCanvas::paintFront (juce::Graphics& g)
{
    const bool singlesOut = (hovered_ || selected_) && std::any_of (drawn_.begin(), drawn_.end(), [this] (const auto& d) { return isTouched (patch_.cables[d.cable]); });
    const auto draw = [&] (const juce::Path& path, juce::Colour colour, float width, float alpha)
    {
        const juce::PathStrokeType round (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        if (alpha > 0.4f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
            g.strokePath (path, juce::PathStrokeType (width + 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (1.5f, 4.0f));
        }
        g.setColour (colour.withAlpha (alpha));
        g.strokePath (path, round);
        if (width > 4.0f)
        {
            g.setColour (colour.brighter (0.7f).withAlpha (0.5f * alpha));
            g.strokePath (path, juce::PathStrokeType (width * 0.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (-0.7f, -1.2f));
        }
    };

    for (const bool touchedOnes : { false, true })
        for (const auto& d : drawn_)
        {
            const auto& cable  = patch_.cables[d.cable];
            const bool touched = isTouched (cable);
            if (touched != touchedOnes || ! isShown (d))
                continue;
            const bool isFaint = d.isUsual && mode_ == Cables::own && ! touched;
            const auto alpha   = (isFaint ? 0.22f : 0.92f) * (singlesOut && ! touched ? 0.35f : 1.0f) * (juce::exactlyEqual (cable.gain, 0.0f) ? 0.4f : 1.0f);
            const bool isChosen = selected_ && cable.joins (selected_->first, selected_->second);
            if (isChosen)
                draw (d.path, juce::Colours::white, 10.0f, 0.5f);
            draw (d.path, d.colour, isFaint ? 2.6f : 6.0f, alpha);
            if (! isFaint)
                for (const auto end : { d.path.getPointAlongPath (0.0f), d.path.getPointAlongPath (d.path.getLength()) })
                {
                    g.setColour (juce::Colour (0xff1a1b1d).withAlpha (alpha));
                    g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (end));
                    g.setColour (d.colour.withAlpha (alpha));
                    g.drawEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (end), 2.4f);
                }
            if (! isFaint && std::any_of (loops_.begin(), loops_.end(), [&cable] (const auto& c) { return c.joins (cable.from, cable.to); }))
            {
                // Here a loop is opened: the cable carries a delay of one sample.
                const auto middle = d.path.getPointAlongPath (d.path.getLength() * 0.5f);
                g.setColour (juce::Colour (0xff1a1b1d));
                g.fillEllipse (juce::Rectangle<float> (16.0f, 16.0f).withCentre (middle));
                g.setColour (kLamp);
                g.drawEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (middle), 2.0f);
            }
        }

    if (cableDrag_)
    {
        // Where it can go.
        for (const auto& [id, panel] : views_)
            for (const auto& s : panel->sockets())
                if (s.isOutput != cableDrag_->fixedIsOutput)
                {
                    g.setColour (kLamp.withAlpha (0.55f));
                    g.drawEllipse (juce::Rectangle<float> (23.0f, 23.0f).withCentre ((s.centre() + panel->getPosition()).toFloat()), 1.6f);
                }
        if (const auto start = socketPosition (cableDrag_->fixed, cableDrag_->fixedIsOutput))
        {
            const auto* target = cableDrag_->target;
            const auto end     = target != nullptr ? *socketPosition (target->jack, target->isOutput) : cableDrag_->position;
            const auto colour  = target == nullptr ? juce::Colour (0xffd8dadc) : cableDrag_->problem.isEmpty() ? kLamp : juce::Colour (0xffd8432b);
            if (target != nullptr && target->isOutput && cableDrag_->original)
                draw (hang (end, *socketPosition (cableDrag_->original->to, false)), colour, 6.0f, 1.0f); // another source for the same input
            else
                draw (cableDrag_->fixedIsOutput ? hang (*start, end) : hang (end, *start), colour, 6.0f, 1.0f);
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (end.toFloat()));
        }
    }

    const auto insertion = [&] (juce::Point<int> at, const std::string& except)
    {
        const auto place = placeAt (at, except);
        int x            = kMargin;
        if (place.row < layout_.rows.size())
            for (std::size_t i = 0; i < std::min (place.index, layout_.rows[place.row].size()); ++i)
                x += view (layout_.rows[place.row][i])->getWidth();
        g.setColour (kLamp);
        g.fillRoundedRectangle (static_cast<float> (x) - 4.0f, static_cast<float> (static_cast<int> (place.row) * kPitch + kRail), 8.0f, static_cast<float> (ModuleView::kHeight), 3.0f);
    };
    if (moduleDrag_ && moduleDrag_->hasMoved)
    {
        const auto* panel = view (moduleDrag_->id);
        insertion (moduleDrag_->position, moduleDrag_->id);
        const auto ghost = panel->getBounds() + (moduleDrag_->position - moduleDrag_->start);
        g.setColour (kAccent.withAlpha (0.35f));
        g.fillRect (ghost);
        g.setColour (kLamp);
        g.drawRect (ghost, 2);
        g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        g.drawFittedText (moduleTitle (patch_, moduleDrag_->id), ghost, juce::Justification::centred, 2);
    }
    if (preview_)
        insertion (*preview_, {});
}

//==============================================================================
CabinetLayout::Place CabinetCanvas::placeAt (juce::Point<int> p, const std::string&) const
{
    CabinetLayout::Place place;
    place.row = std::min (static_cast<std::size_t> (std::max (0, p.y) / kPitch), layout_.rows.size());
    if (place.row < layout_.rows.size())
        for (const auto& id : layout_.rows[place.row])
            if (view (id)->getBounds().getCentreX() < p.x)
                ++place.index;
    return place;
}

std::optional<std::size_t> CabinetCanvas::cableAt (juce::Point<int> p) const
{
    for (auto d = drawn_.rbegin(); d != drawn_.rend(); ++d)
    {
        // The faint ones are too many to be in the way of everything else.
        if (! isShown (*d) || (d->isUsual && mode_ == Cables::own && ! isTouched (patch_.cables[d->cable])))
            continue;
        if (! d->path.getBounds().expanded (6.0f).contains (p.toFloat()))
            continue;
        juce::Point<float> nearest;
        (void) d->path.getNearestPoint (p.toFloat(), nearest);
        if (nearest.getDistanceFrom (p.toFloat()) < 6.0f)
            return d->cable;
    }
    return std::nullopt;
}

const Cable* CabinetCanvas::selected() const
{
    if (selected_)
        for (const auto& c : patch_.cables)
            if (c.joins (selected_->first, selected_->second))
                return &c;
    return nullptr;
}

void CabinetCanvas::setSelectedGain (float gain)
{
    if (const auto* c = selected())
    {
        const auto cable = *c;
        for (auto& own : patch_.cables)
            if (own.joins (cable.from, cable.to))
                own.gain = gain;
        processor_.setCableGain (cable, gain);
        drawCables();
    }
}

void CabinetCanvas::removeSelected()
{
    if (selected() == nullptr)
        return;
    auto next = patch_;
    std::erase_if (next.cables, [this] (const auto& c) { return c.joins (selected_->first, selected_->second); });
    apply (next);
}

void CabinetCanvas::apply (const Patch& patch)
{
    const auto problems = processor_.editPatch (patch);
    if (! problems.empty())
        say (juce::String (problems.front()));
    refresh();
}

void CabinetCanvas::add (std::string_view type, std::optional<juce::Point<int>> at)
{
    preview_.reset();
    auto next         = processor_.engine().patch();
    const auto* added = next.addModule (type);
    if (added == nullptr)
    {
        say ("The cabinet is full");
        front_.repaint();
        return;
    }
    const auto id = added->id;
    if (at)
    {
        // The place is known before the module exists, so the layout is told first.
        auto layout = layout_;
        layout.move (id, placeAt (*at, {}));
        if (processor_.editPatch (next).empty())
            processor_.setCabinetLayout (layout);
        refresh();
    }
    else
        apply (next);
    say (moduleTitle (patch_, id) + " added");
}

void CabinetCanvas::previewAdd (std::optional<juce::Point<int>> at)
{
    preview_ = at;
    front_.repaint();
}

void CabinetCanvas::toggleCompact (const std::string& id)
{
    auto layout = layout_;
    if (layout.compact.erase (id) == 0)
        layout.compact.insert (id);
    processor_.setCabinetLayout (layout);
    refresh();
}

//==============================================================================
Patch CabinetCanvas::withCable (const CableDrag& d) const
{
    auto next  = patch_;
    float gain = 1.0f;
    if (d.original)
    {
        gain = d.original->gain;
        std::erase_if (next.cables, [&d] (const auto& c) { return c.joins (d.original->from, d.original->to); });
    }
    if (d.target != nullptr && d.original && d.target->isOutput)
        next.cables.push_back ({ d.target->jack, d.original->to, gain });
    else if (d.target != nullptr)
        next.cables.push_back (d.fixedIsOutput ? Cable { d.fixed, d.target->jack, gain } : Cable { d.target->jack, d.fixed, gain });
    return next;
}

void CabinetCanvas::press (const juce::MouseEvent& e, ModuleView* panel)
{
    grabKeyboardFocus();
    const auto p = e.getPosition();
    if (e.mods.isPopupMenu())
    {
        showMenu (p, panel);
        return;
    }

    if (panel != nullptr)
    {
        const auto local = p - panel->getPosition();
        if (const auto* s = panel->socketAt (local))
        {
            CableDrag d;
            d.position = p;
            // An input that is taken gives its cable away; with shift, or from an output, a new one begins.
            const auto taken = std::find_if (patch_.cables.rbegin(), patch_.cables.rend(), [s] (const auto& c) { return ! s->isOutput && c.to == s->jack; });
            if (taken != patch_.cables.rend() && ! e.mods.isShiftDown())
            {
                d.fixed    = taken->from;
                d.original = *taken;
                d.target   = s;
            }
            else
            {
                d.fixed         = s->jack;
                d.fixedIsOutput = s->isOutput;
            }
            cableDrag_ = d;
            front_.repaint();
            return;
        }
        switch (panel->partAt (local))
        {
            case ModuleView::Part::lamp:
            {
                auto next = patch_;
                if (std::erase (next.bypassed, panel->id()) == 0)
                    next.bypassed.push_back (panel->id());
                apply (next);
                return;
            }
            case ModuleView::Part::remove:
            {
                auto next = patch_;
                if (next.removeModule (panel->id()))
                    apply (next);
                return;
            }
            case ModuleView::Part::title:
                moduleDrag_ = ModuleDrag { panel->id(), p, p, false };
                return;
            case ModuleView::Part::body:
                break;
        }
    }

    if (const auto cable = cableAt (p))
        selected_ = { patch_.cables[*cable].from, patch_.cables[*cable].to };
    else
    {
        selected_.reset();
        pan_ = e.getScreenPosition();
    }
    front_.repaint();
    changed();
}

void CabinetCanvas::drag (const juce::MouseEvent& e)
{
    const auto p = e.getPosition();
    if (cableDrag_)
    {
        auto& d    = *cableDrag_;
        d.position = p;
        const auto* s     = socketAt (p);
        const auto* before = d.target;
        d.target          = s != nullptr && (s->isOutput != d.fixedIsOutput || d.original) ? s : nullptr;
        if (d.target != before)
        {
            d.problem.clear();
            if (d.target != nullptr)
                if (const auto problems = validate (withCable (d)); ! problems.empty())
                    d.problem = juce::String (problems.front());
            say (d.problem.isNotEmpty() ? d.problem : d.target != nullptr ? jackTitle (patch_, d.target->jack, d.target->isOutput) : juce::String());
        }
        // Only what the cable has left and what it covers now.
        const auto start = socketPosition (d.fixed, d.fixedIsOutput).value_or (p);
        auto area        = juce::Rectangle<int> (start, p);
        if (d.target != nullptr)
            area = area.getUnion ({ start, *socketPosition (d.target->jack, d.target->isOutput) });
        if (d.original)
            if (const auto end = socketPosition (d.original->to, false))
                area = area.getUnion ({ *end, p });
        area = area.expanded (20).withBottom (area.getBottom() + 170);
        front_.repaint (area.getUnion (d.area));
        d.area = area;
        if (onDragNearEdge)
            onDragNearEdge();
    }
    else if (moduleDrag_)
    {
        moduleDrag_->position = p;
        moduleDrag_->hasMoved = moduleDrag_->hasMoved || p.getDistanceFrom (moduleDrag_->start) > 8;
        front_.repaint();
        if (moduleDrag_->hasMoved && onDragNearEdge)
            onDragNearEdge();
    }
    else if (pan_)
    {
        const auto now = e.getScreenPosition();
        if (onPan)
            onPan (*pan_ - now);
        pan_ = now;
    }
}

void CabinetCanvas::release (const juce::MouseEvent& e)
{
    pan_.reset();
    if (cableDrag_)
    {
        const auto d = *cableDrag_;
        cableDrag_.reset();
        front_.repaint();
        const bool wasClick = e.getDistanceFromDragStart() < 4;
        if (d.original && wasClick)
        {
            // A click on a cable's end chooses the cable.
            selected_ = { d.original->from, d.original->to };
            changed();
        }
        else if (d.target != nullptr && d.problem.isEmpty())
        {
            const auto next = withCable (d);
            if (d.original && next.cables.back() == *d.original)
                return; // back where it was
            apply (next);
            selected_ = { next.cables.back().from, next.cables.back().to };
            changed();
        }
        else if (d.target != nullptr)
            say (d.problem);
        else if (d.original)
        {
            apply (withCable (d));
            say ("Cable removed");
        }
    }
    else if (moduleDrag_)
    {
        const auto d = *moduleDrag_;
        moduleDrag_.reset();
        if (d.hasMoved)
        {
            auto layout = layout_;
            layout.move (d.id, placeAt (d.position, d.id));
            processor_.setCabinetLayout (layout);
            refresh();
        }
        front_.repaint();
    }
}

void CabinetCanvas::hover (juce::Point<int> p)
{
    const auto* s = socketAt (p);
    std::optional<std::pair<Jack, bool>> now;
    if (s != nullptr)
        now = std::pair { s->jack, s->isOutput };
    std::string module;
    for (const auto& [id, panel] : views_)
        if (panel->getBounds().contains (p) && p.y - panel->getY() < ModuleView::kTitle)
            module = id;
    if (now != hovered_ || module != hoveredModule_)
    {
        hovered_       = now;
        hoveredModule_ = module;
        front_.repaint();
    }
}

void CabinetCanvas::hoverEnds()
{
    if (hovered_ || ! hoveredModule_.empty())
    {
        hovered_.reset();
        hoveredModule_.clear();
        front_.repaint();
    }
}

void CabinetCanvas::showMenu (juce::Point<int> p, ModuleView* panel)
{
    juce::PopupMenu menu;
    std::vector<std::function<void()>> actions;
    const auto item = [&] (const juce::String& text, bool isTicked, std::function<void()> action)
    {
        actions.push_back (std::move (action));
        menu.addItem (static_cast<int> (actions.size()), text, true, isTicked);
    };
    const auto removeCable = [this] (const Cable& c)
    {
        auto next = patch_;
        std::erase_if (next.cables, [&c] (const auto& o) { return o.joins (c.from, c.to); });
        apply (next);
    };

    const auto* s = panel != nullptr ? panel->socketAt (p - panel->getPosition()) : nullptr;
    if (s != nullptr)
    {
        menu.addSectionHeader (jackTitle (patch_, s->jack, s->isOutput));
        for (const auto& c : patch_.cables)
            if (s->isOutput ? c.from == s->jack : c.to == s->jack)
                item ("Remove cable " + (s->isOutput ? "to " + jackTitle (patch_, c.to, false) : "from " + jackTitle (patch_, c.from, true)), false, [removeCable, c] { removeCable (c); });
        if (actions.empty())
            menu.addItem (1000, "No cable", false);
    }
    else if (const auto cable = cableAt (p); cable && (panel == nullptr || panel->partAt (p - panel->getPosition()) == ModuleView::Part::body))
    {
        const auto c = patch_.cables[*cable];
        selected_    = { c.from, c.to };
        front_.repaint();
        changed();
        menu.addSectionHeader (jackTitle (patch_, c.from, true) + "  >  " + jackTitle (patch_, c.to, false));
        item ("Invert", c.gain < 0.0f, [this, c] { processor_.rememberPatch(); setSelectedGain (-c.gain); changed(); });
        item ("Full level", juce::exactlyEqual (c.gain, 1.0f), [this] { processor_.rememberPatch(); setSelectedGain (1.0f); changed(); });
        item ("Remove", false, [removeCable, c] { removeCable (c); });
    }
    else if (panel != nullptr)
    {
        const auto id = panel->id();
        menu.addSectionHeader (moduleTitle (patch_, id));
        if (panel->canBypass())
            item ("Bypass", patch_.isBypassed (id), [this, id] { auto next = patch_; if (std::erase (next.bypassed, id) == 0) next.bypassed.push_back (id); apply (next); });
        item ("Jacks only", panel->isCompact(), [this, id] { toggleCompact (id); });
        if (const auto* own = patch_.findModule (id))
            item ("One for all voices", own->shared, [this, id] { auto next = patch_; if (auto* m = next.findModule (id)) m->shared = ! m->shared; apply (next); });
        item ("Unplug all cables", false, [this, id] { auto next = patch_; std::erase_if (next.cables, [&id] (const auto& c) { return c.from.module == id || c.to.module == id; }); apply (next); });
        if (! panel->isRack())
            item ("Remove module", false, [this, id] { auto next = patch_; if (next.removeModule (id)) apply (next); });
    }
    else
        return;

    menu.showMenuAsync ({}, [safe = juce::Component::SafePointer<CabinetCanvas> (this), actions] (int choice)
    {
        if (safe != nullptr && choice > 0 && choice <= static_cast<int> (actions.size()))
            actions[static_cast<std::size_t> (choice - 1)]();
    });
}

void CabinetCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        if (onZoom)
            onZoom (std::exp (wheel.deltaY * 1.2f), e.position);
    }
    else
        juce::Component::mouseWheelMove (e, wheel); // the viewport scrolls
}

void CabinetCanvas::mouseMagnify (const juce::MouseEvent& e, float factor)
{
    if (onZoom)
        onZoom (factor, e.position);
}

bool CabinetCanvas::keyPressed (const juce::KeyPress& key)
{
    const auto command = juce::ModifierKeys::commandModifier;
    if (key == juce::KeyPress::escapeKey && (cableDrag_ || moduleDrag_ || selected_))
    {
        cableDrag_.reset();
        moduleDrag_.reset();
        selected_.reset();
        front_.repaint();
        changed();
        return true;
    }
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && selected() != nullptr)
    {
        removeSelected();
        return true;
    }
    if (key == juce::KeyPress ('z', command, 0))
        return processor_.undoPatch() || true;
    if (key == juce::KeyPress ('z', command | juce::ModifierKeys::shiftModifier, 0) || key == juce::KeyPress ('y', command, 0))
        return processor_.redoPatch() || true;
    return false;
}

//==============================================================================
/** Every kind of module that can be added. Click one, or drag it to its place. */
class CabinetView::Drawer final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Drawer (CabinetView& owner) : owner_ (owner)
    {
        const std::vector<std::pair<const char*, std::vector<const char*>>> groups {
            { "SOUND", { "vco", "digital", "noise", "wavefolder" } },
            { "FILTERS", { "filter.904", "filter.multimode", "filter.914" } },
            { "LEVEL", { "mixer", "vca", "attenuverter" } },
            { "ENVELOPES", { "env", "stages", "follower" } },
            { "MODULATION", { "lfo", "random", "samplehold", "slew", "quantizer", "vibrato" } },
            { "TIME", { "clock", "divider", "multiplier" } } };
        std::vector<std::string_view> named;
        for (const auto& [title, types] : groups)
        {
            rows_.push_back ({ title, nullptr });
            for (const auto* id : types)
                if (const auto* type = findModuleType (id))
                {
                    rows_.push_back ({ toJuce (type->info->name), type });
                    named.push_back (type->id);
                }
        }
        // Whatever a later release adds without a group.
        for (const auto* type : moduleTypes())
            if (type->canBeAdded && std::find (named.begin(), named.end(), type->id) == named.end())
                rows_.push_back ({ toJuce (type->info->name), type });
        setTooltip ("Click to add, or drag to its place");
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff202225));
        const auto height = rowHeight();
        for (std::size_t i = 0; i < rows_.size(); ++i)
        {
            const auto row = juce::Rectangle<int> (0, static_cast<int> (i) * height, getWidth(), height);
            if (rows_[i].type == nullptr)
            {
                g.setColour (kAccent);
                g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
                g.drawText (rows_[i].text, row.reduced (10, 2), juce::Justification::bottomLeft);
                continue;
            }
            g.setColour (static_cast<int> (i) == over_ ? juce::Colour (0xff45403c) : juce::Colour (0xff2f3134));
            g.fillRoundedRectangle (row.reduced (6, 2).toFloat(), 3.0f);
            g.setColour (kText);
            g.setFont (juce::FontOptions (13.0f));
            g.drawFittedText (rows_[i].text, row.reduced (14, 0), juce::Justification::centredLeft, 1);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { choose (rowAt (e.y)); }
    void mouseExit (const juce::MouseEvent&) override { choose (-1); }
    void mouseDown (const juce::MouseEvent& e) override { held_ = rowAt (e.y); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (held_ >= 0 && rows_[static_cast<std::size_t> (held_)].type != nullptr)
            owner_.canvas_.previewAdd (target (e));
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto held = std::exchange (held_, -1);
        const auto* type = held >= 0 ? rows_[static_cast<std::size_t> (held)].type : nullptr;
        if (type == nullptr)
            return;
        if (const auto at = target (e))
            owner_.canvas_.add (type->id, at);
        else if (rowAt (e.y) == held && getLocalBounds().contains (e.getPosition()))
            owner_.canvas_.add (type->id);
        else
            owner_.canvas_.previewAdd ({});
    }

private:
    struct Row { juce::String text; const ModuleType* type; };

    [[nodiscard]] int rowHeight() const { return juce::jlimit (18, 34, getHeight() / static_cast<int> (rows_.size())); }
    [[nodiscard]] int rowAt (int y) const { const auto row = y / rowHeight(); return y >= 0 && row < static_cast<int> (rows_.size()) ? row : -1; }

    void choose (int row)
    {
        if (row != over_)
        {
            over_ = row;
            repaint();
        }
    }

    /** The point of the cabinet under the mouse, unless it is still over the drawer. */
    [[nodiscard]] std::optional<juce::Point<int>> target (const juce::MouseEvent& e) const
    {
        const auto inView = owner_.viewport_.getLocalPoint (this, e.getPosition());
        return owner_.viewport_.getLocalBounds().contains (inView) ? std::optional (owner_.canvas_.getLocalPoint (this, e.getPosition())) : std::nullopt;
    }

    CabinetView& owner_;
    std::vector<Row> rows_;
    int over_ = -1, held_ = -1;
};

//==============================================================================
CabinetView::CabinetView (PluginProcessor& processor) : processor_ (processor), canvas_ (processor), drawer_ (std::make_unique<Drawer> (*this))
{
    setOpaque (true);
    stage_.addAndMakeVisible (canvas_);
    viewport_.setViewedComponent (&stage_, false);
    viewport_.setScrollBarThickness (12);
    addAndMakeVisible (viewport_);
    addAndMakeVisible (*drawer_);

    canvas_.onSay    = [this] (const juce::String& text) { message_.setText (text, juce::dontSendNotification); messageTicks_ = 20; };
    canvas_.onChange = [this] { showSelection(); };
    canvas_.onZoom   = [this] (float factor, juce::Point<float> at) { setZoom (zoom_ * factor, at); };
    canvas_.onPan    = [this] (juce::Point<int> by) { viewport_.setViewPosition (viewport_.getViewPosition() + by); };
    canvas_.onDragNearEdge = [this]
    {
        const auto p = viewport_.getMouseXYRelative();
        viewport_.autoScroll (p.x, p.y, 30, 14);
    };

    add_.setClickingTogglesState (true);
    add_.setToggleState (true, juce::dontSendNotification);
    add_.setTooltip ("Shows the drawer with modules to add");
    add_.onClick = [this] { drawer_->setVisible (add_.getToggleState()); resized(); };
    undo_.onClick    = [this] { (void) processor_.undoPatch(); };
    redo_.onClick    = [this] { (void) processor_.redoPatch(); };
    smaller_.onClick = [this] { setZoom (zoom_ / 1.2f); };
    larger_.onClick  = [this] { setZoom (zoom_ * 1.2f); };
    fit_.onClick     = [this] { fit(); };
    fit_.setTooltip ("Shows the whole cabinet. Ctrl or Cmd with the wheel zooms, dragging the background moves");
    classic_.onClick = [this] { (void) processor_.editPatch (Patch::classic()); };
    classic_.setTooltip ("Removes added modules and restores the usual wiring. Can be undone");
    remove_.onClick  = [this] { canvas_.removeSelected(); };
    asList_.setClickingTogglesState (true);
    asList_.setTooltip ("The same patch as a list of cables");
    asList_.onClick = [this]
    {
        if (asList_.getToggleState() && list_ == nullptr)
        {
            list_ = std::make_unique<PatchView> (processor_);
            addChildComponent (*list_);
        }
        if (list_ != nullptr)
            list_->setVisible (asList_.getToggleState());
        resized();
    };
    for (auto* button : { &add_, &asList_ })
        button->setColour (juce::TextButton::buttonOnColourId, kAccent);

    cables_.addItemList ({ "Own cables bright", "All cables", "Only where the mouse is", "No cables" }, 1);
    cables_.setSelectedId (1, juce::dontSendNotification);
    cables_.onChange = [this]
    {
        constexpr std::array modes { CabinetCanvas::Cables::own, CabinetCanvas::Cables::all, CabinetCanvas::Cables::touched, CabinetCanvas::Cables::none };
        canvas_.setCables (modes[static_cast<std::size_t> (cables_.getSelectedId() - 1)]);
    };

    gain_.setSliderStyle (juce::Slider::LinearHorizontal);
    gain_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
    gain_.setRange (-2.0, 2.0, 0.01);
    gain_.setDoubleClickReturnValue (true, 1.0);
    gain_.setTitle ("Level of the chosen cable");
    gain_.setColour (juce::Slider::thumbColourId, kAccent);
    gain_.onDragStart   = [this] { processor_.rememberPatch(); };
    gain_.onValueChange = [this] { canvas_.setSelectedGain (static_cast<float> (gain_.getValue())); };
    cable_.setJustificationType (juce::Justification::centredRight);
    cable_.setMinimumHorizontalScale (0.7f);
    message_.setColour (juce::Label::textColourId, kLamp);
    message_.setMinimumHorizontalScale (0.7f);

    for (auto* c : std::initializer_list<juce::Component*> { &add_, &undo_, &redo_, &cables_, &smaller_, &larger_, &fit_, &classic_, &asList_, &remove_, &message_, &cable_, &gain_ })
        addAndMakeVisible (c);
    processor_.patchChanges().addChangeListener (this);
    showSelection();
}

CabinetView::~CabinetView()
{
    if (isBuilt_)
    {
        processor_.viewState.zoom     = zoom_;
        processor_.viewState.position = viewport_.getViewPosition();
    }
    processor_.patchChanges().removeChangeListener (this);
}

void CabinetView::visibilityChanged()
{
    if (! isVisible())
    {
        stopTimer();
        return;
    }
    // Built when it is first seen: two hundred knobs take a moment.
    canvas_.refresh();
    if (! isBuilt_)
    {
        isBuilt_ = true;
        if (processor_.viewState.zoom > 0.0f)
        {
            setZoom (processor_.viewState.zoom);
            viewport_.setViewPosition (processor_.viewState.position);
        }
        else
            fit();
    }
    startTimerHz (10);
}

void CabinetView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (isBuilt_ && isVisible())
        canvas_.refresh();
}

void CabinetView::timerCallback()
{
    canvas_.follow();
    processor_.engine().collectGarbage();
    if (messageTicks_ > 0 && --messageTicks_ == 0)
        message_.setText ({}, juce::dontSendNotification);
}

void CabinetView::showSelection()
{
    const auto size = (canvas_.getLocalBounds().toFloat() * zoom_).getSmallestIntegerContainer();
    if (stage_.getWidth() != size.getWidth() || stage_.getHeight() != size.getHeight())
        stage_.setSize (size.getWidth(), size.getHeight());

    const auto* c = canvas_.selected();
    cable_.setText (c != nullptr ? jackTitle (canvas_.patch(), c->from, true) + "  >  " + jackTitle (canvas_.patch(), c->to, false) : juce::String ("No cable chosen"), juce::dontSendNotification);
    cable_.setColour (juce::Label::textColourId, c != nullptr ? kText : kDim);
    if (c != nullptr && ! gain_.isMouseButtonDown())
        gain_.setValue (static_cast<double> (c->gain), juce::dontSendNotification);
    gain_.setEnabled (c != nullptr);
    remove_.setEnabled (c != nullptr);
    undo_.setEnabled (processor_.canUndoPatch());
    redo_.setEnabled (processor_.canRedoPatch());
}

void CabinetView::setZoom (float zoom, std::optional<juce::Point<float>> around)
{
    zoom = juce::jlimit (kSmallest, kLargest, zoom);
    const auto fixed  = around ? *around : canvas_.getLocalPoint (&viewport_, viewport_.getLocalBounds().getCentre().toFloat());
    const auto onView = viewport_.getLocalPoint (&canvas_, fixed);
    zoom_ = zoom;
    canvas_.setTransform (juce::AffineTransform::scale (zoom_));
    showSelection();
    viewport_.setViewPosition ((fixed * zoom_ - onView).roundToInt());
}

void CabinetView::fit()
{
    const auto across = static_cast<float> (viewport_.getWidth() - 2) / static_cast<float> (std::max (1, canvas_.getWidth()));
    const auto down   = static_cast<float> (viewport_.getHeight() - viewport_.getScrollBarThickness()) / static_cast<float> (std::max (1, canvas_.usedHeight()));
    setZoom (std::min (across, down));
    viewport_.setViewPosition (0, 0);
}

void CabinetView::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff17181a)); }

void CabinetView::resized()
{
    auto area        = getLocalBounds();
    auto top         = area.removeFromTop (32).withTrimmedBottom (4);
    const auto place = [&top] (juce::Component& c, int width, int gap = 4) { c.setBounds (top.removeFromLeft (width)); top.removeFromLeft (gap); };
    place (add_, 84, 10);
    place (undo_, 56);
    place (redo_, 56, 10);
    place (cables_, 180, 10);
    place (smaller_, 28);
    place (larger_, 28);
    place (fit_, 44, 10);
    place (classic_, 116);
    place (asList_, 48, 10);
    remove_.setBounds (top.removeFromRight (70));
    top.removeFromRight (6);
    gain_.setBounds (top.removeFromRight (190));
    top.removeFromRight (4);
    cable_.setBounds (top.removeFromRight (290));
    message_.setBounds (top);

    if (list_ != nullptr && list_->isVisible())
        list_->setBounds (area);
    viewport_.setVisible (list_ == nullptr || ! list_->isVisible());
    drawer_->setVisible (viewport_.isVisible() && add_.getToggleState());
    if (drawer_->isVisible())
    {
        drawer_->setBounds (area.removeFromLeft (170));
        area.removeFromLeft (4);
    }
    viewport_.setBounds (area);
}

} // namespace mm
