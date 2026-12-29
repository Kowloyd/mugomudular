#include "modules/StageEnvelopeModule.h"

#include "dsp/Envelope.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, StageEnvelopeModule::numInputs> kInputs
        {{ { "gate", "Gate", SignalType::gate }, { "trigger", "Trigger", SignalType::trigger }, { "velocity", "Velocity", SignalType::cv } }};
    constexpr std::array<PortInfo, 1> kOutputs {{ { "out", "Out", SignalType::cv } }};
    constexpr ModuleInfo kInfo { "stages", "Multi-Stage Envelope", kInputs, kOutputs };

    constexpr ParameterSpec time (std::string_view id, float def)
    {
        return { .id = id, .name = id, .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = def, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 };
    }
    constexpr ParameterSpec level (std::string_view id, float def)
    {
        return { .id = id, .name = id, .unit = "%", .min = -100.0f, .max = 100.0f, .def = def, .decimals = 0 };
    }
    constexpr std::array<std::string_view, 2> kSwitch { "Off", "On" };
    constexpr std::array<ParameterSpec, 12> kSpecs
    {{
        time ("time1", 5.0f), level ("level1", 100.0f), time ("time2", 200.0f), level ("level2", 40.0f), time ("time3", 400.0f), level ("level3", 70.0f),
        time ("time4", 100.0f), level ("level4", 30.0f), time ("time5", 500.0f),
        { .id = "loop", .name = "Loop", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSwitch },
        { .id = "curve", .name = "Curve", .unit = "%", .min = -100.0f, .max = 100.0f, .def = 40.0f, .decimals = 0 },
        { .id = "velocity", .name = "Velocity", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 },
    }};
    constexpr std::array<ModuleParameter, 12> kParameterList
    {{
        { .id = "time1", .name = "Time 1", .own = &kSpecs[0] }, { .id = "level1", .name = "Level 1", .own = &kSpecs[1] },
        { .id = "time2", .name = "Time 2", .own = &kSpecs[2] }, { .id = "level2", .name = "Level 2", .own = &kSpecs[3] },
        { .id = "time3", .name = "Time 3", .own = &kSpecs[4] }, { .id = "level3", .name = "Sustain 3", .own = &kSpecs[5] },
        { .id = "time4", .name = "Release 4", .own = &kSpecs[6] }, { .id = "level4", .name = "Level 4", .own = &kSpecs[7] },
        { .id = "time5", .name = "Release 5", .own = &kSpecs[8] }, { .id = "loop", .name = "Loop", .own = &kSpecs[9] },
        { .id = "curve", .name = "Curve", .own = &kSpecs[10] }, { .id = "velocity", .name = "Velocity", .own = &kSpecs[11] },
    }};
}

const ModuleInfo& StageEnvelopeModule::info() const noexcept { return kInfo; }

const ModuleType& StageEnvelopeModule::type() noexcept
{
    static const ModuleType type { "stages", &kInfo, kParameterList,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<StageEnvelopeModule>(); } };
    return type;
}

void StageEnvelopeModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    velocity_.prepare (sampleRate, 0.001);
    holdCoeff_ = -std::expm1 (-1.0 / (0.005 * sampleRate));
    reset();
}

void StageEnvelopeModule::reset() noexcept
{
    stage_ = kIdle;
    level_ = 0.0;
    gateWasOpen_ = false;
    velocity_.snapTo (1.0);
}

void StageEnvelopeModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    curvature_ = static_cast<double> (p[10]) / 100.0 * 6.0;
    if (std::abs (curvature_) < 0.01)
        curvature_ = 0.0;
    scale_ = curvature_ == 0.0 ? 1.0 : 1.0 / (1.0 - std::exp (-curvature_));
    constexpr std::array<std::size_t, kStages> times { 0, 2, 4, 6, 8 };
    for (std::size_t i = 0; i < times.size(); ++i)
    {
        const auto seconds = std::max (Envelope::kShortestSegment, static_cast<double> (p[times[i]]) / 1000.0);
        steps_[i] = 1.0 / std::max (1.0, seconds * sampleRate_);
        decay_[i] = std::exp (-curvature_ * steps_[i]);
    }
    levels_ = { static_cast<double> (p[1]) / 100.0, static_cast<double> (p[3]) / 100.0, static_cast<double> (p[5]) / 100.0, static_cast<double> (p[7]) / 100.0, 0.0 };
    loops_       = p[9] > 0.0f;
    sensitivity_ = static_cast<double> (p[11]) / 100.0;
}

void StageEnvelopeModule::enter (int stage) noexcept
{
    stage_     = stage;
    from_      = level_;
    progress_  = 0.0;
    remaining_ = 1.0;
}

void StageEnvelopeModule::process (const ProcessArgs& args) noexcept
{
    const auto* gate     = args.inputs[gateIn];
    const auto* trigger  = args.inputs[triggerIn];
    const auto* velocity = args.inputs[velocityIn];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const bool open = gate != nullptr && gate[i] >= 0.5;
        if ((trigger != nullptr && trigger[i] > 0.0) || (open && ! gateWasOpen_))
        {
            const auto gain = 1.0 - sensitivity_ * (1.0 - std::clamp (velocity != nullptr ? velocity[i] : 1.0, 0.0, 1.0));
            if (stage_ == kIdle)
                velocity_.snapTo (gain);
            else
                velocity_.setTarget (gain);
            enter (0);
        }
        else if (! open && (gateWasOpen_ || (gate == nullptr && stage_ == kHold)) && stage_ != kIdle && stage_ != 3 && stage_ != 4)
        {
            enter (3);
        }
        gateWasOpen_ = open;

        if (stage_ >= 0 && stage_ < kStages)
        {
            const auto s = static_cast<std::size_t> (stage_);
            progress_ += steps_[s];
            if (progress_ >= 1.0 - 1.0e-9)
            {
                level_ = levels_[s];
                if (stage_ == 2)
                    enter (loops_ ? 0 : kHold);
                else
                    enter (stage_ == 4 ? kIdle : stage_ + 1);
            }
            else
            {
                remaining_ *= decay_[s];
                const auto shape = curvature_ == 0.0 ? progress_ : (1.0 - remaining_) * scale_;
                level_ = from_ + (levels_[s] - from_) * shape;
            }
        }
        else if (stage_ == kHold)
        {
            level_ += holdCoeff_ * (levels_[2] - level_); // follows the knob
        }

        const auto gain = velocity_.next();
        if (args.outputs[0] != nullptr)
            args.outputs[0][i] = stage_ == kIdle ? 0.0 : level_ * gain;
    }
}

} // namespace mm
