#include "modules/KeyboardModule.h"

#include <array>

namespace mm
{

namespace
{
    constexpr std::array<PortInfo, KeyboardModule::numOutputs> kOutputs
    {{
        { "pitch",    "Pitch",    SignalType::cv },
        { "tune",     "Tune",     SignalType::cv },
        { "gate",     "Gate",     SignalType::gate },
        { "trigger",  "Trigger",  SignalType::trigger },
        { "velocity", "Velocity", SignalType::cv },
        { "pressure", "Pressure", SignalType::cv },
        { "timbre",   "Timbre",   SignalType::cv },
        { "wheel",    "Wheel",    SignalType::cv },
        { "cutoff",   "Cutoff",   SignalType::cv },
        { "bend",     "Bend",     SignalType::cv },
        { "pedal",    "Pedal",    SignalType::cv },
        { "random",   "Random",   SignalType::cv },
    }};
    constexpr ModuleInfo kInfo { "keyboard", "Keyboard", {}, kOutputs };

    constexpr std::array<ModuleParameter, 6> kParameterList
    {{
        { "glide",    "Glide",             ParamId::glideTime },
        { "type",     "Glide Type",        ParamId::glideType },
        { "tune",     "Tune",              ParamId::masterTune },
        { "wheel",    "Wheel to Cutoff",   ParamId::wheelCutoff },
        { "pressure", "Pressure to Cutoff", ParamId::pressureCutoff },
        { "timbre",   "Timbre to Cutoff",  ParamId::timbreCutoff },
    }};
}

const ModuleInfo& KeyboardModule::info() const noexcept { return kInfo; }

const ModuleType& KeyboardModule::type() noexcept
{
    static const ModuleType type { "keyboard", &kInfo, kParameterList,
                                   [] (std::uint64_t seed) -> std::unique_ptr<Module> { return std::make_unique<KeyboardModule> (seed); }, false };
    return type;
}

void KeyboardModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    glideType_    = static_cast<PitchGlide::Type> (static_cast<int> (p[1]));
    glideSeconds_ = static_cast<double> (p[0]) / 1000.0;
    pitch_.set (glideType_, glideSeconds_);
    tune_.setTarget (static_cast<double> (p[2]) / 1200.0);
    temperatureVolts_.setTarget (3.0 * context.character / 1200.0);
    wheelCutoff_    = static_cast<double> (p[3]);
    pressureCutoff_ = static_cast<double> (p[4]);
    timbreCutoff_   = static_cast<double> (p[5]);
    express (expression_);
}

void KeyboardModule::prepare (double sampleRate)
{
    pitch_.prepare (sampleRate);
    temperature_.prepare (sampleRate, seed_);
    for (auto* s : { &tune_, &detune_ })
        s->prepare (sampleRate, 0.005);
    for (auto* s : { &bend_, &pressure_, &timbre_, &wheel_, &cutoff_, &rawBend_, &pedal_ })
        s->prepare (sampleRate, 0.003);
    temperatureVolts_.prepare (sampleRate, 0.05);
    reset();
}

void KeyboardModule::snapControls() noexcept
{
    for (auto* s : { &tune_, &detune_, &bend_, &pressure_, &timbre_, &wheel_, &cutoff_, &rawBend_, &pedal_, &temperatureVolts_ })
        s->snapTo (s->target());
}

void KeyboardModule::reset() noexcept
{
    pitch_.jumpTo (0.0);
    temperature_.reset();
    random_.seed (seed_);
    gateOpen_ = gateSent_ = startPending_ = releaseQueued_ = held_ = false;
    express ({});
    snapControls();
}

void KeyboardModule::wake (std::uint64_t moment) noexcept
{
    // Pitch, glide and a waiting note stay: they are why the voice is being woken.
    temperature_.restart (Random (seed_ ^ moment).next());
    random_.seed (seed_ + 77 * moment);
    gateSent_ = false;
    snapControls();
}

void KeyboardModule::express (const Expression& e) noexcept
{
    expression_ = e;
    bend_.setTarget (e.bendVolts);
    pressure_.setTarget (e.pressure);
    timbre_.setTarget (e.timbre);
    wheel_.setTarget (e.wheel);
    rawBend_.setTarget (e.bend);
    pedal_.setTarget (e.pedal);
    cutoff_.setTarget (e.wheel * wheelCutoff_ + e.pressure * pressureCutoff_ + e.timbre * timbreCutoff_);
}

void KeyboardModule::moveTo (double volts, bool glide) noexcept
{
    if (glide)
        pitch_.moveTo (volts);
    else
        pitch_.jumpTo (volts);
}

void KeyboardModule::start (const Start& s) noexcept
{
    if (s.move == PitchMove::glideFromLast)
        pitch_.jumpTo (s.lastVolts);
    if (s.glideSeconds >= 0.0)
        pitch_.set (PitchGlide::Type::glide, s.glideSeconds);
    else
        pitch_.set (glideType_, glideSeconds_);
    moveTo (s.volts, s.move != PitchMove::jump);
    express (s.expression);
    velocity_      = s.velocity;
    pendingLegato_ = s.legato;
    startPending_  = true;
    releaseQueued_ = false;
}

void KeyboardModule::release() noexcept
{
    // A note shorter than one frame still gets its trigger.
    if (startPending_)
        releaseQueued_ = true;
    else
        gateOpen_ = false;
}

void KeyboardModule::close() noexcept
{
    gateOpen_ = gateSent_ = startPending_ = releaseQueued_ = false;
}

void KeyboardModule::process (const ProcessArgs& args) noexcept
{
    const auto put = [&] (Output port, std::size_t i, double value)
    {
        if (auto* const out = args.outputs[port])
            out[i] = value;
    };

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        bool trigger = false;
        if (held_)
        {
            gateSent_ = false;
        }
        else if (startPending_ && ! (gateSent_ && ! pendingLegato_))
        {
            startPending_ = false;
            trigger = gateSent_ = true;
            randomValue_   = random_.bipolar();
            gateOpen_      = ! releaseQueued_;
            releaseQueued_ = false;
        }
        else
        {
            gateSent_ = gateOpen_ && ! startPending_;
        }

        put (pitchOut, i, pitch_.next());
        put (tuneOut, i, bend_.next() + tune_.next() + detune_.next() + temperatureVolts_.next() * temperature_.next());
        put (gateOut, i, gateSent_ ? 1.0 : 0.0);
        put (triggerOut, i, trigger ? 1.0 : 0.0);
        put (velocityOut, i, velocity_);
        put (pressureOut, i, pressure_.next());
        put (timbreOut, i, timbre_.next());
        put (wheelOut, i, wheel_.next());
        put (cutoffOut, i, cutoff_.next());
        put (bendOut, i, rawBend_.next());
        put (pedalOut, i, pedal_.next());
        put (randomOut, i, randomValue_);
    }
}

} // namespace mm
