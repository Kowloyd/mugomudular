#pragma once

#include "params/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace mm
{

/** Builds the host-visible parameters from the core's table. */
[[nodiscard]] juce::AudioProcessorValueTreeState::ParameterLayout createHostParameters();

[[nodiscard]] inline juce::String toJuce (std::string_view s)
{
    return juce::String::fromUTF8 (s.data(), static_cast<int> (s.size()));
}

} // namespace mm
