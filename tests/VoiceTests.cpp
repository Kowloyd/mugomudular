/** Keyboard behaviour: allocation, stealing, priority, glide, unison, sustain, expression and MPE. */

#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"

#include <algorithm>
#include <bit>
#include <random>

using namespace mm;
using mmtest::noteOff;
using mmtest::noteOn;
using mmtest::render;
using mmtest::set;
using Type = NoteEvent::Type;

namespace
{
    constexpr double kRate = 48000.0;

    void prepareSine (Engine& e, bool poly, std::initializer_list<std::pair<const char*, float>> changes = {})
    {
        mmtest::makeBare (e);
        set (e, "vco1.waveform", 4.0f);
        set (e, "env1.attack", 3.0f);
        set (e, "voice.mode", poly ? 1.0f : 0.0f);
        for (const auto& [id, value] : changes)
            set (e, id, value);
        e.prepare (kRate);
    }

    NoteEvent event (Type type, float value, int channel = 0, int note = 0, int offset = 0)
    {
        return { offset, type, static_cast<std::uint8_t> (channel), static_cast<std::uint8_t> (note), value };
    }

    NoteEvent on (int channel, int note) { return event (Type::noteOn, 1.0f, channel, note); }
    NoteEvent off (int channel, int note) { return event (Type::noteOff, 0.0f, channel, note); }

    /** Amplitude of one frequency in the last half second or so. */
    double levelAt (const std::vector<float>& x, double hz)
    {
        const auto n = std::min<std::size_t> (x.size(), 19200);
        double re = 0.0, im = 0.0, weight = 0.0;
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto window = 0.5 - 0.5 * std::cos (kTwoPi * static_cast<double> (i) / static_cast<double> (n));
            const auto phase  = kTwoPi * hz * static_cast<double> (i) / kRate;
            const auto v      = window * static_cast<double> (x[x.size() - n + i]);
            re += v * std::cos (phase);
            im += v * std::sin (phase);
            weight += window;
        }
        return 2.0 * std::hypot (re, im) / weight;
    }

    double hz (double note) { return voltsToHz (noteToVolts (note)); }

    /** Which of the notes are sounding? */
    std::vector<int> sounding (const std::vector<float>& x, const std::vector<int>& candidates)
    {
        std::vector<int> result;
        for (const auto note : candidates)
            if (levelAt (x, hz (note)) > 0.03)
                result.push_back (note);
        return result;
    }

    int voices (const Engine& e) { return std::popcount (e.activeVoices()); }

    double frequencyOf (const std::vector<float>& x, std::size_t count = 12000)
    {
        return mmtest::measureFrequency ({ x.end() - static_cast<std::ptrdiff_t> (count), x.end() }, kRate);
    }

    double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }

    std::pair<std::vector<float>, std::vector<float>> renderStereo (Engine& e, int frames, const std::vector<NoteEvent>& events)
    {
        std::vector<float> left (static_cast<std::size_t> (frames)), right (left);
        float* out[] { left.data(), right.data() };
        e.process (out, 2, frames, std::span<const NoteEvent> (events));
        return { left, right };
    }

    const std::vector<int> kChord { 40, 45, 50, 55, 60, 65, 70, 75 };
}

MM_TEST ("Voices", "sixteen notes sound at once, each in its own voice, and all end")
{
    Engine e;
    prepareSine (e, true);
    std::vector<NoteEvent> events;
    std::vector<int> notes;
    for (int i = 0; i < 16; ++i)
    {
        notes.push_back (36 + 3 * i);
        events.push_back (noteOn (0, notes.back()));
    }
    const auto x = render (e, 24000, 512, events);
    CHECK (voices (e) == 16);
    CHECK (sounding (x, notes) == notes);

    events.clear();
    for (const auto note : notes)
        events.push_back (noteOff (0, note));
    (void) render (e, 24000, 512, events);
    CHECK (voices (e) == 0);
    CHECK (! e.isGateOpen());
}

