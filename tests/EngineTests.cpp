#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "base/ScopedFlushToZero.h"

#include <chrono>
#include <iomanip>
#include <limits>
#include <random>
#include <thread>

using namespace mm;
using mmtest::noteOff;
using mmtest::noteOn;
using mmtest::render;

namespace
{
    double centsBetween (double a, double b) { return 1200.0 * std::log2 (a / b); }

    double peakOf (const std::vector<float>& x, std::size_t from = 0)
    {
        double peak = 0.0;
        for (auto i = from; i < x.size(); ++i)
            peak = std::max (peak, static_cast<double> (std::abs (x[i])));
        return peak;
    }

    std::vector<float> tail (const std::vector<float>& x, std::size_t count)
    {
        return { x.end() - static_cast<std::ptrdiff_t> (count), x.end() };
    }
}

MM_TEST ("Engine", "silent until played, silent again after release, at every sample rate")
{
    for (const auto rate : mmtest::kSampleRates)
    {
        Engine engine;
        mmtest::makeBare (engine);
        engine.prepare (rate);
        const auto second = static_cast<int> (rate);
        CHECK (peakOf (render (engine, second / 10, 512, {})) == 0.0);
        CHECK (peakOf (render (engine, second / 4, 512, { noteOn (0, 48) })) > 0.12);
        const auto after = render (engine, second / 2, 512, { noteOff (0, 48) });
        CHECK (peakOf (after, after.size() / 2) == 0.0);
        CHECK (! engine.isGateOpen());
    }
}

MM_TEST ("Engine", "in tune within 0.05 cent at every sample rate")
{
    for (const auto rate : mmtest::kSampleRates)
        for (const auto note : { 36, 57, 69, 93 })
        {
            Engine engine;
            mmtest::makeBare (engine);
            engine.parameters().set (vcoParam (0, VcoParam::waveform), 4.0f); // sine
            engine.prepare (rate);
            const auto x = render (engine, static_cast<int> (rate * 1.5), 256, { noteOn (0, note) });
            const auto f = mmtest::measureFrequency (tail (x, static_cast<std::size_t> (rate)), rate);
            CHECK_NEAR (centsBetween (f, 440.0 * std::exp2 ((note - 69) / 12.0)), 0.0, 0.05);
        }
}

MM_TEST ("Engine", "range, semitone, fine tune, master tune and bend add up")
{
    Engine engine;
    mmtest::makeBare (engine);
    auto& p = engine.parameters();
    p.set (vcoParam (0, VcoParam::waveform), 4.0f);
    p.set (vcoParam (0, VcoParam::range), 2.0f);       // 16', one octave down
    p.set (vcoParam (0, VcoParam::semitone), 7.0f);
    p.set (vcoParam (0, VcoParam::fine), -30.0f);
    p.set (ParamId::masterTune, 10.0f);
    p.set (ParamId::pitchBendRange, 12.0f);
    engine.prepare (48000.0);
    const auto x = render (engine, 96000, 480, { noteOn (0, 69), { 0, NoteEvent::Type::pitchBend, 0, 0, 0.5f } });
    const auto expectedCents = -1200.0 + 700.0 - 30.0 + 10.0 + 600.0;
    CHECK_NEAR (centsBetween (mmtest::measureFrequency (tail (x, 48000), 48000.0), 440.0), expectedCents, 0.1);
}

MM_TEST ("Engine", "output is bit-identical for any host block size")
{
    const std::vector<NoteEvent> events { noteOn (0, 40), noteOn (3001, 52), { 5003, NoteEvent::Type::pitchBend, 0, 0, 0.7f },
                                          noteOff (7001, 52), noteOff (9999, 40), noteOn (12345, 64) };
    std::vector<float> reference;
    for (const auto block : { 20000, 1, 7, 32, 64, 441, 512, 1024 })
    {
        Engine engine;
        mmtest::makeBare (engine);
        engine.parameters().set (ParamId::glideTime, 200.0f);
        engine.parameters().set (vcoParam (0, VcoParam::waveform), 3.0f);
        engine.prepare (44100.0);
        const auto x = render (engine, 20000, block, events);
        if (reference.empty())
            reference = x;
        CHECK (x == reference);
    }
}

MM_TEST ("Engine", "events take effect at their exact sample")
{
    Engine engine;
    mmtest::makeBare (engine);
    engine.parameters().set (vcoParam (0, VcoParam::waveform), 1.0f);
    engine.prepare (48000.0);
    const auto x = render (engine, 2048, 2048, { noteOn (777, 60) });
    for (std::size_t i = 0; i < 777; ++i)
        CHECK (x[i] == 0.0f);
    CHECK (std::abs (x[777]) > 0.0f);
}

