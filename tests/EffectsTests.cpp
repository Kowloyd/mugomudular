#include "TestFramework.h"
#include "TestSupport.h"

#include "effects/EffectsRack.h"
#include "graph/Module.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <numbers>

using namespace mm;
using namespace mmtest;

namespace
{
    using Audio = std::array<std::vector<double>, 2>;

    /** A rack by itself, with its controls by name. */
    struct Rack
    {
        explicit Rack (double sampleRate = 48000.0) : rate (sampleRate)
        {
            for (std::size_t i = 0; i < kNumParams; ++i)
                values[i] = kParameters[i].def;
            rack->prepare (rate);
        }

        Rack& set (const char* id, float value)
        {
            values[indexOf (*findParameter (id))] = sanitise (specFor (*findParameter (id)), value);
            return *this;
        }

        Rack& start()
        {
            rack->apply (values, context);
            rack->reset();
            return *this;
        }

        void run (Audio& audio, std::size_t from, std::size_t to, int chunk = kMaxModuleFrames)
        {
            rack->apply (values, context);
            while (from < to)
            {
                const auto count = std::min (to - from, static_cast<std::size_t> (chunk));
                if (rack->isRunning())
                    rack->process (audio[0].data() + from, audio[1].data() + from, static_cast<int> (count));
                from += count;
            }
        }

        Audio play (std::size_t frames, const std::function<double (std::size_t)>& source)
        {
            Audio audio;
            for (auto& side : audio)
                for (std::size_t i = 0; i < frames; ++i)
                    side.push_back (source (i));
            run (audio, 0, frames);
            return audio;
        }

        double rate;
        std::array<float, kNumParams> values {};
        EffectContext context {};
        std::unique_ptr<EffectsRack> rack = std::make_unique<EffectsRack>();
    };

    double impulse (std::size_t i) { return i == 0 ? 1.0 : 0.0; }

    std::function<double (std::size_t)> sine (double cyclesPerSample, double level)
    {
        return [=] (std::size_t i) { return level * std::sin (2.0 * std::numbers::pi * cyclesPerSample * static_cast<double> (i)); };
    }

    double energy (const std::vector<double>& x, std::size_t from, std::size_t to)
    {
        double sum = 0.0;
        for (auto i = from; i < std::min (to, x.size()); ++i)
            sum += x[i] * x[i];
        return sum;
    }

    double peak (const std::vector<double>& x)
    {
        double most = 0.0;
        for (const auto v : x)
            most = std::max (most, std::abs (v));
        return most;
    }

    double decibels (double power) { return 10.0 * std::log10 (power + 1.0e-30); }

    /** Harmonics 1 to 9 of a sine on bin 101 of the last 8192 samples, in dB. */
    std::array<double, 10> harmonics (const std::vector<double>& x, double* worstOther = nullptr)
    {
        constexpr std::size_t size = 8192, bin = 101;
        const auto spectrum = powerSpectrum (std::vector<double> (x.end() - static_cast<std::ptrdiff_t> (size), x.end()));
        std::array<double, 10> result {};
        for (std::size_t h = 0; h < result.size(); ++h)
            result[h] = decibels (spectrum[h * bin]);
        if (worstOther != nullptr)
        {
            *worstOther = -300.0;
            for (std::size_t b = 1; b < spectrum.size(); ++b)
                if (b % bin != 0)
                    *worstOther = std::max (*worstOther, decibels (spectrum[b]));
        }
        return result;
    }

    constexpr std::array<const char*, kNumEffects> kSwitches { "sat.on", "dist.on", "crush.on", "phaser.on", "flanger.on", "chorus.on", "delay.on", "reverb.on", "stereo.on" };
}

MM_TEST ("Effects", "all off: the instrument is untouched to the last bit, wherever the other controls stand")
{
    const std::vector<NoteEvent> notes { noteOn (0, 48), noteOn (3000, 55), noteOff (9000, 48) };
    Engine plain, dressed;
    Random random (5);
    for (auto i = indexOf (ParamId::fxPlaceFirst); i <= indexOf (ParamId::stereoSpeed); ++i)
        if (kParameters[i].id.find (".on") == std::string_view::npos)
            dressed.parameters().set (static_cast<ParamId> (i), fromNormalised (kParameters[i], static_cast<float> (random.unipolar())));
    set (plain, "fx.on", 0.0f);
    plain.prepare (48000);
    dressed.prepare (48000);
    CHECK (render (plain, 24000, 480, notes) == render (dressed, 24000, 480, notes));
}

