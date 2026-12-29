#include "presets/PatchGenerator.h"

#include "base/Random.h"
#include "presets/Audition.h"
#include "presets/Bank.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

namespace mm
{

namespace
{
    /** Writes a sound in the same shorthand as the factory banks, line by line. */
    class Composer
    {
    public:
        Composer (PatchKind k, double c, std::uint64_t seed) : kind (k), complexity (c), random (seed)
        {
            for (int i = 0; i < 8; ++i)
                (void) random.next();
        }

        std::string compose()
        {
            foundation();

            std::vector<const Idea*> fitting;
            for (const auto& idea : ideas())
                if (idea.kinds.find (letter()) != std::string_view::npos)
                    fitting.push_back (&idea);
            for (std::size_t i = fitting.size(); i > 1; --i)
                std::swap (fitting[i - 1], fitting[static_cast<std::size_t> (whole (0, static_cast<int> (i) - 1))]);

            // Each idea takes something that exists only once: an oscillator, a place in the signal path. Those that come too late are left out.
            const auto wanted = static_cast<std::size_t> (std::lround (complexity * (kind == PatchKind::experimental ? 9.0 : 8.0))) + (kind == PatchKind::experimental ? 2 : 0);
            std::size_t used = 0;
            for (const auto* idea : fitting)
                if (used < wanted && take (idea->needs))
                {
                    idea->write (*this);
                    ++used;
                }
            effects();
            return text;
        }

        std::string name()
        {
            static constexpr std::array<std::string_view, 24> adjectives { "Amber", "Broken", "Copper", "Dusty", "Electric", "Fading", "Granite", "Hidden", "Iron", "Lunar", "Magnetic", "Northern",
                                                                           "Orbital", "Patient", "Quiet", "Restless", "Silver", "Tidal", "Uneven", "Velvet", "Wandering", "Young", "Zinc", "Burning" };
            static constexpr std::array<std::array<std::string_view, 6>, 6> nouns {{ { "Floor", "Column", "Root", "Hammer", "Pillar", "Engine" }, { "Voice", "Needle", "Arrow", "Horn", "Singer", "Flare" },
                                                                                    { "Cloud", "Field", "Curtain", "Harbour", "Horizon", "Meadow" }, { "Current", "Cavern", "Glacier", "Signal", "Tunnel", "Orbit" },
                                                                                    { "Steps", "Machine", "Clockwork", "Circuit", "Pulse", "Pattern" }, { "Accident", "Laboratory", "Theorem", "Paradox", "Creature", "Fault" } }};
            return std::string (adjectives[static_cast<std::size_t> (whole (0, 23))]) + " " + std::string (nouns[static_cast<std::size_t> (kind)][static_cast<std::size_t> (whole (0, 5))]);
        }

        [[nodiscard]] bool isPoly() const { return poly; }

    private:
        struct Idea
        {
            std::string_view kinds;                           ///< B L P D S X
            std::vector<std::string_view> needs;              ///< what it occupies
            std::function<void (Composer&)> write;
        };

        [[nodiscard]] char letter() const { return "BLPDSX"[static_cast<std::size_t> (kind)]; }

        bool take (const std::vector<std::string_view>& needs)
        {
            for (const auto need : needs)
                if (need == "lfo" ? lfos >= 4 : std::find (taken.begin(), taken.end(), need) != taken.end())
                    return false;
            for (const auto need : needs)
                if (need != "lfo")
                    taken.push_back (need);
            return true;
        }

        //==============================================================================
        [[nodiscard]] bool chance (double p) { return random.unipolar() < p; }
        [[nodiscard]] int whole (int from, int to) { return from + static_cast<int> (random.unipolar() * (to - from + 1)); }
        [[nodiscard]] double between (double from, double to) { return from + (to - from) * random.unipolar(); }
        /** For frequencies and times: every doubling is equally likely. */
        [[nodiscard]] double along (double from, double to) { return from * std::pow (to / from, random.unipolar()); }
        [[nodiscard]] std::string_view one (std::initializer_list<std::string_view> of) { return of.begin()[whole (0, static_cast<int> (of.size()) - 1)]; }

