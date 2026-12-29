/** Tests the plugin's own classes directly: patch editing, state and the lists in the patch view.
    Usage: mm_plugin_test [directory for screenshots]   (screenshots need a display) */

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <memory>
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

    const auto firstOwner = std::make_unique<mm::PluginProcessor>(); // too large for the stack on Windows
    auto& first = *firstOwner;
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
        const auto sequencedOwner = std::make_unique<mm::PluginProcessor>(); // too large for the stack on Windows
        auto& sequenced = *sequencedOwner;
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

    // The cabinet, worked with a mouse.
    {
        const auto synthOwner = std::make_unique<mm::PluginProcessor>(); // too large for the stack on Windows
        auto& synth = *synthOwner;
        prepare (synth);
        juce::Component parent;
        parent.setSize (1400, 878);
        const auto started = juce::Time::getMillisecondCounterHiRes();
        mm::CabinetView cabinet (synth);
        parent.addChildComponent (cabinet);
        cabinet.setBounds (parent.getLocalBounds());
        cabinet.setVisible (true);
        std::cout << "  cabinet opens in " << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - started) << " ms\n";
        auto& canvas = cabinet.canvas();
        check (canvas.view ("vco1") != nullptr && canvas.view ("matrix") != nullptr && canvas.view ("vco1")->sockets().size() == 16, "all modules stand in it with their jacks");

        bool allApart = true, allInside = true;
        for (const auto& rack : mm::rackModules())
        {
            const auto& sockets = canvas.view (rack.id)->sockets();
            for (std::size_t i = 0; i < sockets.size(); ++i)
            {
                allInside = allInside && canvas.view (rack.id)->getLocalBounds().contains (sockets[i].cell);
                for (std::size_t j = 0; j < i; ++j)
                    allApart = allApart && ! sockets[i].cell.intersects (sockets[j].cell);
            }
        }
        check (allApart && allInside, "no jack covers another or lies outside its panel");
        const auto asBuilt = synth.engine().patch();
        check (std::all_of (asBuilt.cables.begin(), asBuilt.cables.end(), [&] (const auto& c) { return canvas.socketPosition (c.from, true) && canvas.socketPosition (c.to, false); }), "every cable of the classic patch has two ends");

        const auto now   = juce::Time::getCurrentTime();
        const auto mouse = [&] (juce::Point<int> at, juce::Point<int> from, juce::ModifierKeys keys = juce::ModifierKeys::leftButtonModifier)
        {
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), keys, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &canvas, &canvas, now, from.toFloat(), now, 1, at != from);
        };
        const auto under = [&] (juce::Point<int> p) -> mm::ModuleView*
        {
            for (const auto& row : synth.cabinetLayout().rows)
                for (const auto& id : row)
                    if (canvas.view (id)->getBounds().contains (p))
                        return canvas.view (id);
            return nullptr;
        };
        const auto pull = [&] (juce::Point<int> from, juce::Point<int> to, juce::ModifierKeys keys = juce::ModifierKeys::leftButtonModifier)
        {
            canvas.press (mouse (from, from, keys), under (from));
            canvas.drag (mouse ((from + to) / 2, from));
            canvas.drag (mouse (to, from));
            canvas.release (mouse (to, from));
        };
        const auto out   = [&] (const char* module, const char* port) { return *canvas.socketPosition ({ module, port }, true); };
        const auto in    = [&] (const char* module, const char* port) { return *canvas.socketPosition ({ module, port }, false); };
        const auto has   = [&] (const char* fm, const char* fp, const char* tm, const char* tp)
        {
            const auto patch = synth.engine().patch();
            return std::any_of (patch.cables.begin(), patch.cables.end(), [&] (const auto& c) { return c.joins ({ fm, fp }, { tm, tp }); });
        };
        const auto count = [&] { return synth.engine().patch().cables.size(); };
        const auto usual = count();

        pull (out ("lfo1", "out"), in ("filter", "resonance"), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
        check (has ("lfo1", "out", "filter", "resonance") && count() == usual + 1 && canvas.selected() != nullptr, "a cable drawn from an output to an input");
        const auto* chosen = canvas.selected();
        check (chosen != nullptr && chosen->from.module == "lfo1", "and chosen");
        canvas.setSelectedGain (-0.5f);
        check (juce::approximatelyEqual (synth.engine().patch().cables.back().gain, -0.5f), "its level turned");

        // A taken input dropped on an output: that one feeds it from now on.
        pull (in ("vco1", "width"), out ("lfo2", "out"));
        check (has ("lfo2", "out", "vco1", "width") && ! has ("matrix", "width", "vco1", "width") && count() == usual + 1, "another source for a taken input");
        // Backwards, from an input to an output, on a free one.
        pull (in ("output", "left"), out ("noise", "white"));
        check (has ("noise", "white", "output", "left"), "a cable drawn from an input to an output");
        while (synth.undoPatch()) {}
        canvas.refresh();
        check (synth.engine().patch() == mm::Patch::classic() && synth.canRedoPatch(), "undone to the beginning");
        (void) synth.redoPatch();
        canvas.refresh();
        check (has ("lfo1", "out", "filter", "resonance"), "and redone");

        // Pull a cable's end out of one input and put it into another, then drop it on the floor.
        const auto before = count();
        pull (in ("bank", "in"), in ("vibrato", "osc"));
        check (! has ("multimode", "out", "bank", "in") && has ("multimode", "out", "vibrato", "osc") && count() == before, "a cable moved to another input");
        pull (in ("vibrato", "osc"), { canvas.getWidth() - 3, canvas.getHeight() - 3 });
        check (! has ("multimode", "out", "vibrato", "osc") && count() == before - 1, "and dropped: removed");

        // Output to output is no connection.
        const auto same = synth.engine().patch();
        pull (out ("vco1", "out"), out ("vco2", "out"));
        check (synth.engine().patch() == same, "two outputs cannot be joined");
        pull (out ("vco1", "out"), in ("mixer", "vco1"), juce::ModifierKeys::leftButtonModifier);
        check (synth.engine().patch() == same, "nor the same two jacks twice");

        // Modules: add at a place, move, fold, bypass, remove.
        canvas.add ("filter.multimode", canvas.view ("vco2")->getBounds().getCentre() - juce::Point<int> (20, 0));
        mm::CabinetLayout::Place place;
        const auto id = synth.engine().patch().modules.back().id;
        check (synth.cabinetLayout().find (id, place) && place.row == 0 && place.index == 2, "a module dropped between two others");
        const auto title = [&] (const std::string& module) { return canvas.view (module)->getPosition() + juce::Point<int> (40, 8); };
        pull (title (id), { 30, canvas.getHeight() - 100 });
        check (synth.cabinetLayout().find (id, place) && place.row == 3 && place.index == 0, "moved to a new row");
        canvas.toggleCompact ("filter");
        check (canvas.view ("filter")->isCompact() && canvas.view ("filter")->getWidth() < mm::ModuleView::widthOf (*mm::findRackModule ("filter")->type, mm::findRackModule ("filter"), false), "a module folded to its jacks");
        const auto lamp = canvas.view ("filter")->getPosition() + juce::Point<int> (12, 12);
        pull (lamp, lamp);
        check (synth.engine().patch().isBypassed ("filter"), "bypassed by its lamp");
        const auto cross = canvas.view (id)->getBounds().getTopRight() + juce::Point<int> (-10, 10);
        pull (cross, cross);
        check (synth.engine().patch().findModule (id) == nullptr && canvas.view (id) == nullptr, "removed by its cross");

        // Zooming keeps the point under the mouse where it is.
        cabinet.fit();
        const auto fitted = cabinet.zoom();
        const auto point  = canvas.view ("env1")->getBounds().getCentre().toFloat();
        cabinet.setZoom (1.0f, point);
        const auto there = cabinet.getLocalPoint (&canvas, point);
        cabinet.setZoom (1.3f, point);
        check (cabinet.getLocalPoint (&canvas, point).getDistanceFrom (there) < 2.0f && fitted > 0.3f && fitted < 1.0f, "zooming around a point");

        // The project remembers the places.
        juce::MemoryBlock saved;
        synth.getStateInformation (saved);
        const auto otherOwner = std::make_unique<mm::PluginProcessor>(); // too large for the stack on Windows
        auto& other = *otherOwner;
        other.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
        check (other.cabinetLayout() == synth.cabinetLayout() && other.engine().patch() == synth.engine().patch(), "the project keeps the cabinet as it stands");
        check (play (synth, 40) >= 0.0f && synth.engine().faultCount() == 0, "and it plays on");
    }

    // A switch is thrown by a click, a knob is not.
    {
        const auto synthOwner = std::make_unique<mm::PluginProcessor>(); // too large for the stack on Windows
        auto& synth = *synthOwner;
        mm::PanelLookAndFeel look;
        mm::ParameterKnob onOff (synth.hostParameters(), mm::ParamId::bankSwitch, "BANK"), knob (synth.hostParameters(), mm::ParamId::filterCutoff, "CUTOFF");
        const auto click = [] (juce::Slider& s)
        {
            const auto now = juce::Time::getCurrentTime();
            const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), { 20.0f, 20.0f }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &s, &s, now, { 20.0f, 20.0f }, now, 1, false);
            s.mouseDown (e);
            s.mouseUp (e);
        };
        onOff.setSize (62, 62);
        knob.setSize (62, 62);
        const auto cutoff = synth.knob (mm::ParamId::filterCutoff);
        click (onOff.slider());
        click (knob.slider());
        check (juce::approximatelyEqual (synth.knob (mm::ParamId::bankSwitch), 1.0f) && juce::approximatelyEqual (synth.knob (mm::ParamId::filterCutoff), cutoff), "a click throws a switch");
        click (onOff.slider());
        check (juce::approximatelyEqual (synth.knob (mm::ParamId::bankSwitch), 0.0f), "and back");
    }

    // Presets: loading, changes, saving, A and B, morphing, and the project's memory of all that.
    {
        const auto folderOfUser = juce::File::createTempFile ("presets");
        const auto synthOwner = std::make_unique<mm::PluginProcessor> (folderOfUser);
        auto& synth = *synthOwner;
        prepare (synth);
        auto& presets    = synth.presets();
        const auto sound = [&] { return presets.current(); };
        const auto turn  = [&] (const char* id, float value) { auto* p = synth.hostParameters().getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (value)); };
        std::vector<std::string> ignored;

        check (presets.name() == "Init" && ! presets.isModified(), "starts with the plain sound");
        turn ("master.tune", 33.0f);
        bool allExact = true;
        for (const auto& info : presets.library().all())
            allExact = presets.load (info.id).empty() && sound().soundsLike (*presets.library().load (info.id, ignored)) && ! presets.isModified() && allExact;
        check (allExact, "every factory preset arrives in the host parameters, the patch and the patterns as it is");
        check (juce::approximatelyEqual (synth.knob (mm::ParamId::masterTune), 33.0f), "and leaves the studio's tuning alone");
        check (! presets.load ("factory/nothing").empty(), "a missing one is reported");

        const std::string first1 = "factory/Classic Leads/Hard Sync Scream", second1 = "factory/Vintage Leads/Two Hands";
        (void) presets.load (first1);
        turn ("filter.cutoff", 500.0f);
        check (presets.isModified() && ! presets.save().empty(), "a changed factory preset cannot be overwritten");
        check (presets.saveAs ("Moj vrisak", "Classic Leads", "sync, HARD", "test").empty() && ! presets.isModified() && presets.name() == "Moj vrisak", "but saved under a new name");
        turn ("filter.cutoff", 800.0f);
        check (presets.isModified() && presets.save().empty() && ! presets.isModified(), "and that one can be changed");
        const auto own = presets.id();
        check (juce::approximatelyEqual (std::round (presets.library().load (own, ignored)->values[mm::indexOf (mm::ParamId::filterCutoff)]), 800.0f), "the file has the change");

        // B, with a knob changed there; back to A; everything where it was.
        const auto a = sound();
        presets.moveTo (1.0f);
        (void) presets.load (second1);
        turn ("vco1.fine", 11.0f);
        const auto b = sound();
        presets.moveTo (0.0f);
        check (sound().soundsLike (a) && presets.name() == "Moj vrisak", "A is still there");
        presets.moveTo (1.0f);
        check (sound().soundsLike (b) && presets.isModified() && presets.id() == second1, "B too, with its change");

        // Dragging with a sounding note.
        (void) play (synth, 4);
        float loudest = 0.0f;
        for (int i = 0; i <= 40; ++i)
        {
            presets.moveTo (1.0f - static_cast<float> (i) / 40.0f, i < 40);
            juce::AudioBuffer<float> audio (2, 512);
            juce::MidiBuffer midi;
            audio.clear();
            if (i == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            synth.processBlock (audio, midi);
            loudest = juce::jmax (loudest, audio.getMagnitude (0, 512));
        }
        check (loudest > 0.01f && loudest < 1.0f && synth.engine().faultCount() == 0, "morphing under a note is audible and in bounds");
        check (sound().soundsLike (a), "and ends exactly at A");
        presets.moveTo (1.0f);
        check (sound().soundsLike (b), "without having touched B");

        presets.moveTo (0.3f);
        const auto blend = sound();
        check (! blend.soundsLike (a) && ! blend.soundsLike (b), "in between is something else");
        juce::MemoryBlock saved;
        synth.getStateInformation (saved);
        const auto restoredOwner = std::make_unique<mm::PluginProcessor> (folderOfUser);
        auto& restored = *restoredOwner;
        restored.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
        check (restored.presets().current().soundsLike (blend) && juce::approximatelyEqual (restored.presets().position(), 0.3f), "a project restores the blend");
        restored.presets().moveTo (1.0f);
        check (restored.presets().current().soundsLike (b) && restored.presets().isModified(), "and both sounds behind it");

        presets.moveTo (0.0f);
        presets.copyToOther();
        presets.moveTo (1.0f);
        check (sound().soundsLike (a), "A copied to B");

        check (presets.rename (own, "Drugi vrisak").empty() && presets.name() == "Drugi vrisak" && presets.library().find (own) == nullptr, "renamed while in use");
        const auto ids = std::vector<std::string> { first1, second1 };
        presets.step (ids, 1);
        presets.step (ids, -1);
        check (presets.id() == second1, "stepping goes round");
        check (presets.remove (presets.library().search ({ .from = mm::PresetLibrary::Filter::From::user }).front()->id).empty() && presets.library().all().size() == 250, "deleted");
        presets.loadInit();
        check (sound().soundsLike (mm::Preset()), "back to the plain sound");
        folderOfUser.deleteRecursively();
    }

    juce::MemoryBlock state;
    first.getStateInformation (state);

    const auto beforeOwner = std::make_unique<mm::PluginProcessor>(), afterOwner = std::make_unique<mm::PluginProcessor>();
    auto &beforePrepare = *beforeOwner, &afterPrepare = *afterOwner;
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
        (void) first.presets().load ("factory/Sequences/Berlin Motorway");
        choose ("macro.1", 40.0f);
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
        std::unique_ptr<juce::TimedCallback> waiting;
        int waited = 0;
        // Changes reach the view as messages, so each step waits for the message loop.
        juce::Timer::callAfterDelay (200, [&]
        {
            check (capture ("panel.png"), "front panel drawn");
            for (const auto* page : { "PRESETS", "MODULATION", "SEQUENCER", "EFFECTS", "SCOPE", "CABINET" })
            {
                wanted = page;
                if (auto* button = find (*editor))
                    button->setToggleState (true, juce::sendNotificationSync);
                if (wanted == "SCOPE")
                {
                    (void) play (first, 60);
                    std::function<mm::ScopeView* (juce::Component&)> findScope = [&] (juce::Component& c) -> mm::ScopeView*
                    {
                        if (auto* scope = dynamic_cast<mm::ScopeView*> (&c))
                            return scope;
                        for (auto* child : c.getChildren())
                            if (auto* scope = findScope (*child))
                                return scope;
                        return nullptr;
                    };
                    auto* scope = findScope (*editor);
                    check (scope != nullptr && first.output().isWatched(), "the scope listens while it is open");
                    if (scope != nullptr)
                        for (int i = 0; i < 3; ++i)
                            scope->update();
                    check (capture ("scope.png"), "scope drawn");
                }
                if (wanted == "CABINET")
                    (void) first.presets().load ("factory/Drones/Under the Ice");
                if (wanted == "CABINET")
                    check (! first.output().isWatched(), "and stops when it is closed");
                if (wanted == "PRESETS")
                    check (capture ("presets.png"), "preset page drawn");
                if (wanted == "EFFECTS")
                {
                    check (capture ("effects.png"), "effects page drawn");
                    // A click on the first tile, then a drag of the first to the third place.
                    std::function<mm::EffectChain* (juce::Component&)> findChain = [&] (juce::Component& c) -> mm::EffectChain*
                    {
                        if (auto* chain = dynamic_cast<mm::EffectChain*> (&c))
                            return chain;
                        for (auto* child : c.getChildren())
                            if (auto* chain = findChain (*child))
                                return chain;
                        return nullptr;
                    };
                    auto* chain = findChain (*editor);
                    check (chain != nullptr, "effect chain");
                    if (chain != nullptr)
                    {
                        const auto start = juce::Time::getCurrentTime();
                        const auto at    = [&] (int place, int from)
                        {
                            const auto x = [&] (int n) { return static_cast<float> (74 + (chain->getWidth() - 148) * (2 * n + 1) / 18 + 6); };
                            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x (place), 40.0f }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                     chain, chain, start, { x (from), 40.0f }, start, 1, false);
                        };
                        const auto before  = chain->order();
                        const auto wasOn   = chain->isOn (before[0]);
                        chain->mouseDown (at (0, 0));
                        chain->mouseUp (at (0, 0));
                        check (chain->isOn (before[0]) != wasOn && chain->order() == before, "a click switches an effect");
                        chain->mouseDown (at (0, 0));
                        chain->mouseDrag (at (2, 0));
                        chain->mouseUp (at (2, 0));
                        const auto after = chain->order();
                        check (after[2] == before[0] && after[0] == before[1] && after[1] == before[2] && after[3] == before[3], "a drag moves it and closes the gap");
                        chain->mouseDown (at (2, 2));
                        chain->mouseDrag (at (0, 2));
                        chain->mouseUp (at (0, 2));
                        check (chain->order() == before, "and back");
                    }
                }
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
        juce::Timer::callAfterDelay (1500, [&]
        {
            std::function<mm::CabinetView* (juce::Component&)> findCabinet = [&] (juce::Component& c) -> mm::CabinetView*
            {
                if (auto* cabinet = dynamic_cast<mm::CabinetView*> (&c))
                    return cabinet;
                for (auto* child : c.getChildren())
                    if (auto* cabinet = findCabinet (*child))
                        return cabinet;
                return nullptr;
            };
            auto* cabinet = findCabinet (*editor);
            if (cabinet != nullptr)
                cabinet->canvas().refresh(); // the message may still be on its way
            check (cabinet != nullptr && cabinet->canvas().view ("mouth") == nullptr && cabinet->canvas().view ("la") != nullptr, "the cabinet follows a preset");
            if (cabinet != nullptr)
            {
                cabinet->fit();
                const auto time = juce::Time::getMillisecondCounterHiRes();
                check (capture ("cabinet.png"), "cabinet drawn");
                std::cout << "  picture of the cabinet in " << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - time) << " ms\n";
                const auto again = juce::Time::getMillisecondCounterHiRes();
                (void) capture ("cabinet.png");
                std::cout << "  once more, from the kept pictures, in " << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - again) << " ms\n";
                wanted = "LIST";
                auto* list = find (*cabinet);
                check (list != nullptr, "list button");
                if (list != nullptr)
                {
                    list->setToggleState (true, juce::sendNotificationSync);
                    check (capture ("cabinet-list.png"), "the patch as a list");
                    list->setToggleState (false, juce::sendNotificationSync);
                }
                cabinet->setZoom (1.0f, cabinet->canvas().view ("a")->getBounds().getCentre().toFloat());
                check (capture ("cabinet-close.png"), "cabinet drawn from close by");
            }
            check (first.editPatch (mm::Patch::classic()).empty(), "patch reset");
            juce::Timer::callAfterDelay (600, [&] { 
                check (capture ("classic.png"), "cabinet follows a change");
                for (const auto* text : { "PRESETS", "GENERATE" })
                {
                    wanted = text;
                    auto* const button = find (*editor);
                    check (button != nullptr, "generator button");
                    if (button == nullptr)
                        break;
                    if (wanted == "PRESETS")
                        button->setToggleState (true, juce::sendNotificationSync);
                    else
                        button->onClick();
                }
                waiting = std::make_unique<juce::TimedCallback> ([&]
                {
                    const auto sound = first.presets().current();
                    if (sound.author != "Generator" && ++waited < 600)
                        return;
                    waiting->stopTimer();
                    check (sound.author == "Generator" && ! sound.name.empty(), "the generator makes a sound and loads it");
                    (void) play (first, 20);
                    check (capture ("generated.png"), "and the page shows it");
                    juce::MessageManager::getInstance()->stopDispatchLoop();
                });
                waiting->startTimer (100);
            });
        });
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

    std::cout << failures << " failed checks\n";
    return failures == 0 ? 0 : 1;
}