MM_TEST ("Effects", "everything at once: the same for any block size, while switching and reordering, without allocating")
{
    const auto play = [] (int block)
    {
        Engine e;
        for (const auto* id : kSwitches)
            set (e, id, 1.0f);
        set (e, "delay.type", 2.0f);
        set (e, "stereo.speed", 0.7f);
        set (e, "reverb.type", 3.0f);
        e.prepare (44100);
        std::vector<float> all;
        const auto part = [&] (std::vector<NoteEvent> events) { const auto a = render (e, 8820, block, events); all.insert (all.end(), a.begin(), a.end()); };
        part ({ noteOn (100, 48) });
        for (const auto* id : { "sat.on", "phaser.on", "delay.on", "chorus.on" })
            set (e, id, 0.0f);
        part ({});
        set (e, "fx.place.1", 7.0f);
        set (e, "reverb.type", 0.0f);
        set (e, "dist.type", 2.0f);
        set (e, "fx.input", 6.0f);
        part ({ noteOff (10, 48) });
        for (const auto* id : kSwitches)
            set (e, id, 0.0f);
        part ({ noteOn (200, 60) });
        set (e, "fx.on", 0.0f);
        part ({});
        return all;
    };
    const auto a = play (512);
    CHECK (a == play (8820) && a == play (37) && a == play (1));

    Engine e;
    e.prepare (48000);
    std::vector<float> left (480), right (480);
    float* out[] { left.data(), right.data() };
    const std::vector<NoteEvent> note { noteOn (0, 50) };
    e.process (out, 2, 480, std::span<const NoteEvent> (note));
    int allocations = 0;
    {
        const AllocationCounter counter;
        for (int i = 0; i < 120; ++i)
        {
            e.parameters().set (*findParameter (kSwitches[static_cast<std::size_t> (i) % kNumEffects]), static_cast<float> (i / 9 % 3 != 0));
            e.parameters().set (ParamId::reverbType, static_cast<float> (i % 4));
            e.parameters().set (fxPlaceParam (0), static_cast<float> (i % 9));
            e.process (out, 2, 480, {});
        }
        allocations = counter.count();
    }
    CHECK (allocations == 0 && e.faultCount() == 0);
}

MM_TEST ("Effects", "switching any of them, its type or the order under a tone makes no click")
{
    // A clean 100 Hz tone moves by 0.0033 per sample at most; the fades add little to that.
    const auto worstStep = [] (const Audio& a)
    {
        double most = 0.0;
        for (const auto& side : a)
            for (std::size_t i = 1; i < side.size(); ++i)
                most = std::max (most, std::abs (side[i] - side[i - 1]));
        return most;
    };
    for (std::size_t unit = 0; unit < kNumEffects; ++unit)
    {
        if (unit == 2)
            continue; // the bitcrusher is made of steps
        Rack r;
        r.set ("dist.drive", 6.0f).set ("sat.drive", 3.0f).start();
        Audio audio;
        for (auto& side : audio)
            for (std::size_t i = 0; i < 48000; ++i)
                side.push_back (sine (100.0 / 48000.0, 0.25) (i));
        r.run (audio, 0, 8000);
        r.set (kSwitches[unit], 1.0f).run (audio, 8000, 20000);
        for (const auto* id : { "sat.type", "dist.type", "phaser.stages", "delay.type", "reverb.type" })
            r.set (id, 0.0f);
        r.run (audio, 20000, 26000);
        r.set ("fx.place.1", 7.0f).run (audio, 26000, 32000);
        r.set (kSwitches[unit], 0.0f).run (audio, 32000, 40000);
        if (worstStep (audio) >= 0.012)
            std::printf ("    %s: %.4f\n", kSwitches[unit], worstStep (audio));
        CHECK (worstStep (audio) < 0.012);
        // Off means gone.
        double difference = 0.0;
        for (std::size_t i = 34000; i < 40000; ++i)
            difference = std::max (difference, std::abs (audio[0][i] - sine (100.0 / 48000.0, 0.25) (i)));
        CHECK (difference == 0.0);
    }
}