MM_TEST ("Engine", "last-note priority returns to the held key")
{
    Engine engine;
    mmtest::makeBare (engine);
    engine.parameters().set (vcoParam (0, VcoParam::waveform), 4.0f);
    engine.prepare (48000.0);
    const auto pitch = [&] (const std::vector<NoteEvent>& e)
    {
        return mmtest::measureFrequency (tail (render (engine, 48000, 512, e), 24000), 48000.0);
    };
    CHECK_NEAR (centsBetween (pitch ({ noteOn (0, 57) }), 220.0), 0.0, 0.2);
    CHECK_NEAR (centsBetween (pitch ({ noteOn (0, 69) }), 440.0), 0.0, 0.2);
    CHECK_NEAR (centsBetween (pitch ({ noteOff (0, 69) }), 220.0), 0.0, 0.2);
    CHECK_NEAR (centsBetween (pitch ({ noteOff (0, 12) }), 220.0), 0.0, 0.2); // stray note-off
    CHECK (engine.isGateOpen());
}

MM_TEST ("Engine", "same-sample note off and note on keeps the voice sounding")
{
    Engine engine;
    mmtest::makeBare (engine);
    engine.prepare (48000.0);
    (void) render (engine, 4800, 256, { noteOn (0, 48) });
    const auto x = render (engine, 9600, 256, { noteOff (100, 48), noteOn (100, 48) });
    CHECK (engine.isGateOpen());
    CHECK (peakOf (x, 4800) > 0.2);
}

MM_TEST ("Engine", "waveform and level changes while playing do not click")
{
    // At 40 Hz a sine moves slowly, so any large sample-to-sample jump is a click.
    Engine engine;
    mmtest::makeBare (engine);
    engine.parameters().set (vcoParam (0, VcoParam::waveform), 4.0f);
    engine.parameters().set (ParamId::masterLevel, 0.0f);
    mmtest::set (engine, "env1.attack", 10.0f);
    engine.prepare (48000.0);
    auto x = render (engine, 9601, 480, { noteOn (0, 27) });
    const auto change = [&] (ParamId id, float v)
    {
        engine.parameters().set (id, v);
        const auto more = render (engine, 9601, 480, {});
        x.insert (x.end(), more.begin(), more.end());
    };
    change (vcoParam (0, VcoParam::waveform), 2.0f);
    change (vcoParam (0, VcoParam::waveform), 4.0f);
    change (vcoParam (0, VcoParam::level), 0.0f);
    change (vcoParam (0, VcoParam::level), 100.0f);
    change (ParamId::masterLevel, -60.0f);

    double jump = 0.0;
    for (std::size_t i = 1; i < x.size(); ++i)
        jump = std::max (jump, static_cast<double> (std::abs (x[i] - x[i - 1])));
    CHECK (jump < 0.03);
}

MM_TEST ("Engine", "process never allocates")
{
    Engine engine;
    mmtest::makeBare (engine);
    engine.prepare (48000.0);
    std::vector<float> left (512), right (512);
    float* channels[] { left.data(), right.data() };
    const std::vector<NoteEvent> events { noteOn (0, 50), noteOn (100, 62), noteOff (300, 62) };

    const auto countDuring = [] (auto&& work)
    {
        const mmtest::AllocationCounter counter;
        work();
        return counter.count(); // read before CHECK builds its own message string
    };

    const auto control = countDuring ([] { ::operator delete (::operator new (64)); }); // a new-expression could be optimised away
    const auto during  = countDuring ([&]
    {
        for (int block = 0; block < 200; ++block)
        {
            engine.parameters().set (vcoParam (0, VcoParam::waveform), static_cast<float> (block % 5));
            engine.parameters().set (ParamId::voiceMode, static_cast<float> (block / 20 % 2));
            engine.parameters().set (ParamId::polyVoices, static_cast<float> (1 + block % 3));
            engine.process (channels, 2, 512, std::span<const NoteEvent> (events));
        }
    });
    CHECK (control > 0); // the counter itself works
    CHECK (during == 0);
}

MM_TEST ("Engine", "mono, stereo, double precision and empty blocks agree")
{
    Engine a, b;
    mmtest::makeBare (a);
    mmtest::makeBare (b);
    a.prepare (44100.0);
    b.prepare (44100.0);
    std::vector<float> mono (300);
    std::vector<double> left (300), right (300);
    float* monoOut[] { mono.data() };
    double* stereoOut[] { left.data(), right.data() };
    const std::vector<NoteEvent> events { noteOn (0, 45) };

    a.process (monoOut, 1, 0, std::span<const NoteEvent> (events)); // the event must not be lost
    b.process (stereoOut, 2, 0, std::span<const NoteEvent> (events));
    a.process (monoOut, 1, 300, {});
    b.process (stereoOut, 2, 300, {});
    CHECK (peakOf (mono) > 0.0);
    for (std::size_t i = 0; i < mono.size(); ++i)
        CHECK (left[i] == right[i] && mono[i] == static_cast<float> (left[i]));
}

