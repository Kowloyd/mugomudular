#include "ScopeView.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    const juce::Colour kText   { 0xffe4e2dc };
    const juce::Colour kDim    { 0xff8a8d91 };
    const juce::Colour kAccent { 0xffc4694a };
    const juce::Colour kLamp   { 0xffff9a3c };
    const juce::Colour kTrace  { 0xffffb060 };

    constexpr int kHeading = 24;
    constexpr double kLowest = 20.0, kHighest = 20000.0;

    float decibels (float gain) { return juce::Decibels::gainToDecibels (gain, -96.0f); }
}

ScopeView::ScopeView (PluginProcessor& processor)
    : processor_ (processor), left_ (AudioTap::kSize * 3 / 4), right_ (AudioTap::kSize * 3 / 4), levels_ (Spectrum::kBins, kFloor), shown_ (Spectrum::kBins, kFloor), peaks_ (Spectrum::kBins, kFloor), mono_ (Spectrum::kSize)
{
    setOpaque (true);
    time_.setRange (2.0, 100.0, 0.1);
    time_.setSkewFactorFromMidPoint (20.0);
    time_.setValue (20.0, juce::dontSendNotification);
    time_.setTextValueSuffix (" ms");
    scale_.setRange (0.5, 16.0, 0.1);
    scale_.setSkewFactorFromMidPoint (2.0);
    scale_.setValue (1.5, juce::dontSendNotification);
    scale_.setTextValueSuffix (" x");
    for (auto* slider : { &time_, &scale_ })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
        slider->setColour (juce::Slider::trackColourId, kAccent);
        slider->onValueChange = [this] { repaint(); };
        addAndMakeVisible (*slider);
    }
    for (auto* label : { &timeLabel_, &scaleLabel_ })
    {
        label->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        addAndMakeVisible (*label);
    }
    for (auto* button : { &freeze_, &hold_ })
    {
        button->setClickingTogglesState (true);
        button->setColour (juce::TextButton::buttonOnColourId, kAccent);
        addAndMakeVisible (*button);
    }
    hold_.setToggleState (true, juce::dontSendNotification);
    hold_.setTooltip ("Shows the highest level of each frequency");
    hold_.onClick = [this] { std::fill (peaks_.begin(), peaks_.end(), kFloor); repaint(); };
}

ScopeView::~ScopeView() { processor_.output().setWatched (false); }

void ScopeView::visibilityChanged()
{
    processor_.output().setWatched (isVisible());
    if (isVisible())
        startTimerHz (30);
    else
        stopTimer();
}