        static std::string word (std::string_view s) { return std::string (s); }
        static std::string word (int v) { return std::to_string (v); }
        static std::string word (double v)
        {
            std::ostringstream out;
            out.imbue (std::locale::classic());
            out.setf (std::ios::fixed);
            out.precision (std::abs (v) < 10.0 ? 2 : 0);
            out << v;
            return out.str();
        }
        /** One line: parts are joined as they are, so spaces belong to the pieces of text. */
        template <typename... Parts>
        void line (const Parts&... parts) { ((text += word (parts)), ...); text += '\n'; }

        std::string lfo (std::string_view wave, double rate, std::string_view options = "")
        {
            ++lfos;
            line ("l", lfos, " ", wave, " ", rate, " ", options);
            return "lfo" + std::to_string (lfos);
        }

        //==============================================================================
        void foundation()
        {
            const bool square = chance (0.35);
            const auto wave   = square ? "sqr" : chance (0.25) ? "pulse" : "saw";
            taken = { "osc1", "osc2" };
            switch (kind)
            {
                case PatchKind::bass:
                    line ("o1 ", wave, " 16 85");
                    line ("o2 ", one ({ "saw", "sqr", "tri" }), " ", one ({ "16", "16", "32" }), " ", whole (35, 70), " fine=", between (3.0, 9.0));
                    line ("f ", along (110.0, 420.0), " ", whole (8, 48), " ", between (1.6, 3.4), " ", whole (20, 45), " drive=-8 bass=8");
                    line ("e1 ", whole (2, 8), " ", whole (250, 600), " ", chance (0.5) ? whole (50, 85) : 0, " ", whole (70, 180));
                    line ("e2 ", whole (4, 10), " ", along (90.0, 420.0), " ", whole (0, 18), " ", whole (80, 180), " velocity=", whole (30, 70));
                    line ("k Punch filter.env 15 env2.decay -10");
                    break;
                case PatchKind::lead:
                    line ("o1 ", wave, " 8 75");
                    line ("o2 ", one ({ "saw", "sqr", "pulse" }), " ", one ({ "8", "8", "16", "4" }), " ", whole (35, 65), " fine=", between (4.0, 9.0));
                    line ("f ", along (650.0, 2400.0), " ", whole (8, 35), " ", between (0.8, 2.2), " ", whole (40, 80), " drive=-7");
                    line ("e1 ", whole (4, 25), " 500 ", whole (70, 95), " ", whole (120, 380));
                    line ("e2 ", whole (5, 60), " ", whole (250, 900), " ", whole (25, 60), " 300");
                    line ("x glide.time=", whole (25, 110));
                    line ("m ", lfo ("sine", between (4.6, 5.8), "mode=key fade=600"), " pitch ", whole (8, 16), " fine");
                    line ("k Vibrato matrix.1.amount 25");
                    break;
                case PatchKind::pad:
                    poly = true;
                    line ("x mode=poly");
                    line ("o1 ", wave, " 8 62 fine=-", between (2.0, 6.0));
                    line ("o2 ", one ({ "saw", "pulse", "tri" }), " ", one ({ "8", "8", "16", "4" }), " ", whole (35, 60), " fine=", between (2.0, 6.0));
                    line ("f ", along (380.0, 1300.0), " ", whole (4, 20), " ", between (0.6, 2.4), " ", whole (30, 55), " drive=-9");
                    line ("e1 ", along (180.0, 1200.0), " 1200 ", whole (75, 95), " ", along (900.0, 3000.0));
                    line ("e2 ", along (400.0, 2500.0), " ", whole (1200, 3000), " ", whole (30, 65), " 1800");
                    line ("m random pan ", whole (30, 55), " bi");
                    line ("k Air filter.cutoff 18");
                    break;
                case PatchKind::drone:
                    line ("o1 ", wave, " 16 65 fine=-", between (1.0, 5.0));
                    line ("o2 ", one ({ "saw", "tri", "pulse" }), " ", one ({ "8", "16", "32" }), " ", whole (35, 60), " semitone=", one ({ "0", "7", "12", "-5" }), " fine=", between (1.0, 5.0));
                    line ("f ", along (220.0, 800.0), " ", whole (15, 55), " 0 40 drive=-8");
                    line ("e1 ", along (700.0, 2500.0), " 2000 100 ", along (1500.0, 5000.0));
                    line ("m ", lfo ("sine", along (0.04, 0.2)), " cutoff ", whole (12, 28));
                    line ("k Drift matrix.1.amount 20 filter.resonance 10");
                    break;
                case PatchKind::sequence:
                    line ("o1 ", wave, " 8 80");
                    line ("o2 ", one ({ "saw", "sqr", "tri" }), " ", one ({ "8", "16", "4" }), " ", whole (25, 60), " fine=", between (3.0, 8.0));
                    line ("f ", along (240.0, 900.0), " ", whole (15, 55), " ", between (1.6, 3.2), " 40 drive=-8");
                    line ("e1 3 ", whole (220, 520), " ", chance (0.5) ? whole (20, 50) : 0, " ", whole (60, 240));
                    line ("e2 4 ", along (80.0, 320.0), " ", whole (0, 12), " 160 velocity=70");
                    line ("k Open filter.cutoff 22 env2.decay 12");
                    melody();
                    break;
                case PatchKind::experimental:
                    poly = chance (0.35);
                    if (poly)
                        line ("x mode=poly");
                    line ("o1 ", one ({ "sine", "tri", "saw", "pulse" }), " ", one ({ "16", "8", "8" }), " ", whole (50, 80));
                    line ("o2 ", one ({ "sine", "sqr", "saw" }), " ", one ({ "16", "8", "4" }), " ", whole (20, 55), " semitone=", one ({ "0", "1", "6", "7", "-2", "11" }), " fine=", between (-20.0, 20.0));
                    line ("f ", along (300.0, 2600.0), " ", whole (10, 70), " ", between (-1.5, 2.5), " ", whole (0, 100), " drive=-9");
                    line ("e1 ", along (3.0, 600.0), " ", whole (400, 1500), " ", whole (55, 95), " ", along (200.0, 2500.0));
                    line ("e2 ", along (3.0, 900.0), " ", along (200.0, 2000.0), " ", whole (0, 60), " 600");
                    line ("k Shift filter.cutoff 20 vco2.fine 30");
                    break;
            }
        }

