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

    auto sequence = first.engine().sequence();
    randomise (sequence.patterns[0], 21, { true, true, true, true });
    sequence.patterns[0].length = 32;
    sequence.patterns[0].steps[13].skip = true;
    chainFromText ("AABA", sequence);
    std::vector<std::string> problems;
    check (mm::fromText (toText (sequence), sequence, problems), "sequence written as text"); // rounds to what a file can hold
    first.editSequence (sequence);

    // Drawing with the mouse.
    {
        mm::StepGridView grid;
        grid.setSize (1372, 715); // 92 for the names, then 20 for each step
        int changes   = 0;
        grid.onChange = [&] { ++changes; };
        const auto start = juce::Time::getCurrentTime();
        const auto event = [&] (int x, int y)
        {
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { static_cast<float> (x), static_cast<float> (y) }, juce::ModifierKeys::leftButtonModifier,
                                     0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &grid, &grid, start, { static_cast<float> (x), static_cast<float> (y) }, start, 1, false);
        };
        const auto column = [] (int step) { return 92 + step * 20 + 10; };
        const auto& steps = grid.pattern();

        grid.mouseDown (event (column (2), 10));
        grid.mouseDrag (event (column (5), 600)); // far below its lane
        check (steps.steps[1].on && ! steps.steps[2].on && ! steps.steps[3].on && ! steps.steps[4].on && ! steps.steps[5].on && steps.steps[6].on && steps.steps[5].cutoff == 0.0f,
               "a drag switches off every step it crosses, and stays in its lane");

        grid.mouseDown (event (column (0), 27)); // top of the pitch lane
        grid.mouseDrag (event (column (8), 222));
        bool falls = steps.steps[0].pitch > 30 && steps.steps[8].pitch < -30;
        for (std::size_t i = 1; i <= 8; ++i)
            falls = falls && steps.steps[i].pitch < steps.steps[i - 1].pitch;
        check (falls, "a fast drag draws a straight line of pitches");

        grid.mouseDrag (event (-50, 120));
        grid.mouseDown (event (20, 120)); // on the name of a lane
        grid.mouseDrag (event (5000, 120));
        grid.mouseDown (event (column (63), 714));
        grid.mouseDrag (event (5000, 5000));
        check (steps.steps[63].cutoff < -0.9f && steps.steps[40].pitch == 0, "the edges are safe");

        const auto before = changes;
        grid.mouseDoubleClick (event (column (8), 120));
        check (steps.steps[8].pitch == 0 && changes == before + 1, "a double-click resets the value");
    }

    // Sequencer and MIDI output through the plugin's own buffers.
    {
        mm::PluginProcessor sequenced;
        sequenced.editSequence (sequence);
        for (const auto& [id, value] : std::initializer_list<std::pair<const char*, float>> { { "seq.mode", 1.0f }, { "midi.output", 1.0f }, { "clock.tempo", 240.0f } })
            if (auto* p = sequenced.hostParameters().getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (value));
        prepare (sequenced);
        juce::AudioBuffer<float> buffer (2, 512);
        int ons = 0, offs = 0;
        for (int i = 0; i < 200; ++i)
        {
            juce::MidiBuffer midi;
            buffer.clear();
            sequenced.processBlock (buffer, midi);
            for (const auto m : midi)
            {
                ons += m.getMessage().isNoteOn() ? 1 : 0;
                offs += m.getMessage().isNoteOff() ? 1 : 0;
            }
        }
        // Switch the output off while a note sounds.
        for (int i = 0; i < 100 && ons == offs; ++i)
        {
            juce::MidiBuffer midi;
            sequenced.processBlock (buffer, midi);
            for (const auto m : midi)
                (m.getMessage().isNoteOn() ? ons : offs) += 1;
        }
        const bool wasSounding = ons > offs;
        if (auto* p = sequenced.hostParameters().getParameter ("midi.output"))
            p->setValueNotifyingHost (0.0f);
        juce::MidiBuffer last;
        sequenced.processBlock (buffer, last);
        check (wasSounding && last.getNumEvents() == ons - offs, "a note still sounding is ended when the MIDI output is switched off");
        check (ons > 15 && std::abs (ons - offs) <= 1, "sequenced notes reach the MIDI output, each with its end");
    }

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
    check (beforePrepare.engine().sequence() == sequence && afterPrepare.engine().sequence() == sequence, "and the sequence");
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
        choose ("seq.mode", 1.0f);
        choose ("matrix.1.source", 1.0f);
        choose ("matrix.1.target", 1.0f);
        choose ("matrix.1.amount", 12.0f);
        choose ("matrix.1.scale", 2.0f);
        choose ("matrix.2.source", 7.0f);
        choose ("matrix.2.target", 7.0f);
        choose ("matrix.2.amount", -35.0f);
        (void) play (first, 90); // so that a step is lit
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
            for (const auto* page : { "MODULATION", "SEQUENCER", "PATCH" })
            {
                wanted = page;
                if (auto* button = find (*editor))
                    button->setToggleState (true, juce::sendNotificationSync);
                if (wanted == "MODULATION")
                    check (capture ("modulation.png"), "modulation page drawn");
                if (wanted == "SEQUENCER")
                {
                    check (capture ("sequencer.png"), "sequencer page drawn");
                    const auto press = [&] (const char* text)
                    {
                        wanted = text;
                        auto* button = find (*editor);
                        if (button != nullptr && button->onClick)
                            button->onClick();
                        check (button != nullptr, text);
                    };
                    const auto at = [&] (std::size_t i) { return first.engine().sequence().patterns[i]; };
                    const auto a  = at (0);
                    press ("COPY");
                    press ("C");
                    press ("PASTE");
                    check (at (2) == a && at (0) == a, "copy and paste from pattern A to C");
                    press (">");
                    check (! (at (2) == a) && at (0) == a, "rotating C leaves A alone");
                    press ("<");
                    check (at (2) == a, "and rotating back restores it");
                    press ("CLEAR");
                    check (at (2).length == a.length && at (2).steps[0] == mm::Step {}, "clear keeps the length");
                }
            }
        });
        juce::Timer::callAfterDelay (500, [&] { check (capture ("patch.png"), "patch view drawn"); check (first.editPatch (mm::Patch::classic()).empty(), "patch reset"); });
        juce::Timer::callAfterDelay (900, [&] { check (capture ("classic.png"), "patch view follows a change"); juce::MessageManager::getInstance()->stopDispatchLoop(); });
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

    std::cout << failures << " failed checks\n";
    return failures == 0 ? 0 : 1;
}