MM_TEST ("Effects", "distortion: four different characters, no DC, and hardly any alias")
{
    std::array<std::array<double, 10>, 4> h {};
    for (int type = 0; type < 4; ++type)
    {
        Rack r;
        r.set ("dist.on", 1).set ("dist.type", static_cast<float> (type)).set ("dist.drive", 18).set ("dist.tone", 20000).start();
        double other = 0.0;
        const auto out = r.play (48000, sine (101.0 / 8192.0, 0.25));
        h[static_cast<std::size_t> (type)] = harmonics (out[0], &other);
        std::printf ("    type %d: harmonics %.0f %.0f %.0f %.0f dB, DC %.0f, worst alias %.0f dB\n", type, h[static_cast<std::size_t> (type)][1], h[static_cast<std::size_t> (type)][2],
                     h[static_cast<std::size_t> (type)][3], h[static_cast<std::size_t> (type)][5], h[static_cast<std::size_t> (type)][0], other);
        CHECK (h[static_cast<std::size_t> (type)][0] < -60.0);
        CHECK (other < h[static_cast<std::size_t> (type)][1] - 55.0);
    }
    for (const auto symmetric : { 0u, 1u })
        CHECK (h[symmetric][2] < h[symmetric][1] - 80.0);
    CHECK (h[2][2] > h[2][1] - 30.0 && h[3][2] > h[3][1] - 45.0); // tube and transistor lean to one side
    CHECK (std::abs (h[1][5] - h[0][5]) > 1.0);

    // Mixing in dry sound must not cancel anything.
    Rack r;
    r.set ("dist.on", 1).set ("dist.drive", 0).set ("dist.tone", 20000).set ("dist.mix", 50).start();
    const auto out = r.play (24000, sine (0.2, 0.01));
    CHECK_NEAR (decibels (energy (out[0], 12000, 24000) / 12000.0 / (0.01 * 0.01 / 2.0)), 0.0, 0.3);
}

MM_TEST ("Effects", "saturation: tape loses highs when loud, the transformer distorts lows, and quiet sound passes")
{
    const auto thirdAt = [] (int type, double frequency, double level)
    {
        Rack r;
        r.set ("sat.on", 1).set ("sat.type", static_cast<float> (type)).set ("sat.drive", 12).start();
        const auto out = r.play (65536, sine (frequency, level));
        const auto tail = std::vector<double> (out[0].end() - 32768, out[0].end());
        const auto s = powerSpectrum (tail);
        const auto bin = static_cast<std::size_t> (frequency * 32768.0 + 0.5);
        return std::pair { decibels (s[bin]), 3 * bin < s.size() ? decibels (s[3 * bin]) : -300.0 };
    };
    const double low = 41.0 / 32768.0, high = 1400.0 / 32768.0; // 60 Hz and 2 kHz
    const auto [lowLevel, lowThird]   = thirdAt (2, low, 0.3);
    const auto [highLevel, highThird] = thirdAt (2, high, 0.3);
    CHECK (lowThird - lowLevel > highThird - highLevel + 6.0);

    const double treble = 6000.0 / 32768.0;
    const auto loss = [&] (int type) { return thirdAt (type, treble, 0.003).first - thirdAt (type, treble, 0.3).first + 40.0; };
    CHECK (loss (1) > loss (0) + 2.0);

    for (int type = 0; type < 3; ++type)
    {
        Rack r;
        r.set ("sat.on", 1).set ("sat.type", static_cast<float> (type)).set ("sat.drive", 0).start();
        const auto out = r.play (48000, sine (1000.0 / 48000.0, 0.01));
        CHECK_NEAR (decibels (energy (out[0], 24000, 48000) / 24000.0 / 0.00005), 0.0, 0.5);
    }
}

MM_TEST ("Effects", "bitcrusher: as many levels as the bits allow, held as long as the rate says, silent in silence")
{
    Rack r;
    r.set ("crush.on", 1).set ("crush.bits", 3).set ("crush.rate", 4800).set ("crush.mix", 100).start();
    const auto out = r.play (48000, sine (0.00123, 0.9));
    std::vector<double> levels = out[0];
    std::sort (levels.begin(), levels.end());
    levels.erase (std::unique (levels.begin(), levels.end(), [] (double a, double b) { return std::abs (a - b) < 1.0e-9; }), levels.end());
    CHECK (levels.size() == 9); // -1 to 1 in quarters
    int changes = 0;
    for (std::size_t i = 1; i < out[0].size(); ++i)
        if (out[0][i] != out[0][i - 1])
        {
            ++changes;
            CHECK (i % 10 == 0);
        }
    CHECK (changes > 200);
    CHECK (peak (r.play (4800, [] (std::size_t) { return 0.0; })[0]) < 1.0e-9);
}

