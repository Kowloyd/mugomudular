#include "modules/MatrixModule.h"

#include <algorithm>
#include <cmath>

namespace mm
{

namespace
{
    // The order of the jacks is the order of the choices in kMatrixSources and kMatrixDestinations.
    constexpr std::array<PortInfo, kNumMatrixSources> kInputs
    {{
        { "lfo1",     "LFO 1",       SignalType::cv },
        { "lfo2",     "LFO 2",       SignalType::cv },
        { "lfo3",     "LFO 3",       SignalType::cv },
        { "lfo4",     "LFO 4",       SignalType::cv },
        { "env1",     "Envelope 1",  SignalType::cv },
        { "env2",     "Envelope 2",  SignalType::cv },
        { "env3",     "Envelope 3",  SignalType::cv },
        { "env4",     "Envelope 4",  SignalType::cv },
        { "velocity", "Velocity",    SignalType::cv },
        { "wheel",    "Mod Wheel",   SignalType::cv },
        { "pressure", "Pressure",    SignalType::cv },
        { "bend",     "Pitch Bend",  SignalType::cv },
        { "timbre",   "Timbre",      SignalType::cv },
        { "pedal",    "Expression",  SignalType::cv },
        { "key",      "Key",         SignalType::cv },
        { "random",   "Note Random", SignalType::cv },
        { "noise",    "Noise",       SignalType::audio },
        { "seqa",     "Sequencer A", SignalType::cv },
        { "seqb",     "Sequencer B", SignalType::cv },
    }};

    struct Destination { PortInfo port; double fullScale; };
    constexpr std::array<Destination, kNumMatrixDestinations> kDestinations
    {{
        { { "pitch",     "Pitch",       SignalType::cv }, 4.0 },
        { { "pitch1",    "VCO 1 Pitch", SignalType::cv }, 4.0 },
        { { "pitch2",    "VCO 2 Pitch", SignalType::cv }, 4.0 },
        { { "pitch3",    "VCO 3 Pitch", SignalType::cv }, 4.0 },
        { { "pitch4",    "VCO 4 Pitch", SignalType::cv }, 4.0 },
        { { "width",     "Pulse Width", SignalType::cv }, 0.5 },
        { { "cutoff",    "Cutoff",      SignalType::cv }, 8.0 },
        { { "resonance", "Resonance",   SignalType::cv }, 1.0 },
        { { "drive",     "Drive",       SignalType::cv }, 1.0 },
        { { "multi",     "Multi Cutoff", SignalType::cv }, 8.0 },
        { { "level",     "Level",       SignalType::cv }, 1.0 },
        { { "pan",       "Pan",         SignalType::cv }, 1.0 },
        { { "rate1",     "LFO 1 Rate",  SignalType::cv }, 4.0 },
        { { "rate2",     "LFO 2 Rate",  SignalType::cv }, 4.0 },
        { { "rate3",     "LFO 3 Rate",  SignalType::cv }, 4.0 },
        { { "rate4",     "LFO 4 Rate",  SignalType::cv }, 4.0 },
    }};
    constexpr auto kOutputs = []
    {
        std::array<PortInfo, kNumMatrixDestinations> ports {};
        for (std::size_t i = 0; i < ports.size(); ++i)
            ports[i] = kDestinations[i].port;
        return ports;
    }();
    constexpr ModuleInfo kInfo { "matrix", "Modulation Matrix", kInputs, kOutputs };

    /** Identifiers "source1" to "curve16", kept as plain characters for the life of the program. */
    struct ParameterNames
    {
        std::array<std::array<char, 16>, kNumMatrixSlots * kMatrixParams> text {};
        std::array<ModuleParameter, kNumMatrixSlots * kMatrixParams> list {};

        ParameterNames()
        {
            constexpr std::array<std::string_view, kMatrixParams> names { "source", "target", "amount", "scale", "polarity", "curve" };
            for (std::size_t slot = 0; slot < kNumMatrixSlots; ++slot)
                for (std::size_t p = 0; p < kMatrixParams; ++p)
                {
                    const auto index = slot * kMatrixParams + p;
                    auto end = std::copy (names[p].begin(), names[p].end(), text[index].begin());
                    if (slot >= 9)
                        *end++ = '1';
                    *end++ = static_cast<char> ('0' + (slot + 1) % 10);
                    const std::string_view id (text[index].data(), static_cast<std::size_t> (end - text[index].begin()));
                    list[index] = { id, id, matrixParam (slot, static_cast<MatrixParam> (p)) };
                }
        }
    };
}

const ModuleInfo& MatrixModule::info() const noexcept { return kInfo; }

const ModuleType& MatrixModule::type() noexcept
{
    static const ParameterNames names;
    static const ModuleType type { "matrix", &kInfo, names.list,
                                   [] (std::uint64_t) -> std::unique_ptr<Module> { return std::make_unique<MatrixModule>(); }, false, true };
    return type;
}

void MatrixModule::prepare (double sampleRate)
{
    for (auto& slot : slots_)
        slot.gain.prepare (sampleRate, 0.005);
    rounding_ = -std::expm1 (-1.0 / (0.0006 * sampleRate));
    reset();
}

void MatrixModule::reset() noexcept
{
    isFresh_ = true;
    for (auto& slot : slots_)
    {
        slot.active = slot.wanted;
        slot.gain.snapTo (slot.isUsed() ? slot.amount : 0.0);
    }
}

void MatrixModule::joinLate() noexcept
{
    for (auto& slot : slots_)
    {
        slot.gain.snapTo (0.0);
        slot.gain.setTarget (slot.isUsed() ? slot.amount : 0.0);
    }
}

void MatrixModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    constexpr std::array<double, 3> scales { 1.0, 0.25, 1.0 / 48.0 }; // for pitch: four octaves, one octave, one semitone

