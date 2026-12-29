#include "presets/Bank.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <locale>
#include <optional>
#include <sstream>
#include <utility>

namespace mm
{

namespace
{
    using Words = std::vector<std::string_view>;

    std::string_view trim (std::string_view s)
    {
        const auto first = s.find_first_not_of (" \t\r\n");
        return first == std::string_view::npos ? std::string_view() : s.substr (first, s.find_last_not_of (" \t\r\n") - first + 1);
    }

    Words split (std::string_view s)
    {
        Words words;
        while (! (s = trim (s)).empty())
        {
            const auto end = std::min (s.find_first_of (" \t"), s.size());
            words.push_back (s.substr (0, end));
            s.remove_prefix (end);
        }
        return words;
    }

    std::optional<float> number (std::string_view s)
    {
        // std::from_chars for float is missing from older Apple libraries.
        std::istringstream in { std::string (s) };
        in.imbue (std::locale::classic());
        float value = 0.0f;
        return in >> value && in.peek() == std::istringstream::traits_type::eof() ? std::optional (value) : std::nullopt;
    }

    std::string simplified (std::string_view s)
    {
        std::string out (s);
        std::transform (out.begin(), out.end(), out.begin(), [] (char c) { return c == '_' ? ' ' : c >= 'A' && c <= 'Z' ? static_cast<char> (c - 'A' + 'a') : c; });
        return out;
    }

    constexpr std::array<std::pair<std::string_view, std::string_view>, 7> kShortNames
        {{ { "saw", "sawtooth" }, { "tri", "triangle" }, { "sqr", "square" }, { "s&h", "sample & hold" }, { "rsaw", "reverse saw" }, { "exp", "exponential" }, { "log", "logarithmic" } }};

    /** Unlike fromText() for parameters, this refuses what it does not understand and what is out of range. */
    std::optional<float> valueOf (const ParameterSpec& spec, std::string_view text)
    {
        if (spec.scale == ParamScale::choice)
        {
            auto wanted = simplified (text);
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                for (std::size_t i = 0; i < spec.choices.size(); ++i)
                    if (const auto choice = simplified (spec.choices[i]); choice == wanted || choice == wanted + "'")
                        return static_cast<float> (i);
                for (const auto& [brief, full] : kShortNames)
                    if (wanted == brief)
                        wanted = full;
            }
            return std::nullopt;
        }
        const auto value = number (text);
        return value && *value >= spec.min && *value <= spec.max ? value : std::nullopt;
    }

    constexpr std::array<std::string_view, kNumMatrixSources> kSources
        { "lfo1", "lfo2", "lfo3", "lfo4", "env1", "env2", "env3", "env4", "vel", "wheel", "press", "bend", "timbre", "pedal", "key", "random", "noise", "seqa", "seqb" };
    constexpr std::array<std::string_view, kNumMatrixDestinations> kDestinations
        { "pitch", "p1", "p2", "p3", "p4", "width", "cutoff", "reso", "drive", "multi", "level", "pan", "rate1", "rate2", "rate3", "rate4" };

    class Reader
    {
    public:
        explicit Reader (Preset& preset) : p (preset) {}

        bool line (std::string_view text)
        {
            const auto words = split (text);
            const auto kind  = words.front();
            const Words args (words.begin() + 1, words.end());

            if (kind.size() == 2 && kind[1] >= '1' && kind[1] <= '4')
            {
                const auto n = std::string (1, kind[1]);
                if (kind[0] == 'o') return section ("vco" + n + ".", { "waveform", "range", "level" }, args);
                if (kind[0] == 'e') return section ("env" + n + ".", { "attack", "decay", "sustain", "release" }, args);
                if (kind[0] == 'l') return lfo ("lfo" + n + ".", args);
            }
            if (kind == "n") return section ("noise.", { "type", "level" }, args);
            if (kind == "f") return section ("filter.", { "cutoff", "resonance", "env", "track" }, args);
            if (kind == "x") return section ("", {}, args);
            if (kind == "v") return section ("master.", { "level" }, args);
            if (kind == "q") return section ("", { "seq.mode", "seq.rate" }, args);
            if (kind == "a") return set ("arp.on", "on") && section ("", { "arp.mode", "arp.octaves", "arp.rate" }, args);
            if (kind == "fx") return effect (args);
            if (kind == "fo") return effectOrder (args);
            if (kind == "m") return matrix (args);
            if (kind == "k") return macro (args);
            if (kind == "s") return pattern (args);
            if (kind == "sa") return lane (args, &Step::modA);
            if (kind == "sb") return lane (args, &Step::modB);
            if (kind == "sc") return lane (args, &Step::cutoff);
            if (kind == "+") return module (args);
            if (kind == "~") return cable (args);
            if (kind == "!") return unplug (args);
            if (kind == "c") return control (args);
            if (kind == "=" && args.size() == 1)
                if (auto* const m = p.patch.findModule (args[0]))
                    return m->shared = true;
            return false;
        }

