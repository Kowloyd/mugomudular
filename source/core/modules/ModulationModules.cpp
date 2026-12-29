#include "modules/ModulationModules.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    template <typename ModuleClass>
    std::unique_ptr<Module> make (std::uint64_t seed)
    {
        if constexpr (std::is_constructible_v<ModuleClass, std::uint64_t>)
            return std::make_unique<ModuleClass> (seed);
        else
            return std::make_unique<ModuleClass>();
    }

    void put (double* out, std::size_t i, double value) noexcept
    {
        if (out != nullptr)
            out[i] = value;
    }

    //==============================================================================
    constexpr std::array<PortInfo, SampleHoldModule::numInputs> kHoldInputs
        {{ { "in", "In", SignalType::cv }, { "trigger", "Trigger", SignalType::trigger } }};
    constexpr std::array<PortInfo, 1> kPlainOutput {{ { "out", "Out", SignalType::cv } }};
    constexpr ModuleInfo kHoldInfo { "samplehold", "Sample and Hold", kHoldInputs, kPlainOutput };
    constexpr std::array<std::string_view, 2> kHoldModes { "Sample", "Track" };
    constexpr ParameterSpec kHoldMode { .id = "mode", .name = "Mode", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kHoldModes };
    constexpr std::array<ModuleParameter, 1> kHoldParameters {{ { .id = "mode", .name = "Mode", .own = &kHoldMode } }};

    //==============================================================================
    constexpr std::array<PortInfo, 1> kPlainInput {{ { "in", "In", SignalType::cv } }};
    constexpr ModuleInfo kSlewInfo { "slew", "Slew Limiter and Lag", kPlainInput, kPlainOutput };
    constexpr std::array<std::string_view, 2> kSlewTypes { "Slew", "Lag" };
    constexpr ParameterSpec kSlewRise { .id = "rise", .name = "Rise", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 100.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 };
    constexpr ParameterSpec kSlewFall { .id = "fall", .name = "Fall", .unit = "ms", .min = 0.0f, .max = 10000.0f, .def = 100.0f, .scale = ParamScale::power, .curve = 4.0f, .decimals = 1 };
    constexpr ParameterSpec kSlewType { .id = "type", .name = "Type", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kSlewTypes };
    constexpr std::array<ModuleParameter, 3> kSlewParameters
        {{ { .id = "rise", .name = "Rise", .own = &kSlewRise }, { .id = "fall", .name = "Fall", .own = &kSlewFall }, { .id = "type", .name = "Type", .own = &kSlewType } }};

    //==============================================================================
    constexpr std::array<PortInfo, AttenuverterModule::numInputs> kGainInputs
        {{ { "in", "In", SignalType::cv }, { "gain", "Gain", SignalType::cv } }};
    constexpr ModuleInfo kGainInfo { "attenuverter", "Attenuverter", kGainInputs, kPlainOutput };
    constexpr ParameterSpec kGainGain { .id = "gain", .name = "Gain", .unit = "", .min = -2.0f, .max = 2.0f, .def = 1.0f };
    constexpr ParameterSpec kGainOffset { .id = "offset", .name = "Offset", .unit = "V", .min = -5.0f, .max = 5.0f, .def = 0.0f };
    constexpr std::array<ModuleParameter, 2> kGainParameters
        {{ { .id = "gain", .name = "Gain", .own = &kGainGain }, { .id = "offset", .name = "Offset", .own = &kGainOffset } }};

    //==============================================================================
    constexpr std::array<PortInfo, RandomModule::numInputs> kRandomInputs
        {{ { "trigger", "Trigger", SignalType::trigger }, { "rate", "Rate", SignalType::cv } }};
    constexpr std::array<PortInfo, RandomModule::numOutputs> kRandomOutputs
        {{ { "out", "Stepped", SignalType::cv }, { "smooth", "Smooth", SignalType::cv }, { "trigger", "Trigger", SignalType::trigger } }};
    constexpr ModuleInfo kRandomInfo { "random", "Random Generator", kRandomInputs, kRandomOutputs };
    constexpr ParameterSpec kRandomRate { .id = "rate", .name = "Rate", .unit = "Hz", .min = 0.01f, .max = 100.0f, .def = 2.0f, .scale = ParamScale::logarithmic };
    constexpr ParameterSpec kRandomSmooth { .id = "smooth", .name = "Smooth", .unit = "ms", .min = 1.0f, .max = 5000.0f, .def = 100.0f, .scale = ParamScale::logarithmic, .decimals = 0 };
    constexpr ParameterSpec kRandomRange { .id = "range", .name = "Range", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 };
    constexpr std::array<std::string_view, 3> kRandomSpreads { "Even", "Middle", "Edges" };
    constexpr ParameterSpec kRandomSpread { .id = "spread", .name = "Spread", .unit = "", .min = 0.0f, .max = 2.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kRandomSpreads };
    constexpr ParameterSpec kRandomChance { .id = "chance", .name = "Chance", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 100.0f, .decimals = 0 };
    constexpr ParameterSpec kRandomLoop { .id = "loop", .name = "Loop", .unit = "steps", .min = 0.0f, .max = 16.0f, .def = 0.0f, .scale = ParamScale::integer, .decimals = 0 };
    constexpr ParameterSpec kRandomRenewal { .id = "renewal", .name = "Renewal", .unit = "%", .min = 0.0f, .max = 100.0f, .def = 0.0f, .decimals = 0 };
    constexpr std::array<ModuleParameter, 7> kRandomParameters
        {{ { .id = "rate", .name = "Rate", .own = &kRandomRate }, { .id = "smooth", .name = "Smooth", .own = &kRandomSmooth }, { .id = "range", .name = "Range", .own = &kRandomRange },
           { .id = "spread", .name = "Spread", .own = &kRandomSpread }, { .id = "chance", .name = "Chance", .own = &kRandomChance },
           { .id = "loop", .name = "Loop", .own = &kRandomLoop }, { .id = "renewal", .name = "Renewal", .own = &kRandomRenewal } }};

    //==============================================================================
    constexpr std::array<PortInfo, 1> kFollowerInputs {{ { "in", "In", SignalType::audio } }};
    constexpr std::array<PortInfo, FollowerModule::numOutputs> kFollowerOutputs
        {{ { "out", "Envelope", SignalType::cv }, { "gate", "Gate", SignalType::gate } }};
    constexpr ModuleInfo kFollowerInfo { "follower", "Envelope Follower", kFollowerInputs, kFollowerOutputs };
    constexpr ParameterSpec kFollowerAttack { .id = "attack", .name = "Attack", .unit = "ms", .min = 0.1f, .max = 500.0f, .def = 5.0f, .scale = ParamScale::logarithmic, .decimals = 1 };
    constexpr ParameterSpec kFollowerRelease { .id = "release", .name = "Release", .unit = "ms", .min = 1.0f, .max = 5000.0f, .def = 150.0f, .scale = ParamScale::logarithmic, .decimals = 0 };
    constexpr ParameterSpec kFollowerGain { .id = "gain", .name = "Gain", .unit = "dB", .min = -24.0f, .max = 24.0f, .def = 0.0f, .decimals = 1 };
    constexpr ParameterSpec kFollowerThreshold { .id = "threshold", .name = "Threshold", .unit = "%", .min = 1.0f, .max = 100.0f, .def = 20.0f, .decimals = 0 };
    constexpr std::array<ModuleParameter, 4> kFollowerParameters
        {{ { .id = "attack", .name = "Attack", .own = &kFollowerAttack }, { .id = "release", .name = "Release", .own = &kFollowerRelease },
           { .id = "gain", .name = "Gain", .own = &kFollowerGain }, { .id = "threshold", .name = "Threshold", .own = &kFollowerThreshold } }};
}

