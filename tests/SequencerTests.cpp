/** Timeline, step sequencer and arpeggiator: which note, at which sample, and nothing left hanging. */

#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <random>

using namespace mm;
using mmtest::noteOff;
using mmtest::noteOn;
using mmtest::set;
using Type = NoteEvent::Type;

namespace
{
    constexpr double kRate = 48000.0;
    constexpr int kSixteenth = 6000; // at 120 BPM

    /** Plays an engine under a simulated host and records what the sequencers play. */
    class Stage
    {
    public:
        explicit Stage (std::initializer_list<std::pair<const char*, float>> settings, const Sequence& sequence = {}, double rate = kRate) : rate_ (rate)
        {
            mmtest::makeBare (engine);
            set (engine, "vco1.waveform", 4.0f);
            set (engine, "env1.attack", 2.0f);
            for (const auto& [id, value] : settings)
                set (engine, id, value);
            engine.setSequence (sequence);
            engine.prepare (rate);
        }

        void run (int frames, int block = 512, std::vector<NoteEvent> events = {})
        {
            std::size_t next = 0;
            for (int at = 0; at < frames; at += block)
            {
                const auto count = std::min (block, frames - at);
                std::vector<NoteEvent> now;
                for (; next < events.size() && events[next].offset < at + count; ++next)
                {
                    now.push_back (events[next]);
                    now.back().offset -= at;
                }
                if (host.known)
                {
                    host.beat = beat;
                    engine.setTransport (host);
                    if (host.playing)
                        beat += count * host.tempo / 60.0 / rate_;
                }
                std::vector<float> left (static_cast<std::size_t> (count));
                float* out[] { left.data() };
                engine.process (out, 1, count, std::span<const NoteEvent> (now));
                audio.insert (audio.end(), left.begin(), left.end());
                for (auto e : engine.playedNotes())
                {
                    e.offset += static_cast<int> (position);
                    notes.push_back (e);
                }
                position += count;
            }
        }

        struct Played { int at, note, length; float velocity; };

        /** Note-ons with their lengths; length -1 if the note never ended. */
        [[nodiscard]] std::vector<Played> played() const
        {
            std::vector<Played> result;
            for (std::size_t i = 0; i < notes.size(); ++i)
            {
                if (notes[i].type != Type::noteOn)
                    continue;
                Played p { notes[i].offset, notes[i].note, -1, notes[i].value };
                for (auto k = i + 1; k < notes.size(); ++k)
                    if (notes[k].type == Type::noteOff && notes[k].note == notes[i].note)
                    {
                        p.length = notes[k].offset - p.at;
                        break;
                    }
                result.push_back (p);
            }
            return result;
        }

        [[nodiscard]] std::vector<int> pitches() const
        {
            std::vector<int> result;
            for (const auto& p : played())
                result.push_back (p.note);
            return result;
        }

        [[nodiscard]] bool nothingHangs() const
        {
            std::map<int, int> open;
            for (const auto& e : notes)
                open[e.note] += e.type == Type::noteOn ? 1 : -1;
            return std::all_of (open.begin(), open.end(), [] (const auto& o) { return o.second == 0; });
        }

        Engine engine;
        Transport host;
        double beat = 0.0;
        std::int64_t position = 0;
        std::vector<NoteEvent> notes;
        std::vector<float> audio;

    private:
        double rate_;
    };

    Sequence scale (int length = 16)
    {
        Sequence s;
        for (auto& p : s.patterns)
            p.length = length;
        for (std::size_t i = 0; i < Pattern::kMaxSteps; ++i)
            s.patterns[0].steps[i].pitch = static_cast<int> (i % 24);
        return s;
    }

    std::vector<int> first (std::vector<int> v, std::size_t n)
    {
        v.resize (std::min (n, v.size()));
        return v;
    }
}

