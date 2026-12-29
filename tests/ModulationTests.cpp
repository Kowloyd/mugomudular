/** LFOs, matrix, shared modules, clocks and the other modulation tools. */

#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "graph/Patch.h"

#include <algorithm>
#include <functional>
#include <map>

using namespace mm;
using mmtest::noteOff;
using mmtest::noteOn;
using mmtest::render;
using mmtest::set;

namespace
{
    constexpr double kRate = 48000.0;

    using Signal = std::vector<double>;

    /** One module on the bench: signals in by port name, signals out by port name. */
    class Bench
    {
    public:
        Bench (const char* type, std::initializer_list<std::pair<const char*, float>> changes = {}, ModuleContext context = {}, double rate = kRate)
            : type_ (*findModuleType (type)), module_ (type_.create (42)), context_ (context)
        {
            for (const auto& p : type_.parameters)
                values_.push_back (specOf (p).def);
            for (const auto& [id, value] : changes)
                values_[*findParameter (type_, id)] = value;
            module_->prepare (rate);
            module_->apply (values_, context_);
            module_->reset();
        }

        std::map<std::string, Signal> run (std::size_t length, const std::map<std::string, Signal>& in = {})
        {
            const auto& info = *type_.info;
            std::map<std::string, Signal> out;
            for (const auto& port : info.outputs)
                out[std::string (port.id)].resize (length);
            for (std::size_t at = 0; at < length; at += static_cast<std::size_t> (kMaxModuleFrames))
            {
                std::vector<const double*> inputs;
                std::vector<double*> outputs;
                for (const auto& port : info.inputs)
                {
                    const auto found = in.find (std::string (port.id));
                    inputs.push_back (found != in.end() ? found->second.data() + at : nullptr);
                }
                for (const auto& port : info.outputs)
                    outputs.push_back (out[std::string (port.id)].data() + at);
                module_->process ({ inputs, outputs, static_cast<int> (std::min (length - at, static_cast<std::size_t> (kMaxModuleFrames))) });
            }
            return out;
        }

    private:
        const ModuleType& type_;
        std::unique_ptr<Module> module_;
        ModuleContext context_;
        std::vector<float> values_;
    };

    Signal ticks (std::size_t length, std::size_t interval, std::size_t first = 0)
    {
        Signal s (length, 0.0);
        for (auto i = first; i < length; i += interval)
            s[i] = 1.0;
        return s;
    }

    std::vector<std::size_t> events (const Signal& s)
    {
        std::vector<std::size_t> at;
        for (std::size_t i = 0; i < s.size(); ++i)
            if (s[i] > 0.0)
                at.push_back (i);
        return at;
    }

