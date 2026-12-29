#include "modules/ModernModules.h"

#include "base/Math.h"

#include <bit>
#include <vector>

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

    constexpr ModuleParameter own (const ParameterSpec& spec) { return { .id = spec.id, .name = spec.name, .own = &spec }; }

    constexpr ParameterSpec percent (std::string_view id, std::string_view name, float min, float def)
    {
        return { .id = id, .name = name, .unit = "%", .min = min, .max = 100.0f, .def = def, .decimals = 0 };
    }

    //==============================================================================
    constexpr std::array<PortInfo, WavefolderModule::numInputs> kFolderInputs
        {{ { "in", "In", SignalType::audio }, { "fold", "Fold", SignalType::cv }, { "symmetry", "Symmetry", SignalType::cv } }};
    constexpr std::array<PortInfo, 1> kAudioOutput {{ { "out", "Out", SignalType::audio } }};
    constexpr ModuleInfo kFolderInfo { "wavefolder", "Wavefolder", kFolderInputs, kAudioOutput };
    constexpr std::array<std::string_view, 2> kFolderShapes { "Round", "Sharp" };
    constexpr ParameterSpec kFolderShape { .id = "shape", .name = "Shape", .unit = "", .min = 0.0f, .max = 1.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kFolderShapes };
    constexpr auto kFolderFold     = percent ("fold", "Fold", 0.0f, 30.0f);
    constexpr auto kFolderSymmetry = percent ("symmetry", "Symmetry", -100.0f, 0.0f);
    constexpr auto kFolderMix      = percent ("mix", "Mix", 0.0f, 100.0f);
    constexpr std::array<ModuleParameter, 4> kFolderParameters {{ own (kFolderFold), own (kFolderSymmetry), own (kFolderShape), own (kFolderMix) }};

    //==============================================================================
    constexpr std::array<PortInfo, DigitalOscillatorModule::numInputs> kDigitalInputs
        {{ { "pitch", "1V/Oct", SignalType::cv }, { "tune", "Tune", SignalType::cv }, { "position", "Position", SignalType::cv }, { "phase", "Phase Mod", SignalType::audio } }};
    constexpr ModuleInfo kDigitalInfo { "digital", "Digital Oscillator", kDigitalInputs, kAudioOutput };
    constexpr std::array<std::string_view, DigitalOscillatorModule::kBanks> kDigitalTables { "Harmonics", "Vowels", "Glass", "Resonance" };
    constexpr std::array<std::string_view, 5> kDigitalRanges { "32'", "16'", "8'", "4'", "2'" };
    constexpr std::array<std::string_view, 2> kOffOn { "Off", "On" };
    constexpr ParameterSpec kDigitalTable { .id = "table", .name = "Table", .unit = "", .min = 0.0f, .max = 3.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kDigitalTables };
    constexpr auto kDigitalPosition = percent ("position", "Position", 0.0f, 50.0f);
    constexpr ParameterSpec kDigitalRange { .id = "range", .name = "Range", .unit = "", .min = 0.0f, .max = 4.0f, .def = 2.0f, .scale = ParamScale::choice, .choices = kDigitalRanges };
    constexpr ParameterSpec kDigitalSemitone { .id = "semitone", .name = "Semitone", .unit = "st", .min = -12.0f, .max = 12.0f, .def = 0.0f, .scale = ParamScale::integer, .decimals = 0 };
    constexpr ParameterSpec kDigitalFine { .id = "fine", .name = "Fine", .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f, .decimals = 1 };
    constexpr ParameterSpec kDigitalKeyboard { .id = "keyboard", .name = "Keyboard", .unit = "", .min = 0.0f, .max = 1.0f, .def = 1.0f, .scale = ParamScale::choice, .choices = kOffOn };
    constexpr auto kDigitalDepth = percent ("phasemod", "Phase Mod", 0.0f, 0.0f);
    constexpr std::array<ModuleParameter, 7> kDigitalParameters
        {{ own (kDigitalTable), own (kDigitalPosition), own (kDigitalRange), own (kDigitalSemitone), own (kDigitalFine), own (kDigitalKeyboard), own (kDigitalDepth) }};

    //==============================================================================
    constexpr std::array<PortInfo, QuantizerModule::numInputs> kQuantizerInputs {{ { "in", "In", SignalType::cv }, { "trigger", "Trigger", SignalType::trigger } }};
    constexpr std::array<PortInfo, QuantizerModule::numOutputs> kQuantizerOutputs {{ { "out", "Out", SignalType::cv }, { "trigger", "Changed", SignalType::trigger } }};
    constexpr ModuleInfo kQuantizerInfo { "quantizer", "Quantizer", kQuantizerInputs, kQuantizerOutputs };
    constexpr std::array<std::string_view, 12> kScaleNames
        { "Chromatic", "Major", "Minor", "Harmonic Minor", "Dorian", "Phrygian", "Major Pentatonic", "Minor Pentatonic", "Blues", "Whole Tone", "Fifths", "Octaves" };
    constexpr unsigned scaleOf (std::initializer_list<unsigned> notes)
    {
        unsigned bits = 0;
        for (const auto n : notes)
            bits |= 1u << n;
        return bits;
    }
    constexpr std::array<unsigned, kScaleNames.size()> kScales
        { 0xfffu, scaleOf ({ 0, 2, 4, 5, 7, 9, 11 }), scaleOf ({ 0, 2, 3, 5, 7, 8, 10 }), scaleOf ({ 0, 2, 3, 5, 7, 8, 11 }), scaleOf ({ 0, 2, 3, 5, 7, 9, 10 }),
          scaleOf ({ 0, 1, 3, 5, 7, 8, 10 }), scaleOf ({ 0, 2, 4, 7, 9 }), scaleOf ({ 0, 3, 5, 7, 10 }), scaleOf ({ 0, 3, 5, 6, 7, 10 }),
          scaleOf ({ 0, 2, 4, 6, 8, 10 }), scaleOf ({ 0, 7 }), scaleOf ({ 0 }) };
    constexpr std::array<std::string_view, 12> kNoteNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    constexpr ParameterSpec kQuantizerScale { .id = "scale", .name = "Scale", .unit = "", .min = 0.0f, .max = 11.0f, .def = 2.0f, .scale = ParamScale::choice, .choices = kScaleNames };
    constexpr ParameterSpec kQuantizerRoot { .id = "root", .name = "Root", .unit = "", .min = 0.0f, .max = 11.0f, .def = 0.0f, .scale = ParamScale::choice, .choices = kNoteNames };
    constexpr ParameterSpec kQuantizerTranspose { .id = "transpose", .name = "Transpose", .unit = "st", .min = -24.0f, .max = 24.0f, .def = 0.0f, .scale = ParamScale::integer, .decimals = 0 };
    constexpr std::array<ModuleParameter, 3> kQuantizerParameters {{ own (kQuantizerScale), own (kQuantizerRoot), own (kQuantizerTranspose) }};
}