        void melody()
        {
            static constexpr std::array<std::array<int, 7>, 4> scales {{ { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 3, 5, 7, 10, 12, 15 }, { 0, 2, 4, 7, 9, 12, 14 } }};
            const auto& scale = scales[static_cast<std::size_t> (whole (0, 3))];
            const auto length = complexity < 0.35 ? 8 : chance (0.7) ? 16 : whole (10, 15);
            std::string steps, cutoffs;
            int degree = 0;
            for (int i = 0; i < length; ++i)
            {
                cutoffs += " " + std::to_string (whole (-10, 25));
                if (i > 0 && chance (0.18 + 0.12 * (1.0 - complexity)))
                {
                    steps += " .";
                    continue;
                }
                // Mostly small steps that keep returning to the root on the beat.
                degree = i % 4 == 0 && chance (0.6) ? 0 : std::clamp (degree + whole (-2, 2), -2, 7);
                const auto octave = degree < 0 ? -1 : degree / 7;
                steps += " " + std::to_string (scale[static_cast<std::size_t> (degree - 7 * octave)] + 12 * octave + (chance (0.12) ? 12 : 0));
                steps += i % 4 == 0 ? "!" : chance (0.25) ? "," : "";
                steps += chance (0.15) ? "~" : chance (0.2) ? "'" : "";
                if (chance (0.12 * complexity))
                    steps += "x2";
                if (i % 4 != 0 && chance (0.25 * complexity))
                    steps += "?" + std::to_string (whole (40, 80));
            }
            line ("q key ", one ({ "1/16", "1/16", "1/8" }), " seq.root=48 seq.glide=60", chance (0.3) ? " seq.swing=56" : "");
            line ("s A", steps);
            line ("sc A", cutoffs);
        }