MM_TEST ("Sequencer", "every step starts on its exact sample, at every rate and block size")
{
    for (const auto rate : mmtest::kSampleRates)
        for (const auto block : { 64, 511, 4096 })
        {
            Stage s ({ { "seq.mode", 1.0f }, { "clock.tempo", 125.0f } }, scale(), rate);
            s.run (static_cast<int> (rate * 4.0), block);
            const auto played = s.played();
            const auto step   = rate * 60.0 / 125.0 / 4.0;
            CHECK (played.size() == 34);
            for (std::size_t i = 0; i < played.size(); ++i)
            {
                CHECK_NEAR (played[i].at, static_cast<double> (i) * step, 1.0);
                CHECK (played[i].note == 48 + static_cast<int> (i % 16));
                if (i + 1 < played.size())
                    CHECK_NEAR (played[i].length, 0.5 * step, 1.0);
            }
        }
}

MM_TEST ("Sequencer", "follows the host: starts in the right place, stops, and jumps with it")
{
    Stage s ({ { "seq.mode", 1.0f } }, scale());
    s.host = { true, false, true, 120.0, 0.0 };
    s.run (24000);
    CHECK (s.notes.empty()); // the host stands still

    s.beat         = 1.375;  // halfway through a step: the next one is number 6
    s.host.playing = true;
    s.run (24000);
    auto played = s.played();
    CHECK (played.size() == 4 && played[0].note == 48 + 6);
    CHECK_NEAR (played[0].at, 24000 + kSixteenth / 2, 1.0);

    s.host.playing = false;
    s.run (24000);
    CHECK (s.played().size() == 4 && s.nothingHangs());

    s.notes.clear();
    s.host.playing = true;
    s.beat         = 2.0;
    s.run (kSixteenth * 2);
    s.beat = 0.0;            // the loop goes back to the start
    s.run (kSixteenth * 2);
    CHECK ((s.pitches() == std::vector<int> { 56, 57, 48, 49 }));
    s.host.playing = false;
    s.run (512);
    CHECK (s.nothingHangs());
}

MM_TEST ("Sequencer", "tempo changes and long songs stay on the grid")
{
    Stage s ({ { "seq.mode", 1.0f } }, scale (64));
    s.host = { true, true, true, 90.0, 0.0 };
    s.run (96000);
    s.host.tempo = 173.0;
    s.run (480000);
    // Whatever happened before, every note must lie where the host's position says.
    s.host = { true, true, true, 173.0, 0.0 };
    s.beat = 100000.0;
    s.notes.clear();
    const auto start = s.position;
    s.run (48000);
    const auto step = kRate * 60.0 / 173.0 / 4.0;
    const auto played = s.played();
    for (std::size_t i = 0; i < played.size(); ++i)
        CHECK_NEAR (static_cast<double> (played[i].at - start), static_cast<double> (i) * step, 1.0);
    CHECK (played.size() == 12);
}

MM_TEST ("Sequencer", "off, skip, ratchet, gate, glide and ties do what they say")
{
    Sequence q;
    auto& p  = q.patterns[0];
    p.length = 8;
    p.steps[0] = { .pitch = 0 };
    p.steps[1] = { .on = false };
    p.steps[2] = { .pitch = 3, .ratchet = 3, .gate = 0.5f };
    p.steps[3] = { .skip = true, .pitch = 30 };
    p.steps[4] = { .pitch = 5, .gate = 1.0f };
    p.steps[5] = { .glide = true, .pitch = 7, .gate = 1.0f };
    p.steps[6] = { .glide = true, .pitch = 7, .gate = 0.25f }; // the same note: held on
    p.steps[7] = { .pitch = 12, .velocity = 0.3f };
    Stage s ({ { "seq.mode", 1.0f } }, q);
    s.run (kSixteenth * 7);
    const auto n = s.played();
    CHECK ((s.pitches() == std::vector<int> { 48, 51, 51, 51, 53, 55, 60 }));
    CHECK_NEAR (n[1].at, 2 * kSixteenth, 1.0);
    CHECK_NEAR (n[2].at, 2 * kSixteenth + 2000, 1.0);
    CHECK_NEAR (n[1].length, 1000, 1.0);
    CHECK_NEAR (n[4].at, 3 * kSixteenth, 1.0);                     // step 4 took no time
    CHECK_NEAR (n[4].length, kSixteenth, 1.0);
    CHECK_NEAR (n[5].length, kSixteenth + kSixteenth / 4, 1.0);
    CHECK (n[6].velocity == 0.3f);

    // Glide: the new note begins before the old one ends.
    const auto on  = std::find_if (s.notes.begin(), s.notes.end(), [] (const auto& e) { return e.type == Type::noteOn && e.note == 55; });
    const auto off = std::find_if (s.notes.begin(), s.notes.end(), [] (const auto& e) { return e.type == Type::noteOff && e.note == 53; });
    CHECK (on < off && on->offset == off->offset && on->glideSeconds > 0.0f);
}

