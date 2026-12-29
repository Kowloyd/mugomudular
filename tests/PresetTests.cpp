#include "TestFramework.h"
#include "TestSupport.h"

#include "presets/Audition.h"
#include "presets/Bank.h"
#include "presets/PatchGenerator.h"
#include "presets/PresetLibrary.h"

#include <algorithm>
#include <fstream>
#include <memory>
#include <random>
#include <set>

using namespace mm;
using namespace mmtest;
namespace fs = std::filesystem;

namespace
{
    std::unique_ptr<Engine> engineWith (const Preset& p, double sampleRate = 48000.0)
    {
        auto e = std::make_unique<Engine>();
        for (std::size_t i = 0; i < kNumParams; ++i)
            e->parameters().set (static_cast<ParamId> (i), p.values[i]);
        (void) e->setPatch (p.patch);
        e->setSequence (p.sequence);
        e->setMacros (p.macros);
        e->prepare (sampleRate);
        return e;
    }

    const std::vector<Preset>& factory()
    {
        static const auto presets = []
        {
            std::vector<Preset> all;
            std::vector<std::string> problems;
            for (const auto& bank : factoryBanks())
                for (const auto& entry : splitBank (bank.text))
                    all.push_back (readBankEntry (bank.category, entry, problems));
            return all;
        }();
        return presets;
    }

    const Preset& factory (std::string_view name)
    {
        return *std::find_if (factory().begin(), factory().end(), [name] (const auto& p) { return p.name == name; });
    }

    /** A folder of its own for each test, gone afterwards. */
    struct TemporaryFolder
    {
        fs::path path = fs::temp_directory_path() / ("mm-presets-" + std::to_string (std::random_device {}()));
        ~TemporaryFolder() { std::error_code e; fs::remove_all (path, e); }
    };

    void write (const fs::path& file, const std::string& text)
    {
        fs::create_directories (file.parent_path());
        std::ofstream (file, std::ios::binary) << text;
    }

    float loudest (const std::vector<float>& audio)
    {
        float peak = 0.0f;
        for (const auto x : audio)
            peak = std::max (peak, std::abs (x));
        return peak;
    }
}

MM_TEST ("Presets", "text keeps every part of every factory sound")
{
    for (const auto& p : factory())
    {
        Preset back;
        std::vector<std::string> problems;
        CHECK (fromText (toText (p), back, problems));
        CHECK (problems.empty());
        CHECK (back.soundsLike (p));
        CHECK (back.name == p.name && back.category == p.category && back.tags == p.tags && back.description == p.description
               && back.author == p.author && back.macroNames == p.macroNames);
    }
}

MM_TEST ("Presets", "damaged, foreign and newer texts are survived")
{
    const auto text = toText (factory ("Parallel Universe"));
    Preset p;
    std::vector<std::string> problems;
    CHECK (! fromText ("", p, problems) && ! fromText ("moog-patch 3\n", p, problems) && ! fromText ("RIFF....", p, problems));
    CHECK (p.name == "Init");

    // Cut anywhere, or with any byte replaced, it is either refused or gives something that can be played.
    Random random (7);
    for (int i = 0; i < 300; ++i)
    {
        auto damaged = text;
        if (i % 2 == 0)
            damaged.resize (static_cast<std::size_t> (random.unipolar() * static_cast<double> (text.size())));
        else
            for (int n = 0; n < 5; ++n)
                damaged[static_cast<std::size_t> (random.unipolar() * static_cast<double> (text.size() - 1))] = static_cast<char> (random.unipolar() * 255.0);
        Preset result;
        problems.clear();
        if (fromText (damaged, result, problems))
        {
            CHECK (validate (result.patch).empty());
            for (std::size_t v = 0; v < kNumParams; ++v)
                CHECK (result.values[v] >= kParameters[v].min && result.values[v] <= kParameters[v].max);
        }
    }

    problems.clear();
    CHECK (fromText ("moog-preset 9\nname New\nhologram 3\nset filter.cutoff 900\nset future.thing 1\nset vco1.level nan\nroute 1 macro.2 1\n"
                     "begin hologram\nset filter.cutoff 20\nend hologram\nset filter.resonance 40", p, problems));
    CHECK (p.name == "New" && problems.size() >= 5);
    CHECK (p.values[indexOf (ParamId::filterCutoff)] == 900.0f && p.values[indexOf (ParamId::filterResonance)] == 40.0f);
}

