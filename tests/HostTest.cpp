/** Loads the built VST3 through JUCE's plugin host, exactly as a DAW would, and checks
    scanning, audio, parameters, state restoration, sample rates and the editor.
    Usage: mm_host_test <path to .vst3> [--editor]
           mm_host_test <path to .vst3> --save <file>   writes the state after changing the VCO 1 range
           mm_host_test <path to .vst3> --load <file>   loads a state and prints every parameter */

#include "../source/plugin/StateMigration.h"
#include "params/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
        failures += ok ? 0 : 1;
    }

    juce::AudioProcessorParameter* find (juce::AudioPluginInstance& plugin, const juce::String& name)
    {
        for (auto* p : plugin.getParameters())
            if (p->getName (128) == name)
                return p;
        return nullptr;
    }

    float play (juce::AudioPluginInstance& plugin, double rate, int blockSize, bool noteOn, int blocks)
    {
        plugin.setRateAndBufferSizeDetails (rate, blockSize);
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin.getTotalNumOutputChannels()), blockSize);
        float peak = 0.0f;
        for (int i = 0; i < blocks; ++i)
        {
            juce::MidiBuffer midi;
            if (i == 0)
                midi.addEvent (noteOn ? juce::MidiMessage::noteOn (1, 48, 0.8f) : juce::MidiMessage::noteOff (1, 48), 5);
            buffer.clear();
            plugin.processBlock (buffer, midi);
            peak = buffer.getMagnitude (0, blockSize);
        }
        return peak;
    }
}

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: mm_host_test <plugin.vst3> [--editor]\n";
        return 2;
    }

    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, juce::String::fromUTF8 (argv[1]));
    check (found.size() == 1, "one plugin found in the bundle");
    if (found.isEmpty())
        return 1;
    check (found[0]->isInstrument, "reported as an instrument");

    if (argc > 3)
    {
        const juce::String mode (argv[2]);
        const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (argv[3])));
        juce::String error;
        const auto plugin = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
        if (plugin == nullptr)
            return 1;
        plugin->prepareToPlay (48000.0, 512);
        juce::MemoryBlock state;
        if (mode == "--save")
        {
            if (auto* range = find (*plugin, "VCO 1 Range"))
                range->setValueNotifyingHost (0.25f);
            (void) play (*plugin, 48000.0, 512, true, 4);
            plugin->getStateInformation (state);
            return file.replaceWithData (state.getData(), state.getSize()) ? 0 : 1;
        }
        if (! file.loadFileAsData (state))
            return 1;
        plugin->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        (void) play (*plugin, 48000.0, 512, true, 4);
        for (const auto* p : plugin->getParameters())
            std::cout << p->getName (64) << " = " << p->getCurrentValueAsText() << '\n';
        return 0;
    }

    const auto create = [&]
    {
        juce::String error;
        auto plugin = format.createInstanceFromDescription (*found[0], 48000.0, 512, error);
        check (plugin != nullptr, "instance created " + error);
        return plugin;
    };

    auto plugin = create();
    if (plugin == nullptr)
        return 1;

    for (const auto& spec : mm::kParameters)
        check (find (*plugin, juce::String (spec.name.data(), spec.name.size())) != nullptr,
               "parameter visible: " + juce::String (spec.name.data(), spec.name.size()));

    for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const auto block : { 32, 480, 2048 })
        {
            plugin->prepareToPlay (rate, block);
            const auto settle   = juce::roundToInt (rate * 0.4 / block) + 2;
            const auto sounding = play (*plugin, rate, block, true, settle);
            const auto silent   = play (*plugin, rate, block, false, settle);
            check (sounding > 0.02f && sounding < 1.0f && silent < 1.0e-6f,
                   "note on and off at " + juce::String (rate) + " Hz, block " + juce::String (block));
            plugin->releaseResources();
        }

    auto* level    = find (*plugin, "Master Level");
    auto* waveform = find (*plugin, "VCO 1 Waveform");
    auto* glide    = find (*plugin, "Glide");
    auto* cutoff   = find (*plugin, "Filter Cutoff");
    if (level == nullptr || waveform == nullptr || glide == nullptr || cutoff == nullptr)
        return 1;

    plugin->prepareToPlay (48000.0, 512);
    const auto loud = play (*plugin, 48000.0, 512, true, 60);
    level->setValueNotifyingHost (0.0f);
    const auto quiet = play (*plugin, 48000.0, 512, true, 60);
    check (quiet < loud * 0.02f, "automating the level changes the sound");

    level->setValueNotifyingHost (0.8f);
    cutoff->setValueNotifyingHost (0.42f);
    waveform->setValueNotifyingHost (0.75f);
    glide->setValueNotifyingHost (0.5f);
    (void) play (*plugin, 48000.0, 512, false, 4);

    if (auto* mode = find (*plugin, "Voice Mode"))
    {
        // A chord, the sustain pedal and a system exclusive message, as MIDI.
        mode->setValueNotifyingHost (1.0f);
        juce::AudioBuffer<float> buffer (juce::jmax (2, plugin->getTotalNumOutputChannels()), 512);
        const auto run = [&] (std::initializer_list<juce::MidiMessage> messages, int blocks)
        {
            juce::MidiBuffer midi;
            for (const auto& m : messages)
                midi.addEvent (m, 3);
            for (int i = 0; i < blocks; ++i)
            {
                buffer.clear();
                plugin->processBlock (buffer, midi);
                midi.clear();
            }
            return buffer.getMagnitude (0, 512);
        };
        const juce::uint8 sysex[] { 0x7e, 0x7f, 0x06, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
        (void) run ({}, 100);
        run ({ juce::MidiMessage::createSysExMessage (sysex, sizeof (sysex)), juce::MidiMessage::controllerEvent (1, 64, 127),
               juce::MidiMessage::noteOn (1, 48, 0.8f), juce::MidiMessage::noteOn (1, 55, 0.8f), juce::MidiMessage::noteOn (1, 64, 0.8f) }, 20);
        const auto held = run ({ juce::MidiMessage::noteOff (1, 48), juce::MidiMessage::noteOff (1, 55), juce::MidiMessage::noteOff (1, 64) }, 60);
        const auto ended = run ({ juce::MidiMessage::controllerEvent (1, 64, 0) }, 100);
        check (held > 0.01f && ended < 1.0e-6f, "poly chord is held by the pedal and ends with it");
    }

    juce::MemoryBlock state;
    plugin->getStateInformation (state);
    plugin->releaseResources();

    auto second = create();
    if (second == nullptr)
        return 1;
    second->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    second->prepareToPlay (48000.0, 512);
    (void) play (*second, 48000.0, 512, false, 4);

    const auto matches = [&] (const juce::String& name)
    {
        const auto* a = find (*plugin, name);
        const auto* b = find (*second, name);
        return a != nullptr && b != nullptr && std::abs (a->getValue() - b->getValue()) < 1.0e-4f;
    };
    check (matches ("Master Level") && matches ("VCO 1 Waveform") && matches ("Glide") && matches ("Filter Cutoff") && matches ("Voice Mode"), "a new instance restores the saved state");

    const char rubbish[] = "this is not a preset";
    second->setStateInformation (rubbish, sizeof (rubbish));
    (void) play (*second, 48000.0, 512, false, 4);
    check (matches ("Master Level"), "damaged state is ignored");

    {
        // A project from release 0.1 numbered the ranges without "LO" and knew nothing of the filter.
        juce::ValueTree old { "PARAMETERS" };
        old.appendChild ({ "PARAM", { { "id", "vco1.range" }, { "value", 1.0f } } }, nullptr); // 16'
        mm::migrateFrom1To2 (old);
        const auto value = [&] (const char* id) { return static_cast<float> (old.getChildWithProperty ("id", id).getProperty ("value")); };
        check (juce::exactlyEqual (value ("vco1.range"), 2.0f) && juce::exactlyEqual (value ("filter.cutoff"), 20000.0f)
                   && juce::exactlyEqual (value ("vco2.level"), 0.0f), "release 0.1 state is migrated");
    }

    check (plugin->getBusCount (true) == 1, "external input bus is offered");

    if (argc > 2)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (plugin->createEditorAndMakeActive());
        check (editor != nullptr, "editor opens");
    }

    std::cout << failures << " failed checks\n";
    return failures == 0 ? 0 : 1;
}
