/** Tests the plugin's own classes directly: patch editing, state and the lists in the patch view.
    Usage: mm_plugin_test [directory for screenshots]   (screenshots need a display) */

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <iostream>

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
        failures += ok ? 0 : 1;
    }

    float play (mm::PluginProcessor& p, int blocks)
    {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.9f), 0);
        float peak = 0.0f;
        for (int i = 0; i < blocks; ++i)
        {
            buffer.clear();
            p.processBlock (buffer, midi);
            midi.clear();
            peak = buffer.getMagnitude (0, 512);
        }
        return peak;
    }

    void prepare (mm::PluginProcessor& p)
    {
        p.setPlayConfigDetails (0, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
    }

    mm::Patch example()
    {
        auto p = mm::Patch::classic();
        const auto vco    = p.addModule ("vco")->id;
        const auto filter = p.addModule ("filter.multimode")->id;
        const auto env    = p.addModule ("env")->id;
        auto& m = *p.findModule (vco);
        m.values[1]   = 0.0f; // LO
        m.controls[3] = 4;
        p.cables.push_back ({ { vco, "triangle" }, { filter, "cutoff" }, 0.8f });
        p.cables.push_back ({ { "vco4", "saw" }, { filter, "in" }, -0.5f });
        p.cables.push_back ({ { filter, "out" }, { "amp", "in" }, 1.0f });
        p.cables.push_back ({ { "keyboard", "gate" }, { env, "gate" }, 1.0f });
        p.cables.push_back ({ { filter, "out" }, { vco, "fm.exp" }, 0.25f });
        p.bypassed.push_back (filter);
        return p;
    }
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI juceRuntime;

    mm::PluginProcessor first;
    prepare (first);
    check (first.engine().patch() == mm::Patch::classic(), "a new instance has the classic patch");
    check (play (first, 40) > 0.01f, "and plays");

    const auto patch = example();
    check (first.editPatch (patch).empty(), "an edited patch is accepted");
    check (play (first, 40) > 0.01f, "and plays");

    auto broken = patch;
    broken.cables.push_back ({ { "nobody", "out" }, { "amp", "in" }, 1.0f });
    check (! first.editPatch (broken).empty() && first.engine().patch() == patch, "a broken one is refused with a reason");
    first.setCableGain (patch.cables.back(), 0.1f);
    first.setModuleValue (patch.modules[0].id, 3, 42.0f);

    juce::MemoryBlock state;
    first.getStateInformation (state);

    mm::PluginProcessor beforePrepare, afterPrepare;
    beforePrepare.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    prepare (beforePrepare);
    prepare (afterPrepare);
    afterPrepare.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    const auto expected = first.engine().patch();
    check (expected.cables.back().gain == 0.1f && expected.modules[0].values[3] == 42.0f, "small edits are part of the patch");
    check (beforePrepare.engine().patch() == expected && afterPrepare.engine().patch() == expected, "state restores the patch, before or after preparing");
    check (play (beforePrepare, 40) > 0.01f && play (afterPrepare, 40) > 0.01f, "and the restored patch plays");

    juce::MemoryBlock other;
    mm::PluginProcessor().getStateInformation (other);
    afterPrepare.setStateInformation (other.getData(), static_cast<int> (other.getSize()));
    check (afterPrepare.engine().patch() == mm::Patch::classic(), "loading another state replaces the patch");

    if (argc > 1)
    {
        const juce::File folder { juce::String::fromUTF8 (argv[1]) };
        const auto choose = [&] (const char* id, float value)
        {
            if (auto* p = first.hostParameters().getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (value));
        };
        choose ("matrix.1.source", 1.0f);
        choose ("matrix.1.target", 1.0f);
        choose ("matrix.1.amount", 12.0f);
        choose ("matrix.1.scale", 2.0f);
        choose ("matrix.2.source", 7.0f);
        choose ("matrix.2.target", 7.0f);
        choose ("matrix.2.amount", -35.0f);
        const std::unique_ptr<juce::AudioProcessorEditor> editor (first.createEditor());
        editor->setSize (1420, editor->getHeight() * 1420 / editor->getWidth());
        const auto capture = [&] (const char* name)
        {
            const auto file = folder.getChildFile (name);
            file.deleteFile();
            juce::FileOutputStream out (file);
            return juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), out);
        };
        juce::String wanted;
        std::function<juce::TextButton* (juce::Component&)> find = [&] (juce::Component& c) -> juce::TextButton*
        {
            if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && b->getButtonText() == wanted)
                return b;
            for (auto* child : c.getChildren())
                if (auto* b = find (*child))
                    return b;
            return nullptr;
        };
        // Changes reach the view as messages, so each step waits for the message loop.
        juce::Timer::callAfterDelay (200, [&]
        {
            check (capture ("panel.png"), "front panel drawn");
            for (const auto* page : { "MODULATION", "PATCH" })
            {
                wanted = page;
                if (auto* button = find (*editor))
                    button->setToggleState (true, juce::sendNotificationSync);
                if (wanted == "MODULATION")
                    check (capture ("modulation.png"), "modulation page drawn");
            }
        });
        juce::Timer::callAfterDelay (500, [&] { check (capture ("patch.png"), "patch view drawn"); check (first.editPatch (mm::Patch::classic()).empty(), "patch reset"); });
        juce::Timer::callAfterDelay (900, [&] { check (capture ("classic.png"), "patch view follows a change"); juce::MessageManager::getInstance()->stopDispatchLoop(); });
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

    std::cout << failures << " failed checks\n";
    return failures == 0 ? 0 : 1;
}