//==============================================================================
const ModuleInfo& SampleHoldModule::info() const noexcept { return kHoldInfo; }

const ModuleType& SampleHoldModule::type() noexcept
{
    static const ModuleType type { "samplehold", &kHoldInfo, kHoldParameters, make<SampleHoldModule> };
    return type;
}

void SampleHoldModule::apply (std::span<const float> p, const ModuleContext&) noexcept { tracks_ = p[0] > 0.0f; }

void SampleHoldModule::wake (std::uint64_t moment) noexcept
{
    noise_.seed (Random (seed_ ^ moment).next());
    held_    = 0.0;
    wasHigh_ = false;
}

void SampleHoldModule::process (const ProcessArgs& args) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto source = args.inputs[signalIn] != nullptr ? args.inputs[signalIn][i] : noise_.bipolar();
        // Track mode follows the input until a trigger freezes it, and the next trigger lets go again.
        if (args.inputs[triggerIn] != nullptr && args.inputs[triggerIn][i] > 0.0)
        {
            wasHigh_ = ! wasHigh_;
            held_    = source;
        }
        else if (tracks_ && ! wasHigh_)
        {
            held_ = source;
        }
        put (args.outputs[0], i, held_);
    }
}

//==============================================================================
const ModuleInfo& SlewModule::info() const noexcept { return kSlewInfo; }

