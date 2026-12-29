/** The patch: description, validation, text form, compilation, feedback and live changes. */

#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "graph/Patch.h"
#include "analysis/AudioTap.h"
#include "analysis/Spectrum.h"
#include "graph/CabinetLayout.h"

#include <algorithm>
#include <random>
#include <thread>

using namespace mm;
using mmtest::noteOff;
using mmtest::noteOn;
using mmtest::render;
using mmtest::set;

namespace
{
    double rms (const std::vector<float>& x, std::size_t from = 0)
    {
        double sum = 0.0;
        for (auto i = from; i < x.size(); ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (sum / static_cast<double> (std::max<std::size_t> (1, x.size() - from)));
    }

    double largestStep (const std::vector<float>& x)
    {
        double step = 0.0;
        for (std::size_t i = 1; i < x.size(); ++i)
            step = std::max (step, static_cast<double> (std::abs (x[i] - x[i - 1])));
        return step;
    }

    bool unplug (Patch& p, const char* from, const char* out, const char* to, const char* in)
    {
        return std::erase_if (p.cables, [&] (const Cable& c) { return c.joins ({ from, out }, { to, in }); }) == 1;
    }

    void plug (Patch& p, std::string from, const char* out, std::string to, const char* in, float gain = 1.0f)
    {
        p.cables.push_back ({ { std::move (from), out }, { std::move (to), in }, gain });
    }

    void setValue (Patch& p, const std::string& module, const char* parameter, float value)
    {
        auto* const m = p.findModule (module);
        m->values[*findParameter (*findModuleType (m->type), parameter)] = value;
    }

    std::size_t indexOfValue (const char* type, const char* parameter) { return *findParameter (*findModuleType (type), parameter); }

    /** A patch made of nothing but the keyboard and an added oscillator, straight to the output. */
    Patch minimal (std::string& vco)
    {
        Patch p;
        vco = p.addModule ("vco")->id;
        setValue (p, vco, "waveform", 4.0f);
        plug (p, "keyboard", "pitch", vco, "pitch");
        plug (p, "keyboard", "tune", vco, "tune");
        plug (p, "keyboard", "gate", "env1", "gate");
        plug (p, "env1", "out", "amp", "gain");
        plug (p, vco, "out", "amp", "in");
        plug (p, "amp", "out", "output", "in");
        return p;
    }

    void prepareQuiet (Engine& e, bool poly = false)
    {
        mmtest::makeBare (e);
        set (e, "voice.mode", poly ? 1.0f : 0.0f);
        set (e, "env1.attack", 3.0f);
        e.prepare (48000.0);
    }

    double pitchOf (const std::vector<float>& x)
    {
        return mmtest::measureFrequency ({ x.end() - 24000, x.end() }, 48000.0);
    }
}

MM_TEST ("Graph", "every module type describes itself consistently")
{
    for (const auto* type : moduleTypes())
    {
        CHECK (type->info != nullptr && type->info->typeId == type->id);
        CHECK (type->info->inputs.size() <= kMaxPorts && type->info->outputs.size() <= kMaxPorts);
        CHECK (type->parameters.size() <= kMaxModuleParams);
        const auto distinct = [] (const auto& items)
        {
            for (std::size_t a = 0; a < items.size(); ++a)
                for (std::size_t b = a + 1; b < items.size(); ++b)
                    if (items[a].id == items[b].id)
                        return false;
            return true;
        };
        CHECK (distinct (type->info->inputs) && distinct (type->info->outputs) && distinct (type->parameters));

        const auto module = type->create (1);
        CHECK (&module->info() == type->info);

        // Every module must accept having nothing patched and nobody listening.
        module->prepare (48000.0);
        std::vector<float> values;
        for (const auto& p : type->parameters)
            values.push_back (specOf (p).def);
        module->apply (values, {});
        module->wake (123);
        const std::vector<const double*> in (type->info->inputs.size(), nullptr);
        const std::vector<double*> out (type->info->outputs.size(), nullptr);
        module->process ({ in, out, kMaxModuleFrames });
        module->process ({ in, out, 1 });
    }
}

MM_TEST ("Graph", "every rack parameter reaches exactly one host parameter")
{
    std::vector<int> uses (kNumParams, 0);
    for (const auto& rack : rackModules())
        for (std::size_t i = 0; i < rack.type->parameters.size(); ++i)
            if (const auto id = rackParameter (rack, i))
                ++uses[indexOf (*id)];
    CHECK (*std::max_element (uses.begin(), uses.end()) == 1);
    CHECK (rackParameter (*findRackModule ("vco3"), indexOfValue ("vco", "sync")) == ParamId::vco3Sync);
    CHECK (! rackParameter (*findRackModule ("vco4"), indexOfValue ("vco", "sync")));
    CHECK (rackParameter (*findRackModule ("env4"), 7) == ParamId::envLast);
}

MM_TEST ("Graph", "the classic patch is valid, opens its loops where expected and survives the text form")
{
    const auto classic = Patch::classic();
    CHECK (validate (classic).empty());

    Engine e;
    e.prepare (48000.0);
    const auto delayed = e.delayedCables();
    CHECK (delayed.size() == 5); // feedback, and the matrix back to the rates of the LFOs that feed it
    for (const auto& c : delayed)
        CHECK (c.joins ({ "amp", "out" }, { "mixer", "feedback" }) || c.from.port.starts_with ("rate"));

    Patch read;
    std::vector<std::string> problems;
    CHECK (fromText (toText (classic), read, problems) && problems.empty() && read == classic);
}

MM_TEST ("Graph", "validation names what is wrong, and repair removes only that")
{
    auto p = Patch::classic();
    const auto good = p;
    plug (p, "vco1", "out", "nowhere", "in");
    plug (p, "vco1", "nothing", "mixer", "vco1");
    plug (p, "vco1", "out", "mixer", "nothing");
    plug (p, "mixer", "vco1", "vco1", "out");                          // an input used as an output
    plug (p, "vco1", "out", "mixer", "vco1");                          // already there
    plug (p, "vco2", "sine", "mixer", "vco1", std::nanf (""));
    plug (p, "vco2", "saw", "mixer", "vco1", 11.0f);
    p.modules.push_back ({ "vco1", "vco", {}, {} });                   // name of a rack module
    p.modules.push_back ({ "second-keyboard", "keyboard", {}, {} });   // exists only once
    p.modules.push_back ({ "bad name", "vco", {}, {} });
    p.bypassed = { "keyboard", "missing" };
    CHECK (validate (p).size() == 12);
    CHECK (repair (p).size() == 12);
    CHECK (p == good);

    Engine e;
    e.prepare (48000.0);
    auto broken = good;
    plug (broken, "vco1", "out", "nowhere", "in");
    CHECK (! e.setPatch (broken).empty());
    CHECK (e.patch() == good);
}

MM_TEST ("Graph", "limits on modules and cables hold")
{
    Patch p;
    for (std::size_t i = 0; i < Patch::kMaxModules; ++i)
        CHECK (p.addModule ("vca") != nullptr);
    CHECK (p.addModule ("vca") == nullptr);
    CHECK (p.addModule ("no such type") == nullptr);
    CHECK (validate (p).empty());
    for (const auto& a : p.modules)
        for (const auto& b : p.modules)
            plug (p, a.id, "out", b.id, "in");
    CHECK (repair (p).size() == Patch::kMaxModules * Patch::kMaxModules - Patch::kMaxCables);

    // Every module in one loop, all cables used: still playable and finite.
    Engine e;
    e.prepare (48000.0);
    plug (p, "vco1", "out", p.modules[0].id, "in");
    p.cables.erase (p.cables.begin());
    plug (p, p.modules[5].id, "out", "output", "in");
    p.cables.erase (p.cables.begin());
    CHECK (e.setPatch (p).empty());
    for (const auto v : render (e, 4800, 512, { noteOn (0, 60) }))
        CHECK (std::isfinite (v));
}

MM_TEST ("Graph", "text form: added modules, controls, bypass, odd input")
{
    std::string vco;
    auto p = minimal (vco);
    setValue (p, vco, "fine", -12.3456f);
    p.findModule (vco)->controls[3] = 17;
    p.bypassed = { "filter" };
    plug (p, vco, "saw", "mixer", "vco1", -0.333333343f);
    Patch read;
    std::vector<std::string> problems;
    CHECK (fromText (toText (p), read, problems) && problems.empty() && read == p);

    // From a newer version: unknown statements and modules are reported, the rest loads.
    CHECK (fromText ("moog-patch 7\nposition vco1 3 4\nmodule x quantum\ncable vco1 out output in 0.5\ncable x a output in 1\nvalue vco1\n\n", read, problems));
    CHECK (problems.size() == 4 && read.cables.size() == 1 && read.modules.empty());

    const auto before = read;
    CHECK (! fromText ("", read, problems));
    CHECK (! fromText ("<xml/>", read, problems));
    CHECK (! fromText ("moog-patch", read, problems));
    CHECK (read == before);
}

MM_TEST ("Graph", "random damage to the text never breaks loading or playing")
{
    std::string vco;
    auto p = minimal (vco);
    for (const auto& c : Patch::classic().cables)
        p.cables.push_back (c);
    const auto text = toText (p);
    std::mt19937 rng (5);
    Engine e;
    e.prepare (48000.0);
    for (int round = 0; round < 60; ++round)
    {
        auto damaged = text;
        for (int k = 0; k < 40; ++k)
            damaged[12 + rng() % (damaged.size() - 12)] = static_cast<char> (rng() % 256);
        Patch read;
        std::vector<std::string> problems;
        if (! fromText (damaged, read, problems))
            continue;
        CHECK (validate (read).empty());
        CHECK (e.setPatch (read).empty());
        for (const auto v : render (e, 256, 64, { noteOn (0, 50) }))
            CHECK (std::isfinite (v));
    }
}

MM_TEST ("Graph", "an added oscillator plays in tune, in every one of sixteen voices")
{
    std::string vco;
    const auto p = minimal (vco);
    Engine e;
    prepareQuiet (e);
    CHECK (e.setPatch (p).empty());
    const auto x = render (e, 48000, 512, { noteOn (0, 69) });
    CHECK (rms (x, 24000) > 0.1);
    CHECK_NEAR (1200.0 * std::log2 (pitchOf (x) / 440.0), 0.0, 0.05);

    Engine poly;
    prepareQuiet (poly, true);
    CHECK (poly.setPatch (p).empty());
    std::vector<NoteEvent> events;
    for (int i = 0; i < 16; ++i)
        events.push_back (noteOn (0, 40 + 2 * i));
    (void) render (poly, 4800, 512, events);
    CHECK (poly.activeVoices() == 0xffffu);
}

MM_TEST ("Graph", "cable gain scales and inverts")
{
    std::string vco;
    const auto p = minimal (vco);
    const auto play = [&] (float gain)
    {
        auto q = p;
        q.cables.back().gain = gain;
        Engine e;
        prepareQuiet (e);
        CHECK (e.setPatch (q).empty());
        return render (e, 9600, 512, { noteOn (0, 57) });
    };
    const auto plain = play (1.0f), half = play (0.5f), inverted = play (-1.0f);
    for (std::size_t i = 0; i < plain.size(); ++i)
    {
        CHECK_NEAR (half[i], 0.5f * plain[i], 1e-6);
        CHECK_NEAR (inverted[i], -plain[i], 1e-6);
    }
    CHECK (rms (plain) > 0.05 && rms (play (0.0f)) == 0.0);
}

MM_TEST ("Graph", "several cables into one input add up")
{
    std::string vco;
    auto p = minimal (vco);
    plug (p, vco, "sine", "amp", "in", -1.0f); // the same signal inverted: silence
    Engine e;
    prepareQuiet (e);
    CHECK (e.setPatch (p).empty());
    CHECK (rms (render (e, 9600, 512, { noteOn (0, 57) }), 64) < 1e-6);
}

MM_TEST ("Graph", "added modules: values, patch controls and bypass act")
{
    std::string vco;
    auto p = minimal (vco);
    const auto fine = indexOfValue ("vco", "fine");
    Engine e;
    prepareQuiet (e);
    CHECK (e.setPatch (p).empty());
    CHECK (e.setModuleValue (vco, fine, 50.0f));
    CHECK (! e.setModuleValue ("vco1", fine, 50.0f)); // rack modules belong to the host
    CHECK_NEAR (1200.0 * std::log2 (pitchOf (render (e, 48000, 512, { noteOn (0, 69) })) / 440.0), 50.0, 0.1);
    CHECK (e.patch().findModule (vco)->values[fine] == 50.0f);

    p = e.patch();
    p.findModule (vco)->controls[fine] = 2;
    CHECK (e.setPatch (p).empty());
    set (e, "control.3", 100.0f); // full range: +100 cents
    CHECK_NEAR (1200.0 * std::log2 (pitchOf (render (e, 48000, 512, {})) / 440.0), 100.0, 0.1);

    // A closed filter in the path, then bypassed.
    const auto filter = p.addModule ("filter.904")->id;
    setValue (p, filter, "cutoff", 20.0f);
    setValue (p, filter, "env", 0.0f);
    CHECK (unplug (p, vco.c_str(), "out", "amp", "in"));
    plug (p, vco, "out", filter, "in");
    plug (p, filter, "out", "amp", "in");
    CHECK (e.setPatch (p).empty());
    const auto closed = rms (render (e, 48000, 512, {}), 24000);
    p.bypassed.push_back (filter);
    CHECK (e.setPatch (p).empty());
    const auto open = rms (render (e, 48000, 512, {}), 24000);
    CHECK (closed < 0.01 * open && open > 0.1);
}

MM_TEST ("Graph", "a filter in a loop with nothing else oscillates through the one-sample delay, safely")
{
    // Inverting feedback around a lagging filter, at rising strength, on every rate.
    for (const auto rate : mmtest::kSampleRates)
        for (const auto gain : { -10.0f, -1.0f, 1.0f, 10.0f })
        {
            auto p = Patch::classic();
            plug (p, "filter", "out", "filter", "in", gain);      // a loop of one module
            plug (p, "amp", "out", "vco1", "fm.exp", gain);       // a loop through an oscillator
            plug (p, "bank", "out", "env2", "trigger");           // audio as trigger, inside the loop
            Engine e;
            set (e, "vco1.fmexp", 60.0f);
            set (e, "mixer.feedback", 80.0f);
            e.prepare (rate);
            CHECK (e.setPatch (p).empty());
            CHECK (e.delayedCables().size() >= 3);
            double peak = 0.0;
            for (const auto v : render (e, static_cast<int> (rate / 4), 512, { noteOn (0, 45) }))
                peak = std::max (peak, std::isfinite (v) ? static_cast<double> (std::abs (v)) : 1e9);
            CHECK (peak > 0.0 && peak <= 4.0);
            CHECK (e.faultCount() == 0);
        }
}

MM_TEST ("Graph", "feedback delay is exactly one sample")
{
    // A VCA whose output returns to its own input with gain one half turns a steady 1 into
    // 1, 1.5, 1.75, ... with one step per sample.
    Patch p;
    const auto vca = p.addModule ("vca")->id;
    plug (p, "keyboard", "gate", vca, "in");
    plug (p, "keyboard", "gate", vca, "gain");
    plug (p, vca, "out", vca, "in", 0.5f);
    plug (p, vca, "out", "output", "in");
    Engine e;
    set (e, "master.level", 0.0f);
    set (e, "master.limiter", 0.0f);
    set (e, "analog.amount", 0.0f);
    e.prepare (48000.0);
    CHECK (e.setPatch (p).empty());
    const auto x = render (e, 64, 64, { noteOn (0, 60) });
    double expected = 0.0;
    for (std::size_t i = 0; i < 30; ++i)
    {
        expected = 1.0 + 0.5 * expected;
        CHECK_NEAR (x[i], expected, 1e-6);
    }
}

MM_TEST ("Graph", "patched output stays bit-identical for any block size, loops and conversions included")
{
    std::string vco;
    auto p = Patch::classic();
    vco = p.addModule ("vco")->id;
    const auto env = p.addModule ("env")->id;
    plug (p, "vco3", "out", env, "trigger");            // audio to trigger
    plug (p, "vco2", "pulse", "env3", "gate", 0.9f);    // audio to gate
    plug (p, env, "out", "filter", "cutoff", 2.0f);
    plug (p, "amp", "out", vco, "fm.exp", 0.7f);
    plug (p, "keyboard", "pitch", vco, "pitch");
    plug (p, vco, "triangle", "output", "left", 0.3f);
    setValue (p, vco, "fmexp", 40.0f);

    const std::vector<NoteEvent> events { noteOn (0, 40), noteOn (2001, 47), noteOff (5003, 47), noteOff (9000, 40), noteOn (12001, 52) };
    std::vector<float> reference;
    for (const auto block : { 16000, 1, 7, 64, 333 })
    {
        Engine e;
        set (e, "mixer.feedback", 40.0f);
        set (e, "vco3.range", 0.0f);
        e.prepare (44100.0);
        CHECK (e.setPatch (p).empty());
        const auto x = render (e, 16000, block, events);
        if (reference.empty())
            reference = x;
        CHECK (x == reference);
        CHECK (rms (x) > 0.001);
    }
}

MM_TEST ("Graph", "changing the patch under a held note does not click or restart it")
{
    std::string vco;
    auto p = minimal (vco);
    Engine e;
    prepareQuiet (e);
    set (e, "master.level", 0.0f);
    CHECK (e.setPatch (p).empty());
    auto x = render (e, 9600, 256, { noteOn (0, 33) });
    const auto change = [&] (const Patch& next)
    {
        CHECK (e.setPatch (next).empty());
        const auto more = render (e, 9600, 256, {});
        x.insert (x.end(), more.begin(), more.end());
    };

    auto q = p;
    const auto second = q.addModule ("vco")->id;
    setValue (q, second, "waveform", 4.0f);
    plug (q, "keyboard", "pitch", second, "pitch");
    plug (q, second, "out", "amp", "in", 0.5f);
    change (q);
    change (p);
    CHECK (e.setCableGain ({ vco, "out" }, { "amp", "in" }, 0.2f));
    const auto quieter = render (e, 9600, 256, {});
    x.insert (x.end(), quieter.begin(), quieter.end());
    CHECK (e.isGateOpen());
    CHECK_NEAR (rms (quieter, 4800), 0.2 / std::sqrt (2.0), 0.01);
    CHECK (largestStep (x) < 0.03);
}

MM_TEST ("Graph", "patches may be changed from another thread while playing, without allocation in the audio thread")
{
    std::string vco;
    const auto small = minimal (vco);
    const auto classic = Patch::classic();
    Engine e;
    set (e, "voice.mode", 1.0f);
    e.prepare (48000.0);

    std::atomic<bool> stop { false };
    std::thread editor ([&]
    {
        for (int i = 0; ! stop.load(); ++i)
        {
            (void) e.setPatch (i % 2 == 0 ? small : classic);
            (void) e.setModuleValue (vco, 3, static_cast<float> (i % 100));
            (void) e.setCableGain ({ "amp", "out" }, { "output", "in" }, 0.5f + 0.1f * static_cast<float> (i % 5));
            e.collectGarbage();
        }
    });

    std::vector<float> left (128), right (128);
    float* out[] { left.data(), right.data() };
    std::vector<NoteEvent> events;
    events.reserve (4);
    int allocations = 0;
    bool finite = true;
    for (int block = 0; block < 6000; ++block)
    {
        events.clear();
        if (block % 40 == 0)
            events.push_back (noteOn (5, 40 + block / 40 % 24));
        if (block % 40 == 25)
            events.push_back (noteOff (5, 40 + block / 40 % 24));
        {
            const mmtest::AllocationCounter counter;
            e.process (out, 2, 128, std::span<const NoteEvent> (events));
            allocations += counter.count();
        }
        for (const auto v : left)
            finite = finite && std::isfinite (v);
    }
    stop = true;
    editor.join();
    CHECK (allocations == 0);
    CHECK (finite && e.faultCount() == 0);
}

MM_TEST ("Graph", "an unusual patch cannot keep a voice alive or silent by mistake")
{
    // A drone that ignores the gate never falls silent, but all-sound-off still ends it.
    Patch drone;
    plug (drone, "vco1", "out", "output", "in");
    Engine e;
    prepareQuiet (e, true);
    CHECK (e.setPatch (drone).empty());
    (void) render (e, 4800, 512, { noteOn (0, 50), noteOff (100, 50) });
    CHECK (e.activeVoices() == 1);
    (void) render (e, 4800, 512, { { 0, NoteEvent::Type::allSoundOff, 0, 0, 0.0f } });
    CHECK (e.activeVoices() == 0);

    // Nothing patched at all: silence, and the voice is freed.
    CHECK (e.setPatch (Patch {}).empty());
    CHECK (rms (render (e, 4800, 512, { noteOn (0, 50), noteOff (1000, 50) })) == 0.0);
    CHECK (e.activeVoices() == 0);
}

MM_TEST ("Cabinet", "modules keep their places, new ones find room, and those that are gone are forgotten")
{
    auto patch = Patch::classic();
    auto l     = CabinetLayout::standard();
    const auto width = [] (const std::string&) { return 300; };
    l.adapt (patch, width, 1000);
    CHECK (l == CabinetLayout::standard());
    std::size_t count = 0;
    CabinetLayout::Place place;
    for (const auto& rack : rackModules())
        count += l.find (rack.id, place) ? 1u : 0u;
    CHECK (count == rackModules().size());

    // Three fit into a row of a thousand; the fourth begins another.
    std::vector<std::string> ids;
    for (int i = 0; i < 4; ++i)
        ids.push_back (patch.addModule ("vca")->id);
    l.adapt (patch, width, 1000);
    CHECK (l.rows.size() == 5 && l.rows[3].size() == 3 && l.rows[4].size() == 1);

    l.move (ids[3], { 0, 1 });
    CHECK (l.rows.size() == 4 && l.rows[0][1] == ids[3]);
    l.move (ids[3], { 0, 3 }); // to the right within the row: in front of what stood third
    CHECK (l.rows[0][2] == ids[3] && l.rows[0][3] == "vco2");
    l.move ("vco1", { 99, 7 });
    CHECK (l.rows.back() == std::vector<std::string> { "vco1" });
    l.compact = { ids[0], "matrix" };

    CabinetLayout back;
    CHECK (fromText (toText (l), back) && back == l);
    CHECK (! fromText ("moog-patch 3", back) && back == l);
    CHECK (fromText ("moog-cabinet 1\nrow vco1 vco1 ghost\nnonsense\nrow", back));
    back.adapt (patch, width, 1000);
    count = 0;
    for (const auto& row : back.rows)
        count += row.size();
    CHECK (count == rackModules().size() + 4 && ! back.find ("ghost", place));

    (void) patch.removeModule (ids[0]);
    l.adapt (patch, width, 1000);
    CHECK (! l.find (ids[0], place) && l.compact == std::set<std::string> { "matrix" });
}

MM_TEST ("Analysis", "the tap gives the newest sound, and the spectrum its true level")
{
    auto tap = std::make_unique<AudioTap>();
    std::vector<float> l (1000), r (1000), left (4096), right (4096);
    int n = 0;
    const auto write = [&] (int times)
    {
        for (int t = 0; t < times; ++t)
        {
            for (std::size_t i = 0; i < l.size(); ++i, ++n)
            {
                l[i] = 0.5f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 100.0 / 4096.0 * n));
                r[i] = static_cast<float> (n);
            }
            tap->write (l.data(), r.data(), 1000);
        }
    };
    write (3);
    CHECK (tap->position() == 0); // nobody looks
    tap->setWatched (true);
    n = 0;
    write (2);
    tap->read (tap->position(), left, right);
    CHECK (right.back() == 1999.0f && right[4096 - 2000] == 0.0f && right[4096 - 1999] == 1.0f && left[0] == 0.0f);
    write (70); // more than it holds
    tap->read (tap->position(), left, right);
    CHECK (right.back() == 71999.0f && right.front() == 71999.0f - 4095.0f);

    Spectrum spectrum;
    std::vector<float> levels (Spectrum::kBins);
    spectrum.analyse (left, levels);
    CHECK_NEAR (levels[100], -6.02, 0.05);
    CHECK (levels[50] < -100.0f && levels[1000] < -100.0f && levels[0] < -100.0f);
}