MM_TEST ("Effects", "delay: echoes on their sample, in time with the song, thrown from side to side, dying away as set")
{
    Rack r;
    r.set ("delay.on", 1).set ("delay.time", 100).set ("delay.offset", 50).set ("delay.feedback", 50).set ("delay.lowcut", 20).set ("delay.highcut", 20000).set ("delay.mix", 100).start();
    const auto out = r.play (48000, impulse);
    const auto loudestAt = [] (const std::vector<double>& x, std::size_t from, std::size_t to)
    {
        return static_cast<std::size_t> (std::max_element (x.begin() + static_cast<std::ptrdiff_t> (from), x.begin() + static_cast<std::ptrdiff_t> (to), [] (double a, double b) { return std::abs (a) < std::abs (b); }) - x.begin());
    };
    CHECK (loudestAt (out[0], 0, 6000) == 4800 && loudestAt (out[0], 7000, 12000) == 9600 && loudestAt (out[1], 0, 9000) == 7200);
    CHECK_NEAR (std::sqrt (energy (out[0], 9000, 10200) / energy (out[0], 4500, 5700)), 0.5, 0.05);

    // A dotted eighth at 90 BPM is half a second; four bars at 20 BPM would need 48 s and are halved until they fit.
    Rack synced;
    synced.context.tempo = 90.0;
    synced.set ("delay.on", 1).set ("delay.sync", 10).set ("delay.mix", 100).start();
    CHECK (loudestAt (synced.play (48000, impulse)[0], 0, 48000) == 24000);
    synced.context.tempo = 20.0;
    synced.set ("delay.sync", 1).start();
    CHECK (loudestAt (synced.play (48000 * 4, impulse)[0], 0, 48000 * 4) == 48000 * 3);

    Rack bouncing;
    bouncing.set ("delay.on", 1).set ("delay.type", 1).set ("delay.time", 50).set ("delay.feedback", 70).set ("delay.mix", 100).start();
    const auto b = bouncing.play (24000, impulse);
    CHECK (energy (b[0], 2000, 3000) > 100.0 * energy (b[1], 2000, 3000) && energy (b[1], 4400, 5400) > 100.0 * energy (b[0], 4400, 5400) && energy (b[0], 6800, 7800) > 100.0 * energy (b[1], 6800, 7800));
}

MM_TEST ("Effects", "delay: a new time changes no pitch, except on tape; more than all of the feedback stays bounded")
{
    const auto pitchAfterChange = [] (int type)
    {
        Rack r;
        r.set ("delay.on", 1).set ("delay.type", static_cast<float> (type)).set ("delay.time", 400).set ("delay.feedback", 0).set ("delay.mix", 100).start();
        Audio audio;
        for (auto& side : audio)
            for (std::size_t i = 0; i < 96000; ++i)
                side.push_back (sine (0.01, 0.3) (i));
        r.run (audio, 0, 48000);
        r.set ("delay.time", 200).run (audio, 48000, 96000);
        std::vector<float> part;
        for (std::size_t i = 50400; i < 55200; ++i)
            part.push_back (static_cast<float> (audio[0][i]));
        return measureFrequency (part, 48000.0) / 480.0;
    };
    CHECK_NEAR (pitchAfterChange (0), 1.0, 0.001);
    CHECK (pitchAfterChange (2) > 1.2);

    for (int type = 0; type < 3; ++type)
    {
        Rack r;
        r.set ("delay.on", 1).set ("delay.type", static_cast<float> (type)).set ("delay.time", 20).set ("delay.feedback", 110).set ("delay.mix", 100).set ("delay.highcut", 20000).set ("delay.lowcut", 20).start();
        const auto out = r.play (480000, sine (0.013, 0.8));
        CHECK (peak (out[0]) < 12.0 && std::isfinite (out[0].back()));
    }
}