const ModuleType& SlewModule::type() noexcept
{
    static const ModuleType type { "slew", &kSlewInfo, kSlewParameters, make<SlewModule> };
    return type;
}

void SlewModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    reset();
}

void SlewModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    lag_ = p[2] > 0.0f;
    // Slew: change per sample, one volt in the given time. Lag: coefficient reaching 98 % in that time.
    const auto speed = [this] (float ms)
    {
        const auto samples = static_cast<double> (ms) / 1000.0 * sampleRate_;
        if (samples < 1.0)
            return lag_ ? 1.0 : 1.0e9;
        return lag_ ? -std::expm1 (-4.0 / samples) : 1.0 / samples;
    };
    up_   = speed (p[0]);
    down_ = speed (p[1]);
}

void SlewModule::process (const ProcessArgs& args) noexcept
{
    const auto* in = args.inputs[0];
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto target = in != nullptr ? in[i] : 0.0;
        if (first_)
            value_ = target; // begins at the input instead of travelling there from zero
        first_ = false;
        const auto distance = target - value_;
        const auto speed    = distance > 0.0 ? up_ : down_;
        value_ += lag_ ? speed * distance : std::clamp (distance, -speed, speed);
        put (args.outputs[0], i, value_);
    }
}

//==============================================================================
const ModuleInfo& AttenuverterModule::info() const noexcept { return kGainInfo; }

const ModuleType& AttenuverterModule::type() noexcept
{
    static const ModuleType type { "attenuverter", &kGainInfo, kGainParameters, make<AttenuverterModule> };
    return type;
}

void AttenuverterModule::prepare (double sampleRate)
{
    gain_.prepare (sampleRate, 0.005);
    offset_.prepare (sampleRate, 0.005);
    reset();
}

void AttenuverterModule::reset() noexcept
{
    gain_.snapTo (gain_.target());
    offset_.snapTo (offset_.target());
}

void AttenuverterModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    gain_.setTarget (static_cast<double> (p[0]));
    offset_.setTarget (static_cast<double> (p[1]));
}

void AttenuverterModule::process (const ProcessArgs& args) noexcept
{
    const auto* in   = args.inputs[signalIn];
    const auto* gain = args.inputs[gainIn];
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto g = gain_.next() + (gain != nullptr ? gain[i] : 0.0);
        put (args.outputs[0], i, (in != nullptr ? in[i] * g : 0.0) + offset_.next());
    }
}

//==============================================================================
const ModuleInfo& RandomModule::info() const noexcept { return kRandomInfo; }

const ModuleType& RandomModule::type() noexcept
{
    static const ModuleType type { "random", &kRandomInfo, kRandomParameters, make<RandomModule> };
    return type;
}

void RandomModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    first_.prepare (sampleRate, smoothSeconds_);
    second_.prepare (sampleRate, smoothSeconds_);
    reset();
}

