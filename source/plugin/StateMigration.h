#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <utility>

namespace mm
{

/** Version 2 put "LO" in front of the VCO ranges and added the rest of the voice. An old
    project held one raw oscillator, so everything new is set to stay out of its way. */
inline void migrateFrom1To2 (juce::ValueTree& parameters)
{
    const auto entry = [&] (const juce::String& id)
    {
        auto child = parameters.getChildWithProperty ("id", id);
        if (! child.isValid())
        {
            child = juce::ValueTree { "PARAM" };
            child.setProperty ("id", id, nullptr);
            parameters.appendChild (child, nullptr);
        }
        return child;
    };

    auto range = entry ("vco1.range");
    range.setProperty ("value", static_cast<float> (range.getProperty ("value", 2.0f)) + 1.0f, nullptr);

    for (const auto& [id, value] : std::initializer_list<std::pair<const char*, float>> {
             { "vco2.level", 0.0f }, { "filter.drive", 0.0f }, { "analog.amount", 0.0f }, { "filter.cutoff", 20000.0f }, { "filter.resonance", 0.0f },
             { "filter.track", 0.0f }, { "filter.env", 0.0f }, { "env1.attack", 3.0f }, { "env1.sustain", 100.0f },
             { "env1.release", 25.0f }, { "env1.velocity", 0.0f } })
        entry (id).setProperty ("value", value, nullptr);
}
} // namespace mm
