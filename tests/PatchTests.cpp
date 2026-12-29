/** The complete voice: cross-modulation, feedback, drift, external input and block independence. */

#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"

#include <iomanip>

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
        return std::sqrt (sum / static_cast<double> (x.size() - from));
    }

    void useEverything (Engine& e)
    {
        for (const auto* id : { "vco1.fmexp", "vco2.fmlin", "vco3.fmexp", "vco4.fmlin", "vco1.pwmosc", "vco2.pwmenv", "filter.fmosc",
                                "filter.fmnoise", "noise.level", "mixer.ring", "mixer.feedback", "mixer.saturation", "multi.resonance",
                                "vco3.level", "vco4.level", "amp.modulation", "analog.amount" })
            set (e, id, 45.0f);
        for (const auto* id : { "vco1.sync", "vco2.sync", "multi.mode", "bank.on", "noise.type", "analog.jitter", "key.reset", "vco2.waveform" })
            set (e, id, 1.0f);
        set (e, "vco3.sync", 2.0f);
        set (e, "vco1.waveform", 3.0f);
        set (e, "filter.mode", 2.0f);
        set (e, "filter.resonance", 90.0f);
        set (e, "mixer.routing", 3.0f);
        set (e, "multi.env", 2.0f);
        set (e, "vco2.pitchenv", 12.0f);
        set (e, "env3.type", 2.0f);
        set (e, "glide.time", 100.0f);
    }
}

MM_TEST ("Patch", "with every module in use, output is still bit-identical for any host block size")
{
    const std::vector<NoteEvent> events { noteOn (0, 40), noteOn (3001, 52), { 5003, NoteEvent::Type::pitchBend, 0, 0, 0.7f },
                                          noteOff (7001, 52), noteOff (9999, 40), noteOn (12345, 64) };
    std::vector<float> reference;
    for (const auto block : { 20000, 1, 7, 32, 441, 512 })
    {
        Engine engine;
        useEverything (engine);
        engine.prepare (44100.0);
        const auto x = render (engine, 20000, block, events);
        if (reference.empty())
            reference = x;
        CHECK (rms (x) > 0.001);
        CHECK (x == reference);
    }
}

MM_TEST ("Patch", "rendering is repeatable after reset, drift and noise included")
{
    Engine engine;
    useEverything (engine);
    engine.prepare (48000.0);
    const auto first = render (engine, 24000, 512, { noteOn (10, 45) });
    engine.reset();
    CHECK (render (engine, 24000, 512, { noteOn (10, 45) }) == first);
}

MM_TEST ("Patch", "analogue character never detunes by more than 11 cents, and off means exact")
{
    for (const auto amount : { 0.0f, 100.0f })
    {
        Engine engine;
        mmtest::makeBare (engine);
        set (engine, "vco1.waveform", 4.0f);
        set (engine, "analog.amount", amount);
        engine.prepare (48000.0);
        (void) render (engine, 48000, 512, { noteOn (0, 69) });
        double lowest = 1e9, highest = -1e9;
        for (int second = 0; second < 120; ++second)
        {
            const auto cents = 1200.0 * std::log2 (mmtest::measureFrequency (render (engine, 48000, 512, {}), 48000.0) / 440.0);
            lowest  = std::min (lowest, cents);
            highest = std::max (highest, cents);
        }
        std::cout << "    character " << std::setprecision (0) << amount << " %, two minutes: " << std::setprecision (2)
                  << lowest << " to " << highest << " cents\n";
        if (amount == 0.0f)
            CHECK (std::abs (lowest) < 0.01 && std::abs (highest) < 0.01);
        else
            CHECK (lowest > -11.0 && highest < 11.0 && highest - lowest > 0.3);
    }
}

MM_TEST ("Patch", "maximum feedback, resonance and drive stay bounded and fade out after release")
{
    for (const auto rate : { 44100.0, 192000.0 })
        for (const auto mode : { 0.0f, 1.0f, 2.0f, 3.0f })
        {
            Engine engine;
            for (const auto* id : { "mixer.feedback", "filter.resonance", "mixer.saturation", "multi.resonance", "filter.bass", "vco3.level", "noise.level" })
                set (engine, id, 100.0f);
            set (engine, "filter.drive", 30.0f);
            set (engine, "filter.gain", 12.0f);
            set (engine, "filter.mode", mode);
            set (engine, "multi.mode", 2.0f);
            engine.prepare (rate);
            const auto loud = render (engine, static_cast<int> (rate), 512, { noteOn (0, 40) });
            double peak = 0.0;
            for (const auto v : loud)
                peak = std::max (peak, static_cast<double> (std::abs (v)));
            CHECK (peak <= 4.0);
            (void) render (engine, static_cast<int> (rate), 512, { noteOff (0, 40) });
            CHECK (rms (render (engine, 4096, 512, {})) == 0.0);
            CHECK (engine.faultCount() == 0);
        }
}

