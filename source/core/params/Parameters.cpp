#include "params/Parameters.h"

namespace mm
{

namespace
{
    constexpr std::array<std::string_view, 5> kWaveforms { "Sawtooth", "Square", "Triangle", "Pulse", "Sine" };
    constexpr std::array<std::string_view, 6> kRanges { "LO", "32'", "16'", "8'", "4'", "2'" };
    constexpr std::array<std::string_view, 2> kSwitch { "Off", "On" };
    constexpr std::array<std::string_view, 3> kSyncModes { "Off", "Hard", "Soft" };
    constexpr std::array<std::string_view, 2> kNoiseTypes { "White", "Pink" };
    constexpr std::array<std::string_view, 4> kRoutings { "All to Filter", "VCO 4 to Amp", "Noise to Amp", "VCO 4 + Noise to Amp" };
    constexpr std::array<std::string_view, 4> kFilterModes { "904A LP", "904B HP", "904C BP", "904C BR" };
    constexpr std::array<std::string_view, 5> kMultiModes { "Off", "Low Pass 12", "Band Pass", "Notch", "High Pass 12" };
    constexpr std::array<std::string_view, 2> kResponses { "Linear", "Exponential" };
    constexpr std::array<std::string_view, 3> kEnvTypes { "ADSR", "AR", "Loop" };
    constexpr std::array<std::string_view, 3> kTriggers { "Multi", "Single", "Reset" };
    constexpr std::array<std::string_view, 3> kCurves { "Exponential", "Linear", "Logarithmic" };
    constexpr std::array<std::string_view, 4> kFactors { "1x", "2x", "4x", "8x" };

    constexpr std::array<std::string_view, 2> kVoiceModes { "Mono", "Poly" };
    constexpr std::array<std::string_view, 4> kAllocations { "Round Robin", "Oldest", "Lowest Prio", "Highest Prio" };
    constexpr std::array<std::string_view, 3> kPriorities { "Last", "Lowest", "Highest" };
    constexpr std::array<std::string_view, 2> kGlideTypes { "Glide", "Portamento" };
    constexpr std::array<std::string_view, 2> kGlideModes { "Always", "Legato" };