MM_TEST ("Voices", "allocation strategies steal the right note")
{
    const std::vector<int> held { 50, 40, 60, 70 };
    const std::vector<int> all { 40, 45, 50, 60, 65, 70, 80, 35 };
    const auto after = [&] (float strategy, int newNote)
    {
        Engine e;
        prepareSine (e, true, { { "poly.voices", 4.0f }, { "poly.allocation", strategy } });
        for (const auto note : held)
            (void) render (e, 480, 480, { noteOn (0, note) });
        const auto x = render (e, 24000, 512, { noteOn (0, newNote) });
        CHECK (voices (e) == 4);
        return sounding (x, all);
    };
    CHECK ((after (0.0f, 65) == std::vector<int> { 40, 60, 65, 70 }));     // round robin: the first voice's turn
    CHECK ((after (1.0f, 65) == std::vector<int> { 40, 60, 65, 70 }));     // oldest: 50
    CHECK ((after (2.0f, 45) == std::vector<int> { 40, 45, 50, 60 }));     // low notes win: 70 goes
    CHECK ((after (2.0f, 80) == std::vector<int> { 40, 50, 60, 70 }));     // too high to be let in
    CHECK ((after (3.0f, 65) == std::vector<int> { 50, 60, 65, 70 }));     // high notes win: 40 goes
    CHECK ((after (3.0f, 35) == std::vector<int> { 40, 50, 60, 70 }));
}

MM_TEST ("Voices", "a released note is stolen before any held one")
{
    Engine e;
    prepareSine (e, true, { { "poly.voices", 3.0f }, { "poly.allocation", 1.0f }, { "env1.release", 5000.0f } });
    (void) render (e, 4800, 512, { noteOn (0, 40), noteOn (10, 50), noteOn (20, 60) });
    (void) render (e, 480, 512, { noteOff (0, 60) });
    CHECK ((sounding (render (e, 24000, 512, { noteOn (0, 70) }), { 40, 50, 60, 70 }) == std::vector<int> { 40, 50, 70 }));
}

MM_TEST ("Voices", "stealing does not click")
{
    Engine e;
    prepareSine (e, true, { { "poly.voices", 1.0f }, { "master.level", 0.0f } });
    auto x = render (e, 4800, 512, { noteOn (0, 28) });
    for (const auto note : { 30, 33, 29, 35, 31 })
    {
        const auto more = render (e, 4807, 512, { noteOn (100, note) });
        x.insert (x.end(), more.begin(), more.end());
    }
    double jump = 0.0;
    for (std::size_t i = 1; i < x.size(); ++i)
        jump = std::max (jump, static_cast<double> (std::abs (x[i] - x[i - 1])));
    CHECK (jump < 0.03);
}

MM_TEST ("Voices", "a note released while it waits for a stolen voice still ends")
{
    Engine e;
    prepareSine (e, true, { { "poly.voices", 1.0f } });
    (void) render (e, 4800, 512, { noteOn (0, 40) });
    (void) render (e, 24000, 512, { noteOn (0, 60), noteOff (20, 60) });
    CHECK (voices (e) == 0);
}

MM_TEST ("Voices", "repeating a key reuses its voice; lowering polyphony ends the surplus")
{
    Engine e;
    prepareSine (e, true, { { "env1.release", 3000.0f } });
    for (int i = 0; i < 10; ++i)
        (void) render (e, 960, 512, { noteOn (0, 60), noteOff (400, 60) });
    CHECK (voices (e) == 1);

    std::vector<NoteEvent> events;
    for (const auto note : kChord)
        events.push_back (noteOn (0, note));
    set (e, "env1.release", 20.0f);
    (void) render (e, 24000, 512, events);
    CHECK (voices (e) == 8);
    set (e, "poly.voices", 3.0f);
    (void) render (e, 24000, 512, {});
    CHECK (voices (e) <= 3);
}

MM_TEST ("Voices", "sustain pedal holds notes in both modes")
{
    for (const auto poly : { false, true })
    {
        Engine e;
        prepareSine (e, poly);
        (void) render (e, 4800, 512, { event (Type::sustain, 1.0f), noteOn (0, 60) });
        (void) render (e, 24000, 512, { noteOff (0, 60) });
        CHECK (voices (e) == 1 && e.isGateOpen());
        (void) render (e, 24000, 512, { event (Type::sustain, 0.0f) });
        CHECK (voices (e) == 0 && ! e.isGateOpen());

        // A key that is still down survives the pedal.
        (void) render (e, 4800, 512, { event (Type::sustain, 1.0f), noteOn (0, 60) });
        (void) render (e, 24000, 512, { event (Type::sustain, 0.0f) });
        CHECK (voices (e) == 1);
    }
}