void ScopeView::update()
{
    voices_    = processor_.engine().activeVoices();
    reduction_ = std::min (reduction_ + 0.02f, processor_.engine().takeLimiterGain());
    const auto now = processor_.output().position();
    if (freeze_.getToggleState())
        return;

    const auto rate = std::max (8000.0, processor_.getSampleRate());
    processor_.output().read (now, left_, right_);
    const auto size  = left_.size();
    const auto fresh = static_cast<std::size_t> (std::min<std::uint64_t> (now - seen_, static_cast<std::uint64_t> (size)));
    seen_            = now;

    // Meters: what has come since the last look, and the last 300 ms for the slow bar.
    const auto window = std::min (size, static_cast<std::size_t> (0.3 * rate));
    double ll = 0.0, rr = 0.0, lr = 0.0;
    for (auto i = size - window; i < size; ++i)
    {
        const auto l = static_cast<double> (left_[i]), r = static_cast<double> (right_[i]);
        ll += l * l;
        rr += r * r;
        lr += l * r;
    }
    correlation_ += 0.25f * ((ll > 1.0e-9 && rr > 1.0e-9 ? static_cast<float> (lr / std::sqrt (ll * rr)) : 0.0f) - correlation_);
    for (std::size_t side = 0; side < 2; ++side)
    {
        auto& m          = meters_[side];
        const auto& data = side == 0 ? left_ : right_;
        float peak       = 0.0f;
        for (auto i = size - fresh; i < size; ++i)
            peak = std::max (peak, std::abs (data[i]));
        m.rms  = decibels (static_cast<float> (std::sqrt ((side == 0 ? ll : rr) / static_cast<double> (window))));
        m.peak = std::max (decibels (peak), m.peak - 1.0f);
        if (m.peak >= m.held || ++m.heldFor > 45)
        {
            m.held    = m.peak;
            m.heldFor = 0;
        }
        m.isOver = peak > 1.0f || (m.isOver && m.heldFor < 45 && peak > 0.0f);
    }

    // The picture stands still if it always begins where the wave rises through zero.
    const auto span   = std::min (size / 2, static_cast<std::size_t> (time_.getValue() * 0.001 * rate));
    const auto search = std::min (size - span - 1, static_cast<std::size_t> (0.045 * rate));
    const auto mid    = [this] (std::size_t i) { return 0.5f * (left_[i] + right_[i]); };
    float loudest     = 0.0f;
    for (auto i = size - span - search; i < size; ++i)
        loudest = std::max (loudest, std::abs (mid (i)));
    auto start   = size - span;
    bool isArmed = false;
    for (auto i = size - span - search; i < size - span; ++i)
    {
        isArmed = isArmed || mid (i) < -0.25f * loudest;
        if (isArmed && mid (i) < 0.0f && mid (i + 1) >= 0.0f)
        {
            start   = i;
            isArmed = false;
        }
    }
    wave_.resize (span);
    for (std::size_t i = 0; i < span; ++i)
        wave_[i] = mid (start + i);

    for (std::size_t i = 0; i < Spectrum::kSize; ++i)
        mono_[i] = mid (size - Spectrum::kSize + i);
    spectrum_.analyse (mono_, levels_);
    for (std::size_t b = 0; b < levels_.size(); ++b)
    {
        shown_[b] = std::max (levels_[b], shown_[b] - 2.0f);
        peaks_[b] = std::max (levels_[b], peaks_[b] - 0.12f);
    }
    repaint();
}

void ScopeView::drawScreen (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title) const
{
    const auto frame = area.toFloat();
    g.setGradientFill ({ juce::Colour (0xff34373b), 0.0f, frame.getY(), juce::Colour (0xff26282b), 0.0f, frame.getBottom(), false });
    g.fillRect (frame);
    g.setColour (juce::Colour (0xff6e7175));
    g.drawRect (frame, 1.0f);
    g.setColour (kText);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawText (title, area.withHeight (kHeading), juce::Justification::centred);
    const auto screen = area.withTrimmedTop (kHeading).reduced (8, 8).withTrimmedTop (-4).toFloat();
    g.setColour (juce::Colour (0xff0d0f0e));
    g.fillRoundedRectangle (screen, 5.0f);
}

void ScopeView::drawWave (juce::Graphics& g, juce::Rectangle<float> area) const
{
    g.setColour (kDim.withAlpha (0.25f));
    for (int i = 1; i < 10; ++i)
        g.fillRect (area.getX() + area.getWidth() * static_cast<float> (i) / 10.0f, area.getY(), 1.0f, area.getHeight());
    for (int i = 1; i < 8; ++i)
        g.fillRect (area.getX(), area.getY() + area.getHeight() * static_cast<float> (i) / 8.0f, area.getWidth(), i == 4 ? 2.0f : 1.0f);
    if (wave_.size() < 2)
        return;

    const auto height = static_cast<float> (scale_.getValue()) * area.getHeight() * 0.5f;
    const auto y      = [&] (float x) { return juce::jlimit (area.getY(), area.getBottom(), area.getCentreY() - x * height); };
    juce::Path path;
    const auto pixels = static_cast<int> (area.getWidth());
    const auto count  = static_cast<int> (wave_.size());
    if (count <= 2 * pixels)
        for (int i = 0; i < count; ++i)
        {
            const juce::Point<float> p (area.getX() + area.getWidth() * static_cast<float> (i) / static_cast<float> (count - 1), y (wave_[static_cast<std::size_t> (i)]));
            i == 0 ? path.startNewSubPath (p) : path.lineTo (p);
        }
    else
        for (int x = 0; x < pixels; ++x)
        {
            // Lowest and highest of what falls into one pixel.
            const auto from = wave_.begin() + static_cast<std::ptrdiff_t> (x) * count / pixels, to = wave_.begin() + static_cast<std::ptrdiff_t> (x + 1) * count / pixels;
            const auto [low, high] = std::minmax_element (from, to);
            const auto px = area.getX() + static_cast<float> (x);
            x == 0 ? path.startNewSubPath (px, y (*low)) : path.lineTo (px, y (*low));
            path.lineTo (px, y (*high));
        }
    g.setColour (kTrace.withAlpha (0.25f));
    g.strokePath (path, juce::PathStrokeType (4.5f));
    g.setColour (kTrace);
    g.strokePath (path, juce::PathStrokeType (1.6f));
}