    double rms (const std::vector<float>& x, std::size_t from = 0)
    {
        double sum = 0.0;
        for (auto i = from; i < x.size(); ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (sum / static_cast<double> (x.size() - from));
    }

    void sine (Engine& e, bool poly = false)
    {
        mmtest::makeBare (e);
        set (e, "vco1.waveform", 4.0f);
        set (e, "env1.attack", 3.0f);
        set (e, "voice.mode", poly ? 1.0f : 0.0f);
    }

    void slot (Engine& e, int number, float source, float target, float amount, float scale = 0.0f, float polarity = 0.0f, float curve = 0.0f)
    {
        const auto p = "matrix." + std::to_string (number) + ".";
        set (e, (p + "source").c_str(), source);
        set (e, (p + "target").c_str(), target);
        set (e, (p + "amount").c_str(), amount);
        set (e, (p + "scale").c_str(), scale);
        set (e, (p + "polarity").c_str(), polarity);
        set (e, (p + "curve").c_str(), curve);
    }

    double centsOver (const std::vector<float>& x, double hz)
    {
        return 1200.0 * std::log2 (mmtest::measureFrequency ({ x.end() - 12000, x.end() }, kRate) / hz);
    }

    /** Numbers of the choices in the matrix menus. */
    enum Source { lfo1 = 1, lfo2, env1 = 5, env3 = 7, velocity = 9, wheel = 10, pressure = 11, bend = 12, pedal = 14, key = 15, noteRandom = 16 };
    enum Target { pitch = 1, pitch1 = 2, width = 6, cutoff = 7, resonance = 8, drive = 9, multi = 10, level = 11, pan = 12, rate1 = 13, rate2 = 14 };
}

MM_TEST ("Modulation", "LFO: rate, range and polarity of every wave at every sample rate")
{
    for (const auto rate : mmtest::kSampleRates)
        for (int wave = 0; wave < 7; ++wave)
        {
            Bench lfo ("lfo", { { "wave", static_cast<float> (wave) }, { "rate", 4.0f } }, {}, rate);
            const auto out = lfo.run (static_cast<std::size_t> (rate * 2.0));
            const auto [low, high] = std::minmax_element (out.at ("out").begin(), out.at ("out").end());
            CHECK (*low >= -1.0 && *high <= 1.0);
            if (wave < 5)
                CHECK (*low < -0.99 && *high > 0.99);
            CHECK_NEAR (events (out.at ("trigger")).size(), 8, 1);

            Bench positive ("lfo", { { "wave", static_cast<float> (wave) }, { "rate", 4.0f }, { "polarity", 1.0f }, { "depth", 50.0f } }, {}, rate);
            const auto half = positive.run (static_cast<std::size_t> (rate));
            const auto [l, h] = std::minmax_element (half.at ("out").begin(), half.at ("out").end());
            CHECK (*l >= 0.0 && *h <= 0.5);
        }
}

MM_TEST ("Modulation", "LFO: phase, reset, one shot, fade, rate input and tempo sync")
{
    CHECK_NEAR (Bench ("lfo", { { "phase", 90.0f } }).run (1).at ("out")[0], 1.0, 1e-9);

    const auto restarted = Bench ("lfo", { { "rate", 1.0f }, { "wave", 2.0f } }).run (48000, { { "reset", ticks (48000, 100000, 30000) } });
    CHECK_NEAR (restarted.at ("out")[29999], 2.0 * 29999 / 48000.0 - 1.0, 1e-6);
    CHECK_NEAR (restarted.at ("out")[30000], -1.0, 1e-9);

    const auto once = Bench ("lfo", { { "rate", 10.0f }, { "wave", 2.0f }, { "mode", 2.0f } }).run (20000);
    CHECK_NEAR (once.at ("out").back(), 1.0, 1e-3);

    const auto faded = Bench ("lfo", { { "rate", 50.0f }, { "wave", 4.0f }, { "mode", 1.0f }, { "fade", 500.0f } }).run (48000);
    CHECK (std::abs (faded.at ("out")[480]) < 0.03);
    CHECK_NEAR (std::abs (faded.at ("out")[12000]), 0.5, 0.01);
    CHECK_NEAR (std::abs (faded.at ("out")[40000]), 1.0, 1e-6);

    const auto faster = Bench ("lfo", { { "rate", 2.0f } }).run (48000, { { "rate", Signal (48000, 2.0) } }); // two octaves up
    CHECK_NEAR (events (faster.at ("trigger")).size(), 8, 1);

    ModuleContext context;
    context.tempo = 90.0;
    const auto synced = Bench ("lfo", { { "sync", 6.0f } }, context).run (96000);                              // eighths: three per second
    const auto starts = events (synced.at ("trigger"));
    CHECK (starts.size() == 6);
    for (std::size_t i = 0; i < starts.size(); ++i)
        CHECK_NEAR (starts[i], i * 16000, 1);
}

MM_TEST ("Modulation", "clock, divider and multiplier keep exact time")
{
    ModuleContext context;
    context.tempo = 125.0;
    const auto clock = Bench ("clock", { { "length", 6.0f }, { "width", 25.0f } }, context).run (144000);       // sixteenths: 5760 samples
    const auto beats = events (clock.at ("out"));
    CHECK (beats.size() == 25);
    for (std::size_t i = 0; i < beats.size(); ++i)
        CHECK_NEAR (beats[i], i * 5760, 1);
    CHECK_NEAR (std::count (clock.at ("gate").begin(), clock.at ("gate").end(), 1.0), 36000, 30);

    const auto divided = Bench ("divider", { { "divide", 3.0f } }).run (4800, { { "clock", ticks (4800, 100) } });
    const auto thirds  = events (divided.at ("out"));
    CHECK (thirds.size() == 16 && thirds[1] == 300);
    CHECK (events (divided.at ("out2"))[1] == 600 && events (divided.at ("out8"))[1] == 2400);
    const auto reset = Bench ("divider", { { "divide", 4.0f } }).run (1000, { { "clock", ticks (1000, 100) }, { "reset", ticks (1000, 5000, 200) } });
    CHECK ((events (reset.at ("out")) == std::vector<std::size_t> { 0, 200, 600 }));

    const auto multiplied = events (Bench ("multiplier", { { "multiply", 4.0f } }).run (5000, { { "clock", ticks (5000, 1000) } }).at ("out"));
    CHECK (multiplied.size() == 1 + 4 * 4);
    for (std::size_t i = 1; i < multiplied.size(); ++i)
        CHECK (multiplied[i] == 1000 + (i - 1) * 250);
}

MM_TEST ("Modulation", "sample and hold, slew, lag, attenuverter, random and follower")
{
    Signal ramp (1000);
    for (std::size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = static_cast<double> (i);
    const auto held = Bench ("samplehold").run (1000, { { "in", ramp }, { "trigger", ticks (1000, 100, 50) } }).at ("out");
    CHECK (held[49] == 0.0 && held[50] == 50.0 && held[149] == 50.0 && held[150] == 150.0);
    const auto tracked = Bench ("samplehold", { { "mode", 1.0f } }).run (1000, { { "in", ramp }, { "trigger", ticks (1000, 100, 50) } }).at ("out");
    CHECK (tracked[49] == 49.0 && tracked[149] == 50.0 && tracked[199] == 199.0);
    CHECK (Bench ("samplehold").run (1000, { { "trigger", ticks (1000, 500) } }).at ("out")[1] != 0.0); // its own noise

    Signal jump (48000, 0.0);
    std::fill (jump.begin() + 100, jump.begin() + 24000, 1.0);
    const auto slewed = Bench ("slew", { { "rise", 100.0f }, { "fall", 200.0f } }).run (48000, { { "in", jump } }).at ("out");
    CHECK_NEAR (slewed[100 + 2400], 0.5, 0.001);
    CHECK_NEAR (slewed[100 + 4800], 1.0, 0.001);
    CHECK_NEAR (slewed[24000 + 4800], 0.5, 0.001);
    const auto lagged = Bench ("slew", { { "rise", 100.0f }, { "fall", 100.0f }, { "type", 1.0f } }).run (48000, { { "in", jump } }).at ("out");
    CHECK_NEAR (lagged[100 + 4800], 0.98, 0.003);
    CHECK_NEAR (lagged[100 + 1200], 1.0 - std::exp (-1.0), 0.003);

    const auto scaled = Bench ("attenuverter", { { "gain", -0.5f }, { "offset", 2.0f } }).run (64, { { "in", Signal (64, 3.0) } }).at ("out");
    CHECK_NEAR (scaled[63], 0.5, 1e-9);

    const auto random = Bench ("random", { { "rate", 10.0f }, { "smooth", 20.0f }, { "range", 50.0f } }).run (96000);
    CHECK_NEAR (events (random.at ("trigger")).size(), 20, 1);
    double step = 0.0;
    for (std::size_t i = 1; i < 96000; ++i)
        step = std::max (step, std::abs (random.at ("smooth")[i] - random.at ("smooth")[i - 1]));
    CHECK (step < 0.003);
    CHECK (*std::max_element (random.at ("out").begin(), random.at ("out").end()) <= 0.5);

    Signal burst (48000, 0.0);
    for (std::size_t i = 4800; i < 24000; ++i)
        burst[i] = std::sin (kTwoPi * 440.0 * static_cast<double> (i) / kRate);
    const auto followed = Bench ("follower", { { "attack", 1.0f }, { "release", 100.0f }, { "threshold", 50.0f } }).run (48000, { { "in", burst } });
    CHECK (followed.at ("out")[23000] > 0.85 && followed.at ("out")[47999] < 0.02);
    const auto& gate = followed.at ("gate");
    int changes = 0;
    for (std::size_t i = 1; i < gate.size(); ++i)
        changes += gate[i] != gate[i - 1] ? 1 : 0;
    CHECK (changes == 2);
}

MM_TEST ("Modulation", "multi-stage envelope: levels at exact times, hold, release and loop")
{
    Signal gate (96000, 1.0);
    std::fill (gate.begin() + 48000, gate.end(), 0.0);
    for (const auto curve : { -80.0f, 0.0f, 80.0f })
    {
        Bench bench ("stages", { { "time1", 100.0f }, { "level1", 80.0f }, { "time2", 100.0f }, { "level2", -20.0f }, { "time3", 100.0f },
                                 { "level3", 60.0f }, { "time4", 100.0f }, { "level4", 90.0f }, { "time5", 200.0f }, { "curve", curve } });
        const auto x = bench.run (96000, { { "gate", gate } }).at ("out");
        CHECK_NEAR (x[4799], 0.8, 1e-9);
        CHECK_NEAR (x[9599], -0.2, 1e-9);
        CHECK_NEAR (x[14399], 0.6, 1e-9);
        CHECK_NEAR (x[47999], 0.6, 1e-9);
        CHECK_NEAR (x[48000 + 4799], 0.9, 1e-9);
        CHECK (x[48000 + 4800 + 9600] == 0.0 && x.back() == 0.0);
    }
    const auto looped = Bench ("stages", { { "time1", 10.0f }, { "level1", 100.0f }, { "time2", 10.0f }, { "level2", 0.0f }, { "time3", 5.0f }, { "level3", 0.0f }, { "loop", 1.0f } })
                            .run (48000, { { "gate", Signal (48000, 1.0) } }).at ("out");
    CHECK_NEAR (std::count_if (looped.begin(), looped.end(), [] (double v) { return v == 1.0; }), 40, 1);
}

MM_TEST ("Modulation", "matrix: each source reaches its destination by the stated amount")
{
    using Type = NoteEvent::Type;
    const auto centsWith = [] (const std::function<void (Engine&)>& setUp, const std::vector<NoteEvent>& more = {}, float vel = 1.0f, int note = 60)
    {
        Engine e;
        sine (e);
        setUp (e);
        e.prepare (kRate);
        std::vector<NoteEvent> events { { 0, Type::noteOn, 0, static_cast<std::uint8_t> (note), vel } };
        events.insert (events.end(), more.begin(), more.end());
        return centsOver (render (e, 48000, 512, events), voltsToHz (noteToVolts (note)));
    };
    // Full scale is four octaves; a quarter of that one octave; fine, one semitone.
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, velocity, pitch, 25.0f); }), 1200.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 5, velocity, pitch1, 50.0f, 1.0f); }, {}, 0.5f), 300.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 16, velocity, pitch, 100.0f, 2.0f); }), 100.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 2, velocity, pitch, -100.0f, 2.0f); }), -100.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, wheel, pitch, 100.0f, 2.0f); }, { { 0, Type::modWheel, 0, 0, 0.5f } }), 50.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, pedal, pitch, 100.0f, 2.0f); }, { { 0, Type::expressionPedal, 0, 0, 1.0f } }), 100.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, key, pitch, 25.0f); }, {}, 1.0f, 72), 1200.0, 0.1);       // key tracking doubled
    // Two slots into one destination add up; an empty or silent slot does nothing.
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, velocity, pitch, 100.0f, 2.0f); slot (e, 2, velocity, pitch1, 100.0f, 2.0f); slot (e, 3, 0, pitch, 100.0f); }), 200.0, 0.1);
    // Polarity and curve.
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, velocity, pitch, 100.0f, 2.0f, 3.0f); }), -100.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, velocity, pitch, 100.0f, 2.0f, 2.0f); }, {}, 0.25f), -50.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, velocity, pitch, 100.0f, 2.0f, 0.0f, 1.0f); }, {}, 0.5f), 25.0, 0.1);
    CHECK_NEAR (centsWith ([] (Engine& e) { slot (e, 1, velocity, pitch, 100.0f, 2.0f, 0.0f, 2.0f); }, {}, 0.25f), 50.0, 0.1);
}