MM_TEST ("Sequencer", "swing delays every second step; probability is fair and repeatable")
{
    Stage s ({ { "seq.mode", 1.0f }, { "seq.swing", 66.0f } }, scale());
    s.run (kSixteenth * 8);
    const auto n = s.played();
    for (std::size_t i = 0; i < n.size(); ++i)
        CHECK_NEAR (n[i].at, static_cast<double> (i) * kSixteenth + (i % 2 == 1 ? 0.32 * kSixteenth : 0.0), 1.0);

    auto q = scale();
    for (auto& step : q.patterns[0].steps)
        step.probability = 0.3f;
    const auto play = [&] { Stage t ({ { "seq.mode", 1.0f }, { "clock.tempo", 300.0f }, { "seq.rate", 7.0f } }, q); t.run (480000, 4096); return t.pitches(); };
    const auto once = play();
    CHECK (once == play());
    CHECK_NEAR (static_cast<double> (once.size()) / 400.0, 0.3, 0.06);
    // It is not the same steps in every round.
    CHECK (std::vector<int> (once.begin(), once.begin() + 5) != std::vector<int> (once.begin() + 5, once.begin() + 10));
}

MM_TEST ("Sequencer", "patterns of any length, selection and chaining")
{
    Sequence q;
    for (std::size_t i = 0; i < Sequence::kNumPatterns; ++i)
    {
        q.patterns[i].length = 2;
        q.patterns[i].steps[0].pitch = static_cast<int> (i);
        q.patterns[i].steps[1].pitch = static_cast<int> (i) + 12;
    }
    chainFromText ("a A c", q);
    CHECK (chainToText (q) == "A A C");
    Stage chained ({ { "seq.mode", 1.0f }, { "seq.chain", 1.0f } }, q);
    chained.run (kSixteenth * 8);
    CHECK ((chained.pitches() == std::vector<int> { 48, 60, 48, 60, 50, 62, 48, 60 }));

    Stage chosen ({ { "seq.mode", 1.0f }, { "seq.pattern", 4.0f } }, q);
    chosen.run (kSixteenth * 3);
    CHECK ((chosen.pitches() == std::vector<int> { 52, 64, 52 }));

    for (const auto length : { 16, 32, 64 })
    {
        Stage s ({ { "seq.mode", 1.0f }, { "clock.tempo", 300.0f } }, scale (length));
        s.run (2400 * (length + 1), 1024);
        CHECK (s.played().size() == static_cast<std::size_t> (length) + 1 && s.pitches().back() == 48);
    }

    // Nothing but skipped steps: silence, not an endless loop.
    for (auto& step : q.patterns[0].steps)
        step.skip = true;
    Stage empty ({ { "seq.mode", 1.0f } }, q);
    empty.run (48000);
    CHECK (empty.notes.empty());
}

MM_TEST ("Sequencer", "keys transpose; key mode plays only while a key is held")
{
    Stage s ({ { "seq.mode", 2.0f } }, scale());
    s.run (12000);
    CHECK (s.notes.empty());
    s.run (12000, 512, { noteOn (1000, 60) });
    CHECK ((s.pitches() == std::vector<int> { 60, 61 }));
    CHECK (s.played()[0].at == 13000);
    s.run (12000, 512, { noteOn (0, 65), noteOff (10, 60) });
    CHECK ((s.pitches() == std::vector<int> { 60, 61, 67, 68 }));
    s.run (12000, 512, { noteOff (0, 65) });
    CHECK (s.pitches().size() == 4 && s.nothingHangs());

    Stage running ({ { "seq.mode", 1.0f } }, scale());
    running.run (kSixteenth * 4, 512, { noteOn (kSixteenth * 2 - 100, 72) });
    CHECK ((running.pitches() == std::vector<int> { 48, 49, 74, 75 }));
    running.run (10); // into the fifth step
    CHECK (running.engine.isGateOpen());
}