MM_TEST ("Voices", "mono priority: last, lowest, highest, with return to the held key")
{
    const auto play = [] (float priority, const std::vector<std::vector<NoteEvent>>& steps)
    {
        Engine e;
        prepareSine (e, false, { { "mono.priority", priority } });
        std::vector<int> heard;
        for (const auto& step : steps)
            heard.push_back (static_cast<int> (std::lround (69.0 + cents (frequencyOf (render (e, 16000, 512, step)), 440.0) / 100.0)));
        return heard;
    };
    const std::vector<std::vector<NoteEvent>> steps { { noteOn (0, 60) }, { noteOn (0, 55) }, { noteOn (0, 65) }, { noteOff (0, 65) }, { noteOff (0, 55) } };
    CHECK ((play (0.0f, steps) == std::vector<int> { 60, 55, 65, 55, 60 }));
    CHECK ((play (1.0f, steps) == std::vector<int> { 60, 55, 55, 55, 60 }));
    CHECK ((play (2.0f, steps) == std::vector<int> { 60, 60, 65, 60, 60 }));
}

MM_TEST ("Voices", "a key without priority does not retrigger the envelope")
{
    Engine e;
    prepareSine (e, false, { { "mono.priority", 1.0f }, { "env1.sustain", 0.0f }, { "env1.decay", 50.0f } });
    (void) render (e, 24000, 512, { noteOn (0, 50) });
    const auto x = render (e, 4800, 512, { noteOn (0, 60) });
    CHECK (*std::max_element (x.begin(), x.end()) == 0.0f);
}

MM_TEST ("Voices", "glide takes equal time, portamento equal speed, and legato mode needs a held key")
{
    const auto pitchAfter = [] (float type, float mode, int from, int to, bool legato, double seconds)
    {
        Engine e;
        prepareSine (e, false, { { "glide.time", 400.0f }, { "glide.type", type }, { "glide.mode", mode } });
        (void) render (e, 9600, 512, { noteOn (0, from) });
        if (! legato)
            (void) render (e, 9600, 512, { noteOff (0, from) });
        const auto x = render (e, static_cast<int> (seconds * kRate), 512, { noteOn (0, to) });
        return 69.0 + cents (frequencyOf (x, 1200), 440.0) / 100.0;
    };
    // Portamento: 0.4 s per octave. After 0.2 s it has covered half an octave, whatever the interval.
    CHECK_NEAR (pitchAfter (1.0f, 0.0f, 60, 72, true, 0.2125), 66.0, 0.3);
    CHECK_NEAR (pitchAfter (1.0f, 0.0f, 60, 84, true, 0.2125), 66.0, 0.3);
    CHECK_NEAR (pitchAfter (1.0f, 0.0f, 60, 72, true, 0.5), 72.0, 0.01);
    // Glide: 98 % after 0.4 s, whatever the interval.
    CHECK_NEAR (pitchAfter (0.0f, 0.0f, 60, 72, true, 0.4125), 71.78, 0.05);
    CHECK_NEAR (pitchAfter (0.0f, 0.0f, 48, 72, true, 0.4125), 71.56, 0.1);
    CHECK_NEAR (pitchAfter (0.0f, 1.0f, 60, 72, false, 0.05), 72.0, 0.01);
    CHECK (pitchAfter (0.0f, 1.0f, 60, 72, true, 0.05) < 71.0);
    CHECK (pitchAfter (0.0f, 0.0f, 60, 72, false, 0.05) < 71.0);
}

MM_TEST ("Voices", "unison: right number of voices, detuned to the set width and spread in stereo")
{
    Engine e;
    prepareSine (e, false, { { "unison.voices", 3.0f }, { "unison.detune", 60.0f }, { "unison.spread", 100.0f } });
    const auto [left, right] = renderStereo (e, 96000, { noteOn (0, 72) });
    CHECK (voices (e) == 3);
    for (const auto offset : { -0.3, 0.0, 0.3 })
        CHECK (std::max (levelAt (left, hz (72.0 + offset)), levelAt (right, hz (72.0 + offset))) > 0.05);
    CHECK (levelAt (left, hz (72.7)) < 0.02);
    double difference = 0.0;
    for (std::size_t i = 0; i < left.size(); ++i)
        difference = std::max (difference, static_cast<double> (std::abs (left[i] - right[i])));
    CHECK (difference > 0.05);

    set (e, "unison.voices", 1.0f);
    (void) renderStereo (e, 24000, {});
    CHECK (voices (e) == 1);
    const auto [l, r] = renderStereo (e, 4800, {});
    CHECK (l == r);
}

