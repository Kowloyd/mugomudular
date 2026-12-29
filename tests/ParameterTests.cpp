#include "TestFramework.h"
#include "params/Parameters.h"

#include <limits>

using namespace mm;

MM_TEST ("Parameters", "normalised mapping round-trips over the whole range")
{
    for (const auto& spec : kParameters)
    {
        CHECK_NEAR (fromNormalised (spec, 0.0f), spec.min, 1e-6);
        CHECK_NEAR (fromNormalised (spec, 1.0f), spec.max, 1e-3);

        for (int i = 0; i <= 200; ++i)
        {
            const auto plain = sanitise (spec, spec.min + (spec.max - spec.min) * static_cast<float> (i) / 200.0f);
            CHECK_NEAR (fromNormalised (spec, toNormalised (spec, plain)), plain, 2e-5 * (spec.max - spec.min));
        }
    }
}

MM_TEST ("Parameters", "text round-trips, including choices")
{
    for (const auto& spec : kParameters)
    {
        const auto tolerance = 0.51 * std::pow (10.0, -spec.decimals);
        for (int i = 0; i <= 50; ++i)
        {
            const auto plain = fromNormalised (spec, static_cast<float> (i) / 50.0f);
            CHECK_NEAR (fromText (spec, toText (spec, plain)), plain, spec.isStepped() ? 0.0 : tolerance);
        }
    }
    CHECK (toText (specFor (ParamId::masterLevel), -12.0f) == "-12.0 dB");
    CHECK (fromText (specFor (ParamId::vco1Waveform), "  triangle ") == 2.0f);
    CHECK (fromText (specFor (ParamId::vco1Range), "16'") == 1.0f);
    CHECK (fromText (specFor (ParamId::masterLevel), "rubbish") == -12.0f);
}

MM_TEST ("Parameters", "store rejects out-of-range and NaN input")
{
    ParameterStore store;
    store.set (ParamId::masterLevel, 1000.0f);
    CHECK (store.get (ParamId::masterLevel) == 6.0f);
    store.set (ParamId::masterLevel, std::numeric_limits<float>::quiet_NaN());
    CHECK (store.get (ParamId::masterLevel) == -12.0f);
    store.set (ParamId::vco1Waveform, 1.6f);
    CHECK (store.get (ParamId::vco1Waveform) == 2.0f);
}

MM_TEST ("Parameters", "persistent IDs are unchanged since release 1")
{
    // Renaming any of these breaks saved projects. Append new IDs; never edit this list.
    for (const auto* id : { "vco1.waveform", "vco1.range", "vco1.semitone", "vco1.fine", "vco1.pulsewidth",
                            "vco1.level", "glide.time", "bend.range", "master.tune", "master.level" })
        CHECK (findParameter (id).has_value());
}