MM_TEST ("Sequencer", "lanes modulate while the keys play as usual")
{
    Sequence q;
    q.patterns[0].length = 2;
    q.patterns[0].steps[0].modA = 1.0f;
    q.patterns[0].steps[1].modA = -1.0f;
    q.patterns[0].steps[1].cutoff = -1.0f;
    Stage s ({ { "seq.mode", 1.0f }, { "seq.notes", 0.0f }, { "seq.rate", 4.0f }, { "matrix.1.source", 18.0f }, { "matrix.1.target", 1.0f },
               { "matrix.1.amount", 100.0f }, { "matrix.1.scale", 2.0f }, { "filter.cutoff", 1000.0f }, { "seq.cutoff", 6.0f } }, q);
    s.run (48000, 512, { noteOn (0, 69) });
    CHECK (s.notes.empty());
    const auto part = [&] (int from) { return std::vector<float> (s.audio.begin() + from, s.audio.begin() + from + 12000); };
    CHECK_NEAR (1200.0 * std::log2 (mmtest::measureFrequency (part (10000), kRate) / 440.0), 100.0, 0.5);
    const auto loudness = [] (const std::vector<float>& x) { return *std::max_element (x.begin(), x.end()); };
    CHECK (loudness (part (34000)) < 0.05f * loudness (part (10000))); // the cutoff lane has closed the filter
}

MM_TEST ("Sequencer", "sequenced glide slides the pitch by its own time and leaves the panel's alone")
{
    Sequence q;
    q.patterns[0].length = 2;
    q.patterns[0].steps[0].gate  = 1.0f;
    q.patterns[0].steps[1] = { .glide = true, .pitch = 12, .gate = 1.0f };
    Stage s ({ { "seq.mode", 1.0f }, { "seq.rate", 4.0f }, { "seq.glide", 200.0f }, { "seq.root", 69.0f }, { "glide.time", 1000.0f } }, q);
    s.run (48000);
    const auto pitchAt = [&] (int from) { return 1200.0 * std::log2 (mmtest::measureFrequency ({ s.audio.begin() + from, s.audio.begin() + from + 1000 }, kRate) / 440.0); };
    CHECK_NEAR (pitchAt (20000), 0.0, 2.0);
    CHECK (pitchAt (24000 + 1500) > 300.0 && pitchAt (24000 + 1500) < 1100.0);
    CHECK_NEAR (pitchAt (24000 + 20000), 1200.0, 2.0);
}

MM_TEST ("Sequencer", "switching, editing and all-notes-off while it runs leave nothing hanging")
{
    std::mt19937 rng (9);
    const auto pick = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
    for (const auto poly : { 0.0f, 1.0f })
    {
        Stage s ({ { "seq.mode", 1.0f }, { "voice.mode", poly }, { "clock.tempo", 300.0f }, { "env1.release", 20.0f } }, scale());
        std::array<bool, 128> down {};
        for (int i = 0; i < 1500; ++i)
        {
            const std::vector<std::pair<const char*, int>> switches { { "seq.mode", 2 }, { "seq.notes", 1 }, { "arp.on", 1 }, { "arp.mode", 5 }, { "arp.hold", 1 },
                { "seq.rate", 12 }, { "arp.rate", 12 }, { "seq.pattern", 7 }, { "arp.octaves", 4 }, { "clock.source", 1 }, { "arp.retrigger", 1 }, { "seq.chain", 1 } };
            if (pick (0, 3) == 0)
            {
                const auto& [id, most] = switches[static_cast<std::size_t> (pick (0, static_cast<int> (switches.size()) - 1))];
                set (s.engine, id, static_cast<float> (pick (0, most)));
            }
            if (pick (0, 9) == 0)
            {
                auto q = s.engine.sequence();
                randomise (q.patterns[static_cast<std::size_t> (pick (0, 7))], rng());
                chainFromText ("ABCH", q);
                s.engine.setSequence (q);
            }
            s.host = { pick (0, 5) > 0, pick (0, 3) > 0, true, 200.0 + pick (0, 50), 0.0 };
            if (pick (0, 20) == 0)
                s.beat = pick (0, 64);
            std::vector<NoteEvent> events;
            for (int n = pick (0, 3), offset = 0; n > 0; --n, offset += pick (0, 60))
            {
                const auto note = pick (40, 70);
                auto& isDown = down[static_cast<std::size_t> (note)];
                events.push_back (isDown ? noteOff (offset, note) : noteOn (offset, note));
                isDown = ! isDown;
            }
            if (pick (0, 60) == 0)
                events.push_back ({ 200, Type::sustain, 0, 0, static_cast<float> (pick (0, 1)) });
            s.run (256, 256, events);
        }
        CHECK (s.notes.size() > 500);

        // Everything off and every key up: all voices must end.
        set (s.engine, "seq.mode", 0.0f);
        set (s.engine, "arp.on", 0.0f);
        std::vector<NoteEvent> events { { 0, Type::sustain, 0, 0, 0.0f } };
        for (int note = 0; note < 128; ++note)
            if (down[static_cast<std::size_t> (note)])
                events.push_back (noteOff (0, note));
        s.run (24000, 512, events);
        CHECK (s.engine.activeVoices() == 0);
        CHECK (s.nothingHangs());
        CHECK (s.engine.faultCount() == 0);
    }
}