    private:
        bool set (const std::string& id, std::string_view text)
        {
            const auto parameter = findParameter (id == "mode" ? "voice.mode" : std::string_view (id));
            const auto value     = parameter && ! isSetup (*parameter) ? valueOf (specFor (*parameter), text) : std::nullopt;
            if (value)
                p.values[indexOf (*parameter)] = *value;
            return value.has_value();
        }

        /** Values in the usual order, then "name=value" for the rest. */
        bool section (const std::string& prefix, std::initializer_list<const char*> order, const Words& args)
        {
            auto next = order.begin();
            for (const auto arg : args)
                if (const auto equals = arg.find ('='); equals != std::string_view::npos)
                {
                    if (! set (prefix + std::string (arg.substr (0, equals)), arg.substr (equals + 1)))
                        return false;
                }
                else if (next == order.end() || ! set (prefix + *next++, arg))
                    return false;
            return true;
        }

        bool lfo (const std::string& prefix, const Words& args)
        {
            if (args.size() < 2 || ! set (prefix + "wave", args[0]) || ! (set (prefix + "rate", args[1]) || set (prefix + "sync", args[1])))
                return false;
            return section (prefix, {}, Words (args.begin() + 2, args.end()));
        }

        bool effect (const Words& args)
        {
            if (args.empty())
                return false;
            const std::string name (args[0]);
            Words rest (args.begin() + 1, args.end());
            if (! set (name + ".on", "on"))
                return false;
            if (name == "delay" && rest.size() >= 2)
            {
                // Milliseconds or a note length.
                if (! set ("delay.type", rest[0]) || ! (set ("delay.time", rest[1]) || set ("delay.sync", rest[1])))
                    return false;
                rest.erase (rest.begin(), rest.begin() + 2);
                return section ("delay.", { "feedback", "mix" }, rest);
            }
            const auto prefix = name + ".";
            if (name == "sat" || name == "dist")
                return section (prefix, { "type", "drive", "mix" }, rest);
            if (name == "crush")
                return section (prefix, { "bits", "rate", "mix" }, rest);
            if (name == "phaser" || name == "flanger" || name == "chorus")
                return section (prefix, { "rate", "depth", "mix" }, rest);
            if (name == "reverb")
                return section (prefix, { "type", "decay", "mix" }, rest);
            return name == "stereo" && section (prefix, { "width" }, rest);
        }

        bool effectOrder (const Words& args)
        {
            constexpr std::array<std::string_view, kNumEffects> names { "sat", "dist", "crush", "phaser", "flanger", "chorus", "delay", "reverb", "stereo" };
            std::vector<std::size_t> order;
            for (const auto arg : args)
            {
                const auto unit = static_cast<std::size_t> (std::find (names.begin(), names.end(), arg) - names.begin());
                if (unit == names.size() || std::find (order.begin(), order.end(), unit) != order.end())
                    return false;
                order.push_back (unit);
            }
            for (std::size_t unit = 0; unit < names.size(); ++unit)
                if (std::find (order.begin(), order.end(), unit) == order.end())
                    order.push_back (unit);
            for (std::size_t place = 0; place < order.size(); ++place)
                p.values[indexOf (fxPlaceParam (place))] = static_cast<float> (order[place]);
            return ! args.empty();
        }