MM_TEST ("Modulation", "matrix: every destination changes the sound, and sixteen slots work at once")
{
    const auto play = [] (const std::function<void (Engine&)>& setUp)
    {
        Engine e;
        mmtest::makeBare (e);
        set (e, "vco1.waveform", 3.0f);
        for (const auto* id : { "vco2.level", "vco3.level", "vco4.level" })
            set (e, id, 30.0f);
        set (e, "filter.cutoff", 1200.0f);
        set (e, "filter.resonance", 30.0f);
        set (e, "multi.mode", 1.0f);
        for (const auto* id : { "lfo1.rate", "lfo2.rate", "lfo3.rate", "lfo4.rate" })
            set (e, id, 5.0f);
        setUp (e);
        e.prepare (kRate);
        std::vector<float> left (24000), right (24000);
        float* out[] { left.data(), right.data() };
        const std::vector<NoteEvent> events { noteOn (0, 45) };
        e.process (out, 2, 24000, std::span<const NoteEvent> (events));
        left.insert (left.end(), right.begin(), right.end());
        return left;
    };
    const auto different = [] (std::vector<float> a, const std::vector<float>& b)
    {
        for (std::size_t i = 0; i < a.size(); ++i)
            a[i] -= b[i];
        return rms (a) > 0.01 * rms (b);
    };

    const auto plain = play ([] (Engine&) {});
    for (int target = 1; target <= 12; ++target)
        mmtest::report (different (play ([&] (Engine& e) { slot (e, 1, velocity, static_cast<float> (target), 60.0f); }), plain),
                        "destination " + std::to_string (target), __FILE__, __LINE__);
    for (int lfo = 0; lfo < 4; ++lfo) // an LFO's rate, heard through its effect on the pitch
        for (const auto mode : { 0.0f, 1.0f })
        {
            const auto base = [&] (Engine& e)
            {
                set (e, ("lfo" + std::to_string (lfo + 1) + ".mode").c_str(), mode);
                slot (e, 1, static_cast<float> (lfo1 + lfo), pitch, 20.0f);
            };
            const auto steady = play (base);
            CHECK (different (steady, plain));
            // A free LFO belongs to no note, so its rate follows what acts on all: here the wheel, which is down.
            const auto changed = play ([&] (Engine& e) { base (e); slot (e, 2, velocity, static_cast<float> (rate1 + lfo), 50.0f); });
            CHECK (different (changed, steady) == (mode > 0.0f));
        }

    CHECK (different (play ([] (Engine& e) { for (int i = 1; i <= 16; ++i) slot (e, i, static_cast<float> (i), static_cast<float> (1 + i % 12), 20.0f, 1.0f); }), plain));
}