MM_TEST ("Presets", "names cannot break the format, and studio settings stay out of it")
{
    Preset p;
    p.name        = "Two\nset filter.cutoff 20\r\n lines";
    p.description = "begin patch\nx";
    p.tags        = { "a\nb" };
    p.values[indexOf (ParamId::masterTune)]   = 50.0f;
    p.values[indexOf (ParamId::oversampling)] = 3.0f;
    Preset back;
    std::vector<std::string> problems;
    CHECK (fromText (toText (p), back, problems) && problems.empty());
    CHECK (back.name == "Two set filter.cutoff 20   lines" && back.soundsLike (p));
    CHECK (back.values[indexOf (ParamId::masterTune)] == 0.0f && back.values[indexOf (ParamId::oversampling)] == 1.0f);
}

MM_TEST ("Presets", "macros add to the knobs, do nothing at zero, and stop at the end of the scale")
{
    MacroMap map;
    CHECK (map.add (0, ParamId::filterCutoff, 0.25f) && map.add (1, ParamId::filterCutoff, -0.5f) && map.add (1, ParamId::vco2Sync, 1.0f));
    CHECK (! map.add (0, macroParam (3), 0.5f) && ! map.add (0, ParamId::midiOutput, 0.5f) && ! map.add (0, ParamId::tempo, 0.5f) && ! map.add (8, ParamId::filterCutoff, 0.5f));

    std::array<float, kNumParams> knobs = Preset().values, result {};
    const auto cutoff = indexOf (ParamId::filterCutoff);
    map.apply (knobs, result);
    CHECK (result == knobs);

    const auto& spec = specFor (ParamId::filterCutoff);
    knobs[indexOf (macroParam (0))] = 100.0f;
    map.apply (knobs, result);
    CHECK_NEAR (toNormalised (spec, result[cutoff]), toNormalised (spec, knobs[cutoff]) + 0.25, 1.0e-4);
    knobs[indexOf (macroParam (1))] = 50.0f;
    map.apply (knobs, result);
    CHECK_NEAR (result[cutoff], knobs[cutoff], 0.05); // they cancel out
    knobs[indexOf (macroParam (0))] = 0.0f;
    knobs[indexOf (macroParam (1))] = 100.0f;
    knobs[cutoff] = 20.0f;
    map.apply (knobs, result);
    CHECK (result[cutoff] == spec.min && result[indexOf (ParamId::vco2Sync)] == 2.0f);
}

MM_TEST ("Presets", "a macro sounds exactly like turning its knobs, at any block size, without allocating")
{
    auto p = factory ("Five Voice Classic");
    p.values[indexOf (macroParam (0))] = 60.0f;
    p.values[indexOf (macroParam (2))] = 35.0f;
    auto turned = p;
    p.macros.apply (p.values, turned.values);
    turned.macros = {};

    const std::vector<NoteEvent> notes { noteOn (100, 48), noteOn (100, 60), noteOff (15000, 48) };
    const auto a = render (*engineWith (p), 24000, 512, notes), b = render (*engineWith (turned), 24000, 512, notes), c = render (*engineWith (p), 24000, 37, notes);
    CHECK (a == b && a == c && loudest (a) > 0.01f);

    auto engine = engineWith (p);
    (void) render (*engine, 4800, 480, notes);
    engine->setMacros (factory ("Acid Line Saw").macros);
    std::vector<float> left (480), right (480);
    float* out[] { left.data(), right.data() };
    const AllocationCounter counter;
    for (int i = 0; i < 50; ++i)
    {
        engine->parameters().set (macroParam (static_cast<std::size_t> (i % 8)), static_cast<float> (i * 2));
        engine->process (out, 2, 480, {});
    }
    const auto allocations = counter.count(); // before CHECK makes its message, which allocates
    CHECK (allocations == 0);
}