        bool matrix (const Words& args)
        {
            if (args.size() < 3 || slot >= kNumMatrixSlots)
                return false;
            const auto from   = std::find (kSources.begin(), kSources.end(), args[0]);
            const auto to     = std::find (kDestinations.begin(), kDestinations.end(), args[1]);
            const auto amount = number (args[2]);
            if (from == kSources.end() || to == kDestinations.end() || ! amount || std::abs (*amount) > 100.0f)
                return false;
            const auto put = [this] (MatrixParam q, float v) { p.values[indexOf (matrixParam (slot, q))] = v; };
            put (MatrixParam::source, static_cast<float> (from - kSources.begin() + 1));
            put (MatrixParam::destination, static_cast<float> (to - kDestinations.begin() + 1));
            put (MatrixParam::amount, *amount);
            for (std::size_t i = 3; i < args.size(); ++i)
            {
                if (args[i] == "quarter")     put (MatrixParam::scale, 1.0f);
                else if (args[i] == "fine")   put (MatrixParam::scale, 2.0f);
                else if (args[i] == "uni")    put (MatrixParam::polarity, 1.0f);
                else if (args[i] == "bi")     put (MatrixParam::polarity, 2.0f);
                else if (args[i] == "exp")    put (MatrixParam::curve, 1.0f);
                else if (args[i] == "log")    put (MatrixParam::curve, 2.0f);
                else if (args[i] == "scurve") put (MatrixParam::curve, 3.0f);
                else return false;
            }
            ++slot;
            return true;
        }

        bool macro (const Words& args)
        {
            if (args.size() < 3 || args.size() % 2 == 0 || nextMacro >= kNumMacros)
                return false;
            for (std::size_t i = 1; i + 1 < args.size(); i += 2)
            {
                const auto target = findParameter (args[i]);
                const auto amount = number (args[i + 1]);
                if (! target || ! amount || std::abs (*amount) > 100.0f || ! p.macros.add (nextMacro, *target, *amount / 100.0f))
                    return false;
            }
            std::string name (args[0]);
            std::replace (name.begin(), name.end(), '_', ' ');
            p.macroNames[nextMacro++] = name;
            return true;
        }

        [[nodiscard]] static std::optional<std::size_t> letter (const Words& args)
        {
            return args.size() >= 2 && args[0].size() == 1 && args[0][0] >= 'A' && args[0][0] <= 'H' ? std::optional (static_cast<std::size_t> (args[0][0] - 'A')) : std::nullopt;
        }

        bool pattern (const Words& args)
        {
            const auto index = letter (args);
            if (! index || args.size() > Pattern::kMaxSteps + 1)
                return false;
            auto& target  = p.sequence.patterns[*index];
            target.length = static_cast<int> (args.size() - 1);
            for (std::size_t i = 1; i < args.size(); ++i)
            {
                auto word  = args[i];
                auto& step = target.steps[i - 1];
                if (word == ".")
                {
                    step.on = false;
                    continue;
                }
                const auto end   = std::min (word.find_first_not_of ("-0123456789"), word.size());
                const auto pitch = number (word.substr (0, end));
                if (! pitch || std::abs (*pitch) > 36.0f)
                    return false;
                step.pitch = static_cast<int> (*pitch);
                for (word.remove_prefix (end); ! word.empty();)
                {
                    const auto mark = word.front();
                    word.remove_prefix (1);
                    if (mark == '!')       step.velocity = 1.0f;
                    else if (mark == ',')  step.velocity = 0.45f;
                    else if (mark == '~')  step.glide = true;
                    else if (mark == '_')  step.gate = 1.0f;
                    else if (mark == '\'') step.gate = 0.2f;
                    else if (mark == 'x' || mark == '?')
                    {
                        const auto digits = std::min (word.find_first_not_of ("0123456789"), word.size());
                        const auto value  = number (word.substr (0, digits));
                        if (! value)
                            return false;
                        (mark == 'x' ? static_cast<void> (step.ratchet = static_cast<int> (*value)) : static_cast<void> (step.probability = *value / 100.0f));
                        word.remove_prefix (digits);
                    }
                    else
                        return false;
                }
            }
            const auto before = target;
            sanitise (target);
            return target == before;
        }

        bool lane (const Words& args, float Step::* member)
        {
            const auto index = letter (args);
            if (! index)
                return false;
            // Shorter than the pattern: the lane repeats.
            auto& target = p.sequence.patterns[*index];
            for (std::size_t i = 0; i < static_cast<std::size_t> (target.length); ++i)
            {
                const auto value = number (args[1 + i % (args.size() - 1)]);
                if (! value || std::abs (*value) > 100.0f)
                    return false;
                target.steps[i].*member = *value / 100.0f;
            }
            return true;
        }

        bool module (const Words& args)
        {
            const auto* type = args.size() >= 2 ? findModuleType (args[1]) : nullptr;
            if (type == nullptr || ! type->canBeAdded || p.patch.typeOf (args[0]) != nullptr)
                return false;
            PatchModule m { std::string (args[0]), std::string (args[1]), {}, std::vector<int> (type->parameters.size(), -1), false };
            for (const auto& parameter : type->parameters)
                m.values.push_back (specOf (parameter).def);
            for (std::size_t i = 2; i < args.size(); ++i)
            {
                const auto equals = args[i].find ('=');
                const auto index  = equals != std::string_view::npos ? findParameter (*type, args[i].substr (0, equals)) : std::nullopt;
                const auto value  = index ? valueOf (specOf (type->parameters[*index]), args[i].substr (equals + 1)) : std::nullopt;
                if (! value)
                    return false;
                m.values[*index] = *value;
            }
            p.patch.modules.push_back (std::move (m));
            return true;
        }