MM_TEST ("Effects", "reverb: dies away in the time that it says, on both sides alike, after its pre-delay")
{
    for (int type = 0; type < 4; ++type)
        for (const auto seconds : { 0.8f, 4.0f })
        {
            Rack r;
            r.set ("reverb.on", 1).set ("reverb.type", static_cast<float> (type)).set ("reverb.decay", seconds).set ("reverb.damping", 20000).set ("reverb.lowcut", 20)
             .set ("reverb.shimmer", 0).set ("reverb.predelay", 50).set ("reverb.mix", 100).start();
            Random random (9);
            const auto out = r.play (static_cast<std::size_t> (48000.0 * (0.2 + static_cast<double> (seconds))), [&] (std::size_t i) { return i < 4800 ? random.bipolar() * 0.3 : 0.0; });
            // Slope between two points, 50 ms each, a fifth and three fifths of the way down.
            const auto at = [&] (double t) { const auto i = static_cast<std::size_t> (48000.0 * (0.15 + t)); return decibels (energy (out[0], i, i + 2400)); };
            const auto first = 0.2 * static_cast<double> (seconds), second = 0.6 * static_cast<double> (seconds);
            const auto measured = 60.0 * (second - first) / (at (first) - at (second));
            std::printf ("    type %d: %.1f s set, %.2f s measured\n", type, static_cast<double> (seconds), measured);
            CHECK (measured > 0.75 * static_cast<double> (seconds) && measured < 1.25 * static_cast<double> (seconds));
            CHECK (energy (out[0], 0, 2390) == 0.0 && energy (out[0], 2400, 9600) > 0.0);
            CHECK_NEAR (decibels (energy (out[0], 0, out[0].size()) / energy (out[1], 0, out[1].size())), 0.0, 2.0);
        }
}

MM_TEST ("Effects", "reverb: the shimmer sings an octave higher and never runs away")
{
    Rack r;
    r.set ("reverb.on", 1).set ("reverb.type", 3).set ("reverb.decay", 6).set ("reverb.shimmer", 100).set ("reverb.mix", 100).set ("reverb.damping", 20000).start();
    const auto out = r.play (48000 * 2 + 32768, [] (std::size_t i) { return i < 48000 * 2 ? sine (300.0 / 32768.0, 0.3) (i) : 0.0; });
    const auto s   = powerSpectrum (std::vector<double> (out[0].end() - 32768, out[0].end()));
    const auto around = [&s] (std::size_t bin) { double sum = 0.0; for (auto b = bin - 12; b <= bin + 12; ++b) sum += s[b]; return decibels (sum); };
    std::printf ("    tone %.0f dB, octave %.0f dB, a fifth beside it %.0f dB\n", around (300), around (600), around (450));
    CHECK (around (600) > around (450) + 15.0 && around (600) > around (300) - 25.0);

    for (const auto shimmer : { 0.0f, 50.0f, 100.0f })
        for (const auto size : { 30.0f, 160.0f })
        {
            Rack longest;
            longest.set ("reverb.on", 1).set ("reverb.type", 3).set ("reverb.decay", 30).set ("reverb.shimmer", shimmer).set ("reverb.size", size).set ("reverb.mix", 100).set ("reverb.damping", 20000).set ("reverb.lowcut", 20).start();
            Random random (4);
            const auto noise = longest.play (48000 * 20, [&] (std::size_t i) { return i < 48000 * 4 ? 0.3 * random.bipolar() : 0.0; });
            std::printf ("    30 s, shimmer %.0f, size %.0f: from %.1f to %.1f dB in 13 s\n", static_cast<double> (shimmer), static_cast<double> (size), decibels (energy (noise[0], 48000 * 5, 48000 * 7)), decibels (energy (noise[0], 48000 * 18, 48000 * 20)));
            CHECK (energy (noise[0], 48000 * 5, 48000 * 7) > energy (noise[0], 48000 * 18, 48000 * 20) && peak (noise[0]) < 10.0);
        }
}

