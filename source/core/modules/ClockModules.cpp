#include "modules/ClockModules.h"

#include "dsp/NoteLength.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm
{

namespace
{
    template <typename ModuleClass>
    std::unique_ptr<Module> make (std::uint64_t) { return std::make_unique<ModuleClass>(); }

    constexpr std::array<PortInfo, 1> kClockInputs {{ { "reset", "Reset", SignalType::trigger } }};
    constexpr std::array<PortInfo, ClockModule::numOutputs> kClockOutputs
        {{ { "out", "Trigger", SignalType::trigger }, { "gate", "Gate", SignalType::gate } }};
    constexpr ModuleInfo kClockInfo { "clock", "Clock", kClockInputs, kClockOutputs };
    constexpr std::array<std::string_view, 2> kSources { "Host", "Own" };
    constexpr ParameterSpec kSource { .id = "source", .name = "Tempo From", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSources };
    constexpr ParameterSpec kTempo { .id = "tempo", .name = "Own Tempo", .unit = "BPM", .min = 20.0f, .max = 300.0f, .def = 120.0f, .decimals = 1 };
    constexpr ParameterSpec kLength { .id = "length", .name = "Length", .unit = "", .min = 0.0f, .max = static_cast<float> (kNoteLengthNames.size() - 1), .def = 6.0f, .scale = ParamScale::choice, .choices = kNoteLengthNames };
    constexpr ParameterSpec kWidth { .id = "width", .name = "Gate", .unit = "%", .min = 1.0f, .max = 99.0f, .def = 50.0f, .decimals = 0 };
    constexpr std::array<ModuleParameter, 4> kClockParameters
        {{ { .id = "source", .name = "Tempo From", .own = &kSource }, { .id = "tempo", .name = "Own Tempo", .own = &kTempo },
           { .id = "length", .name = "Length", .own = &kLength }, { .id = "width", .name = "Gate", .own = &kWidth } }};

    constexpr std::array<PortInfo, ClockDividerModule::numInputs> kDividerInputs
        {{ { "clock", "Clock", SignalType::trigger }, { "reset", "Reset", SignalType::trigger } }};
    constexpr std::array<PortInfo, ClockDividerModule::kOutputs> kDividerOutputs
        {{ { "out", "/ N", SignalType::trigger }, { "out2", "/ 2N", SignalType::trigger },
           { "out4", "/ 4N", SignalType::trigger }, { "out8", "/ 8N", SignalType::trigger } }};
    constexpr ModuleInfo kDividerInfo { "divider", "Clock Divider", kDividerInputs, kDividerOutputs };
    constexpr ParameterSpec kDivide { .id = "divide", .name = "Divide", .unit = "", .min = 1.0f, .max = 32.0f, .def = 2.0f, .scale = ParamScale::integer };
    constexpr std::array<ModuleParameter, 1> kDividerParameters {{ { .id = "divide", .name = "Divide", .own = &kDivide } }};

    constexpr std::array<PortInfo, 1> kMultiplierInputs {{ { "clock", "Clock", SignalType::trigger } }};
    constexpr std::array<PortInfo, 1> kMultiplierOutputs {{ { "out", "x N", SignalType::trigger } }};
    constexpr ModuleInfo kMultiplierInfo { "multiplier", "Clock Multiplier", kMultiplierInputs, kMultiplierOutputs };
    constexpr ParameterSpec kMultiply { .id = "multiply", .name = "Multiply", .unit = "", .min = 1.0f, .max = 16.0f, .def = 2.0f, .scale = ParamScale::integer };
    constexpr std::array<ModuleParameter, 1> kMultiplierParameters {{ { .id = "multiply", .name = "Multiply", .own = &kMultiply } }};
}

const ModuleInfo& ClockModule::info() const noexcept           { return kClockInfo; }
const ModuleInfo& ClockDividerModule::info() const noexcept    { return kDividerInfo; }
const ModuleInfo& ClockMultiplierModule::info() const noexcept { return kMultiplierInfo; }

const ModuleType& ClockModule::type() noexcept
{
    static const ModuleType type { "clock", &kClockInfo, kClockParameters, make<ClockModule> };
    return type;
}

const ModuleType& ClockDividerModule::type() noexcept
{
    static const ModuleType type { "divider", &kDividerInfo, kDividerParameters, make<ClockDividerModule> };
    return type;
}

const ModuleType& ClockMultiplierModule::type() noexcept
{
    static const ModuleType type { "multiplier", &kMultiplierInfo, kMultiplierParameters, make<ClockMultiplierModule> };
    return type;
}

void ClockModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    const auto tempo = p[0] > 0.0f ? static_cast<double> (p[1]) : context.tempo;
    hz_    = noteLengthHz (static_cast<std::size_t> (p[2]), tempo);
    width_ = static_cast<double> (p[3]) / 100.0;
    beats_ = p[0] > 0.0f ? 0.0 : kNoteLengthBeats[static_cast<std::size_t> (p[2])]; // its own tempo has no place in the song
}

void ClockModule::followSong (double beat) noexcept
{
    if (beats_ <= 0.0)
        return;
    const auto wanted = beat / beats_ - std::floor (beat / beats_);
    const auto error  = std::abs (wanted - phase_);
    if (std::min (error, 1.0 - error) > 1.0e-4)
    {
        starts_ = wanted < 1.0e-6;
        phase_  = wanted;
    }
}

void ClockModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        if (args.inputs[0] != nullptr && args.inputs[0][i] > 0.0)
            reset();
        if (args.outputs[triggerOut] != nullptr)
            args.outputs[triggerOut][i] = starts_ ? 1.0 : 0.0;
        if (args.outputs[gateOut] != nullptr)
            args.outputs[gateOut][i] = phase_ < width_ ? 1.0 : 0.0;
        phase_ += hz_ / sampleRate_;
        starts_ = phase_ >= 1.0;
        if (starts_)
            phase_ -= 1.0;
    }
}

void ClockDividerModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        if (args.inputs[resetIn] != nullptr && args.inputs[resetIn][i] > 0.0)
            count_ = 0;
        const bool ticks = args.inputs[clockIn] != nullptr && args.inputs[clockIn][i] > 0.0;
        for (std::size_t o = 0; o < kOutputs; ++o)
            if (args.outputs[o] != nullptr)
                args.outputs[o][i] = ticks && count_ % (divide_ << o) == 0 ? 1.0 : 0.0;
        if (ticks)
            count_ = (count_ + 1) % (divide_ * 8);
    }
}

void ClockMultiplierModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        bool out = false;
        if (args.inputs[0] != nullptr && args.inputs[0][i] > 0.0)
        {
            interval_  = running_ ? sinceLast_ : 0;
            running_   = true;
            sinceLast_ = 0;
            sent_      = 1;
            out        = true;
        }
        else if (interval_ > 0 && sent_ < multiply_ && sinceLast_ * multiply_ >= interval_ * sent_)
        {
            ++sent_;
            out = true;
        }
        if (sinceLast_ < std::numeric_limits<std::int32_t>::max())
            ++sinceLast_;
        if (args.outputs[0] != nullptr)
            args.outputs[0][i] = out ? 1.0 : 0.0;
    }
}

} // namespace mm