        [[nodiscard]] static std::optional<Jack> jack (std::string_view s)
        {
            const auto dot = s.find ('.');
            return dot != std::string_view::npos ? std::optional (Jack { std::string (s.substr (0, dot)), std::string (s.substr (dot + 1)) }) : std::nullopt;
        }

        bool cable (const Words& args)
        {
            const auto from = args.size() >= 2 ? jack (args[0]) : std::nullopt, to = args.size() >= 2 ? jack (args[1]) : std::nullopt;
            const auto gain = args.size() == 3 ? number (args[2]) : std::optional (1.0f);
            if (! from || ! to || ! gain || args.size() > 3)
                return false;
            p.patch.cables.push_back ({ *from, *to, *gain });
            return true;
        }

        bool unplug (const Words& args)
        {
            const auto from = args.size() == 2 ? jack (args[0]) : std::nullopt, to = args.size() == 2 ? jack (args[1]) : std::nullopt;
            return from && to && std::erase_if (p.patch.cables, [&] (const auto& c) { return c.joins (*from, *to); }) > 0;
        }

        bool control (const Words& args)
        {
            auto* const m      = args.size() == 3 ? p.patch.findModule (args[0]) : nullptr;
            const auto* type   = m != nullptr ? findModuleType (m->type) : nullptr;
            const auto index   = type != nullptr ? findParameter (*type, args[1]) : std::nullopt;
            const auto which   = index ? number (args[2]) : std::nullopt;
            if (! which || *which < 1.0f || *which > static_cast<float> (kNumPatchControls))
                return false;
            const auto slotIndex = static_cast<std::size_t> (*which) - 1;
            m->controls[*index]  = static_cast<int> (slotIndex);
            // The control starts where the module's own value stands.
            const auto id = indexOf (controlParam (slotIndex));
            p.values[id]  = 100.0f * toNormalised (specOf (type->parameters[*index]), m->values[*index]);
            return true;
        }

        Preset& p;
        std::size_t slot = 0, nextMacro = 0;
    };
}

std::vector<BankEntry> splitBank (std::string_view bank)
{
    std::vector<BankEntry> entries;
    auto at = bank.find ("# ");
    while (at != std::string_view::npos)
    {
        const auto next = bank.find ("\n# ", at);
        auto entry      = bank.substr (at + 2, next == std::string_view::npos ? next : next - at - 2);
        const auto end  = std::min (entry.find ('\n'), entry.size());
        auto title      = entry.substr (0, end);
        BankEntry e;
        e.body = entry.substr (end);
        for (auto* part : { &e.name, &e.tags, &e.description })
        {
            const auto bar = std::min (title.find ('|'), title.size());
            *part          = trim (title.substr (0, bar));
            title.remove_prefix (std::min (bar + 1, title.size()));
        }
        entries.push_back (e);
        at = next == std::string_view::npos ? next : next + 1;
    }
    return entries;
}

Preset readBankEntry (std::string_view category, const BankEntry& entry, std::vector<std::string>& problems)
{
    Preset p;
    p.name        = entry.name;
    p.category    = category;
    p.author      = "Factory";
    p.description = entry.description;
    for (const auto tag : split (entry.tags))
        p.tags.emplace_back (tag);
    p.macros     = {};
    p.macroNames = {};
    p.values[indexOf (vcoParam (0, VcoParam::level))] = 0.0f;
    p.values[indexOf (vcoParam (1, VcoParam::level))] = 0.0f;

    Reader reader (p);
    for (auto rest = entry.body; ! rest.empty();)
    {
        const auto end  = std::min (rest.find ('\n'), rest.size());
        const auto line = trim (rest.substr (0, end));
        rest.remove_prefix (std::min (end + 1, rest.size()));
        if (! line.empty() && ! reader.line (line))
            problems.push_back (p.name + ": " + std::string (line));
    }
    for (const auto& problem : repair (p.patch))
        problems.push_back (p.name + ": " + problem);
    fillMacros (p);
    return p;
}

} // namespace mm