MM_TEST ("Presets", "morphing: exact at both ends, playable and between them everywhere else")
{
    Random random (3);
    const auto pick = [&]() -> const Preset& { return factory()[static_cast<std::size_t> (random.unipolar() * static_cast<double> (factory().size()))]; };
    for (int i = 0; i < 150; ++i)
    {
        const auto& a = pick();
        const auto& b = pick();
        CHECK (morph (a, b, 0.0f).soundsLike (a) && morph (a, b, 1.0f).soundsLike (b));
        CHECK (morph (a, a, 0.37f).soundsLike (a));

        const auto t = static_cast<float> (random.unipolar());
        const auto m = morph (a, b, t);
        CHECK (validate (m.patch).empty());
        for (std::size_t v = 0; v < indexOf (ParamId::matrixFirst); ++v)
        {
            const auto slack = 1.0e-3f * (kParameters[v].max - kParameters[v].min);
            CHECK (m.values[v] >= std::min (a.values[v], b.values[v]) - slack && m.values[v] <= std::max (a.values[v], b.values[v]) + slack);
        }
    }
}

MM_TEST ("Presets", "morphing starts and arrives without a jump in the sound")
{
    // Different patches: a hair's breadth away from either end, the blend must sound like that end.
    const std::vector<NoteEvent> notes { noteOn (0, 55) };
    const auto difference = [&] (const Preset& p, const Preset& q)
    {
        const auto x = render (*engineWith (p), 24000, 480, notes), y = render (*engineWith (q), 24000, 480, notes);
        double d = 0.0, s = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            d += std::pow (static_cast<double> (x[i]) - static_cast<double> (y[i]), 2.0);
            s += std::pow (static_cast<double> (x[i]), 2.0);
        }
        return 10.0 * std::log10 (d / s + 1.0e-20);
    };
    const auto &d = factory ("Cosmic Slide"), &g = factory ("Glass Harp Solo"); // other effects each; not those that delay by an oversampler
    CHECK (difference (d, morph (d, g, 1.0e-4f)) < -40.0);
    CHECK (difference (g, morph (d, g, 1.0f - 1.0e-4f)) < -40.0);
    const auto &a = factory ("Two Hands"), &b = factory ("Fifth Lead"), &c = factory ("FM Rubber");
    CHECK (difference (a, morph (a, b, 1.0e-5f)) < -40.0);
    CHECK (difference (b, morph (a, b, 1.0f - 1.0e-5f)) < -40.0);
    CHECK (difference (c, morph (c, b, 1.0e-5f)) < -40.0);
}

MM_TEST ("Presets", "the library lists, searches and loads the factory sounds")
{
    const TemporaryFolder folder;
    PresetLibrary library (folder.path);
    CHECK (library.all().size() == 250 && library.categories().size() == 15);
    for (const auto& category : library.categories())
        CHECK (library.search ({ .category = category }).size() >= 16);

    const auto found = library.search ({ .words = "ACID square" });
    CHECK (! found.empty() && std::any_of (found.begin(), found.end(), [] (const auto* p) { return p->name == "Acid Line Square"; }));
    CHECK (library.search ({ .words = "no such sound anywhere" }).empty());
    CHECK (library.search ({ .category = "Brass", .tag = "mono" }).size() < library.search ({ .category = "Brass" }).size());
    CHECK (library.search ({ .from = PresetLibrary::Filter::From::user }).empty());

    std::vector<std::string> problems;
    for (const auto& info : library.all())
    {
        const auto p = library.load (info.id, problems);
        CHECK (p && p->name == info.name);
    }
    CHECK (problems.empty());
    CHECK (! library.load ("user/../../etc/passwd", problems) && ! library.load ("", problems));
    CHECK (! fs::exists (folder.path)); // looking leaves no traces
}

