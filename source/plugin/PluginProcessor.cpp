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

    constexpr int kStateVersion = 7;
    const juce::Identifier kStateTag { "MM_STATE" };
    const juce::Identifier kVersionAttribute { "version" };
    const juce::Identifier kParametersTag { "PARAMETERS" };
    const juce::Identifier kPatchTag { "PATCH" };
    const juce::Identifier kSequenceTag { "SEQUENCE" };
    const juce::Identifier kCabinetTag { "CABINET" };
    constexpr std::size_t kMaxUndo = 100;
    const juce::Identifier kTextAttribute { "text" };
}

PluginProcessor::PluginProcessor (const juce::File& presetFolder)
    : AudioProcessor (BusesProperties()
                          .withInput ("External", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      hostParameters_ (*this, nullptr, kParametersTag, createHostParameters()),
      presets_ (*this, presetFolder)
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

        if (message.isMidiClock())
            as (Type::clockTick, 0.0f);
        else if (message.isMidiStart())
            as (Type::clockStart, 0.0f);
        else if (message.isMidiContinue())
            as (Type::clockContinue, 0.0f);
        else if (message.isMidiStop())
            as (Type::clockStop, 0.0f);
        else if (message.isNoteOn())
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

void PluginProcessor::readTransport() noexcept
{
    // The standalone application has a play head that never plays. It counts as having none.
    Transport transport;
    if (wrapperType != wrapperType_Standalone)
        if (auto* const host = getPlayHead())
            if (const auto position = host->getPosition())
            {
                transport.known   = true;
                transport.playing = position->getIsPlaying();
                transport.tempo   = position->getBpm().orFallback (0.0);
                if (const auto beat = position->getPpqPosition())
                {
                    transport.hasBeat = true;
                    transport.beat    = *beat;
                }
            }
    engine_.setTransport (transport);
}

/** Sends what the sequencer and the arpeggiator play to the host, if the user wants that. */
void PluginProcessor::writePlayedNotes (juce::MidiBuffer& midi)
{
    if (engine_.parameters().get (ParamId::midiOutput) < 0.5f)
    {
        // Switched off in the middle of a note: whoever plays it must still hear its end.
        for (int note = 0; sentNotes_.any() && note < 128; ++note)
            if (sentNotes_.test (static_cast<std::size_t> (note)))
            {
                midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
                sentNotes_.reset (static_cast<std::size_t> (note));
            }
        return;
    }
    for (const auto& e : engine_.playedNotes())
    {
        const bool isOn = e.type == NoteEvent::Type::noteOn;
        // A velocity of zero would mean note-off.
        midi.addEvent (isOn ? juce::MidiMessage::noteOn (1, e.note, static_cast<juce::uint8> (juce::jlimit (1, 127, juce::roundToInt (e.value * 127.0f))))
                            : juce::MidiMessage::noteOff (1, e.note), e.offset);
        sentNotes_.set (e.note & 127u, isOn);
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

    readTransport();

    engine_.process (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(),
                     buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), frames,
                     std::span<const NoteEvent> (events_));
    if (getTotalNumOutputChannels() > 0)
        tap_.write (buffer.getReadPointer (0), buffer.getReadPointer (getTotalNumOutputChannels() > 1 ? 1 : 0), frames);
    writePlayedNotes (midi);
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)  { processAny (buffer, midi); }
void PluginProcessor::processBlock (juce::AudioBuffer<double>& buffer, juce::MidiBuffer& midi) { processAny (buffer, midi); }

void PluginProcessor::markChanged()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

std::vector<std::string> PluginProcessor::editPatch (const Patch& patch)
{
    const auto before = engine_.patch();
    auto problems     = engine_.setPatch (patch);
    if (problems.empty())
    {
        if (! (before == patch))
        {
            undo_.push_back (before);
            redo_.clear();
            if (undo_.size() > kMaxUndo)
                undo_.erase (undo_.begin());
        }
        patchChanges_.sendChangeMessage();
        markChanged();
    }
    return problems;
}

void PluginProcessor::rememberPatch()
{
    undo_.push_back (engine_.patch());
    redo_.clear();
    if (undo_.size() > kMaxUndo)
        undo_.erase (undo_.begin());
}

bool PluginProcessor::undoPatch()
{
    // A gesture that changed nothing in the end left a step that would seem to do nothing.
    const auto now = engine_.patch();
    while (! undo_.empty() && undo_.back() == now)
        undo_.pop_back();
    if (undo_.empty())
        return false;
    (void) engine_.setPatch (undo_.back());
    undo_.pop_back();
    redo_.push_back (now);
    patchChanges_.sendChangeMessage();
    markChanged();
    return true;
}

bool PluginProcessor::redoPatch()
{
    if (redo_.empty())
        return false;
    undo_.push_back (engine_.patch());
    (void) engine_.setPatch (redo_.back());
    redo_.pop_back();
    patchChanges_.sendChangeMessage();
    markChanged();
    return true;
}

CabinetLayout PluginProcessor::cabinetLayout() const
{
    const juce::ScopedLock lock (layoutLock_);
    return layout_;
}

void PluginProcessor::setCabinetLayout (const CabinetLayout& layout)
{
    {
        const juce::ScopedLock lock (layoutLock_);
        if (layout_ == layout)
            return;
        layout_ = layout;
    }
    markChanged();
}

float PluginProcessor::knob (ParamId id) const noexcept { return hostValues_[indexOf (id)]->load (std::memory_order_relaxed); }

void PluginProcessor::turnKnob (ParamId id, float value)
{
    auto* const p         = hostParameters_.getParameter (toJuce (specFor (id).id));
    const auto normalised = p->convertTo0to1 (value);
    if (std::abs (p->getValue() - normalised) > 1.0e-6f)
        p->setValueNotifyingHost (normalised);
}

void PluginProcessor::soundReplaced()
{
    undo_.clear();
    redo_.clear();
    patchChanges_.sendChangeMessage();
    markChanged();
}

void PluginProcessor::editSequence (const Sequence& sequence)
{
    engine_.setSequence (sequence);
    patchChanges_.sendChangeMessage();
    markChanged();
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
    state.appendChild (presets_.toState(), nullptr);
    state.appendChild ({ kCabinetTag, { { kTextAttribute, juce::String (toText (cabinetLayout())) } } }, nullptr);
    state.appendChild ({ kSequenceTag, { { kTextAttribute, juce::String (toText (engine_.sequence())) } } }, nullptr);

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
    Sequence sequence;
    (void) fromText (state.getChildWithName (kSequenceTag).getProperty (kTextAttribute).toString().toStdString(), sequence, problems);
    for (const auto& problem : problems)
        juce::Logger::writeToLog ("State: " + juce::String (problem));
    engine_.setPatch (patch);
    engine_.setSequence (sequence);
    auto layout = CabinetLayout::standard(); // also for projects that have none
    (void) fromText (state.getChildWithName (kCabinetTag).getProperty (kTextAttribute).toString().toStdString(), layout);
    setCabinetLayout (layout);
    presets_.fromState (state.getChildWithName ("PRESETS"));
    patchChanges_.sendChangeMessage();
}

} // namespace mm

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new mm::PluginProcessor();
}