MM_TEST ("Modulation", "a free LFO's rate follows the mod wheel through the matrix")
{
    const auto cyclesWith = [] (float wheelPosition)
    {
        Engine e;
        sine (e);
        set (e, "lfo1.rate", 4.0f);
        set (e, "lfo1.wave", 4.0f);
        slot (e, 1, lfo1, level, 100.0f);
        slot (e, 2, wheel, rate1, 25.0f); // one octave
        e.prepare (kRate);
        (void) render (e, 24000, 512, { noteOn (0, 69), { 0, NoteEvent::Type::modWheel, 0, 0, wheelPosition } });
        const auto x = render (e, 96000, 512, {});
        int changes = 0;
        bool loud = false;
        for (std::size_t at = 0; at + 480 <= x.size(); at += 480)
        {
            const bool now = rms ({ x.begin() + static_cast<std::ptrdiff_t> (at), x.begin() + static_cast<std::ptrdiff_t> (at + 480) }) > 0.05;
            changes += now != loud ? 1 : 0;
            loud = now;
        }
        return changes / 2;
    };
    CHECK_NEAR (cyclesWith (0.0f), 8, 1);
    CHECK_NEAR (cyclesWith (1.0f), 16, 1);
}

MM_TEST ("Modulation", "a free LFO is the same for all voices and runs on in silence; a keyed one starts with each note")
{
    // The LFO switches the level; the time at which a voice becomes loud shows its phase.
    const auto firstLoud = [] (float mode, int silenceBefore)
    {
        Engine e;
        sine (e, true);
        set (e, "lfo1.wave", 3.0f);                       // reverse saw: loud at the start of the cycle
        set (e, "lfo1.rate", 1.0f);
        set (e, "lfo1.mode", mode);
        slot (e, 1, lfo1, level, 100.0f);
        e.prepare (kRate);
        (void) render (e, silenceBefore, 512, {});
        const auto x = render (e, 4800, 512, { noteOn (0, 69) });
        return rms (x, 2400);
    };
    CHECK_NEAR (firstLoud (1.0f, 100), firstLoud (1.0f, 24000), 0.01);
    CHECK (firstLoud (0.0f, 100) > 5.0 * firstLoud (0.0f, 40000));

    // Two notes started at different times: with a free LFO their pitches move together.
    const auto spread = [] (float mode)
    {
        Engine e;
        sine (e, true);
        set (e, "lfo1.rate", 1.0f);
        set (e, "lfo1.wave", 1.0f);
        set (e, "lfo1.mode", mode);
        slot (e, 1, lfo1, pan, 100.0f);
        e.prepare (kRate);
        (void) render (e, 24000, 512, { noteOn (0, 69) });
        std::vector<float> left (2400), right (2400);
        float* out[] { left.data(), right.data() };
        const std::vector<NoteEvent> events { noteOn (0, 69 + 7) };
        for (int i = 0; i < 5; ++i)                       // a quarter of a cycle later: one voice left, the other right
            e.process (out, 2, 2400, i == 0 ? std::span<const NoteEvent> (events) : std::span<const NoteEvent> {});
        return std::abs (rms (left) - rms (right));
    };
    CHECK (spread (0.0f) > 2.0 * spread (1.0f));
}

