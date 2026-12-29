#include "params/Parameters.h"

#include "dsp/NoteLength.h"

#include <cstdint>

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

    constexpr std::array<std::string_view, 7> kLfoWaves { "Sine", "Triangle", "Saw", "Reverse Saw", "Square", "Random", "Sample & Hold" };
    constexpr std::array<std::string_view, 3> kLfoModes { "Free", "Key", "One Shot" };
    constexpr std::array<std::string_view, 2> kPolarities { "Bipolar", "Unipolar" };
    constexpr auto kLfoSync = []
    {
        std::array<std::string_view, kNoteLengthNames.size() + 1> names { "Off" };
        for (std::size_t i = 0; i < kNoteLengthNames.size(); ++i)
            names[i + 1] = kNoteLengthNames[i];
        return names;
    }();
    constexpr std::array<std::string_view, kNumMatrixSources + 1> kMatrixSources
        { "Off", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Envelope 1", "Envelope 2", "Envelope 3", "Envelope 4", "Velocity", "Mod Wheel",
          "Pressure", "Pitch Bend", "Timbre", "Expression", "Key", "Note Random", "Noise", "Sequencer A", "Sequencer B" };
    constexpr std::array<std::string_view, kNumMatrixDestinations + 1> kMatrixDestinations
        { "Off", "Pitch", "VCO 1 Pitch", "VCO 2 Pitch", "VCO 3 Pitch", "VCO 4 Pitch", "Pulse Width", "Cutoff", "Resonance", "Drive",
          "Multi Cutoff", "Level", "Pan", "LFO 1 Rate", "LFO 2 Rate", "LFO 3 Rate", "LFO 4 Rate" };
    constexpr std::array<std::string_view, 3> kMatrixScales { "Full", "Quarter", "Fine" };
    constexpr std::array<std::string_view, 4> kMatrixPolarities { "Normal", "To Unipolar", "To Bipolar", "Inverted" };
    constexpr std::array<std::string_view, 4> kMatrixCurves { "Linear", "Exponential", "Logarithmic", "S-Curve" };

    constexpr std::array<std::string_view, 3> kSeqModes { "Off", "Run", "Key" };
    constexpr std::array<std::string_view, 8> kPatternNames { "A", "B", "C", "D", "E", "F", "G", "H" };
    constexpr std::array<std::string_view, 6> kArpModes { "Up", "Down", "Up/Down", "Random", "As Played", "Chord" };
    constexpr std::array<std::string_view, 3> kClockSources { "Auto", "Internal", "MIDI Clock" };

    constexpr std::array<std::string_view, kNumEffects> kEffects { "Saturation", "Distortion", "Bitcrusher", "Phaser", "Flanger", "Chorus", "Delay", "Reverb", "Stereo" };
    constexpr std::array<std::string_view, 3> kSaturations { "Analog", "Tape", "Transformer" };
    constexpr std::array<std::string_view, 4> kDistortions { "Soft Clip", "Hard Clip", "Tube", "Transistor" };
    constexpr std::array<std::string_view, 3> kPhaserStages { "4", "8", "12" };
    constexpr std::array<std::string_view, 3> kDelays { "Stereo", "Ping Pong", "Tape" };
    constexpr std::array<std::string_view, 4> kReverbs { "Room", "Hall", "Plate", "Shimmer" };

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
        { .id = "filter.drive", .name = "Filter Drive", .unit = "dB", .min = -12.0f, .max = 30.0f, .def = -6.0f, .decimals = 1 },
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
        // Sequencer, arpeggiator and clock
        { .id = "seq.mode", .name = "Sequencer", .unit = "", .min = 0.0f, .max = static_cast<float> (kSeqModes.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kSeqModes },
        { .id = "seq.notes", .name = "Sequencer Notes", .unit = "", .min = 0.0f, .max = static_cast<float> (kSwitch.size() - 1), .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "seq.rate", .name = "Sequencer Rate", .unit = "", .min = 0.0f, .max = static_cast<float> (kNoteLengthNames.size() - 1), .def = 6.0f, .scale = ParamScale::choice, .choices = kNoteLengthNames },
        { .id = "seq.swing", .name = "Sequencer Swing", .unit = "%", .min = 50.0f, .max = 75.0f, .def = 50.0f, .decimals = 0 },
        { .id = "seq.root", .name = "Sequencer Root", .unit = "", .min = 0.0f, .max = 127.0f, .def = 48.0f, .scale = ParamScale::integer },
        { .id = "seq.glide", .name = "Sequencer Glide", .unit = "ms", .min = 0.0f, .max = 1000.0f, .def = 60.0f, .scale = ParamScale::power, .curve = 2.0f, .decimals = 0 },
        { .id = "seq.pattern", .name = "Sequencer Pattern", .unit = "", .min = 0.0f, .max = static_cast<float> (kPatternNames.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kPatternNames },
        { .id = "seq.chain", .name = "Sequencer Chain", .unit = "", .min = 0.0f, .max = static_cast<float> (kSwitch.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "seq.cutoff", .name = "Sequencer to Cutoff", .unit = "oct", .min = -8.0f, .max = 8.0f, .def = 4.0f },
        { .id = "arp.on", .name = "Arpeggiator", .unit = "", .min = 0.0f, .max = static_cast<float> (kSwitch.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "arp.mode", .name = "Arpeggiator Mode", .unit = "", .min = 0.0f, .max = static_cast<float> (kArpModes.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kArpModes },
        { .id = "arp.octaves", .name = "Arpeggiator Octaves", .unit = "", .min = 1.0f, .max = 4.0f, .def = 1.0f, .scale = ParamScale::integer },
        { .id = "arp.rate", .name = "Arpeggiator Rate", .unit = "", .min = 0.0f, .max = static_cast<float> (kNoteLengthNames.size() - 1), .def = 6.0f, .scale = ParamScale::choice, .choices = kNoteLengthNames },
        { .id = "arp.swing", .name = "Arpeggiator Swing", .unit = "%", .min = 50.0f, .max = 75.0f, .def = 50.0f, .decimals = 0 },
        { .id = "arp.gate", .name = "Arpeggiator Gate", .unit = "%", .min = 1.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "arp.hold", .name = "Arpeggiator Hold", .unit = "", .min = 0.0f, .max = static_cast<float> (kSwitch.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "arp.retrigger", .name = "Arpeggiator Retrigger", .unit = "", .min = 0.0f, .max = static_cast<float> (kSwitch.size() - 1), .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "midi.output", .name = "MIDI Output", .unit = "", .min = 0.0f, .max = static_cast<float> (kSwitch.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "clock.source", .name = "Clock Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kClockSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kClockSources },
        { .id = "clock.tempo", .name = "Tempo", .unit = "BPM", .min = 20.0f, .max = 300.0f, .def = 120.0f, .decimals = 1 },
        { .id = "master.tune", .name = "Master Tune", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "master.level", .name = "Master Level", .unit = "dB", .min = -60.0f, .max = 6.0f, .def = -12.0f, .decimals = 1 },
        // LFO 1
        { .id = "lfo1.wave", .name = "LFO 1 Wave", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoWaves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoWaves },
        { .id = "lfo1.rate", .name = "LFO 1 Rate", .unit = "Hz", .min = 0.01f, .max = 50.0f, .def = 5.0f, .scale = ParamScale::logarithmic },
        { .id = "lfo1.sync", .name = "LFO 1 Sync", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoSync.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoSync },
        { .id = "lfo1.phase", .name = "LFO 1 Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "lfo1.mode", .name = "LFO 1 Mode", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoModes.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoModes },
        { .id = "lfo1.fade", .name = "LFO 1 Fade In", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 0.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 0 },
        { .id = "lfo1.depth", .name = "LFO 1 Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "lfo1.polarity", .name = "LFO 1 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kPolarities },
        // LFO 2
        { .id = "lfo2.wave", .name = "LFO 2 Wave", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoWaves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoWaves },
        { .id = "lfo2.rate", .name = "LFO 2 Rate", .unit = "Hz", .min = 0.01f, .max = 50.0f, .def = 1.0f, .scale = ParamScale::logarithmic },
        { .id = "lfo2.sync", .name = "LFO 2 Sync", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoSync.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoSync },
        { .id = "lfo2.phase", .name = "LFO 2 Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "lfo2.mode", .name = "LFO 2 Mode", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoModes.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoModes },
        { .id = "lfo2.fade", .name = "LFO 2 Fade In", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 0.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 0 },
        { .id = "lfo2.depth", .name = "LFO 2 Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "lfo2.polarity", .name = "LFO 2 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kPolarities },
        // LFO 3
        { .id = "lfo3.wave", .name = "LFO 3 Wave", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoWaves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoWaves },
        { .id = "lfo3.rate", .name = "LFO 3 Rate", .unit = "Hz", .min = 0.01f, .max = 50.0f, .def = 0.3f, .scale = ParamScale::logarithmic },
        { .id = "lfo3.sync", .name = "LFO 3 Sync", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoSync.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoSync },
        { .id = "lfo3.phase", .name = "LFO 3 Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "lfo3.mode", .name = "LFO 3 Mode", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoModes.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoModes },
        { .id = "lfo3.fade", .name = "LFO 3 Fade In", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 0.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 0 },
        { .id = "lfo3.depth", .name = "LFO 3 Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "lfo3.polarity", .name = "LFO 3 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kPolarities },
        // LFO 4
        { .id = "lfo4.wave", .name = "LFO 4 Wave", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoWaves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoWaves },
        { .id = "lfo4.rate", .name = "LFO 4 Rate", .unit = "Hz", .min = 0.01f, .max = 50.0f, .def = 0.1f, .scale = ParamScale::logarithmic },
        { .id = "lfo4.sync", .name = "LFO 4 Sync", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoSync.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoSync },
        { .id = "lfo4.phase", .name = "LFO 4 Phase", .unit = "deg", .min = 0.0f, .max = 360.0f, .def = 0.0f, .decimals = 0 },
        { .id = "lfo4.mode", .name = "LFO 4 Mode", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoModes.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoModes },
        { .id = "lfo4.fade", .name = "LFO 4 Fade In", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 0.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 0 },
        { .id = "lfo4.depth", .name = "LFO 4 Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "lfo4.polarity", .name = "LFO 4 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kPolarities },
        // Matrix slot 1
        { .id = "matrix.1.source", .name = "Matrix 1 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.1.target", .name = "Matrix 1 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.1.amount", .name = "Matrix 1 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.1.scale", .name = "Matrix 1 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.1.polarity", .name = "Matrix 1 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.1.curve", .name = "Matrix 1 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 2
        { .id = "matrix.2.source", .name = "Matrix 2 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.2.target", .name = "Matrix 2 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.2.amount", .name = "Matrix 2 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.2.scale", .name = "Matrix 2 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.2.polarity", .name = "Matrix 2 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.2.curve", .name = "Matrix 2 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 3
        { .id = "matrix.3.source", .name = "Matrix 3 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.3.target", .name = "Matrix 3 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.3.amount", .name = "Matrix 3 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.3.scale", .name = "Matrix 3 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.3.polarity", .name = "Matrix 3 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.3.curve", .name = "Matrix 3 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 4
        { .id = "matrix.4.source", .name = "Matrix 4 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.4.target", .name = "Matrix 4 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.4.amount", .name = "Matrix 4 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.4.scale", .name = "Matrix 4 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.4.polarity", .name = "Matrix 4 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.4.curve", .name = "Matrix 4 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 5
        { .id = "matrix.5.source", .name = "Matrix 5 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.5.target", .name = "Matrix 5 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.5.amount", .name = "Matrix 5 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.5.scale", .name = "Matrix 5 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.5.polarity", .name = "Matrix 5 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.5.curve", .name = "Matrix 5 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 6
        { .id = "matrix.6.source", .name = "Matrix 6 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.6.target", .name = "Matrix 6 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.6.amount", .name = "Matrix 6 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.6.scale", .name = "Matrix 6 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.6.polarity", .name = "Matrix 6 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.6.curve", .name = "Matrix 6 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 7
        { .id = "matrix.7.source", .name = "Matrix 7 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.7.target", .name = "Matrix 7 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.7.amount", .name = "Matrix 7 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.7.scale", .name = "Matrix 7 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.7.polarity", .name = "Matrix 7 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.7.curve", .name = "Matrix 7 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 8
        { .id = "matrix.8.source", .name = "Matrix 8 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.8.target", .name = "Matrix 8 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.8.amount", .name = "Matrix 8 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.8.scale", .name = "Matrix 8 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.8.polarity", .name = "Matrix 8 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.8.curve", .name = "Matrix 8 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 9
        { .id = "matrix.9.source", .name = "Matrix 9 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.9.target", .name = "Matrix 9 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.9.amount", .name = "Matrix 9 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.9.scale", .name = "Matrix 9 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.9.polarity", .name = "Matrix 9 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.9.curve", .name = "Matrix 9 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 10
        { .id = "matrix.10.source", .name = "Matrix 10 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.10.target", .name = "Matrix 10 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.10.amount", .name = "Matrix 10 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.10.scale", .name = "Matrix 10 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.10.polarity", .name = "Matrix 10 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.10.curve", .name = "Matrix 10 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 11
        { .id = "matrix.11.source", .name = "Matrix 11 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.11.target", .name = "Matrix 11 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.11.amount", .name = "Matrix 11 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.11.scale", .name = "Matrix 11 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.11.polarity", .name = "Matrix 11 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.11.curve", .name = "Matrix 11 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 12
        { .id = "matrix.12.source", .name = "Matrix 12 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.12.target", .name = "Matrix 12 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.12.amount", .name = "Matrix 12 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.12.scale", .name = "Matrix 12 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.12.polarity", .name = "Matrix 12 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.12.curve", .name = "Matrix 12 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 13
        { .id = "matrix.13.source", .name = "Matrix 13 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.13.target", .name = "Matrix 13 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.13.amount", .name = "Matrix 13 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.13.scale", .name = "Matrix 13 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.13.polarity", .name = "Matrix 13 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.13.curve", .name = "Matrix 13 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 14
        { .id = "matrix.14.source", .name = "Matrix 14 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.14.target", .name = "Matrix 14 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.14.amount", .name = "Matrix 14 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.14.scale", .name = "Matrix 14 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.14.polarity", .name = "Matrix 14 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.14.curve", .name = "Matrix 14 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 15
        { .id = "matrix.15.source", .name = "Matrix 15 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.15.target", .name = "Matrix 15 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.15.amount", .name = "Matrix 15 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.15.scale", .name = "Matrix 15 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.15.polarity", .name = "Matrix 15 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.15.curve", .name = "Matrix 15 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
        // Matrix slot 16
        { .id = "matrix.16.source", .name = "Matrix 16 Source", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixSources.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixSources },
        { .id = "matrix.16.target", .name = "Matrix 16 Destination", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixDestinations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixDestinations },
        { .id = "matrix.16.amount", .name = "Matrix 16 Amount", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 },
        { .id = "matrix.16.scale", .name = "Matrix 16 Scale", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixScales.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixScales },
        { .id = "matrix.16.polarity", .name = "Matrix 16 Polarity", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixPolarities.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixPolarities },
        { .id = "matrix.16.curve", .name = "Matrix 16 Curve", .unit = "", .min = 0.0f, .max = static_cast<float> (kMatrixCurves.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kMatrixCurves },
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
        // Macros
        { .id = "macro.1", .name = "Macro 1", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.2", .name = "Macro 2", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.3", .name = "Macro 3", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.4", .name = "Macro 4", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.5", .name = "Macro 5", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.6", .name = "Macro 6", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.7", .name = "Macro 7", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "macro.8", .name = "Macro 8", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        // Effects
        { .id = "fx.on", .name = "Effects", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "fx.input", .name = "Effects Input", .unit = "dB", .min = -24.0f, .max = 24.0f, .def = 0.0f, .decimals = 1 },
        { .id = "fx.output", .name = "Effects Output", .unit = "dB", .min = -24.0f, .max = 24.0f, .def = 0.0f, .decimals = 1 },
        { .id = "fx.mix", .name = "Effects Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "fx.place.1", .name = "Effects Place 1", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.2", .name = "Effects Place 2", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 1.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.3", .name = "Effects Place 3", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 2.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.4", .name = "Effects Place 4", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 3.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.5", .name = "Effects Place 5", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 4.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.6", .name = "Effects Place 6", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 5.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.7", .name = "Effects Place 7", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 6.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.8", .name = "Effects Place 8", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 7.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "fx.place.9", .name = "Effects Place 9", .unit = "", .min = 0.0f, .max = static_cast<float> (kEffects.size() - 1), .def = 8.0f, .scale = ParamScale::choice, .choices = kEffects },
        { .id = "sat.on", .name = "Saturation", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "sat.type", .name = "Saturation Type", .unit = "", .min = 0.0f, .max = static_cast<float> (kSaturations.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kSaturations },
        { .id = "sat.drive", .name = "Saturation Drive", .unit = "dB", .min = 0.0f, .max = 30.0f, .def = 9.0f, .decimals = 1 },
        { .id = "sat.output", .name = "Saturation Output", .unit = "dB", .min = -24.0f, .max = 12.0f, .def = 0.0f, .decimals = 1 },
        { .id = "sat.mix", .name = "Saturation Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "dist.on", .name = "Distortion", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "dist.type", .name = "Distortion Type", .unit = "", .min = 0.0f, .max = static_cast<float> (kDistortions.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kDistortions },
        { .id = "dist.drive", .name = "Distortion Drive", .unit = "dB", .min = 0.0f, .max = 48.0f, .def = 18.0f, .decimals = 1 },
        { .id = "dist.tone", .name = "Distortion Tone", .unit = "Hz", .min = 300.0f, .max = 20000.0f, .def = 8000.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "dist.output", .name = "Distortion Output", .unit = "dB", .min = -24.0f, .max = 12.0f, .def = 0.0f, .decimals = 1 },
        { .id = "dist.mix", .name = "Distortion Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "crush.on", .name = "Bitcrusher", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "crush.bits", .name = "Bitcrusher Bits", .unit = "", .min = 1.0f, .max = 24.0f, .def = 8.0f, .decimals = 1 },
        { .id = "crush.rate", .name = "Bitcrusher Sample Rate", .unit = "Hz", .min = 200.0f, .max = 48000.0f, .def = 12000.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "crush.mix", .name = "Bitcrusher Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 },
        { .id = "phaser.on", .name = "Phaser", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "phaser.stages", .name = "Phaser Stages", .unit = "", .min = 0.0f, .max = static_cast<float> (kPhaserStages.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kPhaserStages },
        { .id = "phaser.rate", .name = "Phaser Rate", .unit = "Hz", .min = 0.01f, .max = 10.0f, .def = 0.4f, .scale = ParamScale::logarithmic },
        { .id = "phaser.depth", .name = "Phaser Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 70.0f, .decimals = 0 },
        { .id = "phaser.centre", .name = "Phaser Centre", .unit = "Hz", .min = 80.0f, .max = 8000.0f, .def = 800.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "phaser.feedback", .name = "Phaser Feedback", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 40.0f, .decimals = 0 },
        { .id = "phaser.spread", .name = "Phaser Spread", .unit = "deg", .min = 0.0f, .max = 180.0f, .def = 90.0f, .decimals = 0 },
        { .id = "phaser.mix", .name = "Phaser Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "flanger.on", .name = "Flanger", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "flanger.rate", .name = "Flanger Rate", .unit = "Hz", .min = 0.01f, .max = 10.0f, .def = 0.2f, .scale = ParamScale::logarithmic },
        { .id = "flanger.depth", .name = "Flanger Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 80.0f, .decimals = 0 },
        { .id = "flanger.delay", .name = "Flanger Delay", .unit = "ms", .min = 0.2f, .max = 20.0f, .def = 6.0f, .scale = ParamScale::logarithmic },
        { .id = "flanger.feedback", .name = "Flanger Feedback", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "flanger.spread", .name = "Flanger Spread", .unit = "deg", .min = 0.0f, .max = 180.0f, .def = 60.0f, .decimals = 0 },
        { .id = "flanger.mix", .name = "Flanger Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "chorus.on", .name = "Chorus", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "chorus.rate", .name = "Chorus Rate", .unit = "Hz", .min = 0.02f, .max = 10.0f, .def = 0.6f, .scale = ParamScale::logarithmic },
        { .id = "chorus.depth", .name = "Chorus Depth", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "chorus.delay", .name = "Chorus Delay", .unit = "ms", .min = 2.0f, .max = 50.0f, .def = 14.0f, .scale = ParamScale::logarithmic, .decimals = 1 },
        { .id = "chorus.mix", .name = "Chorus Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "delay.on", .name = "Delay", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "delay.type", .name = "Delay Type", .unit = "", .min = 0.0f, .max = static_cast<float> (kDelays.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kDelays },
        { .id = "delay.sync", .name = "Delay Sync", .unit = "", .min = 0.0f, .max = static_cast<float> (kLfoSync.size() - 1), .def = 0.0f, .scale = ParamScale::choice, .choices = kLfoSync },
        { .id = "delay.time", .name = "Delay Time", .unit = "ms", .min = 1.0f, .max = 2000.0f, .def = 375.0f, .scale = ParamScale::power, .curve = 3.0f, .decimals = 0 },
        { .id = "delay.offset", .name = "Delay Right Offset", .unit = "%", .min = -50.0f, .max = 50.0f, .def = 0.0f, .decimals = 1 },
        { .id = "delay.feedback", .name = "Delay Feedback", .unit = "%", .min = 0.0f, .max = 110.0f, .def = 40.0f, .decimals = 0 },
        { .id = "delay.lowcut", .name = "Delay Low Cut", .unit = "Hz", .min = 20.0f, .max = 2000.0f, .def = 120.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "delay.highcut", .name = "Delay High Cut", .unit = "Hz", .min = 500.0f, .max = 20000.0f, .def = 7000.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "delay.mix", .name = "Delay Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 25.0f, .decimals = 0 },
        { .id = "reverb.on", .name = "Reverb", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "reverb.type", .name = "Reverb Type", .unit = "", .min = 0.0f, .max = static_cast<float> (kReverbs.size() - 1), .def = 1.0f, .scale = ParamScale::choice, .choices = kReverbs },
        { .id = "reverb.decay", .name = "Reverb Decay", .unit = "s", .min = 0.1f, .max = 30.0f, .def = 2.2f, .scale = ParamScale::logarithmic },
        { .id = "reverb.size", .name = "Reverb Size", .unit = "%", .min = 30.0f, .max = 160.0f, .def = 100.0f, .decimals = 0 },
        { .id = "reverb.predelay", .name = "Reverb Pre-Delay", .unit = "ms", .min = 0.0f, .max = 200.0f, .def = 15.0f, .scale = ParamScale::power, .curve = 2.0f, .decimals = 0 },
        { .id = "reverb.damping", .name = "Reverb Damping", .unit = "Hz", .min = 500.0f, .max = 20000.0f, .def = 6500.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "reverb.lowcut", .name = "Reverb Low Cut", .unit = "Hz", .min = 20.0f, .max = 1000.0f, .def = 120.0f, .scale = ParamScale::logarithmic, .decimals = 0 },
        { .id = "reverb.shimmer", .name = "Reverb Shimmer", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 50.0f, .decimals = 0 },
        { .id = "reverb.mix", .name = "Reverb Mix", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 25.0f, .decimals = 0 },
        { .id = "stereo.on", .name = "Stereo Field", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "stereo.width", .name = "Stereo Width", .unit = "%", .min = 0.0f, .max = 200.0f, .def = 100.0f, .decimals = 0 },
        { .id = "stereo.pan", .name = "Stereo Pan", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
        { .id = "stereo.rotation", .name = "Stereo Rotation", .unit = "deg", .min = -180.0f, .max = 180.0f, .def = 0.0f, .decimals = 0 },
        { .id = "stereo.speed", .name = "Stereo Rotation Speed", .unit = "Hz", .min = 0.0f, .max = 10.0f, .def = 0.0f, .scale = ParamScale::power, .curve = 3.0f, .decimals = 2 },
        { .id = "master.limiter", .name = "Output Limiter", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kSwitch },
    }};

    constexpr bool tableIsValid() noexcept
    {
        // Comparing every pair of names would exceed what compilers will evaluate, so compare numbers made from them.
        // Two different names with the same number would only fail this check, not slip through it.
        std::array<std::uint64_t, kNumParams> hashes {};
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            hashes[i] = 14695981039346656037u;
            for (const auto c : kTable[i].id)
                hashes[i] = (hashes[i] ^ static_cast<std::uint64_t> (c)) * 1099511628211u;
        }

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
                if (hashes[i] == hashes[j])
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
