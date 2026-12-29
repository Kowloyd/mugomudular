#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "StateMigration.h"

namespace mm
{

namespace
{
    // More than a dense MPE stream produces in one block. Filled to the brim, the
    // list drops controller data but never a note-off; see collectEvents().
    constexpr std::size_t kMaxEventsPerBlock = 4096;
    constexpr std::size_t kReservedForNoteOffs = 512;

    constexpr int kStateVersion = 2;
    const juce::Identifier kStateTag { "MM_STATE" };
    const juce::Identifier kVersionAttribute { "version" };
    const juce::Identifier kParametersTag { "PARAMETERS" };
}

PluginProcessor::PluginProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("External", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      hostParameters_ (*this, nullptr, kParametersTag, createHostParameters())
{
    for (std::size_t i = 0; i < kNumParams; ++i)
    {
        hostValues_[i] = hostParameters_.getRawParameterValue (toJuce (kParameters[i].id));
        jassert (hostValues_[i] != nullptr);
    }
    events_.reserve (kMaxEventsPerBlock);
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto input  = layout.getMainInputChannelSet();
    const auto output = layout.getMainOutputChannelSet();
    if (! input.isDisabled() && input != juce::AudioChannelSet::mono() && input != juce::AudioChannelSet::stereo())
        return false;
    return output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo();
}

void PluginProcessor::prepareToPlay (double sampleRate, int)
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        engine_.parameters().set (static_cast<ParamId> (i), hostValues_[i]->load());
    engine_.prepare (sampleRate);
    keyboard_.reset();
}

void PluginProcessor::reset()
{
    engine_.reset();
}

void PluginProcessor::collectEvents (const juce::MidiBuffer& midi, int numFrames)
{
    events_.clear();

    for (const auto metadata : midi)
    {
        const auto message = metadata.getMessage(); // three bytes or fewer never allocate
        NoteEvent event;
        event.offset  = juce::jlimit (0, juce::jmax (0, numFrames - 1), metadata.samplePosition);
        event.channel = static_cast<std::uint8_t> (juce::jmax (0, message.getChannel() - 1));

        if (message.isNoteOn())
        {
            event.type  = NoteEvent::Type::noteOn;
            event.note  = static_cast<std::uint8_t> (message.getNoteNumber());
            event.value = message.getFloatVelocity();
        }
        else if (message.isNoteOff())
        {
            event.type = NoteEvent::Type::noteOff;
            event.note = static_cast<std::uint8_t> (message.getNoteNumber());
        }
        else if (message.isPitchWheel())
        {
            const auto centred = message.getPitchWheelValue() - 8192;
            event.type  = NoteEvent::Type::pitchBend;
            event.value = static_cast<float> (centred) / (centred < 0 ? 8192.0f : 8191.0f);
        }
        else if (message.isAllNotesOff())
        {
            event.type = NoteEvent::Type::allNotesOff;
        }
        else if (message.isAllSoundOff())
        {
            event.type = NoteEvent::Type::allSoundOff;
        }
        else
        {
            continue;
        }

        const bool ends  = event.type != NoteEvent::Type::noteOn && event.type != NoteEvent::Type::pitchBend;
        const auto limit = ends ? kMaxEventsPerBlock : kMaxEventsPerBlock - kReservedForNoteOffs;
        if (events_.size() < limit)
            events_.push_back (event);
    }
}

template <typename Sample>
void PluginProcessor::processAny (juce::AudioBuffer<Sample>& buffer, juce::MidiBuffer& midi)
{
    const auto frames = buffer.getNumSamples();

    keyboard_.processNextMidiBuffer (midi, 0, frames, true);
    collectEvents (midi, frames);
    midi.clear();

    for (std::size_t i = 0; i < kNumParams; ++i)
        engine_.parameters().set (static_cast<ParamId> (i), hostValues_[i]->load (std::memory_order_relaxed));

    engine_.process (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(),
                     buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), frames,
                     std::span<const NoteEvent> (events_));
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)  { processAny (buffer, midi); }
void PluginProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi) { processAny (buffer, midi); }

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    juce::ValueTree state { kStateTag };
    state.setProperty (kVersionAttribute, kStateVersion, nullptr);
    state.appendChild (hostParameters_.copyState(), nullptr);

    if (const auto xml = state.createXml())
        copyXmlToBinary (*xml, destination);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return; // damaged or foreign data: keep the current sound

    const auto state      = juce::ValueTree::fromXml (*xml);
    const auto parameters = state.getChildWithName (kParametersTag);
    const int version     = state.getProperty (kVersionAttribute, 0);

    if (! state.hasType (kStateTag) || version < 1 || ! parameters.isValid())
        return;

    // One step per version. State from a newer release loads too: unknown parameters are
    // ignored, missing ones take defaults.
    auto migrated = parameters.createCopy();
    if (version < 2)
        migrateFrom1To2 (migrated);
    hostParameters_.replaceState (migrated);
}

} // namespace mm

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new mm::PluginProcessor();
}