//==============================================================================
const ModuleInfo& WavefolderModule::info() const noexcept { return kFolderInfo; }

const ModuleType& WavefolderModule::type() noexcept
{
    static const ModuleType type { "wavefolder", &kFolderInfo, kFolderParameters, make<WavefolderModule> };
    return type;
}

void WavefolderModule::prepare (double sampleRate)
{
    for (auto* s : { &fold_, &symmetry_, &mix_ })
        s->prepare (sampleRate, 0.005);
    block_ = -std::expm1 (-kTwoPi * 5.0 / sampleRate);
    reset();
}

void WavefolderModule::reset() noexcept
{
    for (auto* s : { &fold_, &symmetry_, &mix_ })
        s->snapTo (s->target());
    oversampler_.reset();
    last_ = standing_ = 0.0;
    lastArea_ = area (last_);
}

void WavefolderModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    fold_.setTarget (static_cast<double> (p[0]) / 100.0);
    symmetry_.setTarget (static_cast<double> (p[1]) / 100.0);
    const bool rounded = p[2] == 0.0f;
    if (rounded != rounded_)
    {
        rounded_  = rounded;
        lastArea_ = area (last_);
    }
    mix_.setTarget (static_cast<double> (p[3]) / 100.0);
    oversampler_.setFactor (context.oversampling);
}

// Round is a sine. Sharp is a triangle with the same period and straight flanks; x is in radians for both.
double WavefolderModule::value (double x) const noexcept
{
    if (rounded_)
        return std::sin (x);
    const auto t = x / kTwoPi + 0.25;
    return 1.0 - 4.0 * std::abs (t - std::floor (t) - 0.5);
}

double WavefolderModule::area (double x) const noexcept
{
    if (rounded_)
        return -std::cos (x);
    const auto t = x / kTwoPi + 0.25;
    const auto d = t - std::floor (t) - 0.5; // the integral over a whole period is zero
    return kTwoPi * (d - 2.0 * d * std::abs (d));
}