void ScopeView::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto rate = std::max (8000.0, processor_.getSampleRate());
    const auto x    = [&] (double hz) { return area.getX() + area.getWidth() * static_cast<float> (std::log (hz / kLowest) / std::log (kHighest / kLowest)); };
    const auto y    = [&] (float dB) { return juce::jmap (juce::jlimit (kFloor, 0.0f, dB), kFloor, 0.0f, area.getBottom(), area.getY()); };

    g.setFont (juce::FontOptions (10.0f));
    for (const auto hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        g.setColour (kDim.withAlpha (0.25f));
        g.fillRect (x (hz), area.getY(), 1.0f, area.getHeight());
        g.setColour (kDim);
        g.drawText (hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), juce::Rectangle<float> (x (hz) + 3.0f, area.getBottom() - 14.0f, 30.0f, 12.0f), juce::Justification::centredLeft);
    }
    for (int dB = -84; dB < 0; dB += 12)
    {
        g.setColour (kDim.withAlpha (0.25f));
        g.fillRect (area.getX(), y (static_cast<float> (dB)), area.getWidth(), 1.0f);
        g.setColour (kDim);
        g.drawText (juce::String (dB), juce::Rectangle<float> (area.getX() + 4.0f, y (static_cast<float> (dB)) - 12.0f, 30.0f, 12.0f), juce::Justification::centredLeft);
    }

    const auto curve = [&] (const std::vector<float>& levels)
    {
        juce::Path path;
        const auto pixels = static_cast<int> (area.getWidth());
        const auto hzPerBin = rate / static_cast<double> (Spectrum::kSize);
        for (int p = 0; p <= pixels; p += 2)
        {
            const auto hzAt = [&] (int at) { return kLowest * std::pow (kHighest / kLowest, static_cast<double> (at) / pixels); };
            const auto a = hzAt (p) / hzPerBin, b = hzAt (p + 2) / hzPerBin;
            float level;
            if (b - a < 1.0)
            {
                // Fewer bins than pixels: between two of them.
                const auto i = std::min (static_cast<std::size_t> (a), Spectrum::kBins - 2);
                const auto t = static_cast<float> (std::min (1.0, a - static_cast<double> (i)));
                level = levels[i] + t * (levels[i + 1] - levels[i]);
            }
            else
            {
                const auto from = std::min (static_cast<std::size_t> (a), Spectrum::kBins - 1), to = std::min (static_cast<std::size_t> (b) + 1, Spectrum::kBins);
                level = *std::max_element (levels.begin() + static_cast<std::ptrdiff_t> (from), levels.begin() + static_cast<std::ptrdiff_t> (std::max (from + 1, to)));
            }
            const juce::Point<float> point (area.getX() + static_cast<float> (p), y (level));
            p == 0 ? path.startNewSubPath (point) : path.lineTo (point);
        }
        return path;
    };

    auto filled = curve (shown_);
    const auto line = filled;
    filled.lineTo (area.getBottomRight());
    filled.lineTo (area.getBottomLeft());
    filled.closeSubPath();
    g.setGradientFill ({ kAccent.withAlpha (0.55f), 0.0f, area.getY(), kAccent.withAlpha (0.08f), 0.0f, area.getBottom(), false });
    g.fillPath (filled);
    g.setColour (kTrace);
    g.strokePath (line, juce::PathStrokeType (1.4f));
    if (hold_.getToggleState())
    {
        g.setColour (kText.withAlpha (0.45f));
        g.strokePath (curve (peaks_), juce::PathStrokeType (1.0f));
    }
}