MM_TEST ("Presets", "the user's own: save, save as, rename, delete, favourites, across restarts")
{
    const TemporaryFolder folder;
    std::string id, second, renamed;
    std::vector<std::string> problems;
    {
        PresetLibrary library (folder.path);
        auto p = factory ("Glass Horizon");
        p.name = "Moj zvuk \xc5\xa1\xc4\x91";
        CHECK (library.saveAs (p, id).empty() && library.saveAs (p, second).empty() && id != second);
        CHECK (library.setFavourite (id, true).empty() && library.setFavourite (library.all()[4].id, true).empty());

        p.values[indexOf (ParamId::filterCutoff)] = 1234.0f;
        CHECK (library.save (second, p).empty());
        CHECK (! library.save (library.all()[0].id, p).empty() && ! library.remove (library.all()[0].id).empty() && ! library.rename (library.all()[0].id, "x", renamed).empty());
        CHECK (! library.rename (id, "  ", renamed).empty());
    }
    PresetLibrary library (folder.path); // "restart"
    CHECK (library.search ({ .from = PresetLibrary::Filter::From::user }).size() == 2 && library.search ({ .favouritesOnly = true }).size() == 2);
    CHECK (library.load (id, problems)->soundsLike (factory ("Glass Horizon")));
    CHECK (library.load (second, problems)->values[indexOf (ParamId::filterCutoff)] == 1234.0f);

    CHECK (library.rename (id, "Drugo ime", renamed).empty());
    CHECK (library.find (id) == nullptr && library.find (renamed) != nullptr && library.find (renamed)->isFavourite && library.find (renamed)->name == "Drugo ime");

    // Another instance changes things meanwhile.
    PresetLibrary other (folder.path);
    CHECK (other.setFavourite (second, true).empty());
    CHECK (library.setFavourite (renamed, false).empty());
    library.refresh();
    CHECK (library.find (second)->isFavourite && ! library.find (renamed)->isFavourite);

    CHECK (library.remove (second).empty() && library.remove (renamed).empty());
    CHECK (library.all().size() == 250 && library.search ({ .favouritesOnly = true }).size() == 1);
}

MM_TEST ("Presets", "import, export, awkward names and rubbish in the folder")
{
    const TemporaryFolder folder, elsewhere;
    PresetLibrary library (folder.path);
    std::string id;
    const auto file = elsewhere.path / "exported.mmpreset";
    CHECK (library.exportFile ("factory/Brass/Cup Mute", file).empty());
    CHECK (library.importFile (file, id).empty() && library.find (id) != nullptr && library.find (id)->name == "Cup Mute");
    CHECK (! library.importFile (elsewhere.path / "missing.mmpreset", id).empty());
    write (elsewhere.path / "text.mmpreset", "hello");
    CHECK (! library.importFile (elsewhere.path / "text.mmpreset", id).empty());

    std::set<std::string> ids;
    for (const auto* name : { "../../escape", "a/b\\c:d*e?", "CON", "com1.txt", "...", " . ", "", "x\ny", "Name.with.dots", "%s%n" })
    {
        Preset p;
        p.name = name;
        CHECK (library.saveAs (p, id).empty() && library.find (id) != nullptr);
        ids.insert (id);
        std::vector<std::string> problems;
        CHECK (library.load (id, problems).has_value());
    }
    CHECK (ids.size() == 10);
    Preset p;
    for (int i = 0; i < 60; ++i)
        p.name += "\xc5\xa1"; // longer than a file name may be
    p.name += p.name;
    CHECK (library.saveAs (p, id).empty() && library.find (id) != nullptr);
    CHECK (! fs::exists (folder.path.parent_path() / "escape.mmpreset"));

    const auto before = library.all().size();
    write (folder.path / "broken.mmpreset", std::string (2000, '\0'));
    write (folder.path / "notes.txt", "moog-preset 1\nname no\n");
    fs::create_directories (folder.path / "folder.mmpreset");
    library.refresh();
    CHECK (library.all().size() == before);
    for (const auto& entry : fs::directory_iterator (folder.path))
        CHECK (entry.path().extension() != ".tmp");
}

MM_TEST ("Presets", "a folder that cannot be written is reported")
{
    const TemporaryFolder folder;
    write (folder.path, "a file where the folder should be");
    PresetLibrary library (folder.path);
    std::string id;
    CHECK (! library.saveAs (Preset(), id).empty() && id.empty());
    CHECK (! library.setFavourite (library.all()[0].id, true).empty() && ! library.all()[0].isFavourite);
}

MM_TEST ("Factory", "every sound is complete: read without a complaint, described, tagged, with eight macros that do something")
{
    std::vector<std::string> problems;
    std::set<std::string> names;
    for (const auto& bank : factoryBanks())
        for (const auto& entry : splitBank (bank.text))
        {
            const auto p = readBankEntry (bank.category, entry, problems);
            CHECK (names.insert (p.name).second && p.description.size() > 15 && ! p.tags.empty());
            for (std::size_t m = 0; m < kNumMacros; ++m)
                CHECK (! p.macroNames[m].empty() && std::any_of (p.macros.routes.begin(), p.macros.routes.begin() + static_cast<std::ptrdiff_t> (p.macros.count), [m] (const auto& r) { return r.macro == m && r.amount != 0.0f; }));
            const bool isPoly = p.values[indexOf (ParamId::voiceMode)] != 0.0f;
            CHECK (std::find (p.tags.begin(), p.tags.end(), isPoly ? "poly" : "mono") != p.tags.end());
        }
    for (const auto& problem : problems)
        std::printf ("    %s\n", problem.c_str());
    CHECK (problems.empty() && names.size() == 250);
}

