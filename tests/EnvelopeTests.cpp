#include "TestFramework.h"
#include "TestSupport.h"
#include "base/Math.h"
#include "dsp/Envelope.h"
#include "modules/VcaModule.h"

using namespace mm;

namespace
{
    /** Samples until the predicate holds, or a large number. */
    template <typename Predicate>
    int samplesUntil (Envelope& e, Predicate&& done)
    {
        for (int i = 1; i < 10'000'000; ++i)
            if (done (e.next()))
                return i;
        return 1 << 30;
    }
}

MM_TEST ("Envelope", "segment times are exact at every sample rate and for every curve")
{
    for (const auto rate : mmtest::kSampleRates)
        for (const auto curve : { Envelope::Curve::exponential, Envelope::Curve::linear, Envelope::Curve::logarithmic })
        {
            Envelope e;
            e.set ({ .attack = 0.050, .decay = 0.200, .sustain = 0.4, .release = 0.300, .curve = curve });
            e.prepare (rate);
            e.noteOn (1.0, false);
            CHECK_NEAR (samplesUntil (e, [] (double v) { return v >= 1.0; }) / rate, 0.050, 2.0 / rate);
            CHECK_NEAR (samplesUntil (e, [] (double v) { return v <= 0.4; }) / rate, 0.200, 2.0 / rate);
            for (int i = 0; i < 1000; ++i)
                CHECK_NEAR (e.next(), 0.4, 1e-12);
            e.noteOff();
            CHECK_NEAR (samplesUntil (e, [] (double v) { return v == 0.0; }) / rate, 0.300, 2.0 / rate);
            CHECK (e.isIdle());
        }
}

MM_TEST ("Envelope", "curves bend the right way and never overshoot")
{
    const auto halfway = [] (Envelope::Curve curve)
    {
        Envelope e;
        e.set ({ .attack = 0.1, .decay = 0.1, .sustain = 0.0, .release = 0.1, .curve = curve });
        e.prepare (48000.0);
        e.noteOn (1.0, false);
        double at = 0.0;
        for (int i = 0; i < 4800 + 2400; ++i)
        {
            at = e.next();
            CHECK (at >= 0.0 && at <= 1.0);
        }
        return at;
    };
    CHECK (halfway (Envelope::Curve::exponential) < 0.15);
    CHECK_NEAR (halfway (Envelope::Curve::linear), 0.5, 0.001);
    CHECK (halfway (Envelope::Curve::logarithmic) > 0.7);
}

MM_TEST ("Envelope", "early release starts from the current level without a jump")
{
    Envelope e;
    e.set ({ .attack = 0.1, .release = 0.05 });
    e.prepare (48000.0);
    e.noteOn (1.0, false);
    double last = 0.0;
    for (int i = 0; i < 1000; ++i)
        last = e.next();
    e.noteOff();
    CHECK_NEAR (e.next(), last, 0.003);
}

MM_TEST ("Envelope", "trigger modes: multi restarts, single ignores legato, reset passes through zero")
{
    const auto lowestAfterSecondKey = [] (Envelope::Trigger trigger, double& highest)
    {
        Envelope e;
        e.set ({ .attack = 0.01, .decay = 0.01, .sustain = 0.5, .release = 0.1, .trigger = trigger });
        e.prepare (48000.0);
        e.noteOn (1.0, false);
        for (int i = 0; i < 4800; ++i)
            (void) e.next();
        e.noteOn (1.0, true);
        double lowest = 1.0;
        highest = 0.0;
        for (int i = 0; i < 4800; ++i)
        {
            const auto v = e.next();
            lowest  = std::min (lowest, v);
            highest = std::max (highest, v);
        }
        return lowest;
    };
    double highest = 0.0;
    CHECK_NEAR (lowestAfterSecondKey (Envelope::Trigger::multi, highest), 0.5, 1e-6);
    CHECK (highest == 1.0);
    CHECK_NEAR (lowestAfterSecondKey (Envelope::Trigger::single, highest), 0.5, 1e-6);
    CHECK_NEAR (highest, 0.5, 1e-6);
    CHECK (lowestAfterSecondKey (Envelope::Trigger::reset, highest) == 0.0);
    CHECK (highest == 1.0);
}

MM_TEST ("Envelope", "AR holds at full level; loop repeats while held and stops on release")
{
    Envelope ar;
    ar.set ({ .attack = 0.01, .decay = 0.01, .sustain = 0.1, .release = 0.01, .type = Envelope::Type::ar });
    ar.prepare (48000.0);
    ar.noteOn (1.0, false);
    for (int i = 0; i < 4800; ++i)
        (void) ar.next();
    CHECK_NEAR (ar.next(), 1.0, 1e-12);

    Envelope loop;
    loop.set ({ .attack = 0.01, .decay = 0.01, .sustain = 0.0, .release = 0.01, .type = Envelope::Type::loop });
    loop.prepare (48000.0);
    loop.noteOn (1.0, false);
    int peaks = 0;
    for (int i = 0; i < 48000; ++i)
        peaks += loop.next() >= 1.0 ? 1 : 0;
    CHECK_NEAR (peaks, 50, 1);
    loop.noteOff();
    for (int i = 0; i < 500; ++i)
        (void) loop.next();
    CHECK (loop.isIdle() && loop.next() == 0.0);
}

MM_TEST ("Envelope", "velocity sensitivity scales the output")
{
    const auto levelAt = [] (double sensitivity, double velocity)
    {
        Envelope e;
        e.set ({ .attack = 0.001, .sustain = 1.0, .velocitySensitivity = sensitivity });
        e.prepare (48000.0);
        e.noteOn (velocity, false);
        for (int i = 0; i < 20000; ++i)
            (void) e.next();
        return e.next();
    };
    CHECK_NEAR (levelAt (0.0, 0.1), 1.0, 1e-9);
    CHECK_NEAR (levelAt (1.0, 0.25), 0.25, 1e-9);
    CHECK_NEAR (levelAt (0.5, 0.0), 0.5, 1e-9);
}

MM_TEST ("Envelope", "VCA: unity at 1 V, silence at 0 V, linear and exponential between")
{
    const auto gainAt = [] (VcaModule::Response response, double control, const double* modulation = nullptr)
    {
        VcaModule vca;
        vca.set (response, 1.0);
        vca.prepare (48000.0);
        const double in = 1.0;
        double out = 9.0;
        const std::array<const double*, VcaModule::numInputs> inputs { &in, &control, modulation };
        const std::array<double*, VcaModule::numOutputs> outputs { &out };
        vca.process ({ inputs, outputs, 1 });
        return out;
    };
    for (const auto r : { VcaModule::Response::linear, VcaModule::Response::exponential })
    {
        CHECK (gainAt (r, 0.0) == 0.0);
        CHECK (gainAt (r, -1.0) == 0.0);
        CHECK_NEAR (gainAt (r, 1.0), 1.0, 1e-12);
    }
    CHECK_NEAR (gainAt (VcaModule::Response::linear, 0.5), 0.5, 1e-12);
    CHECK (gainAt (VcaModule::Response::exponential, 0.5) < 0.1);
    const double modulation = -2.0;
    CHECK (gainAt (VcaModule::Response::linear, 1.0, &modulation) == 0.0);
}