void ScopeView::drawImage (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const auto centre = area.getCentre();
    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 4.0f;
    g.setColour (kDim.withAlpha (0.3f));
    g.drawLine (centre.x - radius, centre.y - radius, centre.x + radius, centre.y + radius, 1.0f);
    g.drawLine (centre.x - radius, centre.y + radius, centre.x + radius, centre.y - radius, 1.0f);
    g.setColour (kDim);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText ("L", juce::Rectangle<float> (14.0f, 12.0f).withCentre (centre + juce::Point<float> (-radius + 4.0f, -radius - 0.0f + 14.0f)), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (14.0f, 12.0f).withCentre (centre + juce::Point<float> (radius - 4.0f, -radius + 14.0f)), juce::Justification::centred);
    const auto scale = radius * static_cast<float> (scale_.getValue()) * 0.7071f;
    g.setColour (kTrace.withAlpha (0.45f));
    for (std::size_t i = left_.size() - 2048; i < left_.size(); i += 2)
    {
        // Mono stands upright.
        const auto l = left_[i], r = right_[i];
        const auto p = centre + juce::Point<float> ((r - l) * scale, -(l + r) * scale);
        if (area.contains (p))
            g.fillRect (p.x - 0.8f, p.y - 0.8f, 1.6f, 1.6f);
    }
}

void ScopeView::drawMeters (juce::Graphics& g, juce::Rectangle<int> area) const
{
    const auto y = [&area] (float dB) { return juce::jmap (juce::jlimit (-60.0f, 6.0f, dB), -60.0f, 6.0f, static_cast<float> (area.getBottom() - 22), static_cast<float> (area.getY() + 18)); };
    g.setFont (juce::FontOptions (10.0f));
    const auto scaleX = area.getX() + 6;
    for (const auto dB : { 6, 0, -6, -12, -18, -24, -36, -48, -60 })
    {
        g.setColour (kDim);
        g.drawText (juce::String (dB), scaleX, static_cast<int> (y (static_cast<float> (dB))) - 6, 24, 12, juce::Justification::centredRight);
        g.setColour (kDim.withAlpha (0.25f));
        g.fillRect (static_cast<float> (scaleX + 28), y (static_cast<float> (dB)), static_cast<float> (area.getWidth() - 40), 1.0f);
    }
    const auto width = (area.getWidth() - 52) / 2;
    for (int side = 0; side < 2; ++side)
    {
        const auto& m  = meters_[static_cast<std::size_t> (side)];
        const auto bar = juce::Rectangle<float> (static_cast<float> (scaleX + 32 + side * (width + 6)), y (6.0f), static_cast<float> (width), y (-60.0f) - y (6.0f));
        g.setGradientFill ({ juce::Colour (0xffd8432b), 0.0f, y (3.0f), kLamp, 0.0f, y (-6.0f), false });
        g.setOpacity (0.45f);
        g.fillRect (bar.withTop (y (m.peak)));
        g.setGradientFill ({ juce::Colour (0xffd8432b), 0.0f, y (3.0f), kLamp, 0.0f, y (-6.0f), false });
        g.fillRect (bar.withTop (y (m.rms)).reduced (4.0f, 0.0f));
        g.setColour (kText);
        g.fillRect (bar.getX(), y (m.held) - 1.0f, bar.getWidth(), 2.0f);
        g.setColour (juce::Colour (m.isOver ? 0xffff3020 : 0xff4a2420));
        g.fillRect (bar.getX(), static_cast<float> (area.getY() + 6), bar.getWidth(), 7.0f);
        g.setColour (kText);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText ((side == 0 ? "L " : "R ") + (m.held > -95.0f ? juce::String (m.held, 1) : juce::String ("-")), bar.toNearestInt().withY (area.getBottom() - 18).withHeight (14), juce::Justification::centred);
    }
}