MM_TEST ("Modulation", "note random differs between notes and stays within a note")
{
    Engine e;
    sine (e);
    slot (e, 1, noteRandom, pitch, 100.0f, 2.0f);
    e.prepare (kRate);
    std::vector<double> heard;
    for (int i = 0; i < 5; ++i)
    {
        const auto x = render (e, 24000, 512, { noteOn (0, 69) });
        heard.push_back (centsOver (x, 440.0));
        CHECK_NEAR (centsOver (render (e, 24000, 512, {}), 440.0), heard.back(), 0.1);
        (void) render (e, 12000, 512, { noteOff (0, 69) });
        CHECK (std::abs (heard.back()) <= 100.1);
    }
    std::sort (heard.begin(), heard.end());
    CHECK (heard.back() - heard.front() > 10.0);
}

MM_TEST ("Modulation", "changing a slot while it sounds does not click")
{
    Engine e;
    sine (e);
    set (e, "env1.attack", 20.0f);
    set (e, "master.level", 0.0f);
    slot (e, 1, velocity, level, -50.0f);
    e.prepare (kRate);
    auto x = render (e, 9600, 256, { noteOn (0, 30) });
    const auto change = [&] (float source, float target, float amount)
    {
        slot (e, 1, source, target, amount);
        const auto more = render (e, 9600, 256, {});
        x.insert (x.end(), more.begin(), more.end());
    };
    change (velocity, pan, 80.0f);
    change (env1, level, -80.0f);
    change (0.0f, level, -80.0f);
    change (velocity, level, 60.0f);
    double jump = 0.0;
    for (std::size_t i = 1; i < x.size(); ++i)
        jump = std::max (jump, static_cast<double> (std::abs (x[i] - x[i - 1])));
    CHECK (jump < 0.03);
}