MM_TEST ("Voices", "changing between mono and poly ends the old notes and plays on")
{
    Engine e;
    prepareSine (e, true);
    (void) render (e, 9600, 512, { noteOn (0, 50), noteOn (0, 60) });
    set (e, "voice.mode", 0.0f);
    (void) render (e, 9600, 512, {});
    CHECK (voices (e) == 0);
    (void) render (e, 9600, 512, { noteOff (0, 50), noteOn (10, 62) });
    CHECK (voices (e) == 1);
    set (e, "voice.mode", 1.0f);
    CHECK ((sounding (render (e, 24000, 512, { noteOn (0, 55), noteOn (0, 64) }), { 50, 55, 60, 62, 64 }) == std::vector<int> { 55, 64 }));
}

MM_TEST ("Expression", "MPE bends one note by its own range and the master channel bends all")
{
    Engine e;
    prepareSine (e, true, { { "mpe.on", 1.0f }, { "mpe.range", 48.0f }, { "bend.range", 2.0f } });
    (void) render (e, 4800, 512, { on (1, 50), on (2, 60) });
    auto x = render (e, 24000, 512, { event (Type::pitchBend, 0.25f, 2) });                    // +12 semitones on channel 3
    CHECK ((sounding (x, { 50, 52, 60, 72, 74 }) == std::vector<int> { 50, 72 }));
    x = render (e, 24000, 512, { event (Type::pitchBend, 1.0f, 0) });                          // +2 on the master
    CHECK ((sounding (x, { 50, 52, 60, 72, 74 }) == std::vector<int> { 52, 74 }));
}

MM_TEST ("Expression", "MPE: a fading note keeps its bend when its channel is used again")
{
    Engine e;
    prepareSine (e, true, { { "mpe.on", 1.0f }, { "env1.release", 8000.0f }, { "env1.curve", 1.0f } });
    (void) render (e, 4800, 512, { event (Type::pitchBend, 0.25f, 1), on (1, 48) });           // sounds as 60
    (void) render (e, 4800, 512, { off (1, 48) });
    const auto x = render (e, 24000, 512, { event (Type::pitchBend, 0.0f, 1), on (1, 67) });
    CHECK ((sounding (x, { 48, 60, 67, 79 }) == std::vector<int> { 60, 67 }));
}

MM_TEST ("Expression", "without MPE every channel bends everything by the normal range")
{
    Engine e;
    prepareSine (e, true, { { "bend.range", 12.0f } });
    (void) render (e, 4800, 512, { on (1, 50), on (2, 55) });
    CHECK ((sounding (render (e, 24000, 512, { event (Type::pitchBend, 1.0f, 5) }), { 50, 55, 62, 67 }) == std::vector<int> { 62, 67 }));
}

MM_TEST ("Expression", "pressure, timbre and wheel move the cutoff; polyphonic pressure moves one note only")
{
    const auto levels = [] (const std::vector<std::pair<const char*, float>>& changes, const std::vector<NoteEvent>& controllers)
    {
        Engine e;
        prepareSine (e, true, { { "filter.cutoff", 150.0f } });
        for (const auto& [id, value] : changes)
            set (e, id, value);
        (void) render (e, 4800, 512, { noteOn (0, 72), noteOn (0, 79) });
        const auto x = render (e, 24000, 512, controllers);
        return std::pair { levelAt (x, hz (72)), levelAt (x, hz (79)) };
    };
    const auto closed = levels ({}, {});
    CHECK (levels ({ { "pressure.cutoff", 5.0f } }, { event (Type::channelPressure, 1.0f) }).first > 5.0 * closed.first);
    CHECK (levels ({ { "timbre.cutoff", 5.0f } }, { event (Type::timbre, 1.0f) }).first > 5.0 * closed.first);
    CHECK (levels ({ { "wheel.cutoff", 5.0f } }, { event (Type::modWheel, 1.0f) }).first > 5.0 * closed.first);
    const auto one = levels ({ { "pressure.cutoff", 5.0f } }, { event (Type::polyPressure, 1.0f, 0, 79) });
    CHECK_NEAR (one.first, closed.first, 0.2 * closed.first);
    CHECK (one.second > 5.0 * closed.second);
    const auto reset = levels ({ { "wheel.cutoff", 5.0f } }, { event (Type::modWheel, 1.0f), event (Type::resetControllers, 0.0f) });
    CHECK_NEAR (reset.first, closed.first, 0.05 * closed.first);
}