double WavefolderModule::shape (double x) noexcept
{
    // The mean of the curve between this point and the last one: the difference of its integral over the distance.
    const auto a = area (x), distance = x - last_;
    const auto y = std::abs (distance) > 1.0e-5 ? (a - lastArea_) / distance : value (0.5 * (x + last_));
    last_     = x;
    lastArea_ = a;
    return y;
}

void WavefolderModule::process (const ProcessArgs& args) noexcept
{
    const auto *in = args.inputs[signalIn], *fold = args.inputs[foldIn], *symmetry = args.inputs[symmetryIn];
    auto* const out = args.outputs[0];
    Oversampler::Frame frame;
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto amount = std::clamp (fold_.next() + (fold != nullptr ? fold[i] : 0.0), 0.0, 1.5);
        const auto offset = std::clamp (symmetry_.next() + (symmetry != nullptr ? symmetry[i] : 0.0), -2.0, 2.0);
        const auto mix    = mix_.next();
        const auto dry    = in != nullptr ? std::clamp (in[i], -8.0, 8.0) : 0.0;
        const auto gain   = 0.5 * kPi * (1.0 + 9.0 * amount * amount); // from one quarter turn per volt to ten

        oversampler_.up (dry, frame);
        for (std::size_t k = 0; k < static_cast<std::size_t> (oversampler_.factor()); ++k)
            frame[k] = shape (gain * frame[k] + 0.5 * kPi * offset);
        const auto wet = oversampler_.down (frame);

        standing_ += block_ * (wet - standing_); // what stands still
        if (out != nullptr)
            out[i] = dry + mix * (wet - standing_ - dry);
    }
}

//==============================================================================
/** Eight waves per bank, each in ten versions with up to 1, 2, 4 ... 512 harmonics. Made once per process. */
class DigitalOscillatorModule::Tables
{
public:
    static constexpr std::size_t kSize = 4096, kLevels = 10;

    static const Tables& get()
    {
        static const Tables tables;
        return tables;
    }

    /** With one point before and two after the cycle, for the interpolation. */
    [[nodiscard]] const float* wave (std::size_t bank, std::size_t frame, std::size_t level) const noexcept
    {
        return data_.data() + ((bank * kFrames + frame) * kLevels + level) * kStride + 1;
    }

private:
    static constexpr std::size_t kStride = kSize + 3;

    static double harmonic (std::size_t bank, std::size_t frame, int h)
    {
        const auto n = static_cast<double> (h), f = static_cast<double> (frame);
        const auto hump = [n] (double centre, double width) { const auto d = (n - centre) / width; return std::exp (-d * d); };
        switch (bank)
        {
            case 0: // from a sine to a sawtooth
                return h == 1 ? 1.0 : f == 0.0 ? 0.0 : std::exp (-std::pow (n / std::exp2 (1.4 * f), 2.0)) / n;
            case 1: // ah, eh, ee, oh, oo and back, as sung on a low C
            {
                constexpr double formants[kFrames][3] { { 730, 1090, 2440 }, { 660, 1500, 2450 }, { 530, 1840, 2480 }, { 270, 2290, 3010 },
                                                        { 300, 1700, 2300 }, { 300, 870, 2240 }, { 450, 800, 2500 }, { 730, 1090, 2440 } };
                const auto& v = formants[frame];
                return 0.35 / n + hump (v[0] / 130.8, 0.9) + 0.6 * hump (v[1] / 130.8, 1.1) + 0.35 * hump (v[2] / 130.8, 1.6);
            }
            case 2: // few and distant partials, as of struck glass
            {
                const int k = static_cast<int> (frame);
                double a = 0.0;
                const int partials[] { 1, 2 + k, 5 + 2 * k, 9 + 3 * k, 14 + 5 * k };
                for (int i = 0; i < 5; ++i)
                    a += partials[i] == h ? 1.0 / (1.0 + 0.8 * i) : 0.0;
                return a;
            }
            default: // a sawtooth with a peak that climbs, as the resonance of a filter would
                return 0.6 / n + 0.9 * hump (std::exp2 (1.0 + 0.5 * f), 0.8 + 0.12 * f);
        }
    }