MM_TEST ("Modulation", "tempo: LFOs follow the host, and the panel when the host has none")
{
    const auto cycles = [] (double host)
    {
        Engine e;
        sine (e);
        set (e, "lfo1.sync", 5.0f);        // quarters
        set (e, "lfo1.wave", 4.0f);
        set (e, "clock.tempo", 60.0f);
        slot (e, 1, lfo1, level, 100.0f);
        e.prepare (kRate);
        e.setTransport ({ .known = host > 0.0, .tempo = host });
        const auto x = render (e, 192000, 512, { noteOn (0, 69) });
        int rises = 0;
        bool loud = true;
        for (std::size_t at = 960; at + 480 <= x.size(); at += 480)
        {
            const bool now = rms ({ x.begin() + static_cast<std::ptrdiff_t> (at), x.begin() + static_cast<std::ptrdiff_t> (at + 480) }) > 0.05;
            rises += now && ! loud ? 1 : 0;
            loud = now;
        }
        return rises;
    };
    CHECK_NEAR (cycles (0.0), 3, 1);
    CHECK_NEAR (cycles (180.0), 11, 1);
}

MM_TEST ("Modulation", "added modules can be shared: one clocked random voltage moves all voices alike")
{
    Patch p = Patch::classic();
    const auto clock  = p.addModule ("clock")->id;
    const auto random = p.addModule ("random")->id;
    for (auto& m : p.modules)
        m.shared = true;
    p.cables.push_back ({ { clock, "out" }, { random, "trigger" }, 1.0f });
    p.cables.push_back ({ { random, "out" }, { "output", "pan" }, 1.0f });
    CHECK (validate (p).empty());

    Patch read;
    std::vector<std::string> problems;
    CHECK (fromText (toText (p), read, problems) && problems.empty() && read == p);

    const auto balance = [&] (bool shared)
    {
        auto q = p;
        for (auto& m : q.modules)
            m.shared = shared;
        Engine e;
        sine (e, true);
        e.prepare (kRate);
        CHECK (e.setPatch (q).empty());
        std::vector<NoteEvent> events;
        for (int i = 0; i < 12; ++i)
            events.push_back (noteOn (i * 100, 50 + i));
        std::vector<float> left (4800), right (4800);
        float* out[] { left.data(), right.data() };
        double most = 0.0;
        for (int i = 0; i < 40; ++i)
        {
            e.process (out, 2, 4800, i == 0 ? std::span<const NoteEvent> (events) : std::span<const NoteEvent> {});
            most = std::max (most, std::abs (rms (left) - rms (right)) / (rms (left) + rms (right)));
        }
        return most;
    };
    CHECK (balance (true) > 1.5 * balance (false)); // together they swing further than twelve that disagree
}