void RandomModule::wake (std::uint64_t moment) noexcept
{
    random_.seed (Random (seed_ ^ moment).next());
    phase_  = 0.0;
    filled_ = place_ = 0;
    value_  = draw();
    first_.snapTo (value_);
    second_.snapTo (value_);
}

void RandomModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    hz_            = static_cast<double> (p[0]);
    smoothSeconds_ = static_cast<double> (p[1]) / 1000.0 / 4.0;
    spread_        = static_cast<double> (p[2]) / 100.0;
    shape_         = static_cast<Spread> (static_cast<int> (p[3]));
    chance_        = static_cast<double> (p[4]) / 100.0;
    renewal_       = static_cast<double> (p[6]) / 100.0;
    if (const auto length = static_cast<std::size_t> (p[5]); length != loopLength_)
    {
        loopLength_ = length;
        filled_     = std::min (filled_, length);
        place_      = 0;
    }
    first_.setTimeConstant (smoothSeconds_);
    second_.setTimeConstant (smoothSeconds_);
}

double RandomModule::draw() noexcept
{
    if (loopLength_ > 0 && place_ < filled_ && ! (renewal_ > 0.0 && random_.unipolar() < renewal_))
    {
        const auto known = loop_[place_];
        place_ = (place_ + 1) % loopLength_;
        return known;
    }
    auto x = random_.bipolar();
    if (shape_ == Spread::middle)
        x = 0.5 * (x + random_.bipolar());
    else if (shape_ == Spread::edges)
        x = std::copysign (std::sqrt (std::abs (x)), x);
    if (loopLength_ > 0)
    {
        loop_[place_] = x;
        filled_       = std::max (filled_, place_ + 1);
        place_        = (place_ + 1) % loopLength_;
    }
    return x;
}

void RandomModule::process (const ProcessArgs& args) noexcept
{
    const auto* trigger = args.inputs[triggerIn];
    const auto* rate    = args.inputs[rateIn];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        bool changes = false;
        if (trigger != nullptr)
        {
            changes = trigger[i] > 0.0;
        }
        else
        {
            phase_ += std::min (0.5, (rate != nullptr ? hz_ * fastExp2 (std::clamp (rate[i], -10.0, 10.0)) : hz_) / sampleRate_);
            changes = phase_ >= 1.0;
            if (changes)
                phase_ -= 1.0;
        }
        if (changes && chance_ < 1.0)
            changes = random_.unipolar() < chance_;
        if (changes)
            value_ = draw();

        first_.setTarget (value_);
        second_.setTarget (first_.next());
        const auto smooth = second_.next();
        put (args.outputs[steppedOut], i, spread_ * value_);
        put (args.outputs[smoothOut], i, spread_ * smooth);
        put (args.outputs[triggerOut], i, changes ? 1.0 : 0.0);
    }
}

//==============================================================================
const ModuleInfo& FollowerModule::info() const noexcept { return kFollowerInfo; }

const ModuleType& FollowerModule::type() noexcept
{
    static const ModuleType type { "follower", &kFollowerInfo, kFollowerParameters, make<FollowerModule> };
    return type;
}

void FollowerModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    const auto coefficient = [this] (float ms) { return -std::expm1 (-1000.0 / (static_cast<double> (ms) * sampleRate_)); };
    attack_    = coefficient (p[0]);
    release_   = coefficient (p[1]);
    gain_      = decibelsToGain (static_cast<double> (p[2]));
    threshold_ = static_cast<double> (p[3]) / 100.0;
}

void FollowerModule::process (const ProcessArgs& args) noexcept
{
    const auto* in = args.inputs[0];
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto size = in != nullptr ? std::min (4.0, gain_ * std::abs (in[i])) : 0.0;
        level_ += (size > level_ ? attack_ : release_) * (size - level_);
        // Closes a little lower than it opens, so that it does not chatter.
        open_ = level_ > (open_ ? 0.8 * threshold_ : threshold_);
        put (args.outputs[envelopeOut], i, level_);
        put (args.outputs[gateOut], i, open_ ? 1.0 : 0.0);
    }
}

} // namespace mm