    for (std::size_t i = 0; i < slots_.size(); ++i)
    {
        const auto value = [&] (MatrixParam q) { return p[i * kMatrixParams + static_cast<std::size_t> (q)]; };
        const auto index = [&] (MatrixParam q) { return static_cast<int> (value (q)); };
        auto& slot = slots_[i];
        slot.wanted = { index (MatrixParam::source) - 1, index (MatrixParam::destination) - 1,
                        static_cast<Polarity> (index (MatrixParam::polarity)), static_cast<Curve> (index (MatrixParam::curve)) };
        slot.amount = slot.wanted.destination < 0 ? 0.0
                    : static_cast<double> (value (MatrixParam::amount)) / 100.0 * scales[static_cast<std::size_t> (index (MatrixParam::scale))]
                      * kDestinations[static_cast<std::size_t> (slot.wanted.destination)].fullScale;
        slot.gain.setTarget (slot.wanted == slot.active && slot.isUsed() ? slot.amount : 0.0);
    }
}

bool MatrixModule::isInputActive (std::size_t input) const noexcept
{
    return std::any_of (slots_.begin(), slots_.end(), [input] (const Slot& s) { return s.isUsed() && s.wanted.source == static_cast<int> (input); });
}

bool MatrixModule::isOutputActive (std::size_t output) const noexcept
{
    return std::any_of (slots_.begin(), slots_.end(), [output] (const Slot& s) { return s.isUsed() && s.wanted.destination == static_cast<int> (output); });
}

double MatrixModule::shape (double x, const Routing& r) noexcept
{
    switch (r.polarity)
    {
        case Polarity::normal:   break;
        case Polarity::unipolar: x = 0.5 * (x + 1.0); break;
        case Polarity::bipolar:  x = 2.0 * x - 1.0; break;
        case Polarity::inverted: x = -x; break;
    }

    // Curves act on the size and keep the sign. Beyond +/-1 (key position, for one) they stay straight.
    const auto size = std::abs (x);
    if (r.curve == Curve::linear || size >= 1.0)
        return x;
    const auto curved = r.curve == Curve::exponential ? size * size
                      : r.curve == Curve::logarithmic ? std::sqrt (size)
                                                      : size * size * (3.0 - 2.0 * size);
    return std::copysign (curved, x);
}

void MatrixModule::process (const ProcessArgs& args) noexcept
{
    const auto frames = static_cast<std::size_t> (args.numFrames);
    for (auto* out : args.outputs)
        if (out != nullptr)
            std::fill_n (out, frames, 0.0);

    for (auto& slot : slots_)
    {
        if (slot.active == slot.wanted && slot.gain.isSettled() && slot.gain.value() == 0.0)
            continue;

        for (std::size_t i = 0; i < frames; ++i)
        {
            const auto gain = slot.gain.next();

            // A slot is switched over in silence.
            if (slot.active != slot.wanted && std::abs (gain) < 1.0e-3)
            {
                slot.active = slot.wanted;
                slot.gain.snapTo (0.0);
                slot.gain.setTarget (slot.isUsed() ? slot.amount : 0.0);
                continue;
            }

            if (slot.active.source < 0 || slot.active.destination < 0)
                continue;
            const auto* in  = args.inputs[static_cast<std::size_t> (slot.active.source)];
            auto* const out = args.outputs[static_cast<std::size_t> (slot.active.destination)];
            if (in != nullptr && out != nullptr)
                out[i] += gain * shape (in[i], slot.active);
        }
    }

    for (auto& r : rounded_)
        if (auto* const out = args.outputs[r.output])
        {
            if (isFresh_)
                r.state.fill (out[0]);
            for (std::size_t i = 0; i < frames; ++i)
            {
                r.state[0] += rounding_ * (out[i] - r.state[0]);
                r.state[1] += rounding_ * (r.state[0] - r.state[1]);
                out[i] = r.state[1];
            }
        }
    isFresh_ = false;
}

} // namespace mm