MM_TEST ("Modulation", "output stays bit-identical for any block size with shared and keyed modulation, stealing included")
{
    auto p = Patch::classic();
    const auto random = p.addModule ("random")->id;
    p.modules.back().shared = true;
    const auto hold = p.addModule ("samplehold")->id;
    p.cables.push_back ({ { "lfo2", "out" }, { hold, "in" }, 1.0f });
    p.cables.push_back ({ { random, "trigger" }, { hold, "trigger" }, 1.0f });
    p.cables.push_back ({ { hold, "out" }, { "filter", "cutoff" }, 1.0f });
    p.cables.push_back ({ { random, "smooth" }, { "output", "pan" }, 0.5f });

    std::vector<NoteEvent> events;
    for (int i = 0; i < 40; ++i)
        events.push_back (i % 3 == 2 ? noteOff (i * 613, 40 + (i - 2) * 5 % 24) : noteOn (i * 613, 40 + i * 5 % 24));
    events.push_back ({ 24700, NoteEvent::Type::modWheel, 0, 0, 0.7f });

    std::vector<float> reference;
    for (const auto block : { 30000, 1, 17, 64, 480 })
    {
        Engine e;
        set (e, "voice.mode", 1.0f);
        set (e, "poly.voices", 3.0f);
        set (e, "lfo2.mode", 1.0f);
        set (e, "lfo2.rate", 7.0f);
        slot (e, 1, lfo1, pitch, 30.0f, 2.0f);
        slot (e, 2, lfo2, width, 40.0f);
        slot (e, 3, env3, cutoff, 30.0f);
        slot (e, 4, wheel, rate1, 40.0f);
        slot (e, 5, noteRandom, pan, 80.0f);
        slot (e, 6, lfo1, rate2, 20.0f);
        e.prepare (44100.0);
        CHECK (e.setPatch (p).empty());
        const auto x = render (e, 30000, block, events);
        if (reference.empty())
            reference = x;
        CHECK (rms (x) > 0.001);
        CHECK (x == reference);
    }
}

MM_TEST ("Modulation", "patches from before the matrix are connected to it when they are read")
{
    Patch read;
    std::vector<std::string> problems;
    CHECK (fromText ("moog-patch 1\ncable vco1 out output in 1\n", read, problems) && problems.empty());
    CHECK (std::any_of (read.cables.begin(), read.cables.end(), [] (const Cable& c) { return c.joins ({ "matrix", "cutoff" }, { "filter", "cutoff" }); }));
    CHECK (fromText ("moog-patch 3\ncable vco1 out output in 1\n", read, problems) && read.cables.size() == 1);
}

MM_TEST ("Modulation", "a square wave on the level switches the sound without a click")
{
    // Between two states of a steady low tone the output may not move faster than within a millisecond.
    const auto steepest = [] (float amount)
    {
        Engine e;
        mmtest::makeBare (e);
        mmtest::set (e, "vco1.waveform", 4.0f);
        mmtest::set (e, "lfo1.wave", 4.0f);
        mmtest::set (e, "lfo1.rate", 7.3f);
        mmtest::set (e, "matrix.1.source", 1.0f);
        mmtest::set (e, "matrix.1.target", 11.0f);
        mmtest::set (e, "matrix.1.amount", amount);
        mmtest::set (e, "master.level", -12.0f);
        e.prepare (48000);
        const auto x = mmtest::render (e, 48000, 480, { mmtest::noteOn (0, 36) });
        float most   = 0.0f;
        for (std::size_t i = 4800; i < x.size(); ++i)
            most = std::max (most, std::abs (x[i] - x[i - 1]));
        return most;
    };
    CHECK (steepest (100.0f) < 0.03f && steepest (100.0f) > steepest (0.0f));
}