MM_TEST ("Sequencer", "output is bit-identical for any block size, and the audio thread allocates nothing")
{
    auto q = scale (32);
    randomise (q.patterns[1], 77, { true, true, true, true });
    chainFromText ("AB", q);
    std::vector<float> reference;
    for (const auto block : { 96000, 1, 37, 480 })
    {
        Stage s ({ { "seq.mode", 1.0f }, { "seq.chain", 1.0f }, { "seq.swing", 58.0f }, { "clock.tempo", 143.0f }, { "arp.on", 1.0f }, { "arp.rate", 9.0f },
                   { "filter.cutoff", 900.0f }, { "vco1.waveform", 0.0f }, { "lfo1.sync", 5.0f }, { "matrix.1.source", 1.0f }, { "matrix.1.target", 7.0f }, { "matrix.1.amount", 20.0f } }, q);
        s.run (96000, block, { noteOn (5000, 60), noteOn (9000, 67), noteOff (50000, 60), noteOff (70000, 67) });
        if (reference.empty())
            reference = s.audio;
        CHECK (s.audio == reference);
    }

    Stage s ({ { "seq.mode", 1.0f }, { "arp.on", 1.0f }, { "voice.mode", 1.0f } }, q);
    std::vector<float> left (512);
    float* out[] { left.data() };
    const std::vector<NoteEvent> events { noteOn (0, 60) };
    s.engine.setSequence (scale());
    const mmtest::AllocationCounter counter;
    for (int i = 0; i < 300; ++i)
        s.engine.process (out, 1, 512, i == 0 ? std::span<const NoteEvent> (events) : std::span<const NoteEvent> {});
    const auto allocations = counter.count();
    CHECK (allocations == 0);
}

MM_TEST ("Sequencer", "sequences and patterns survive the text form; damage is reported and repaired")
{
    Sequence q;
    for (std::size_t i = 0; i < Sequence::kNumPatterns; ++i)
        randomise (q.patterns[i], i + 1, { true, true, true, true });
    q.patterns[3].length = 64;
    q.patterns[5].steps[63].skip = true;
    chainFromText ("ABACADAH", q);

    // Text keeps six digits, so compare after one passage.
    Sequence once, twice;
    std::vector<std::string> problems;
    CHECK (fromText (toText (q), once, problems) && fromText (toText (once), twice, problems) && problems.empty());
    CHECK (once == twice && once.chainLength == 8 && once.patterns[3].length == 64 && once.patterns[5].steps[63].skip);
    CHECK (once.patterns[2].steps[7].pitch == q.patterns[2].steps[7].pitch);

    Pattern p;
    CHECK (fromText (toText (once.patterns[2]), p, problems) && p == once.patterns[2]);
    CHECK (! fromText (toText (once), p, problems) && ! fromText ("nonsense", once, problems));

    CHECK (fromText ("moog-sequence 9\nA length 900\nA step 1 1 0 0 99 77 5 -3 nan 0 0 0\nA step 99 1 0 0 0 1 1 1 1 0 0 0\nZ length 3\nmood blue\n", once, problems));
    CHECK (problems.size() >= 3);
    for (const auto& pattern : once.patterns)
        for (const auto& step : pattern.steps)
            CHECK (pattern.length <= 64 && std::abs (step.pitch) <= 36 && step.ratchet <= 8 && step.gate <= 1.0f && step.velocity >= 0.0f);
}

