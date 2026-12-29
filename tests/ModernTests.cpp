/** What the original instrument did not have: wavefolder, digital oscillator, quantizer and the extended random generator. */

#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "graph/Patch.h"

#include <algorithm>
#include <map>
#include <set>

using namespace mm;
using mmtest::noteOn;
using mmtest::render;
using mmtest::set;

namespace
{
    using Signal = std::vector<double>;

    class Bench
    {
    public:
        Bench (const char* type, std::initializer_list<std::pair<const char*, float>> changes, double rate = 48000.0, int oversampling = 2)
            : type_ (*findModuleType (type)), module_ (type_.create (7))
        {
            ModuleContext context;
            context.oversampling = oversampling;
            std::vector<float> values;
            for (const auto& p : type_.parameters)
                values.push_back (specOf (p).def);
            for (const auto& [id, value] : changes)
                values[*findParameter (type_, id)] = value;
            module_->prepare (rate);
            module_->apply (values, context);
            module_->reset();
        }

        std::vector<Signal> run (std::size_t length, const std::map<std::string, Signal>& in = {})
        {
            const auto& info = *type_.info;
            std::vector<Signal> out (info.outputs.size(), Signal (length));
            for (std::size_t at = 0; at < length; at += static_cast<std::size_t> (kMaxModuleFrames))
            {
                std::vector<const double*> inputs;
                std::vector<double*> outputs;
                for (const auto& port : info.inputs)
                {
                    const auto found = in.find (std::string (port.id));
                    inputs.push_back (found != in.end() ? found->second.data() + at : nullptr);
                }
                for (auto& signal : out)
                    outputs.push_back (signal.data() + at);
                module_->process ({ inputs, outputs, static_cast<int> (std::min (length - at, static_cast<std::size_t> (kMaxModuleFrames))) });
            }
            return out;
        }

    private:
        const ModuleType& type_;
        std::unique_ptr<Module> module_;
    };

    constexpr std::size_t kSpectrum = 16384;

    Signal sine (std::size_t length, std::size_t cycles, double level = 1.0)
    {
        Signal s (length);
        for (std::size_t i = 0; i < length; ++i)
            s[i] = level * std::sin (kTwoPi * static_cast<double> (cycles * i % kSpectrum) / static_cast<double> (kSpectrum));
        return s;
    }

    /** Strongest bin below `limit` that is not a multiple of the fundamental, in dB below the whole signal. */
    double aliases (const Signal& s, std::size_t fundamental, std::size_t limit)
    {
        const auto power = mmtest::powerSpectrum (Signal (s.end() - kSpectrum, s.end()));
        double worst = 0.0, sum = 0.0;
        for (std::size_t bin = 1; bin < power.size(); ++bin)
        {
            sum += power[bin];
            if (bin % fundamental != 0 && bin < limit)
                worst = std::max (worst, power[bin]);
        }
        return 10.0 * std::log10 (worst / sum + 1.0e-30);
    }
}

MM_TEST ("Modern", "wavefolder: more folds make more overtones, without DC, whistling or surprises")
{
    const auto brightness = [] (const Signal& s)
    {
        const auto power = mmtest::powerSpectrum (Signal (s.end() - kSpectrum, s.end()));
        double weighted = 0.0, sum = 0.0;
        for (std::size_t bin = 1; bin < power.size(); ++bin)
        {
            weighted += static_cast<double> (bin) * power[bin];
            sum += power[bin];
        }
        return weighted / sum;
    };
    const auto in = sine (4 * kSpectrum, 101);
    for (const float shape : { 0.0f, 1.0f })
    {
        double before = 0.0;
        for (const float fold : { 0.0f, 40.0f, 70.0f, 100.0f })
        {
            const auto out = Bench ("wavefolder", { { "fold", fold }, { "shape", shape } }).run (in.size(), { { "in", in } })[0];
            CHECK (brightness (out) > before);
            before = brightness (out);
            CHECK (std::abs (*std::max_element (out.begin(), out.end())) < 1.4);
        }
        // Asymmetry adds even overtones, and the voltage it leaves standing is removed.
        const auto skewed = Bench ("wavefolder", { { "fold", 40.0f }, { "shape", shape }, { "symmetry", 50.0f } }).run (in.size(), { { "in", in } })[0];
        const auto power  = mmtest::powerSpectrum (Signal (skewed.end() - kSpectrum, skewed.end()));
        CHECK (power[202] > 1.0e-3);
        CHECK (power[0] < 1.0e-5);
    }
    // 2 kHz folded ten times over, about the worst case: nothing audible below 16 kHz that is not an overtone.
    const auto high = sine (4 * kSpectrum, 701);
    for (const int factor : { 2, 4, 8 })
        CHECK (aliases (Bench ("wavefolder", { { "fold", 100.0f } }, 48000.0, factor).run (high.size(), { { "in", high } })[0], 701, 5500) < -90.0);

    const auto dry = Bench ("wavefolder", { { "fold", 100.0f }, { "mix", 0.0f } }).run (in.size(), { { "in", in } })[0];
    CHECK_NEAR (dry[5000], in[5000], 1.0e-12);
}