        void effects()
        {
            if (kind == PatchKind::pad || chance (0.2 + 0.4 * complexity))
                if (kind != PatchKind::bass)
                    line ("fx chorus ", between (0.2, 0.6), " ", whole (25, 45), " ", whole (22, 38));
            if (kind == PatchKind::lead || kind == PatchKind::sequence || kind == PatchKind::experimental)
                line ("fx delay ", one ({ "stereo", "ping_pong", "tape" }), " ", one ({ "1/8_D", "1/8", "1/4" }), " ", whole (25, 42), " ", whole (12, 22), " lowcut=250 highcut=5000");
            if (kind == PatchKind::bass)
            {
                if (chance (complexity))
                    line ("fx reverb room 0.5 ", whole (5, 9));
            }
            else
                line ("fx reverb ", kind == PatchKind::pad || kind == PatchKind::drone ? "hall" : one ({ "plate", "room", "hall" }), " ",
                      kind == PatchKind::pad || kind == PatchKind::drone ? between (3.0, 6.0) : between (1.0, 2.6), " ", whole (14, 30));
        }

        //==============================================================================
        static const std::vector<Idea>& ideas()
        {
            static const std::vector<Idea> all {
                { "BLPDS", { "osc3" }, [] (Composer& c) { c.line ("o3 ", c.one ({ "saw", "tri", "sqr" }), " ", c.kind == PatchKind::bass ? "32" : c.one ({ "16", "4" }), " ", c.whole (18, 40), " fine=", c.between (-7.0, 7.0)); } },
                { "LPDX", { "osc3", "lfo" }, [] (Composer& c) { c.line ("x vco1.waveform=pulse vco1.pulsewidth=45"); c.line ("m ", c.lfo ("tri", c.along (0.15, 0.9)), " width ", c.whole (30, 60)); } },
                { "BLSX", { "osc3" }, [] (Composer& c) { c.line ("x vco2.sync=hard vco2.pitchenv=", c.whole (7, 24)); c.line ("e3 ", c.whole (3, 30), " ", c.whole (150, 900), " ", c.whole (0, 25), " 200"); } },
                { "LPDSX", { "digital", "osc4" }, [] (Composer& c)
                    {
                        c.line ("+ table digital table=", c.one ({ "harmonics", "vowels", "glass", "resonance" }), " position=", c.whole (15, 75), " range=", c.kind == PatchKind::drone ? "16" : c.one ({ "8", "4" }));
                        c.line ("~ keyboard.pitch table.pitch");
                        c.line ("~ keyboard.tune table.tune");
                        c.line ("! vco4.out mixer.vco4");
                        c.line ("~ table.out mixer.vco4");
                        c.line ("x vco4.level=", c.whole (35, 65));
                        c.line ("~ env2.out table.position ", c.between (0.2, 0.5));
                        c.line ("c table position 1");
                    } },
                { "BLSX", { "path" }, [] (Composer& c)
                    {
                        c.line ("+ folder wavefolder fold=", c.whole (12, 38), " symmetry=", c.whole (-30, 30), " shape=", c.one ({ "round", "sharp" }), " mix=", c.whole (50, 90));
                        c.line ("! mixer.out filter.in");
                        c.line ("~ mixer.out folder.in 0.9");
                        c.line ("~ folder.out filter.in 0.8");
                        c.line ("~ env2.out folder.fold ", c.between (0.1, 0.35));
                        c.line ("c folder fold 2");
                    } },
                { "PDSX", { "multi", "lfo" }, [] (Composer& c)
                    {
                        c.line ("x multi.mode=", c.one ({ "notch", "band_pass", "high_pass_12" }), " multi.cutoff=", c.whole (180, 480), " multi.resonance=", c.whole (10, 45));
                        c.line ("m ", c.lfo ("tri", c.along (0.06, 0.5)), " multi ", c.whole (12, 35));
                    } },
                { "BLPS", { "noise" }, [] (Composer& c) { c.line ("n pink ", c.whole (4, 14)); } },
                { "LDSX", { "ring" }, [] (Composer& c) { c.line ("x mixer.ring=", c.whole (20, 55)); } },
                { "BSX", { "samplehold", "lfo" }, [] (Composer& c) { c.line ("m ", c.lfo ("s&h", c.along (2.0, 9.0)), " cutoff ", c.whole (8, 24)); } },
                { "PDL", { "slow", "lfo" }, [] (Composer& c) { c.line ("m ", c.lfo ("random", c.along (0.1, 0.8)), " cutoff ", c.whole (8, 20)); } },
                { "PDX", { "pan", "lfo" }, [] (Composer& c) { c.line ("m ", c.lfo ("sine", c.along (0.08, 0.6)), " pan ", c.whole (25, 60)); } },
                { "BLPSX", { "touch" }, [] (Composer& c) { c.line ("m vel cutoff ", c.whole (8, 20)); c.line ("m wheel reso ", c.whole (10, 25)); } },
                { "BL", { "unison" }, [] (Composer& c) { c.line ("x unison.voices=", c.whole (2, 5), " unison.detune=", c.whole (8, 20), " unison.spread=", c.kind == PatchKind::bass ? c.whole (15, 35) : c.whole (40, 80)); } },
                { "PDX", { "melody" }, [] (Composer& c)
                    {
                        // A chance melody that stays in a scale, played by the second oscillator.
                        c.line ("+ dice random rate=", c.along (0.4, 3.0), " range=", c.whole (30, 80), " loop=", c.whole (3, 8), " renewal=", c.whole (5, 25));
                        c.line ("+ scale quantizer scale=", c.one ({ "minor_pentatonic", "major_pentatonic", "fifths", "dorian" }));
                        c.line ("~ dice.out scale.in");
                        c.line ("~ scale.out vco2.tune");
                    } },
                { "DX", { "bells" }, [] (Composer& c)
                    {
                        // Something that rings by itself while a key is held.
                        c.line ("+ tick random rate=", c.along (0.5, 4.0), " chance=", c.whole (30, 80));
                        c.line ("+ pling stages time1=2 time2=", c.whole (80, 200), " level2=35 time3=", c.whole (300, 1400), " level3=0");
                        c.line ("+ bell digital table=glass position=", c.whole (10, 90), " range=4");
                        c.line ("+ door vca");
                        c.line ("~ keyboard.pitch bell.pitch");
                        c.line ("~ keyboard.tune bell.tune");
                        c.line ("~ tick.trigger pling.trigger");
                        c.line ("~ tick.out bell.position 0.3");
                        c.line ("~ bell.out door.in");
                        c.line ("~ pling.out door.gain");
                        c.line ("~ door.out amp.in ", c.between (0.25, 0.5));
                    } },
                { "X", { "loop" }, [] (Composer& c)
                    {
                        // The filter's output bends the pitch it is made of.
                        c.line ("+ taste attenuverter gain=", c.between (0.1, 0.5));
                        c.line ("~ filter.out taste.in");
                        c.line ("! vco3.out vco1.fm.lin");
                        c.line ("~ taste.out vco1.fm.lin");
                        c.line ("x vco1.fmlin=", c.whole (20, 45));
                    } },
                { "X", { "steps" }, [] (Composer& c)
                    {
                        c.line ("+ grid clock length=", c.one ({ "1/8", "1/16", "1/8_T" }));
                        c.line ("+ hold samplehold");
                        c.line ("~ grid.out hold.trigger");
                        c.line ("~ hold.out filter.cutoff ", c.between (0.4, 1.4));
                        c.line ("~ vco2.triangle hold.in");
                    } },
                { "PX", { "follow" }, [] (Composer& c)
                    {
                        c.line ("+ ear follower attack=20 release=", c.whole (200, 900));
                        c.line ("~ mixer.out ear.in");
                        c.line ("~ ear.out filter.cutoff ", c.between (-1.2, 1.2));
                    } },
                { "BDX", { "smooth" }, [] (Composer& c)
                    {
                        c.line ("+ lag slew rise=", c.whole (150, 900), " fall=", c.whole (150, 900), " type=lag");
                        c.line ("~ keyboard.random lag.in");
                        c.line ("~ lag.out filter.cutoff ", c.between (0.3, 0.9));
                    } },
            };
            return all;
        }