MM_TEST ("Factory", "no sound is a variation of another")
{
    for (std::size_t i = 0; i < factory().size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
        {
            int differences = factory()[i].patch == factory()[j].patch ? 0 : 5;
            for (std::size_t v = 0; v < kNumParams; ++v)
                differences += std::abs (toNormalised (kParameters[v], factory()[i].values[v]) - toNormalised (kParameters[v], factory()[j].values[v])) > 0.02f ? 1 : 0;
            if (differences < 10)
                std::printf ("    %s is too close to %s (%d)\n", factory()[i].name.c_str(), factory()[j].name.c_str(), differences);
            CHECK (differences >= 10);
        }
}

MM_TEST ("Factory", "every sound plays: audible, below full scale, and quiet again after the key")
{
    std::vector<NoteEvent> chord;
    for (const auto note : { 43, 55, 60, 64, 67 })
        chord.push_back (noteOn (0, note));
    for (const auto note : { 43, 55, 60, 64, 67 })
        chord.push_back (noteOff (66150, note));
    for (const auto& p : factory())
    {
        const auto engine = engineWith (p, 44100.0);
        const auto audio  = render (*engine, 88200, 441, chord);
        const auto peak   = loudest (audio);
        if (! (peak > 0.004f && peak < 1.0f) || engine->faultCount() != 0)
            std::printf ("    %s: peak %.4f\n", p.name.c_str(), static_cast<double> (peak));
        CHECK (peak > 0.004f && peak < 1.0f && engine->faultCount() == 0);

        // Whatever loops or runs by itself must also end.
        for (int i = 0; i < 80 && engine->activeVoices() != 0; ++i)
            (void) render (*engine, 11025, 441, {});
        if (engine->activeVoices() != 0)
            std::printf ("    %s never ends\n", p.name.c_str());
        CHECK (engine->activeVoices() == 0);
    }
}

MM_TEST ("Generator", "every kind at every complexity: valid, playable, saveable, and never the same twice")
{
    std::set<std::string> sounds;
    std::size_t simple = 0, complex = 0;
    for (std::size_t kind = 0; kind < kPatchKinds.size(); ++kind)
        for (const double complexity : { 0.0, 0.5, 1.0 })
            for (std::uint64_t seed = 1; seed <= 4; ++seed)
            {
                std::vector<std::string> problems;
                const auto sound = generatePreset (static_cast<PatchKind> (kind), complexity, seed, &problems);
                for (const auto& problem : problems)
                    mmtest::report (false, problem, __FILE__, __LINE__);
                CHECK (problems.empty());
                CHECK (validate (sound.patch).empty());

                const bool isPoly = sound.values[indexOf (ParamId::voiceMode)] != 0.0f;
                const std::vector<int> notes = isPoly ? std::vector<int> { 48, 60, 63, 67 } : std::vector<int> { kind == 0 ? 36 : kind == 1 ? 60 : 48 };
                const auto heard = audition (sound, notes, kind == 3 ? 6.0 : kind == 2 ? 4.0 : 2.5);
                CHECK (heard.loudness > -29.0 && heard.loudness < -20.0);
                CHECK (heard.peak < -2.5 && heard.faults == 0);

                Preset back;
                CHECK (fromText (toText (sound), back, problems) && problems.empty() && back.soundsLike (sound));
                sounds.insert (toText (sound.patch) + toText (sound));
                if (complexity == 0.0)
                    simple += sound.patch.modules.size();
                if (complexity == 1.0)
                    complex += sound.patch.modules.size();
            }
    CHECK (sounds.size() == kPatchKinds.size() * 12);
    CHECK (complex > simple + 24);
    CHECK (toText (generatePreset (PatchKind::experimental, 0.8, 99)) == toText (generatePreset (PatchKind::experimental, 0.8, 99)));
}