MM_TEST ("Modern", "digital oscillator: in tune, equally loud, clean from the lowest to the highest key")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const float table : { 0.0f, 1.0f, 2.0f, 3.0f })
            for (const float position : { 0.0f, 50.0f, 100.0f })
                for (const std::size_t cycles : { std::size_t { 23 }, std::size_t { 401 }, std::size_t { 1399 } })
                {
                    const auto hz  = rate * static_cast<double> (cycles) / static_cast<double> (kSpectrum);
                    const auto out = Bench ("digital", { { "table", table }, { "position", position } }, rate)
                                         .run (2 * kSpectrum, { { "pitch", Signal (2 * kSpectrum, std::log2 (hz / kZeroVoltHz)) } })[0];
                    // Below 0.4 of the sample rate nothing but harmonics.
                    CHECK (aliases (out, cycles, static_cast<std::size_t> (0.4 * kSpectrum)) < -78.0);
                    const auto power = mmtest::powerSpectrum (Signal (out.end() - kSpectrum, out.end()));
                    CHECK (power[cycles] > 0.02);
                    double peak = 0.0;
                    for (const auto x : out)
                        peak = std::max (peak, std::abs (x));
                    CHECK (peak > 0.25 && peak < 2.4); // vowels are thin at the top: their formants stay in proportion
                }

    // Moving through the table and over the whole keyboard makes no steps.
    Signal position (96000), pitch (96000);
    for (std::size_t i = 0; i < position.size(); ++i)
    {
        position[i] = static_cast<double> (i) / 96000.0 - 0.5;
        pitch[i]    = -2.0 + 2.0 * static_cast<double> (i) / 96000.0;
    }
    const auto swept = Bench ("digital", {}).run (96000, { { "position", position }, { "pitch", pitch } })[0];
    double step = 0.0;
    for (std::size_t i = 1; i < swept.size(); ++i)
        step = std::max (step, std::abs (swept[i] - swept[i - 1]));
    CHECK (step < 1.3);
}

MM_TEST ("Modern", "quantizer: every scale and root, steady between two notes, only at triggers if one is patched")
{
    Signal ramp (24000);
    for (std::size_t i = 0; i < ramp.size(); ++i)
        ramp[i] = -2.0 + 4.0 * static_cast<double> (i) / 24000.0;
    const std::vector<std::set<int>> scales { { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 10 },
        { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 }, { 0, 3, 5, 6, 7, 10 }, { 0, 2, 4, 6, 8, 10 }, { 0, 7 }, { 0 } };
    for (std::size_t s = 0; s < scales.size(); ++s)
        for (const int root : { 0, 9 })
        {
            const auto out = Bench ("quantizer", { { "scale", static_cast<float> (s) }, { "root", static_cast<float> (root) } }).run (ramp.size(), { { "in", ramp } });
            std::set<int> heard;
            int triggers = 0, moves = 0;
            for (std::size_t i = 0; i < ramp.size(); ++i)
            {
                const auto semitones = 12.0 * out[0][i];
                CHECK_NEAR (semitones, std::round (semitones), 1.0e-9);
                heard.insert (((static_cast<int> (std::round (semitones)) - root) % 12 + 12) % 12);
                triggers += out[1][i] > 0.0 ? 1 : 0;
                moves += i > 0 && out[0][i] != out[0][i - 1] ? 1 : 0;
            }
            CHECK (heard == scales[s]);
            CHECK (triggers == moves && moves > 0);
        }

    Signal noisy (4800);
    for (std::size_t i = 0; i < noisy.size(); ++i)
        noisy[i] = (0.5 + (i % 2 == 0 ? 0.04 : -0.04)) / 12.0;
    const auto steady = Bench ("quantizer", { { "scale", 0.0f } }).run (noisy.size(), { { "in", noisy } });
    CHECK (std::count_if (steady[1].begin(), steady[1].end(), [] (double t) { return t > 0.0; }) == 0);

    Signal ticks (24000, 0.0);
    ticks[6000] = ticks[18000] = 1.0;
    const auto held = Bench ("quantizer", { { "scale", 11.0f }, { "transpose", 12.0f } }).run (ramp.size(), { { "in", ramp }, { "trigger", ticks } });
    CHECK (held[0][5999] == held[0][0] && held[0][6000] == 0.0 && held[0][17999] == 0.0 && held[0][18000] == 2.0);
}

