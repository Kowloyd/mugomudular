#include "ModulationView.h"

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff8a8d91 };
    const juce::Colour kAccent { 0xffc4694a };

    constexpr int kLfoHeight = 200, kHeadingHeight = 24;
    constexpr std::array<const char*, 7> kHeadings { "SLOT", "SOURCE", "DESTINATION", "AMOUNT", "SCALE", "POLARITY", "CURVE" };

    /** Horizontal division shared by the headings and all rows. */
    std::array<juce::Rectangle<int>, 7> columns (juce::Rectangle<int> area)
    {
        constexpr std::array<int, 7> shares { 5, 16, 16, 30, 10, 12, 11 };
        std::array<juce::Rectangle<int>, 7> cells;
        const auto width = area.getWidth();
        int used = 0;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            const auto left = area.getX() + width * used / 100;
            used += shares[i];
            cells[i] = { left, area.getY(), area.getX() + width * used / 100 - left, area.getHeight() };
        }
        return cells;
    }
}

ModulationView::Row::Row (juce::AudioProcessorValueTreeState& state, std::size_t slot) : slot_ (slot)
{
    constexpr std::array<MatrixParam, 5> parameters { MatrixParam::source, MatrixParam::destination, MatrixParam::scale, MatrixParam::polarity, MatrixParam::curve };
    for (std::size_t i = 0; i < menus_.size(); ++i)
    {
        const auto& spec = specFor (matrixParam (slot, parameters[i]));
        int item = 1;
        for (const auto choice : spec.choices)
            menus_[i].addItem (toJuce (choice), item++);
        menus_[i].setTitle (toJuce (spec.name));
        menuAttachments_.push_back (std::make_unique<ComboAttachment> (state, toJuce (spec.id), menus_[i]));
        menus_[i].onChange = [this] { repaint(); };
        addAndMakeVisible (menus_[i]);
    }

    const auto& spec = specFor (matrixParam (slot, MatrixParam::amount));
    amount_.setSliderStyle (juce::Slider::LinearHorizontal);
    amount_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
    amount_.setColour (juce::Slider::thumbColourId, kAccent);
    amount_.setTitle (toJuce (spec.name));
    amountAttachment_ = std::make_unique<SliderAttachment> (state, toJuce (spec.id), amount_);
    amount_.setDoubleClickReturnValue (true, 0.0);
    amount_.setTextValueSuffix (" %");
    amount_.onValueChange = [this] { repaint(); };
    addAndMakeVisible (amount_);
}

bool ModulationView::Row::isActive() const
{
    return menus_[0].getSelectedId() > 1 && menus_[1].getSelectedId() > 1 && ! juce::approximatelyEqual (amount_.getValue(), 0.0);
}

void ModulationView::Row::paint (juce::Graphics& g)
{
    g.setColour (isActive() ? juce::Colour (0xff34373b) : juce::Colour (0xff232528));
    g.fillRect (getLocalBounds().withTrimmedBottom (2));
    g.setColour (isActive() ? juce::Colour (0xffff9a3c) : kDim);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (juce::String (slot_ + 1), columns (getLocalBounds())[0], juce::Justification::centred);
}

void ModulationView::Row::resized()
{
    const auto cells = columns (getLocalBounds().withTrimmedBottom (2));
    menus_[0].setBounds (cells[1].reduced (4, 3));
    menus_[1].setBounds (cells[2].reduced (4, 3));
    amount_.setBounds (cells[3].reduced (4, 3));
    menus_[2].setBounds (cells[4].reduced (4, 3));
    menus_[3].setBounds (cells[5].reduced (4, 3));
    menus_[4].setBounds (cells[6].reduced (4, 3));
}

ModulationView::ModulationView (juce::AudioProcessorValueTreeState& state)
{
    setOpaque (true);
    for (std::size_t n = 0; n < kNumLfos; ++n)
    {
        const auto id = [n] (LfoParam q) { return lfoParam (n, q); };
        lfos_.push_back (std::make_unique<ModulePanel> (state, "LFO " + juce::String (n + 1), 4, 2, ModulePanel::Items {
            { id (LfoParam::wave), "WAVE" }, { id (LfoParam::rate), "RATE" }, { id (LfoParam::sync), "SYNC" }, { id (LfoParam::mode), "MODE" },
            { id (LfoParam::depth), "DEPTH" }, { id (LfoParam::polarity), "POLARITY" }, { id (LfoParam::phase), "PHASE" }, { id (LfoParam::fade), "FADE (KEY)" } }));
        addAndMakeVisible (*lfos_.back());
    }
    for (std::size_t slot = 0; slot < kNumMatrixSlots; ++slot)
    {
        rows_.push_back (std::make_unique<Row> (state, slot));
        addAndMakeVisible (*rows_.back());
    }
}

void ModulationView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17181a));
    const auto cells = columns ({ 0, kLfoHeight + 8, getWidth(), kHeadingHeight });
    g.setColour (kText);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    for (std::size_t i = 0; i < cells.size(); ++i)
        g.drawText (kHeadings[i], cells[i].reduced (6, 0), i == 0 ? juce::Justification::centred : juce::Justification::centredLeft);
    g.setColour (kAccent);
    g.fillRect (0, kLfoHeight + 8 + kHeadingHeight - 2, getWidth(), 1);
}

void ModulationView::resized()
{
    constexpr int gap = 6;
    const auto count = static_cast<int> (lfos_.size());
    for (int i = 0; i < count; ++i)
    {
        const auto left = (getWidth() + gap) * i / count, right = (getWidth() + gap) * (i + 1) / count - gap;
        lfos_[static_cast<std::size_t> (i)]->setBounds (left, 0, right - left, kLfoHeight);
    }

    const auto top    = kLfoHeight + 8 + kHeadingHeight + 2;
    const auto height = getHeight() - top;
    const auto rows   = static_cast<int> (rows_.size());
    for (int i = 0; i < rows; ++i)
        rows_[static_cast<std::size_t> (i)]->setBounds (0, top + height * i / rows, getWidth(), height * (i + 1) / rows - height * i / rows);
}

} // namespace mm