        const PatchKind kind;
        const double complexity;
        Random random;
        std::string text;
        std::vector<std::string_view> taken;
        int lfos  = 0;
        bool poly = false;
    };
}

Preset generatePreset (PatchKind kind, double complexity, std::uint64_t seed, std::vector<std::string>* problemsOut)
{
    static constexpr std::array<std::string_view, kPatchKinds.size()> categories { "Analog Bass", "Classic Leads", "Poly Synths", "Drones", "Sequences", "Experimental" };
    complexity = std::clamp (complexity, 0.0, 1.0);

    constexpr double wantedLoudness = -22.0, highestPeak = -3.0; // dB, as the factory sounds
    Preset result;
    double smallestMiss = 1.0e9;
    for (std::uint64_t attempt = 0; attempt < 12; ++attempt)
    {
        // Later attempts are simpler; the foundation alone always sounds.
        const auto calmer = complexity * (attempt < 8 ? 1.0 : 1.0 - 0.25 * static_cast<double> (attempt - 7));
        Composer composer (kind, calmer, Random (seed + attempt * 0x51ed270bull).next() ^ static_cast<std::uint64_t> (kind));
        const auto body = composer.compose();
        const auto name = composer.name();
        const auto tags = std::string (composer.isPoly() ? "poly" : "mono") + " generated" + (kind == PatchKind::sequence ? " sequence" : "");

        BankEntry entry;
        entry.name        = name;
        entry.tags        = tags;
        entry.description = "Invented by the patch generator.";
        entry.body        = body;
        std::vector<std::string> problems;
        auto sound   = readBankEntry (categories[static_cast<std::size_t> (kind)], entry, problems);
        sound.author = "Generator";
        if (problemsOut != nullptr)
            problemsOut->insert (problemsOut->end(), problems.begin(), problems.end());
        if (! problems.empty())
            continue; // cannot happen as long as the tests pass

        const std::vector<int> notes = composer.isPoly() ? std::vector<int> { 48, 60, 63, 67 } : std::vector<int> { kind == PatchKind::bass ? 36 : kind == PatchKind::lead ? 60 : 48 };
        const auto heard = audition (sound, notes, kind == PatchKind::drone ? 6.0 : kind == PatchKind::pad ? 4.0 : 2.5);

        // Louder or softer until it fits, but never so loud that it clips.
        auto& level         = sound.values[indexOf (ParamId::masterLevel)];
        const auto& spec    = specFor (ParamId::masterLevel);
        const auto change   = std::min (wantedLoudness - heard.loudness, highestPeak - heard.peak);
        const auto possible = std::clamp (level + static_cast<float> (change), spec.min, spec.max);
        const auto miss     = std::abs (wantedLoudness - (heard.loudness + static_cast<double> (possible - level))) + 100.0 * heard.faults;
        level               = std::round (10.0f * possible) / 10.0f;
        if (miss < smallestMiss)
        {
            smallestMiss = miss;
            result       = std::move (sound);
        }
        if (smallestMiss < 5.0)
            break;
    }
    return result;
}

} // namespace mm
