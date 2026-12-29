#include "HostParameters.h"

namespace mm
{

namespace
{
    juce::NormalisableRange<float> rangeFor (const ParameterSpec& spec)
    {
        return { spec.min, spec.max,
                 [&spec] (float, float, float n)     { return fromNormalised (spec, n); },
                 [&spec] (float, float, float plain) { return toNormalised (spec, plain); },
                 [&spec] (float, float, float plain) { return sanitise (spec, plain); } };
    }

    std::unique_ptr<juce::RangedAudioParameter> createOne (const ParameterSpec& spec)
    {
        const juce::ParameterID id { toJuce (spec.id), spec.versionAdded };
        const auto name = toJuce (spec.name);

        // The host shows the unit separately, so the text must not repeat it.
        const auto withoutUnit = [&spec] (float v, int)
        {
            auto text = toJuce (toText (spec, v));
            return spec.unit.empty() ? text : text.dropLastCharacters (static_cast<int> (spec.unit.size()) + 1);
        };
        const auto parse = [&spec] (const juce::String& t) { return fromText (spec, t.toStdString()); };

        switch (spec.scale)
        {
            case ParamScale::choice:
            {
                juce::StringArray choices;
                for (const auto choice : spec.choices)
                    choices.add (toJuce (choice));
                return std::make_unique<juce::AudioParameterChoice> (
                    id, name, choices, static_cast<int> (spec.def),
                    juce::AudioParameterChoiceAttributes().withAutomatable (spec.automatable));
            }

            case ParamScale::integer:
                return std::make_unique<juce::AudioParameterInt> (
                    id, name, static_cast<int> (spec.min), static_cast<int> (spec.max), static_cast<int> (spec.def),
                    juce::AudioParameterIntAttributes().withLabel (toJuce (spec.unit)).withAutomatable (spec.automatable));

            case ParamScale::linear:
            case ParamScale::power:
            case ParamScale::logarithmic:
                break;
        }

        return std::make_unique<juce::AudioParameterFloat> (
            id, name, rangeFor (spec), spec.def,
            juce::AudioParameterFloatAttributes()
                .withLabel (toJuce (spec.unit))
                .withAutomatable (spec.automatable)
                .withStringFromValueFunction (withoutUnit)
                .withValueFromStringFunction (parse));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout createHostParameters()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& spec : kParameters)
        layout.add (createOne (spec));
    return layout;
}

} // namespace mm