    Tables() : data_ (kBanks * kFrames * kLevels * kStride)
    {
        std::vector<double> sine (kSize), sum (kSize);
        for (std::size_t i = 0; i < kSize; ++i)
            sine[i] = std::sin (kTwoPi * static_cast<double> (i) / static_cast<double> (kSize));

        for (std::size_t bank = 0; bank < kBanks; ++bank)
            for (std::size_t frame = 0; frame < kFrames; ++frame)
            {
                double power = 0.0;
                for (int h = 1; h <= 512; ++h)
                    power += 0.5 * harmonic (bank, frame, h) * harmonic (bank, frame, h);
                const auto gain = 0.5 / std::sqrt (power); // all equally loud, about as a sawtooth
                std::fill (sum.begin(), sum.end(), 0.0);
                int h = 1;
                for (std::size_t level = 0; level < kLevels; ++level)
                {
                    for (; h <= 1 << level; ++h)
                        if (const auto a = gain * harmonic (bank, frame, h); a > 1.0e-7)
                            for (std::size_t i = 0; i < kSize; ++i)
                                sum[i] += a * sine[(i * static_cast<std::size_t> (h)) % kSize];
                    auto* const target = data_.data() + ((bank * kFrames + frame) * kLevels + level) * kStride;
                    for (std::size_t i = 0; i < kStride; ++i)
                        target[i] = static_cast<float> (sum[(i + kSize - 1) % kSize]);
                }
            }
    }

    std::vector<float> data_;
};

DigitalOscillatorModule::DigitalOscillatorModule (std::uint64_t seed) : tables_ (Tables::get()), seed_ (seed) {}

const ModuleInfo& DigitalOscillatorModule::info() const noexcept { return kDigitalInfo; }

const ModuleType& DigitalOscillatorModule::type() noexcept
{
    static const ModuleType type { "digital", &kDigitalInfo, kDigitalParameters, make<DigitalOscillatorModule> };
    return type;
}

void DigitalOscillatorModule::prepare (double sampleRate)
{
    sampleRate_ = sampleRate;
    for (auto* s : { &fine_, &position_, &depth_ })
        s->prepare (sampleRate, 0.005);
    driftVolts_.prepare (sampleRate, 0.05);
    drift_.prepare (sampleRate, seed_);
    reset();
}

void DigitalOscillatorModule::reset() noexcept
{
    phase_ = 0.0;
    for (auto* s : { &fine_, &position_, &depth_, &driftVolts_ })
        s->snapTo (s->target());
    drift_.reset();
}

void DigitalOscillatorModule::wake (std::uint64_t moment) noexcept
{
    reset();
    Random random (seed_ ^ moment);
    phase_ = random.unipolar();
    drift_.restart (random.next());
}

void DigitalOscillatorModule::apply (std::span<const float> p, const ModuleContext& context) noexcept
{
    bank_ = static_cast<std::size_t> (p[0]);
    position_.setTarget (static_cast<double> (p[1]) / 100.0);
    switchedVolts_ = static_cast<double> (p[2]) - 2.0 + static_cast<double> (p[3]) / 12.0;
    fine_.setTarget (static_cast<double> (p[4]) / 1200.0);
    keyboard_ = p[5] > 0.0f;
    depth_.setTarget (static_cast<double> (p[6]) * static_cast<double> (p[6]) / 10000.0); // up to one whole cycle
    modulated_ = p[6] > 0.0f;
    driftVolts_.setTarget (2.0 * context.character / 1200.0); // a crystal, so far steadier than its neighbours
}

bool DigitalOscillatorModule::isInputActive (std::size_t input) const noexcept
{
    return input == pitchIn ? keyboard_ : input == phaseIn ? modulated_ : true;
}