MM_TEST ("Expression", "mod wheel brings in vibrato from VCO 3")
{
    Engine e;
    prepareSine (e, false, { { "wheel.vibrato", 30.0f }, { "vco3.range", 0.0f }, { "vco3.keyboard", 0.0f }, { "vco3.waveform", 4.0f }, { "vco3.semitone", 12.0f } });
    const auto still = render (e, 48000, 512, { noteOn (0, 69) });
    CHECK (levelAt (still, 440.0) > 0.12);
    const auto moving = render (e, 48000, 512, { event (Type::modWheel, 1.0f) });
    CHECK (levelAt (moving, 440.0) < 0.6 * levelAt (still, 440.0)); // energy has moved to the sidebands
}

MM_TEST ("Voices", "poly output is bit-identical for any block size and repeatable, with stealing and MPE")
{
    std::vector<NoteEvent> events;
    std::mt19937 rng (3);
    const auto pick = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
    for (int at = 0; at < 30000; at += pick (1, 700))
    {
        const auto kind = pick (0, 9);
        const auto channel = pick (0, 5), note = pick (40, 60);
        events.push_back (kind < 5 ? event (Type::noteOn, 0.8f, channel, note, at)
                          : kind < 8 ? event (Type::noteOff, 0.0f, channel, note, at)
                          : event (kind == 8 ? Type::pitchBend : Type::channelPressure, static_cast<float> (pick (0, 100)) / 100.0f, channel, 0, at));
    }

    std::vector<float> reference;
    for (const auto block : { 32768, 1, 13, 64, 480 })
    {
        Engine e;
        for (const auto& [id, value] : std::initializer_list<std::pair<const char*, float>> {
                 { "voice.mode", 1.0f }, { "poly.voices", 5.0f }, { "mpe.on", 1.0f }, { "pressure.cutoff", 3.0f }, { "glide.time", 80.0f },
                 { "env1.release", 30.0f }, { "env2.release", 900.0f }, { "analog.amount", 100.0f }, { "vco2.sync", 1.0f }, { "noise.level", 20.0f } })
            set (e, id, value);
        e.prepare (44100.0);
        const auto x = render (e, 32768, block, events);
        if (reference.empty())
            reference = x;
        CHECK (x == reference);
        e.reset();
        CHECK (render (e, 32768, 512, events) == reference);
    }
}

MM_TEST ("Voices", "ten thousand rapid notes leave nothing hanging")
{
    for (const auto poly : { false, true })
    {
        Engine e;
        prepareSine (e, poly, { { "env1.release", 50.0f } });
        std::mt19937 rng (11);
        const auto pick = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };
        std::array<bool, 128> down {};
        for (int block = 0; block < 2500; ++block)
        {
            std::vector<NoteEvent> events;
            for (int n = 0, offset = 0; n < 8; ++n, offset += pick (0, 12))
            {
                const auto note = pick (30, 90);
                auto& isDown = down[static_cast<std::size_t> (note)];
                events.push_back (isDown ? noteOff (offset, note) : noteOn (offset, note));
                isDown = ! isDown;
            }
            (void) render (e, 128, 128, events);
        }
        CHECK (voices (e) > 0);
        std::vector<NoteEvent> events;
        for (int note = 0; note < 128; ++note)
            if (down[static_cast<std::size_t> (note)])
                events.push_back (noteOff (0, note));
        (void) render (e, 24000, 512, events);
        CHECK (voices (e) == 0);
        CHECK (e.faultCount() == 0);
    }
}
