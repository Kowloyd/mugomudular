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

    constexpr int kStateVersion = 4;
    const juce::Identifier kStateTag { "MM_STATE" };
    const juce::Identifier kVersionAttribute { "version" };
    const juce::Identifier kParametersTag { "PARAMETERS" };
    const juce::Identifier kPatchTag { "PATCH" };
    const juce::Identifier kTextAttribute { "text" };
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
    keyboard_.observe ({ 0, NoteEvent::Type::allSoundOff });
}

void PluginProcessor::reset()
{
    engine_.reset();
}

void PluginProcessor::addEvent (const NoteEvent& event) noexcept
{
    // Whatever could leave a note hanging if it were lost may use the reserved space.
    const bool ends  = event.type == NoteEvent::Type::noteOff || event.type == NoteEvent::Type::allNotesOff
                    || event.type == NoteEvent::Type::allSoundOff || event.type == NoteEvent::Type::sustain;
    const auto limit = ends ? kMaxEventsPerBlock : kMaxEventsPerBlock - kReservedForNoteOffs;
    if (events_.size() < limit)
    {
        events_.push_back (event);
        keyboard_.observe (event);
    }
}

void PluginProcessor::collectEvents (const juce::MidiBuffer& midi, int numFrames)
{
    using Type = NoteEvent::Type;

    events_.clear();
    keyboard_.collect ([this] (const NoteEvent& e) { addEvent (e); });

    for (const auto metadata : midi)
    {
        if (metadata.numBytes > 3)
            continue; // system exclusive; copying it would allocate

        const auto message = metadata.getMessage();
        NoteEvent event;
        event.offset  = juce::jlimit (0, juce::jmax (0, numFrames - 1), metadata.samplePosition);
        event.channel = static_cast<std::uint8_t> (juce::jmax (0, message.getChannel() - 1));

        const auto as = [&] (Type type, float value, int note = 0)
        {
            event.type  = type;
            event.value = value;
            event.note  = static_cast<std::uint8_t> (note);
            addEvent (event);
        };

        if (message.isNoteOn())
            as (Type::noteOn, message.getFloatVelocity(), message.getNoteNumber());
        else if (message.isNoteOff())
            as (Type::noteOff, 0.0f, message.getNoteNumber());
        else if (message.isPitchWheel())
        {
            const auto centred = message.getPitchWheelValue() - 8192;
            as (Type::pitchBend, static_cast<float> (centred) / (centred < 0 ? 8192.0f : 8191.0f));
        }
        else if (message.isChannelPressure())
            as (Type::channelPressure, static_cast<float> (message.getChannelPressureValue()) / 127.0f);
        else if (message.isAftertouch())
            as (Type::polyPressure, static_cast<float> (message.getAfterTouchValue()) / 127.0f, message.getNoteNumber());
        else if (message.isAllNotesOff())
            as (Type::allNotesOff, 0.0f);
        else if (message.isAllSoundOff())
            as (Type::allSoundOff, 0.0f);
        else if (message.isController())
        {
            const auto value = static_cast<float> (message.getControllerValue()) / 127.0f;
            switch (message.getControllerNumber())
            {
                case 1:   as (Type::modWheel, value); break;
                case 11:  as (Type::expressionPedal, value); break;
                case 64:  as (Type::sustain, message.getControllerValue() >= 64 ? 1.0f : 0.0f); break;
                case 74:  as (Type::timbre, value); break;
                case 121: as (Type::resetControllers, 0.0f); break;
                default:  break;
            }
        }
    }
}

template <typename Sample>
void PluginProcessor::processAny (juce::AudioBuffer<Sample>& buffer, juce::MidiBuffer& midi)
{
    const auto frames = buffer.getNumSamples();

    collectEvents (midi, frames);
    midi.clear();

    for (std::size_t i = 0; i < kNumParams; ++i)
        engine_.parameters().set (static_cast<ParamId> (i), hostValues_[i]->load (std::memory_order_relaxed));

    double tempo = 0.0;
    if (auto* const host = getPlayHead())
        if (const auto position = host->getPosition())
            if (const auto bpm = position->getBpm())
                tempo = *bpm;
    engine_.setHostTempo (tempo);

    engine_.process (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(),
                     buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), frames,
                     std::span<const NoteEvent> (events_));
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)  { processAny (buffer, midi); }
void PluginProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi) { processAny (buffer, midi); }

void PluginProcessor::markChanged()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

std::vector<std::string> PluginProcessor::editPatch (const Patch& patch)
{
    auto problems = engine_.setPatch (patch);
    if (problems.empty())
    {
        patchChanges_.sendChangeMessage();
        markChanged();
    }
    return problems;
}

void PluginProcessor::setCableGain (const Cable& cable, float gain)
{
    if (engine_.setCableGain (cable.from, cable.to, gain))
        markChanged();
}

void PluginProcessor::setModuleValue (const std::string& module, std::size_t parameter, float value)
{
    if (engine_.setModuleValue (module, parameter, value))
        markChanged();
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destination)
{
    juce::ValueTree state { kStateTag };
    state.setProperty (kVersionAttribute, kStateVersion, nullptr);
    state.appendChild (hostParameters_.copyState(), nullptr);
    state.appendChild ({ kPatchTag, { { kTextAttribute, juce::String (toText (engine_.patch())) } } }, nullptr);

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

    // Before version 3 the wiring was fixed; the classic patch is that wiring.
    auto patch = Patch::classic();
    std::vector<std::string> problems;
    (void) fromText (state.getChildWithName (kPatchTag).getProperty (kTextAttribute).toString().toStdString(), patch, problems);
    for (const auto& problem : problems)
        juce::Logger::writeToLog ("Patch: " + juce::String (problem));
    engine_.setPatch (patch);
    patchChanges_.sendChangeMessage();
}

} // namespace mm

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new mm::PluginProcessor();
}