MM_TEST ("Patch", "each modulation path changes the sound")
{
    const auto play = [] (const std::vector<std::pair<const char*, float>>& changes)
    {
        Engine engine;
        mmtest::makeBare (engine);
        set (engine, "vco1.waveform", 3.0f);
        set (engine, "vco2.level", 50.0f);
        set (engine, "filter.cutoff", 1500.0f);
        set (engine, "vco3.range", 0.0f);
        for (const auto& [id, value] : changes)
            set (engine, id, value);
        engine.prepare (48000.0);
        return render (engine, 24000, 512, { noteOn (0, 48) });
    };

    const auto plain = play ({});
    const std::vector<std::vector<std::pair<const char*, float>>> variants {
        { { "vco1.fmexp", 40.0f } }, { { "vco1.fmlin", 40.0f } }, { { "vco2.fmexp", 40.0f } }, { { "vco1.pwmosc", 60.0f } }, { { "vco1.pwmenv", 60.0f } },
        { { "vco1.pitchenv", 7.0f } }, { { "vco1.sync", 1.0f }, { "vco3.range", 4.0f } }, { { "vco2.sync", 1.0f }, { "vco2.semitone", 5.0f } }, { { "vco1.keyboard", 0.0f } },
        { { "vco1.phase", 90.0f }, { "key.reset", 1.0f } }, { { "noise.level", 30.0f } }, { { "mixer.ring", 80.0f } }, { { "mixer.feedback", 60.0f } },
        { { "mixer.saturation", 60.0f } }, { { "filter.mode", 1.0f } }, { { "filter.mode", 2.0f } }, { { "filter.mode", 3.0f } }, { { "filter.resonance", 70.0f } },
        { { "filter.drive", 20.0f } }, { { "filter.resonance", 70.0f }, { "filter.bass", 100.0f } }, { { "filter.track", 100.0f } }, { { "filter.env", 3.0f } },
        { { "filter.fmosc", 40.0f } }, { { "filter.fmnoise", 40.0f } }, { { "filter.gain", -6.0f } }, { { "multi.mode", 1.0f } }, { { "multi.mode", 1.0f }, { "multi.env", 3.0f } },
        { { "multi.mode", 1.0f }, { "multi.track", 100.0f } }, { { "bank.on", 1.0f } }, { { "bank.on", 1.0f }, { "bank.500", 0.0f } }, { { "bank.on", 1.0f }, { "bank.mix", 30.0f } },
        { { "amp.modulation", 80.0f } }, { { "amp.response", 1.0f }, { "env1.sustain", 50.0f } }, { { "env1.attack", 100.0f } }, { { "analog.amount", 100.0f } } };

    for (std::size_t a = 0; a < variants.size(); ++a)
    {
        const auto changed = play (variants[a]);
        auto difference    = changed;
        for (std::size_t i = 0; i < plain.size(); ++i)
            difference[i] -= plain[i];
        mmtest::report (rms (difference) > 0.01 * rms (plain) && rms (changed) > 1e-4, std::string ("audible change from ") + variants[a].front().first, __FILE__, __LINE__);
    }
}

MM_TEST ("Patch", "external input passes through the mixer, survives shared buffers and rejects NaN")
{
    Engine engine;
    mmtest::makeBare (engine);
    set (engine, "vco1.level", 0.0f);
    set (engine, "mixer.external", 100.0f);
    engine.prepare (48000.0);
    const std::vector<NoteEvent> events { noteOn (0, 60) };

    std::vector<float> shared (48000);
    for (std::size_t i = 0; i < shared.size(); ++i)
        shared[i] = 0.5f * static_cast<float> (std::sin (kTwoPi * 300.0 * static_cast<double> (i) / 48000.0));
    const float* in[] { shared.data() };
    float* out[] { shared.data() };
    engine.process (in, 1, out, 1, 48000, std::span<const NoteEvent> (events));
    const std::vector<float> tail (shared.end() - 24000, shared.end());
    CHECK (rms (tail) > 0.05);
    CHECK_NEAR (mmtest::measureFrequency (tail, 48000.0), 300.0, 0.05);

    std::fill (shared.begin(), shared.end(), std::numeric_limits<float>::quiet_NaN());
    engine.process (in, 1, out, 1, 48000, {});
    for (const auto v : shared)
        CHECK (std::isfinite (v));
    CHECK (engine.faultCount() == 0);
}