MM_TEST ("Sequencer", "randomise is repeatable and respects its lanes; rotate goes round")
{
    Pattern a, b;
    randomise (a, 5);
    randomise (b, 5);
    CHECK (a == b);
    randomise (b, 6);
    CHECK (! (a == b));
    Pattern notesOnly;
    randomise (notesOnly, 5, { true, false, false, false });
    CHECK (notesOnly.steps[9].pitch == a.steps[9].pitch && notesOnly.steps[9].gate == Step {}.gate);

    auto r = a;
    rotate (r, 1);
    CHECK (r.steps[1] == a.steps[0] && r.steps[0] == a.steps[15] && r.steps[16] == a.steps[16]);
    rotate (r, -1);
    CHECK (r == a);
}

MM_TEST ("Clock", "MIDI clock: start, tempo, stop, continue, with uneven messages")
{
    Stage s ({ { "seq.mode", 1.0f }, { "clock.source", 2.0f } }, scale());
    std::mt19937 rng (4);
    const auto jitter = [&] { return std::uniform_int_distribution<int> (-60, 60) (rng); };
    std::vector<NoteEvent> events;
    const auto ticks = [&] (int count, int from)
    {
        for (int i = 0; i < count; ++i)
            events.push_back ({ std::max (0, from + i * 800 + jitter()), Type::clockTick }); // 150 BPM: a sixteenth is six messages
    };
    s.run (24000);
    CHECK (s.notes.empty());
    events.push_back ({ 0, Type::clockStart });
    ticks (96, 100);
    s.run (96 * 800, 512, events);
    const auto n = s.played();
    CHECK (n.size() >= 16 && n.size() <= 17);
    for (std::size_t i = 0; i < 16; ++i)
    {
        CHECK (n[i].note == 48 + static_cast<int> (i));
        CHECK_NEAR (n[i].at, 24000 + 100 + static_cast<double> (i) * 4800, 160.0); // no further off than the messages themselves
    }

    events = { { 0, Type::clockStop } };
    const auto count = s.played().size();
    s.run (24000, 512, events);
    CHECK (s.played().size() <= count + 1 && s.nothingHangs());

    events = { { 0, Type::clockContinue } };
    ticks (24, 50);
    s.run (24 * 800, 512, events);
    const auto resumed = s.pitches();
    CHECK (resumed.size() >= count + 3);
    CHECK (std::abs (resumed[count] - 48) <= 2 || resumed[count] > 60); // goes on, does not start over in the middle of nowhere
}

MM_TEST ("Clock", "a synced LFO keeps step with the song after a jump")
{
    Stage s ({ { "lfo1.sync", 5.0f }, { "lfo1.wave", 4.0f }, { "matrix.1.source", 1.0f }, { "matrix.1.target", 11.0f }, { "matrix.1.amount", 100.0f } });
    s.host = { true, true, true, 120.0, 0.0 };
    const auto loudAt = [&] (double beat)
    {
        s.beat = beat;
        const auto from = s.audio.size();
        s.run (4000, 500);
        return *std::max_element (s.audio.begin() + static_cast<std::ptrdiff_t> (from) + 2500, s.audio.end()) > 0.1f;
    };
    s.run (12000, 512, { noteOn (0, 69) });
    for (const auto beat : { 7.1, 33.6, 2.05, 900.55 })
        CHECK (loudAt (beat) == (beat - std::floor (beat) < 0.5)); // square wave: loud in the first half of each beat
}

