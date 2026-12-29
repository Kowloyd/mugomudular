#pragma once

#include "PanelWidgets.h"
#include "PluginProcessor.h"

#include "analysis/Spectrum.h"

#include <array>
#include <vector>

namespace mm
{

/** The instruments of the laboratory: oscilloscope, spectrum, stereo image, meters and lamps for the voices.
    They look at a copy of the output, which is made only while this page is open. */
class ScopeView final : public juce::Component, private juce::Timer
{
public:
    explicit ScopeView (PluginProcessor&);
    ~ScopeView() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    /** Takes the newest sound, as the timer does. */
    void update();

private:
    void timerCallback() override { update(); }
    void drawScreen (juce::Graphics&, juce::Rectangle<int>, const juce::String& title) const;
    void drawWave (juce::Graphics&, juce::Rectangle<float>) const;
    void drawSpectrum (juce::Graphics&, juce::Rectangle<float>) const;
    void drawImage (juce::Graphics&, juce::Rectangle<float>) const;
    void drawMeters (juce::Graphics&, juce::Rectangle<int>) const;
    void drawVoices (juce::Graphics&, juce::Rectangle<int>) const;

    static constexpr float kFloor = -96.0f;

    struct Meter { float rms = -96.0f, peak = -96.0f, held = -96.0f; int heldFor = 0; bool isOver = false; };

    PluginProcessor& processor_;
    std::vector<float> left_, right_;
    std::vector<float> wave_;             ///< mono, starting at the trigger
    std::vector<float> levels_, shown_, peaks_, mono_;
    std::array<Meter, 2> meters_;
    Spectrum spectrum_;
    float correlation_ = 0.0f, reduction_ = 1.0f;
    std::uint32_t voices_ = 0;
    std::uint64_t seen_ = 0;

    juce::Rectangle<int> waveArea_, spectrumArea_, imageArea_, meterArea_, voiceArea_;
    juce::Slider time_, scale_;
    juce::Label timeLabel_ { {}, "TIME" }, scaleLabel_ { {}, "HEIGHT" };
    juce::TextButton freeze_ { "FREEZE" }, hold_ { "PEAKS" };
};

} // namespace mm