MM_TEST ("Effects", "chorus, phaser and flanger: they move, they spread, and the phaser has a notch for every two stages")
{
    for (const auto* id : { "chorus.on", "phaser.on", "flanger.on" })
    {
        Rack r;
        r.set (id, 1).start();
        Random random (2);
        std::vector<double> noise;
        for (int i = 0; i < 48000; ++i)
            noise.push_back (0.2 * random.bipolar());
        const auto out = r.play (48000, [&] (std::size_t i) { return noise[i]; });
        double sides = 0.0, all = 0.0;
        for (std::size_t i = 4800; i < 48000; ++i)
        {
            sides += std::pow (out[0][i] - out[1][i], 2.0);
            all += std::pow (out[0][i] + out[1][i], 2.0);
        }
        CHECK (sides / all > 0.01 && sides / all < 1.0);
        const auto change = decibels (energy (out[0], 4800, 48000) / energy (noise, 4800, 48000));
        std::printf ("    %s: %.1f dB\n", id, change);
        CHECK (std::abs (change) < 4.0);
    }

    for (const auto& [choice, notches] : { std::pair { 0, 2 }, std::pair { 1, 4 }, std::pair { 2, 6 } })
    {
        Rack r;
        r.set ("phaser.on", 1).set ("phaser.stages", static_cast<float> (choice)).set ("phaser.depth", 0).set ("phaser.feedback", 0).set ("phaser.centre", 2000).start();
        const auto out = r.play (16384, impulse);
        const auto s   = powerSpectrum (out[0]);
        int found      = 0;
        for (std::size_t b = 2; b + 2 < s.size(); ++b)
            if (s[b] < s[b - 1] && s[b] <= s[b + 1] && decibels (s[b]) < decibels (s[1]) - 20.0)
                ++found;
        CHECK (found == notches);
    }

    // Full feedback of either sign.
    for (const auto feedback : { -100.0f, 100.0f })
    {
        Rack r;
        r.set ("phaser.on", 1).set ("flanger.on", 1).set ("phaser.feedback", feedback).set ("flanger.feedback", feedback).start();
        Random random (3);
        CHECK (peak (r.play (480000, [&] (std::size_t) { return random.bipolar() * 0.5; })[0]) < 12.0);
    }
}

MM_TEST ("Effects", "stereo: width, balance and rotation are what they say")
{
    const auto run = [] (std::initializer_list<std::pair<const char*, float>> controls)
    {
        Rack r;
        r.set ("stereo.on", 1);
        for (const auto& [id, value] : controls)
            r.set (id, value);
        r.start();
        Audio audio { std::vector<double> (64, 0.6), std::vector<double> (64, 0.2) };
        r.run (audio, 0, 64);
        return std::pair { audio[0].back(), audio[1].back() };
    };
    const auto is = [] (std::pair<double, double> x, double l, double r) { return std::abs (x.first - l) < 1.0e-9 && std::abs (x.second - r) < 1.0e-9; };
    CHECK (is (run ({}), 0.6, 0.2) && is (run ({ { "stereo.width", 0.0f } }), 0.4, 0.4) && is (run ({ { "stereo.width", 200.0f } }), 0.8, 0.0));
    CHECK (is (run ({ { "stereo.pan", 100.0f } }), 0.0, 0.2) && is (run ({ { "stereo.pan", -100.0f } }), 0.6, 0.0));
    CHECK (is (run ({ { "stereo.rotation", 90.0f } }), -0.2, 0.6) && is (run ({ { "stereo.rotation", 180.0f } }), -0.6, -0.2));
}

MM_TEST ("Effects", "the order is free, and choosing an effect twice loses none")
{
    const auto order = [] (std::initializer_list<std::pair<std::size_t, float>> places)
    {
        std::array<float, kNumParams> values {};
        for (std::size_t i = 0; i < kNumParams; ++i)
            values[i] = kParameters[i].def;
        for (const auto& [place, unit] : places)
            values[indexOf (fxPlaceParam (place))] = unit;
        return EffectsRack::orderFrom (values);
    };
    CHECK (order ({}) == (EffectsRack::Order { 0, 1, 2, 3, 4, 5, 6, 7, 8 }));
    CHECK (order ({ { 0, 7.0f } }) == (EffectsRack::Order { 7, 1, 2, 3, 4, 5, 6, 8, 0 }));
    CHECK (order ({ { 3, 1.0f }, { 4, 1.0f } }) == (EffectsRack::Order { 0, 1, 2, 5, 6, 7, 8, 3, 4 }));

    // Distortion behind the reverb is not the same as in front of it.
    const auto play = [] (bool reverbFirst)
    {
        Rack r;
        r.set ("dist.on", 1).set ("reverb.on", 1).set ("dist.drive", 24);
        if (reverbFirst)
            r.set ("fx.place.1", 7);
        r.start();
        return r.play (24000, sine (0.01, 0.3));
    };
    const auto a = play (false), b = play (true);
    double difference = 0.0;
    for (std::size_t i = 0; i < 24000; ++i)
        difference += std::pow (a[0][i] - b[0][i], 2.0);
    CHECK (difference > 0.01 * energy (a[0], 0, 24000));
}

