#include "modules/LfoModule.h"

#include "base/Math.h"
#include "dsp/NoteLength.h"

#include <array>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, LfoModule::numInputs> kInputs
    {{
        { "rate",  "Rate",  SignalType::cv }, ///< octaves
        { "reset", "Reset", SignalType::trigger },
        { "depth", "Depth", SignalType::cv }, ///< multiplies the depth by 1 + input
    }};
    constexpr std::array<PortInfo, LfoModule::numOutputs> kOutputs
    {{
        { "out",     "Out",     SignalType::cv },
        { "trigger", "Trigger", SignalType::trigger },
    }};
    constexpr ModuleInfo kInfo { "lfo", "Low Frequency Oscillator", kInputs, kOutputs };

    constexpr std::array<ModuleParameter, kLfoParams> kParameterList
    {{
        { "wave",     "Wave",     lfoParam (0, LfoParam::wave) },
        { "rate",     "Rate",     lfoParam (0, LfoParam::rate) },
        { "sync",     "Sync",     lfoParam (0, LfoParam::sync) },
        { "phase",    "Phase",    lfoParam (0, LfoParam::phase) },
        { "mode",     "Mode",     lfoParam (0, LfoParam::mode) },
        { "fade",     "Fade In",  lfoParam (0, LfoParam::fade) },
        { "depth",    "Depth",    lfoParam (0, LfoParam::depth) },
        { "polarity", "Polarity", lfoParam (0, LfoParam::polarity) },
    }};
}

const ModuleInfo& LfoModule::info() const noexcept { return kInfo; }

const ModuleType& LfoModule::type() noexcept
{
    static const ModuleType type { "lfo", &kInfo, kParameterList,
                                   [] (std::uint64_t seed) -> std::unique_ptr<Module> { return std::make_unique<LfoModule> (seed); } };
    return type;
}

void LfoModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    const auto sync = static_cast<std::size_t> (p[2]);
    wave_        = static_cast<Wave> (static_cast<int> (p[0]));
    hz_          = sync == 0 ? static_cast<double> (p[1]) : noteLengthHz (sync - 1, context.tempo);
    beats_       = sync == 0 ? 0.0 : kNoteLengthBeats[sync - 1];
    phaseOffset_ = std::fmod (static_cast<double> (p[3]) / 360.0, 1.0);
    mode_        = static_cast<Mode> (static_cast<int> (p[4]));
    fadeStep_    = p[5] > 0.0f ? 1000.0 / (static_cast<double> (p[5]) * sampleRate_) : 1.0;
    depth_.setTarget (static_cast<double> (p[6]) / 100.0);
    unipolar_.setTarget (p[7] > 0.0f ? 1.0 : 0.0);
}

void LfoModule::followSong (double beat) noexcept
{
    if (beats_ <= 0.0)
        return;
    const auto wanted = beat / beats_ - std::floor (beat / beats_);
    const auto error  = std::abs (wanted - phase_);
    if (std::min (error, 1.0 - error) > 1.0e-4) // otherwise it is in step already
    {
        if (wanted < phase_)
            beginCycle();
        phase_ = wanted;
    }
}

void LfoModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    depth_.prepare (sampleRate, 0.005);
    unipolar_.prepare (sampleRate, 0.005);
    reset();
}

void LfoModule::restart (std::uint64_t moment) noexcept
{
    random_.seed (seed_ ^ (moment * 0x9e3779b97f4a7c15ull));
    phase_   = 0.0;
    fade_    = mode_ != Mode::free && fadeStep_ < 1.0 ? 0.0 : 1.0;
    nextRandom_ = random_.bipolar();
    finished_ = started_ = false;
    depth_.snapTo (depth_.target());
    unipolar_.snapTo (unipolar_.target());
    beginCycle();
}

void LfoModule::beginCycle() noexcept
{
    previousRandom_ = nextRandom_;
    nextRandom_     = random_.bipolar();
}

double LfoModule::shape (double p) const noexcept
{
    switch (wave_)
    {
        case Wave::sine:       return std::sin (kTwoPi * p);
        case Wave::triangle:   return p < 0.25 ? 4.0 * p : p < 0.75 ? 2.0 - 4.0 * p : 4.0 * p - 4.0;
        case Wave::saw:        return 2.0 * p - 1.0;
        case Wave::reverseSaw: return 1.0 - 2.0 * p;
        case Wave::square:     return p < 0.5 ? 1.0 : -1.0;
        case Wave::sampleHold: return previousRandom_;
        case Wave::random:
        {
            const auto blend = 0.5 - 0.5 * std::cos (kPi * p);
            return previousRandom_ + blend * (nextRandom_ - previousRandom_);
        }
    }
    return 0.0;
}

void LfoModule::process (const ProcessArgs& args) noexcept
{
    const auto* rate    = args.inputs[rateIn];
    const auto* restart = args.inputs[resetIn];
    const auto* depthCv = args.inputs[depthIn];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        bool cycleStarts = ! started_;
        started_ = true;

        if (restart != nullptr && restart[i] > 0.0)
        {
            phase_    = 0.0;
            finished_ = false;
            if (mode_ != Mode::free && fadeStep_ < 1.0)
                fade_ = 0.0;
            beginCycle();
            cycleStarts = true;
        }

        // The offset moves the waveform; random shapes change with the cycle itself.
        const bool isRandom = wave_ == Wave::random || wave_ == Wave::sampleHold;
        auto position       = finished_ ? 0.999999 : phase_;
        if (! isRandom)
            position = position + phaseOffset_ - (position + phaseOffset_ >= 1.0 ? 1.0 : 0.0);

        auto depth = depth_.next() * fade_;
        if (depthCv != nullptr)
            depth *= std::max (0.0, 1.0 + depthCv[i]);
        const auto value    = shape (position);
        const auto unipolar = unipolar_.next();

        if (args.outputs[mainOut] != nullptr)
            args.outputs[mainOut][i] = depth * (value + unipolar * (0.5 * (value + 1.0) - value));
        if (args.outputs[triggerOut] != nullptr)
            args.outputs[triggerOut][i] = cycleStarts ? 1.0 : 0.0;

        fade_ = std::min (1.0, fade_ + fadeStep_);

        if (! finished_)
        {
            const auto hz = rate != nullptr ? hz_ * fastExp2 (std::clamp (rate[i], -10.0, 10.0)) : hz_;
            phase_ += std::min (0.5, hz / sampleRate_);
            if (phase_ >= 1.0)
            {
                phase_ -= 1.0;
                if (mode_ == Mode::oneShot)
                    finished_ = true;
                else
                {
                    beginCycle();
                    started_ = false; // the trigger belongs to the sample at which the cycle begins
                }
            }
        }
    }
}

} // namespace mm