MM_TEST ("Engine", "floating-point mode is restored after processing")
{
    volatile double tiny = std::numeric_limits<double>::min();
    {
        const ScopedFlushToZero scope;
       #if MM_FTZ_SSE || MM_FTZ_ARM64
        CHECK (tiny * 0.5 == 0.0);
       #endif
    }
    CHECK (tiny * 0.5 > 0.0);
}

MM_TEST ("Stress", "random events and parameters stay finite, bounded and recoverable")
{
    std::mt19937 rng (20261229);
    const auto pick = [&] (int lo, int hi) { return std::uniform_int_distribution<int> (lo, hi) (rng); };

    for (const auto rate : mmtest::kSampleRates)
    {
        Engine engine;
        engine.prepare (rate);
        double worst = 0.0;

        for (int block = 0; block < 1500; ++block)
        {
            const auto frames = pick (1, 1024);
            std::vector<NoteEvent> events;
            for (int n = pick (0, 12); n > 0; --n)
                events.push_back ({ pick (0, frames - 1), static_cast<NoteEvent::Type> (pick (0, 4) > 0 ? pick (0, 1) : pick (0, static_cast<int> (NoteEvent::Type::allSoundOff))),
                                    static_cast<std::uint8_t> (pick (0, 3)),
                                    static_cast<std::uint8_t> (pick (0, 127)), static_cast<float> (pick (-100, 100)) / 100.0f });
            std::stable_sort (events.begin(), events.end(), [] (const auto& x, const auto& y) { return x.offset < y.offset; });

            const auto id = static_cast<std::size_t> (pick (0, static_cast<int> (kNumParams) - 1));
            engine.parameters().set (static_cast<ParamId> (id), fromNormalised (kParameters[id], static_cast<float> (pick (0, 1000)) / 1000.0f));

            for (const auto v : render (engine, frames, frames, events))
                worst = std::max (worst, std::isfinite (v) ? static_cast<double> (std::abs (v)) : 1e9);
        }

        CHECK (worst <= 4.0);
        CHECK (engine.faultCount() == 0);

        // What plays by itself would rightly start again.
        engine.parameters().set (ParamId::seqMode, 0.0f);
        engine.parameters().set (ParamId::arpSwitch, 0.0f);
        (void) render (engine, static_cast<int> (rate), 512, { { 0, NoteEvent::Type::allSoundOff, 0, 0, 0.0f } });
        CHECK (engine.activeVoices() == 0);
        CHECK (peakOf (render (engine, 4096, 512, {})) < 1.0e-5); // -100 dB: the reverb hears the voices' last milliseconds
    }
}

MM_TEST ("Stress", "parameters may be written from another thread while processing")
{
    Engine engine;
    mmtest::makeBare (engine);
    engine.prepare (48000.0);
    std::atomic<bool> stop { false };
    std::thread writer ([&]
    {
        for (int i = 0; ! stop.load(); ++i)
            engine.parameters().set (static_cast<ParamId> (static_cast<std::size_t> (i) % kNumParams), static_cast<float> (i % 97));
    });
    const auto x = render (engine, 480000, 128, { noteOn (0, 48) });
    stop = true;
    writer.join();
    CHECK (peakOf (x) <= 4.0);
    CHECK (engine.faultCount() == 0);
}

MM_TEST ("Stress", "ten minutes of continuous playing: no drift, no faults, CPU reported")
{
    constexpr double rate = 48000.0;
    constexpr int seconds = 600;
    Engine engine;
    mmtest::makeBare (engine);
    engine.parameters().set (vcoParam (0, VcoParam::waveform), 4.0f);
    engine.prepare (rate);

    const auto begin = std::chrono::steady_clock::now();
    auto x = render (engine, 48000, 512, { noteOn (0, 69) });
    for (int s = 1; s < seconds; ++s)
        x = render (engine, 48000, 512, {});
    const auto elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count();

    CHECK_NEAR (centsBetween (mmtest::measureFrequency (x, rate), 440.0), 0.0, 0.01);
    CHECK (engine.faultCount() == 0);
    std::cout << "    one voice, all modules running, 2x oversampling, 48 kHz: " << std::fixed << std::setprecision (2)
              << 100.0 * elapsed / seconds << " % of one core\n";
}