MM_TEST ("Effects", "tails outlive the notes and a change of patch; all sound off ends them")
{
    Engine e;
    set (e, "delay.on", 1.0f);
    set (e, "delay.feedback", 80.0f);
    set (e, "delay.mix", 50.0f);
    set (e, "env1.release", 5.0f);
    e.prepare (48000);
    (void) render (e, 24000, 480, { noteOn (0, 60), noteOff (12000, 60) });
    CHECK (e.activeVoices() == 0);
    auto patch = Patch::classic();
    (void) patch.addModule ("lfo");
    (void) e.setPatch (patch);
    const auto after = render (e, 48000, 480, {});
    CHECK (*std::max_element (after.begin(), after.end()) > 0.01f);
    NoteEvent off;
    off.type = NoteEvent::Type::allSoundOff;
    (void) render (e, 480, 480, { off });
    const auto silence = render (e, 48000, 480, {});
    CHECK (*std::max_element (silence.begin(), silence.end()) == 0.0f);
}

MM_TEST ("Effects", "any settings at any sample rate stay finite and bounded")
{
    Random random (77);
    for (int i = 0; i < 60; ++i)
    {
        Rack r (kSampleRates[static_cast<std::size_t> (i) % 6]);
        const auto shuffle = [&]
        {
            for (auto p = indexOf (ParamId::fxSwitch); p <= indexOf (ParamId::stereoSpeed); ++p)
                r.values[p] = fromNormalised (kParameters[p], static_cast<float> (random.unipolar() < 0.2 ? std::round (random.unipolar()) : random.unipolar()));
            r.values[indexOf (ParamId::fxSwitch)] = 1.0f;
        };
        shuffle();
        r.start();
        Audio audio;
        for (auto& side : audio)
            for (int n = 0; n < 40000; ++n)
                side.push_back (random.bipolar());
        for (std::size_t part = 0; part < 4; ++part)
        {
            r.run (audio, part * 10000, (part + 1) * 10000, 1 + static_cast<int> (random.unipolar() * 31.0));
            shuffle();
        }
        CHECK (std::isfinite (energy (audio[0], 0, 40000)) && peak (audio[0]) < 2000.0); // +24 dB in and out are 48 dB
    }
}

MM_TEST ("Limiter", "below the ceiling nothing is touched; above it the sound is turned down, not cut off")
{
    PeakLimiter limiter;
    limiter.prepare (48000);
    const auto run = [&limiter] (double level, double cycles, std::size_t frames)
    {
        std::vector<double> out;
        for (std::size_t i = 0; i < frames; ++i)
        {
            auto l = sine (cycles, level) (i), r = 0.5 * l;
            limiter.process (l, r);
            out.push_back (l);
        }
        return out;
    };
    const auto quiet = run (0.88, 0.01, 4800);
    for (std::size_t i = 0; i < quiet.size(); ++i)
        CHECK (quiet[i] == sine (0.01, 0.88) (i));

    // Four times too loud, from high tones down to 40 Hz: at the ceiling, and still a sine.
    for (const auto bin : { 7.0, 101.0, 1001.0 })
    {
        limiter.reset();
        const auto loud = run (3.5, bin / 8192.0, 32768);
        CHECK (peak (loud) <= PeakLimiter::kCeiling + 1.0e-12);
        const auto s = powerSpectrum (std::vector<double> (loud.end() - 8192, loud.end()));
        double rest  = 0.0;
        for (std::size_t b = 1; b < s.size(); ++b)
            rest += b == static_cast<std::size_t> (bin) ? 0.0 : s[b];
        CHECK (decibels (rest / s[static_cast<std::size_t> (bin)]) < -60.0);
    }

    // It lets go again.
    (void) run (0.1, 0.01, 96000);
    CHECK (limiter.gain() == 1.0);
}

MM_TEST ("Limiter", "sixteen loud notes stay below full scale; without it they are untouched")
{
    std::vector<NoteEvent> notes;
    for (int i = 0; i < 16; ++i)
        notes.push_back (noteOn (i * 50, 36 + 3 * i));
    const auto play = [&notes] (float on)
    {
        Engine e;
        set (e, "voice.mode", 1.0f);
        set (e, "master.level", 0.0f);
        set (e, "master.limiter", on);
        e.prepare (48000);
        const auto a = render (e, 48000, 480, notes);
        float most   = 0.0f;
        for (const auto x : a)
            most = std::max (most, std::abs (x));
        return most;
    };
    CHECK (play (1.0f) < 0.892f && play (0.0f) > 1.2f);
}