void ScopeView::drawVoices (juce::Graphics& g, juce::Rectangle<int> area) const
{
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    auto lamps       = area.removeFromTop (84);
    const auto cellW = lamps.getWidth() / 8, cellH = lamps.getHeight() / 2;
    for (int i = 0; i < static_cast<int> (kMaxVoices); ++i)
    {
        const auto cell = juce::Rectangle<int> (lamps.getX() + i % 8 * cellW, lamps.getY() + i / 8 * cellH, cellW, cellH);
        const bool on   = ((voices_ >> i) & 1u) != 0;
        const auto lamp = juce::Rectangle<float> (16.0f, 16.0f).withCentre (cell.toFloat().getCentre().translated (0.0f, -7.0f));
        if (on)
        {
            g.setColour (juce::Colour (0x40ff9a3c));
            g.fillEllipse (lamp.expanded (4.0f));
        }
        g.setColour (on ? kLamp : juce::Colour (0xff3a2a20));
        g.fillEllipse (lamp);
        g.setColour (kDim);
        g.drawText (juce::String (i + 1), cell.withTrimmedTop (cellH - 16), juce::Justification::centredTop);
    }

    const auto row = [&] (const juce::String& name, float from, float to, float value, const juce::String& text)
    {
        auto line = area.removeFromTop (30);
        g.setColour (kText);
        g.drawText (name, line.removeFromLeft (104), juce::Justification::centredLeft);
        g.drawText (text, line.removeFromRight (62), juce::Justification::centredRight);
        const auto bar = line.reduced (4, 11).toFloat();
        g.setColour (juce::Colour (0xff2a2c2e));
        g.fillRect (bar);
        const auto at = [&] (float v) { return juce::jmap (v, from, to, bar.getX(), bar.getRight()); };
        const auto zero = at (0.0f), end = at (juce::jlimit (from, to, value));
        g.setColour (value < 0.0f && from < -0.5f && to > 0.5f ? juce::Colour (0xffd8432b) : kLamp);
        g.fillRect (std::min (zero, end), bar.getY(), std::max (2.0f, std::abs (end - zero)), bar.getHeight());
    };
    const auto reduction = decibels (reduction_);
    row ("LIMITER", 0.0f, 12.0f, -reduction, reduction < -0.05f ? juce::String (reduction, 1) + " dB" : "0 dB");
    row ("CORRELATION", -1.0f, 1.0f, correlation_, juce::String (correlation_, 2));
}

void ScopeView::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff17181a));
    const auto inside = [] (juce::Rectangle<int> area) { return area.withTrimmedTop (kHeading).reduced (12, 10).withTrimmedTop (-4).toFloat(); };
    drawScreen (g, waveArea_, "OSCILLOSCOPE");
    drawWave (g, inside (waveArea_));
    drawScreen (g, spectrumArea_, "SPECTRUM");
    drawSpectrum (g, inside (spectrumArea_));
    drawScreen (g, imageArea_, "STEREO IMAGE");
    drawImage (g, inside (imageArea_));
    drawScreen (g, meterArea_, "LEVEL");
    drawMeters (g, inside (meterArea_).toNearestInt());
    drawScreen (g, voiceArea_, "VOICES");
    drawVoices (g, inside (voiceArea_).toNearestInt().reduced (6, 6));
}

void ScopeView::resized()
{
    constexpr int gap = 6;
    auto area = getLocalBounds();
    auto bar  = area.removeFromTop (32).withTrimmedBottom (4);
    const auto place = [&bar] (juce::Component& c, int width, int after) { c.setBounds (bar.removeFromLeft (width)); bar.removeFromLeft (after); };
    place (freeze_, 90, 16);
    place (timeLabel_, 42, 0);
    place (time_, 260, 16);
    place (scaleLabel_, 58, 0);
    place (scale_, 260, 16);
    place (hold_, 80, 0);

    auto side = area.removeFromRight (360);
    area.removeFromRight (gap);
    waveArea_ = area.removeFromTop ((area.getHeight() - gap) / 2);
    area.removeFromTop (gap);
    spectrumArea_ = area;
    voiceArea_    = side.removeFromBottom (210);
    side.removeFromBottom (gap);
    imageArea_ = side.removeFromTop (300);
    side.removeFromTop (gap);
    meterArea_ = side;
}

} // namespace mm