MM_TEST ("Modern", "random generator: distribution, chance, and a loop that repeats or renews itself")
{
    const auto drawn = [] (std::initializer_list<std::pair<const char*, float>> changes, std::size_t count)
    {
        const auto out = Bench ("random", changes).run (count * 10, { { "trigger", [count]
        {
            Signal t (count * 10, 0.0);
            for (std::size_t i = 0; i < count; ++i)
                t[i * 10] = 1.0;
            return t;
        }() } });
        std::pair<Signal, std::size_t> result { {}, static_cast<std::size_t> (std::count (out[2].begin(), out[2].end(), 1.0)) };
        for (std::size_t i = 0; i < count; ++i)
            result.first.push_back (out[0][i * 10 + 5]);
        return result;
    };
    const auto size = [] (const Signal& s)
    {
        double sum = 0.0;
        for (const auto x : s)
            sum += std::abs (x);
        return sum / static_cast<double> (s.size());
    };
    CHECK_NEAR (size (drawn ({}, 4000).first), 0.5, 0.02);
    CHECK_NEAR (size (drawn ({ { "spread", 1.0f } }, 4000).first), 1.0 / 3.0, 0.02);
    CHECK_NEAR (size (drawn ({ { "spread", 2.0f } }, 4000).first), 2.0 / 3.0, 0.02);
    CHECK_NEAR (static_cast<double> (drawn ({ { "chance", 25.0f } }, 4000).second), 1000.0, 90.0);

    const auto loop = drawn ({ { "loop", 5.0f } }, 100).first;
    const auto changing = drawn ({ { "loop", 5.0f }, { "renewal", 20.0f } }, 1000).first;
    int same = 0, kept = 0;
    for (std::size_t i = 5; i < 100; ++i)
        same += loop[i] == loop[i - 5] ? 1 : 0;
    for (std::size_t i = 5; i < 1000; ++i)
        kept += changing[i] == changing[i - 5] ? 1 : 0;
    CHECK (same == 95 && loop[0] != loop[1]);
    CHECK_NEAR (kept, 796, 50);
}

MM_TEST ("Modern", "in a patch: sixteen voices, any block size, nothing allocated")
{
    Patch patch = Patch::classic();
    for (const char* type : { "digital", "wavefolder", "quantizer", "random" })
        CHECK (patch.addModule (type) != nullptr);
    const auto plug = [&patch] (const char* from, const char* out, const char* to, const char* in, float gain = 1.0f) { patch.cables.push_back ({ { from, out }, { to, in }, gain }); };
    const auto id = [&patch] (const char* type)
    {
        for (const auto& m : patch.modules)
            if (m.type == type)
                return m.id;
        return std::string();
    };
    const auto digital = id ("digital"), folder = id ("wavefolder"), quantizer = id ("quantizer"), random = id ("random");
    plug ("keyboard", "pitch", digital.c_str(), "pitch");
    plug (random.c_str(), "smooth", quantizer.c_str(), "in");
    plug (quantizer.c_str(), "out", digital.c_str(), "tune");
    plug (random.c_str(), "smooth", digital.c_str(), "position", 0.5f);
    plug (digital.c_str(), "out", folder.c_str(), "in");
    plug (folder.c_str(), "out", "amp", "in", 0.5f);
    CHECK (validate (patch).empty());

    const auto play = [&patch] (int block, int* allocations)
    {
        Engine engine;
        engine.parameters().set (ParamId::voiceMode, 1.0f);
        CHECK (engine.setPatch (patch).empty());
        engine.prepare (48000.0);
        std::vector<NoteEvent> events;
        for (int n = 0; n < 16; ++n)
            events.push_back (noteOn (n * 100, 36 + 3 * n));
        (void) render (engine, 512, 512, {});
        const mmtest::AllocationCounter counter;
        std::vector<float> left (static_cast<std::size_t> (block)), all;
        all.reserve (24000);
        const auto before = counter.count();
        for (int at = 0; at < 24000; at += block)
        {
            float* out[] { left.data() };
            std::array<NoteEvent, 16> now;
            std::size_t count = 0;
            for (auto e : events)
                if (e.offset >= at && e.offset < at + block)
                {
                    e.offset -= at;
                    now[count++] = e;
                }
            engine.process (out, 1, std::min (block, 24000 - at), std::span<const NoteEvent> (now.data(), count));
            for (int i = 0; i < std::min (block, 24000 - at); ++i)
                all.push_back (left[static_cast<std::size_t> (i)]);
        }
        *allocations = counter.count() - before;
        CHECK (engine.faultCount() == 0);
        return all;
    };
    int first = 0, second = 0;
    const auto a = play (512, &first), b = play (37, &second);
    CHECK (a == b);
    CHECK (first == 0 && second == 0);
    CHECK (*std::max_element (a.begin(), a.end()) > 0.05f);
}