void DigitalOscillatorModule::process (const ProcessArgs& args) noexcept
{
    const auto *pitch = keyboard_ ? args.inputs[pitchIn] : nullptr, *tune = args.inputs[tuneIn], *position = args.inputs[positionIn], *phaseMod = args.inputs[phaseIn];
    auto* const out = args.outputs[0];

    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        const auto volts = switchedVolts_ + fine_.next() + driftVolts_.next() * 0.5 * (drift_.tolerance() + drift_.next())
                         + (pitch != nullptr ? pitch[i] : 0.0) + (tune != nullptr ? tune[i] : 0.0);
        const auto increment = std::min (0.45, voltsToHz (volts) / sampleRate_);
        const auto place     = static_cast<double> (kFrames - 1) * std::clamp (position_.next() + (position != nullptr ? position[i] : 0.0), 0.0, 1.0);
        const auto depth     = depth_.next();
        phase_ += increment;
        phase_ -= phase_ >= 1.0 ? 1.0 : 0.0;
        if (out == nullptr)
            continue;

        // The richest version whose top harmonic h obeys h * f < 0.58 fs: what little folds back lands above
        // 0.42 fs, where nobody hears it. Towards that limit it fades into the next poorer one.
        const auto room  = std::clamp (0.58 / std::max (increment, 1.0e-6), 1.0, 1024.0);
        const auto split = std::bit_cast<std::uint64_t> (room);
        const auto level = std::min<std::size_t> (Tables::kLevels - 1, static_cast<std::size_t> ((split >> 52) - 1023));
        const auto fade  = std::clamp (4.0 * (room / static_cast<double> (1u << level) - 1.0), 0.0, 1.0);

        auto at = phase_ + (phaseMod != nullptr ? depth * std::clamp (phaseMod[i], -8.0, 8.0) : 0.0);
        at -= std::floor (at);
        const auto exact  = at * static_cast<double> (Tables::kSize);
        const auto index  = std::min (Tables::kSize - 1, static_cast<std::size_t> (exact));
        const auto t      = exact - static_cast<double> (index);
        // Weights of the four points of a cubic through them (Catmull-Rom).
        const double w0 = t * (-0.5 + t * (1.0 - 0.5 * t)), w1 = 1.0 + t * t * (1.5 * t - 2.5), w2 = t * (0.5 + t * (2.0 - 1.5 * t)), w3 = t * t * (0.5 * t - 0.5);
        const auto read = [&] (std::size_t frame, std::size_t which)
        {
            const auto* const x = tables_.wave (bank_, frame, which) + index;
            return w0 * static_cast<double> (x[-1]) + w1 * static_cast<double> (x[0]) + w2 * static_cast<double> (x[1]) + w3 * static_cast<double> (x[2]);
        };
        const auto wave = [&] (std::size_t frame)
        {
            const auto rich = read (frame, level);
            return fade >= 1.0 || level == 0 ? rich : rich * fade + read (frame, level - 1) * (1.0 - fade);
        };
        const auto frame = std::min (kFrames - 1, static_cast<std::size_t> (place));
        const auto blend = place - static_cast<double> (frame);
        out[i] = blend > 0.0 ? wave (frame) * (1.0 - blend) + wave (frame + 1) * blend : wave (frame);
    }
}

//==============================================================================
const ModuleInfo& QuantizerModule::info() const noexcept { return kQuantizerInfo; }

const ModuleType& QuantizerModule::type() noexcept
{
    static const ModuleType type { "quantizer", &kQuantizerInfo, kQuantizerParameters, make<QuantizerModule> };
    return type;
}

void QuantizerModule::apply (std::span<const float> p, const ModuleContext&) noexcept
{
    scale_     = kScales[static_cast<std::size_t> (p[0])];
    root_      = static_cast<int> (p[1]);
    transpose_ = static_cast<double> (p[2]) / 12.0;
}

bool QuantizerModule::allows (int note) const noexcept
{
    return (scale_ >> (((note - root_) % 12 + 12) % 12) & 1u) != 0;
}

int QuantizerModule::nearest (double semitones) const noexcept
{
    const auto below = static_cast<int> (std::floor (semitones));
    int down = below, up = below + 1;
    while (! allows (down))
        --down;
    while (! allows (up))
        ++up;
    return semitones - down <= up - semitones ? down : up;
}

void QuantizerModule::process (const ProcessArgs& args) noexcept
{
    const auto *in = args.inputs[signalIn], *trigger = args.inputs[triggerIn];
    for (std::size_t i = 0; i < static_cast<std::size_t> (args.numFrames); ++i)
    {
        bool changed = false;
        if (first_ || trigger == nullptr || trigger[i] > 0.0)
        {
            const auto semitones = std::clamp (12.0 * (in != nullptr ? in[i] : 0.0), -120.0, 120.0);
            const auto wanted    = nearest (semitones);
            // A voltage half way between two notes must not flutter: the held note is given a little more room.
            const bool holds = trigger == nullptr && ! first_ && allows (note_) && std::abs (semitones - note_) < std::abs (semitones - wanted) + 0.2;
            if (! holds && wanted != note_)
            {
                note_   = wanted;
                changed = ! first_;
            }
            first_ = false;
        }
        if (args.outputs[pitchOut] != nullptr)
            args.outputs[pitchOut][i] = note_ / 12.0 + transpose_;
        if (args.outputs[triggerOut] != nullptr)
            args.outputs[triggerOut][i] = changed ? 1.0 : 0.0;
    }
}

} // namespace mm
