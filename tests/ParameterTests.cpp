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
            CHECK_NEAR (fromNormalised (spec, toNormalised (spec, plain)), plain, 3e-5 * (spec.max - spec.min));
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
    CHECK (fromText (specFor (vcoParam (0, VcoParam::waveform)), "  triangle ") == 2.0f);
    CHECK (fromText (specFor (vcoParam (0, VcoParam::range)), "16'") == 2.0f);
    CHECK (fromText (specFor (ParamId::masterLevel), "rubbish") == -12.0f);
}

MM_TEST ("Parameters", "store rejects out-of-range and NaN input")
{
    ParameterStore store;
    store.set (ParamId::masterLevel, 1000.0f);
    CHECK (store.get (ParamId::masterLevel) == 6.0f);
    store.set (ParamId::masterLevel, std::numeric_limits<float>::quiet_NaN());
    CHECK (store.get (ParamId::masterLevel) == -12.0f);
    store.set (vcoParam (0, VcoParam::waveform), 1.6f);
    CHECK (store.get (vcoParam (0, VcoParam::waveform)) == 2.0f);
}

MM_TEST ("Parameters", "persistent IDs are unchanged since their release")
{
    // Renaming any of these breaks saved projects. Append new IDs; never edit this list.
    for (const auto* id : {
            "vco1.waveform", "vco1.range", "vco1.semitone", "vco1.fine", "vco1.pulsewidth", "vco1.level",
            "vco1.phase", "vco1.keyboard", "vco1.fmexp", "vco1.fmlin", "vco1.pwmenv", "vco1.pwmosc",
            "vco1.pitchenv", "vco2.waveform", "vco2.range", "vco2.semitone", "vco2.fine", "vco2.pulsewidth",
            "vco2.level", "vco2.phase", "vco2.keyboard", "vco2.fmexp", "vco2.fmlin", "vco2.pwmenv",
            "vco2.pwmosc", "vco2.pitchenv", "vco3.waveform", "vco3.range", "vco3.semitone", "vco3.fine",
            "vco3.pulsewidth", "vco3.level", "vco3.phase", "vco3.keyboard", "vco3.fmexp", "vco3.fmlin",
            "vco3.pwmenv", "vco3.pwmosc", "vco3.pitchenv", "vco4.waveform", "vco4.range", "vco4.semitone",
            "vco4.fine", "vco4.pulsewidth", "vco4.level", "vco4.phase", "vco4.keyboard", "vco4.fmexp",
            "vco4.fmlin", "vco4.pwmenv", "vco4.pwmosc", "vco4.pitchenv", "vco1.sync", "vco2.sync",
            "vco3.sync", "noise.type", "noise.lowpass", "noise.highpass", "noise.level", "mixer.ring",
            "mixer.external", "mixer.feedback", "mixer.saturation", "mixer.routing", "filter.mode", "filter.cutoff",
            "filter.width", "filter.resonance", "filter.drive", "filter.bass", "filter.track", "filter.env",
            "filter.fmosc", "filter.fmnoise", "filter.gain", "multi.mode", "multi.cutoff", "multi.resonance",
            "multi.track", "multi.env", "bank.on", "bank.mix", "bank.low", "bank.125",
            "bank.175", "bank.250", "bank.350", "bank.500", "bank.700", "bank.1000",
            "bank.1400", "bank.2000", "bank.2800", "bank.4000", "bank.5600", "bank.high",
            "amp.response", "amp.modulation", "env1.attack", "env1.decay", "env1.sustain", "env1.release",
            "env1.velocity", "env1.type", "env1.trigger", "env1.curve", "env2.attack", "env2.decay",
            "env2.sustain", "env2.release", "env2.velocity", "env2.type", "env2.trigger", "env2.curve",
            "env3.attack", "env3.decay", "env3.sustain", "env3.release", "env3.velocity", "env3.type",
            "env3.trigger", "env3.curve", "env4.attack", "env4.decay", "env4.sustain", "env4.release",
            "env4.velocity", "env4.type", "env4.trigger", "env4.curve", "glide.time", "bend.range",
            "key.reset", "analog.amount", "analog.jitter", "quality.oversampling", "master.tune", "master.level",
            "voice.mode", "poly.voices", "poly.allocation", "mono.priority", "unison.voices", "unison.detune", "unison.spread", "glide.type",
            "glide.mode", "wheel.vibrato", "wheel.cutoff", "pressure.vibrato", "pressure.cutoff", "timbre.cutoff", "mpe.on", "mpe.range",
            "clock.tempo", "lfo1.rate", "lfo4.sync", "matrix.1.target", "matrix.16.scale", "control.1", "control.64" })
        CHECK (findParameter (id).has_value());
}

MM_TEST ("Parameters", "table order follows ParamId")
{
    const auto is = [] (ParamId id, std::string_view text) { CHECK (specFor (id).id == text); };
    is (vcoParam (0, VcoParam::waveform), "vco1.waveform");
    is (vcoParam (2, VcoParam::pwmOsc), "vco3.pwmosc");
    is (ParamId::vcoLast, "vco4.pitchenv");
    is (ParamId::vco3Sync, "vco3.sync");
    is (ParamId::noiseLevel, "noise.level");
    is (ParamId::mixerRouting, "mixer.routing");
    is (ParamId::filterGain, "filter.gain");
    is (ParamId::multiEnv, "multi.env");
    is (ParamId::bankLast, "bank.high");
    is (ParamId::ampModulation, "amp.modulation");
    is (envParam (1, EnvParam::release), "env2.release");
    is (ParamId::envLast, "env4.curve");
    is (ParamId::voiceMode, "voice.mode");
    is (ParamId::unisonSpread, "unison.spread");
    is (ParamId::timbreCutoff, "timbre.cutoff");
    is (ParamId::mpeBendRange, "mpe.range");
    is (ParamId::oversampling, "quality.oversampling");
    is (ParamId::masterLevel, "master.level");
    is (lfoParam (0, LfoParam::wave), "lfo1.wave");
    is (ParamId::lfoLast, "lfo4.polarity");
    is (matrixParam (0, MatrixParam::source), "matrix.1.source");
    is (matrixParam (9, MatrixParam::amount), "matrix.10.amount");
    is (ParamId::matrixLast, "matrix.16.curve");
    is (ParamId::tempo, "clock.tempo");
    is (controlParam (0), "control.1");
    is (ParamId::controlLast, "control.64");
}