MM_TEST ("Arpeggiator", "modes and octaves play the expected figures")
{
    const auto figure = [] (float mode, float octaves, std::vector<int> keys, std::size_t count = 8)
    {
        Stage s ({ { "arp.on", 1.0f }, { "arp.mode", mode }, { "arp.octaves", octaves } });
        std::vector<NoteEvent> events;
        for (const auto key : keys)
            events.push_back (noteOn (0, key));
        s.run (kSixteenth * static_cast<int> (count), 512, events);
        return s.pitches();
    };
    CHECK ((figure (0, 1, { 67, 60, 64 }, 4) == std::vector<int> { 60, 64, 67, 60 }));
    CHECK ((figure (0, 2, { 60, 64 }, 5) == std::vector<int> { 60, 64, 72, 76, 60 }));
    CHECK ((figure (1, 2, { 60, 64 }, 5) == std::vector<int> { 76, 72, 64, 60, 76 }));
    CHECK ((figure (2, 1, { 60, 64, 67 }, 6) == std::vector<int> { 60, 64, 67, 64, 60, 64 }));
    CHECK ((figure (2, 1, { 60 }, 3) == std::vector<int> { 60, 60, 60 }));
    CHECK ((figure (4, 1, { 67, 60, 64 }, 4) == std::vector<int> { 67, 60, 64, 67 }));
    CHECK ((figure (5, 2, { 60, 64 }, 2) == std::vector<int> { 60, 64, 72, 76 }));
    const auto random = figure (3, 2, { 60, 64, 67 }, 40);
    CHECK (random == figure (3, 2, { 60, 64, 67 }, 40));
    for (const auto note : { 60, 64, 67, 72, 76, 79 })
        CHECK (std::find (random.begin(), random.end(), note) != random.end());
    CHECK ((figure (0, 4, { 100 }, 5) == std::vector<int> { 100, 112, 124, 100 })); // the step beyond the range stays silent
}

MM_TEST ("Arpeggiator", "timing, gate, swing, first note at once, last note ended")
{
    Stage s ({ { "arp.on", 1.0f }, { "arp.gate", 25.0f }, { "arp.swing", 60.0f } });
    s.run (30000, 512, { noteOn (1234, 60) });
    const auto n = s.played();
    CHECK (n.size() == 5);
    for (std::size_t i = 0; i < n.size(); ++i)
        CHECK_NEAR (n[i].at, 1234 + static_cast<double> (i) * kSixteenth + (i % 2 == 1 ? 0.2 * kSixteenth : 0.0), 1.0);
    CHECK_NEAR (n[0].length, 0.25 * 1.2 * kSixteenth, 1.0);
    s.run (24000, 512, { noteOff (0, 60) });
    CHECK (s.played().size() == 5 && s.nothingHangs() && s.engine.activeVoices() == 0);
}

MM_TEST ("Arpeggiator", "hold and pedal keep the chord until the next one; without retrigger it waits for the song")
{
    for (const auto pedal : { false, true })
    {
        Stage s ({ { "arp.on", 1.0f }, { "arp.hold", pedal ? 0.0f : 1.0f } });
        s.run (24000, 512, { { 0, Type::sustain, 0, 0, pedal ? 1.0f : 0.0f }, noteOn (0, 60), noteOn (0, 64), noteOff (9000, 60), noteOff (9000, 64) });
        CHECK ((s.pitches() == std::vector<int> { 60, 64, 60, 64 }));
        s.notes.clear();
        s.run (24000, 512, { noteOn (0, 72), noteOff (200, 72) });
        CHECK (first (s.pitches(), 3) == std::vector<int> ({ 72, 72, 72 }));
        if (pedal)
            s.run (24000, 512, { { 0, Type::sustain, 0, 0, 0.0f } });
        else
        {
            set (s.engine, "arp.hold", 0.0f);
            s.run (24000);
        }
        CHECK (s.engine.activeVoices() == 0);
    }

    Stage late ({ { "arp.on", 1.0f }, { "arp.retrigger", 0.0f } });
    late.host = { true, true, true, 120.0, 0.0 };
    late.run (24000, 512, { noteOn (7000, 60) });
    CHECK_NEAR (late.played()[0].at, 2 * kSixteenth, 1.0);
}

MM_TEST ("Arpeggiator", "with the sequencer: the arpeggio transposes the sequence")
{
    Sequence q;
    q.patterns[0].length = 1;
    Stage s ({ { "arp.on", 1.0f }, { "seq.mode", 1.0f }, { "arp.rate", 4.0f } }, q);
    s.run (48000, 512, { noteOn (100, 60), noteOn (100, 67) });
    CHECK ((s.pitches() == std::vector<int> { 48, 60, 60, 60, 60, 67, 67, 67 }));
}