    // The order must follow ParamId; tests/ParameterTests.cpp checks it.
    constexpr ParameterTable kTable
    {{
        // VCO 1
        { .id = "vco1.waveform", .name = "VCO 1 Waveform", .unit = "", .min = 0.0f, .max = 4.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kWaveforms },
        { .id = "vco1.range", .name = "VCO 1 Range", .unit = "", .min = 0.0f, .max = 5.0f, .def = 3.0f, .scale = ParamScale::choice, .choices = kRanges },
        { .id = "vco1.semitone", .name = "VCO 1 Semitone", .unit = "st", .min = -12.0f, .max = 12.0f, .def = 0.0f, .scale = ParamScale::integer },
        { .id = "vco1.fine", .name = "VCO 1 Fine Tune", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "vco1.pulsewidth", .name = "VCO 1 Pulse Width", .unit = "%", .min = 3.0f, .max = 97.0f, .def = 25.0f, .decimals = 1 },
        { .id = "vco1.level", .name = "VCO 1 Level", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "vco1.phase", .name = "VCO 1 Reset Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco1.keyboard", .name = "VCO 1 Keyboard", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "vco1.fmexp", .name = "VCO 1 Exponential FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco1.fmlin", .name = "VCO 1 Linear FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco1.pwmenv", .name = "VCO 1 PWM from Envelope 3", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco1.pwmosc", .name = "VCO 1 PWM from Modulator", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco1.pitchenv", .name = "VCO 1 Pitch from Envelope 3", .unit = "st", .min = -48.0f, .max = 48.0f, .def = 0.0f, .decimals = 1 },
        // VCO 2
        { .id = "vco2.waveform", .name = "VCO 2 Waveform", .unit = "", .min = 0.0f, .max = 4.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kWaveforms },
        { .id = "vco2.range", .name = "VCO 2 Range", .unit = "", .min = 0.0f, .max = 5.0f, .def = 3.0f, .scale = ParamScale::choice, .choices = kRanges },
        { .id = "vco2.semitone", .name = "VCO 2 Semitone", .unit = "st", .min = -12.0f, .max = 12.0f, .def = 0.0f, .scale = ParamScale::integer },
        { .id = "vco2.fine", .name = "VCO 2 Fine Tune", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 5.0f, .decimals = 1 },
        { .id = "vco2.pulsewidth", .name = "VCO 2 Pulse Width", .unit = "%", .min = 3.0f, .max = 97.0f, .def = 25.0f, .decimals = 1 },
        { .id = "vco2.level", .name = "VCO 2 Level", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 60.0f, .decimals = 0 },
        { .id = "vco2.phase", .name = "VCO 2 Reset Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco2.keyboard", .name = "VCO 2 Keyboard", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "vco2.fmexp", .name = "VCO 2 Exponential FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco2.fmlin", .name = "VCO 2 Linear FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco2.pwmenv", .name = "VCO 2 PWM from Envelope 3", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco2.pwmosc", .name = "VCO 2 PWM from Modulator", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco2.pitchenv", .name = "VCO 2 Pitch from Envelope 3", .unit = "st", .min = -48.0f, .max = 48.0f, .def = 0.0f, .decimals = 1 },
        // VCO 3
        { .id = "vco3.waveform", .name = "VCO 3 Waveform", .unit = "", .min = 0.0f, .max = 4.0f, .def = 2.0f, .scale = ParamScale::choice, .choices = kWaveforms },
        { .id = "vco3.range", .name = "VCO 3 Range", .unit = "", .min = 0.0f, .max = 5.0f, .def = 3.0f, .scale = ParamScale::choice, .choices = kRanges },
        { .id = "vco3.semitone", .name = "VCO 3 Semitone", .unit = "st", .min = -12.0f, .max = 12.0f, .def = 0.0f, .scale = ParamScale::integer },
        { .id = "vco3.fine", .name = "VCO 3 Fine Tune", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = -4.0f, .decimals = 1 },
        { .id = "vco3.pulsewidth", .name = "VCO 3 Pulse Width", .unit = "%", .min = 3.0f, .max = 97.0f, .def = 25.0f, .decimals = 1 },
        { .id = "vco3.level", .name = "VCO 3 Level", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco3.phase", .name = "VCO 3 Reset Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco3.keyboard", .name = "VCO 3 Keyboard", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "vco3.fmexp", .name = "VCO 3 Exponential FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco3.fmlin", .name = "VCO 3 Linear FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco3.pwmenv", .name = "VCO 3 PWM from Envelope 3", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco3.pwmosc", .name = "VCO 3 PWM from Modulator", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco3.pitchenv", .name = "VCO 3 Pitch from Envelope 3", .unit = "st", .min = -48.0f, .max = 48.0f, .def = 0.0f, .decimals = 1 },
        // VCO 4
        { .id = "vco4.waveform", .name = "VCO 4 Waveform", .unit = "", .min = 0.0f, .max = 4.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kWaveforms },
        { .id = "vco4.range", .name = "VCO 4 Range", .unit = "", .min = 0.0f, .max = 5.0f, .def = 2.0f, .scale = ParamScale::choice, .choices = kRanges },
        { .id = "vco4.semitone", .name = "VCO 4 Semitone", .unit = "st", .min = -12.0f, .max = 12.0f, .def = 0.0f, .scale = ParamScale::integer },
        { .id = "vco4.fine", .name = "VCO 4 Fine Tune", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "vco4.pulsewidth", .name = "VCO 4 Pulse Width", .unit = "%", .min = 3.0f, .max = 97.0f, .def = 25.0f, .decimals = 1 },
        { .id = "vco4.level", .name = "VCO 4 Level", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco4.phase", .name = "VCO 4 Reset Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco4.keyboard", .name = "VCO 4 Keyboard", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "vco4.fmexp", .name = "VCO 4 Exponential FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco4.fmlin", .name = "VCO 4 Linear FM", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco4.pwmenv", .name = "VCO 4 PWM from Envelope 3", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco4.pwmosc", .name = "VCO 4 PWM from Modulator", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "vco4.pitchenv", .name = "VCO 4 Pitch from Envelope 3", .unit = "st", .min = -48.0f, .max = 48.0f, .def = 0.0f, .decimals = 1 },
        // Sync
        { .id = "vco1.sync", .name = "VCO 1 Sync to VCO 3", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSyncModes },
        { .id = "vco2.sync", .name = "VCO 2 Sync to VCO 1", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSyncModes },
        { .id = "vco3.sync", .name = "VCO 3 Sync to VCO 4", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSyncModes },
        // Noise and mixer
        { .id = "noise.type", .name = "Noise Type", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kNoiseTypes },
        { .id = "noise.lowpass", .name = "Noise Low Pass", .unit = "Hz", .min = 20.0f, .max = 20000.0f, .def = 20000.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "noise.highpass", .name = "Noise High Pass", .unit = "Hz", .min = 20.0f, .max = 20000.0f, .def = 20.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "noise.level", .name = "Noise Level", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "mixer.ring", .name = "Ring Modulation VCO 1 x 2", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "mixer.external", .name = "External Input", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "mixer.feedback", .name = "Feedback", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "mixer.saturation", .name = "Mixer Saturation", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "mixer.routing", .name = "Mixer Routing", .unit = "", .min = 0.0f, .max = 3.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kRoutings },
        // 904 filter section
        { .id = "filter.mode", .name = "Filter Mode", .unit = "", .min = 0.0f, .max = 3.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kFilterModes },
        { .id = "filter.cutoff", .name = "Filter Cutoff", .unit = "Hz", .min = 8.0f, .max = 20000.0f, .def = 700.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "filter.width", .name = "Filter Bandwidth", .unit = "oct", .min = 0.0f, .max = 8.0f, .def = 2.0f, .decimals = 2 },
        { .id = "filter.resonance", .name = "Filter Resonance", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 25.0f, .decimals = 0 },
        { .id = "filter.drive", .name = "Filter Drive", .unit = "dB", .min = -12.0f, .max = 30.0f, .def = 0.0f, .decimals = 1 },
        { .id = "filter.bass", .name = "Filter Bass Compensation", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "filter.track", .name = "Filter Key Tracking", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 33.0f, .decimals = 0 },
        { .id = "filter.env", .name = "Filter Envelope 2 Amount", .unit = "oct", .min = -8.0f, .max = 8.0f, .def = 3.0f, .decimals = 2 },
        { .id = "filter.fmosc", .name = "Filter FM from VCO 3", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "filter.fmnoise", .name = "Filter FM from Noise", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "filter.gain", .name = "Filter Output Gain", .unit = "dB", .min = -24.0f, .max = 12.0f, .def = 0.0f, .decimals = 1 },
        // Multimode filter
        { .id = "multi.mode", .name = "Multimode Type", .unit = "", .min = 0.0f, .max = 4.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kMultiModes },
        { .id = "multi.cutoff", .name = "Multimode Cutoff", .unit = "Hz", .min = 16.0f, .max = 20000.0f, .def = 1200.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "multi.resonance", .name = "Multimode Resonance", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 20.0f, .decimals = 0 },
        { .id = "multi.track", .name = "Multimode Key Tracking", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "multi.env", .name = "Multimode Envelope 4 Amount", .unit = "oct", .min = -8.0f, .max = 8.0f, .def = 0.0f, .decimals = 2 },
        // 914 fixed filter bank
        { .id = "bank.on", .name = "Filter Bank", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "bank.mix", .name = "Filter Bank Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "bank.low", .name = "Bank Low", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.125", .name = "Bank 125 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.175", .name = "Bank 175 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.250", .name = "Bank 250 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.350", .name = "Bank 350 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.500", .name = "Bank 500 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.700", .name = "Bank 700 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.1000", .name = "Bank 1000 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.1400", .name = "Bank 1400 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.2000", .name = "Bank 2000 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.2800", .name = "Bank 2800 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.4000", .name = "Bank 4000 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.5600", .name = "Bank 5600 Hz", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "bank.high", .name = "Bank High", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        // Amplifier
        { .id = "amp.response", .name = "Amplifier Response", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kResponses },
        { .id = "amp.modulation", .name = "Amplitude Modulation from VCO 3", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        // Envelope 1
        { .id = "env1.attack", .name = "Envelope 1 Attack", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 3.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env1.decay", .name = "Envelope 1 Decay", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 400.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env1.sustain", .name = "Envelope 1 Sustain", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 80.0f, .decimals = 0 },
        { .id = "env1.release", .name = "Envelope 1 Release", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 150.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env1.velocity", .name = "Envelope 1 Velocity", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 30.0f, .decimals = 0 },
        { .id = "env1.type", .name = "Envelope 1 Type", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kEnvTypes },
        { .id = "env1.trigger", .name = "Envelope 1 Trigger", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kTriggers },
        { .id = "env1.curve", .name = "Envelope 1 Curve", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kCurves },
        // Envelope 2
        { .id = "env2.attack", .name = "Envelope 2 Attack", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 5.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env2.decay", .name = "Envelope 2 Decay", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 500.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env2.sustain", .name = "Envelope 2 Sustain", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 20.0f, .decimals = 0 },
        { .id = "env2.release", .name = "Envelope 2 Release", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 250.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env2.velocity", .name = "Envelope 2 Velocity", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 30.0f, .decimals = 0 },
        { .id = "env2.type", .name = "Envelope 2 Type", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kEnvTypes },
        { .id = "env2.trigger", .name = "Envelope 2 Trigger", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kTriggers },
        { .id = "env2.curve", .name = "Envelope 2 Curve", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kCurves },
        // Envelope 3
        { .id = "env3.attack", .name = "Envelope 3 Attack", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 5.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env3.decay", .name = "Envelope 3 Decay", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 300.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env3.sustain", .name = "Envelope 3 Sustain", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "env3.release", .name = "Envelope 3 Release", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 200.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env3.velocity", .name = "Envelope 3 Velocity", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "env3.type", .name = "Envelope 3 Type", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kEnvTypes },
        { .id = "env3.trigger", .name = "Envelope 3 Trigger", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kTriggers },
        { .id = "env3.curve", .name = "Envelope 3 Curve", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kCurves },
        // Envelope 4
        { .id = "env4.attack", .name = "Envelope 4 Attack", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 5.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env4.decay", .name = "Envelope 4 Decay", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 500.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env4.sustain", .name = "Envelope 4 Sustain", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "env4.release", .name = "Envelope 4 Release", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 200.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 },
        { .id = "env4.velocity", .name = "Envelope 4 Velocity", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "env4.type", .name = "Envelope 4 Type", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kEnvTypes },
        { .id = "env4.trigger", .name = "Envelope 4 Trigger", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kTriggers },
        { .id = "env4.curve", .name = "Envelope 4 Curve", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kCurves },
        // Performance and global
        { .id = "voice.mode", .name = "Voice Mode", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kVoiceModes },
        { .id = "poly.voices", .name = "Polyphony", .unit = "", .min = 1.0f, .max = 16.0f, .def = 16.0f, .scale = ParamScale::integer },
        { .id = "poly.allocation", .name = "Voice Allocation", .unit = "", .min = 0.0f, .max = 3.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kAllocations },
        { .id = "mono.priority", .name = "Mono Note Priority", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kPriorities },
        { .id = "unison.voices", .name = "Unison Voices", .unit = "", .min = 1.0f, .max = 8.0f, .def = 1.0f, .scale = ParamScale::integer },
        { .id = "unison.detune", .name = "Unison Detune", .unit = "ct", .min = 0.0f, .max = 100.0f, .def = 12.0f, .decimals = 1 },
        { .id = "unison.spread", .name = "Unison Spread", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "glide.time", .name = "Glide", .unit = "ms", .min = 0.0f, .max = 5000.0f, .def = 0.0f, .scale = ParamScale::power, .curve = 3.0f, .decimals = 0 },
        { .id = "glide.type", .name = "Glide Type", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kGlideTypes },
        { .id = "glide.mode", .name = "Glide Mode", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kGlideModes },
        { .id = "bend.range", .name = "Pitch Bend Range", .unit = "st", .min = 0.0f, .max = 24.0f, .def = 2.0f, .scale = ParamScale::integer },
        { .id = "wheel.vibrato", .name = "Mod Wheel to Vibrato", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "wheel.cutoff", .name = "Mod Wheel to Cutoff", .unit = "oct", .min = -6.0f, .max = 6.0f, .def = 0.0f },
        { .id = "pressure.vibrato", .name = "Pressure to Vibrato", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "pressure.cutoff", .name = "Pressure to Cutoff", .unit = "oct", .min = -6.0f, .max = 6.0f, .def = 0.0f },
        { .id = "timbre.cutoff", .name = "Timbre to Cutoff", .unit = "oct", .min = -6.0f, .max = 6.0f, .def = 0.0f },
        { .id = "mpe.on", .name = "MPE", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "mpe.range", .name = "MPE Bend Range", .unit = "st", .min = 1.0f, .max = 96.0f, .def = 48.0f, .scale = ParamScale::integer },
        { .id = "key.reset", .name = "Oscillator Key Reset", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "analog.amount", .name = "Analog Character", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 25.0f, .decimals = 0 },
        { .id = "analog.jitter", .name = "Oscillator Jitter", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "quality.oversampling", .name = "Oversampling", .unit = "", .min = 0.0f, .max = 3.0f, .def = 1.0f, .scale = ParamScale::choice, .automatable = false, .choices = kFactors },
        { .id = "master.tune", .name = "Master Tune", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "master.level", .name = "Master Level", .unit = "dB", .min = -60.0f, .max = 6.0f, .def = -12.0f, .decimals = 1 },
        // Patch controls
        { .id = "control.1", .name = "Patch Control 1", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.2", .name = "Patch Control 2", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.3", .name = "Patch Control 3", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.4", .name = "Patch Control 4", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.5", .name = "Patch Control 5", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.6", .name = "Patch Control 6", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.7", .name = "Patch Control 7", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.8", .name = "Patch Control 8", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.9", .name = "Patch Control 9", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.10", .name = "Patch Control 10", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.11", .name = "Patch Control 11", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.12", .name = "Patch Control 12", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.13", .name = "Patch Control 13", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.14", .name = "Patch Control 14", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.15", .name = "Patch Control 15", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.16", .name = "Patch Control 16", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.17", .name = "Patch Control 17", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.18", .name = "Patch Control 18", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.19", .name = "Patch Control 19", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.20", .name = "Patch Control 20", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.21", .name = "Patch Control 21", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.22", .name = "Patch Control 22", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.23", .name = "Patch Control 23", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.24", .name = "Patch Control 24", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.25", .name = "Patch Control 25", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.26", .name = "Patch Control 26", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.27", .name = "Patch Control 27", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.28", .name = "Patch Control 28", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.29", .name = "Patch Control 29", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.30", .name = "Patch Control 30", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.31", .name = "Patch Control 31", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.32", .name = "Patch Control 32", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.33", .name = "Patch Control 33", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.34", .name = "Patch Control 34", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.35", .name = "Patch Control 35", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.36", .name = "Patch Control 36", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.37", .name = "Patch Control 37", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.38", .name = "Patch Control 38", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.39", .name = "Patch Control 39", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.40", .name = "Patch Control 40", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.41", .name = "Patch Control 41", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.42", .name = "Patch Control 42", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.43", .name = "Patch Control 43", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.44", .name = "Patch Control 44", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.45", .name = "Patch Control 45", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.46", .name = "Patch Control 46", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.47", .name = "Patch Control 47", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.48", .name = "Patch Control 48", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.49", .name = "Patch Control 49", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.50", .name = "Patch Control 50", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.51", .name = "Patch Control 51", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.52", .name = "Patch Control 52", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.53", .name = "Patch Control 53", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.54", .name = "Patch Control 54", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.55", .name = "Patch Control 55", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.56", .name = "Patch Control 56", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.57", .name = "Patch Control 57", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.58", .name = "Patch Control 58", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.59", .name = "Patch Control 59", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.60", .name = "Patch Control 60", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.61", .name = "Patch Control 61", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.62", .name = "Patch Control 62", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.63", .name = "Patch Control 63", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "control.64", .name = "Patch Control 64", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
    }};

    constexpr bool tableIsValid() noexcept
    {
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            const auto& p = kTable[i];

            if (p.id.empty() || p.name.empty() || ! (p.min < p.max) || p.def < p.min || p.def > p.max)
                return false;
            if (p.scale == ParamScale::power && ! (p.curve > 0.0f))
                return false;
            if (p.scale == ParamScale::logarithmic && ! (p.min > 0.0f))
                return false;
            if (p.scale == ParamScale::choice && p.choices.size() != static_cast<std::size_t> (p.max) + 1)
                return false;
            for (std::size_t j = i + 1; j < kNumParams; ++j)
                if (p.id == kTable[j].id)
                    return false;
        }
        return true;
    }

    static_assert (tableIsValid(), "Parameter table: duplicate ID, bad range, default or choice list");
}

constinit const ParameterTable kParameters = kTable;

std::optional<ParamId> findParameter (std::string_view id) noexcept
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (kParameters[i].id == id)
            return static_cast<ParamId> (i);
    return std::nullopt;
}

} // namespace mm
