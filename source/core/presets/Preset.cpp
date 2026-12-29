#include "presets/Preset.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace mm
{

namespace
{
    constexpr std::string_view kHeader = "moog-preset";
    constexpr int kVersion = 1;

    enum class Needs { nothing, reverb, delay, filter, amplifier, second, pitch, steps };

    struct UsualMacro
    {
        const char* name;
        std::array<std::pair<ParamId, float>, 2> targets; ///< an amount of 0 ends the list
        Needs needs = Needs::nothing;                     ///< without which it would do nothing
    };

    constexpr std::array<UsualMacro, 16> kUsualMacros
    {{
        { "Brightness", {{ { ParamId::filterCutoff, 0.3f }, {} }}, Needs::filter },
        { "Resonance",  {{ { ParamId::filterResonance, 0.5f }, {} }}, Needs::filter },
        { "Contour",    {{ { ParamId::filterEnv, 0.2f }, {} }}, Needs::filter },
        { "Space",      {{ { ParamId::reverbMix, 0.3f }, { ParamId::reverbDecay, 0.12f } }}, Needs::reverb },
        { "Echo",       {{ { ParamId::delayMix, 0.25f }, { ParamId::delayFeedback, 0.15f } }}, Needs::delay },
        { "Swing",      {{ { ParamId::seqSwing, 0.6f }, {} }}, Needs::steps },
        { "Attack",     {{ { envParam (0, EnvParam::attack), 0.5f }, {} }}, Needs::amplifier },
        { "Release",    {{ { envParam (0, EnvParam::release), 0.4f }, { envParam (1, EnvParam::release), 0.4f } }}, Needs::amplifier },
        { "Drive",      {{ { ParamId::filterDrive, 0.4f }, {} }}, Needs::filter },
        { "Glide",      {{ { ParamId::glideTime, 0.5f }, {} }}, Needs::pitch },
        { "Detune",     {{ { vcoParam (1, VcoParam::fine), 0.15f }, {} }}, Needs::second },
        { "Noise",      {{ { ParamId::noiseLevel, 0.4f }, {} }}, Needs::filter },
        { "Analog",     {{ { ParamId::analogAmount, 0.75f }, {} }}, Needs::pitch },
        { "Touch",      {{ { envParam (0, EnvParam::velocity), 0.7f }, {} }}, Needs::amplifier },
        { "Decay",      {{ { envParam (0, EnvParam::decay), 0.25f }, { envParam (0, EnvParam::sustain), -0.5f } }}, Needs::amplifier },
        { "Softness",   {{ { ParamId::masterLevel, -0.1f }, {} }} },
    }};

    bool has (const Preset& p, Needs needs)
    {
        const auto value = [&p] (ParamId id) { return p.values[indexOf (id)]; };
        const auto level = [&] (std::size_t vco) { return value (vcoParam (vco, VcoParam::level)); };
        const auto tuned = [&] (std::size_t vco) { return level (vco) > 0.0f && value (vcoParam (vco, VcoParam::keyboard)) != 0.0f; };
        const bool rings = value (ParamId::ringLevel) > 0.0f, runs = value (ParamId::seqMode) != 0.0f && value (ParamId::seqNotes) != 0.0f;
        switch (needs)
        {
            case Needs::nothing: return true;
            case Needs::reverb:  return value (ParamId::reverbSwitch) != 0.0f;
            case Needs::delay:   return value (ParamId::delaySwitch) != 0.0f;
            case Needs::filter:  return level (0) + level (1) + level (2) + level (3) + value (ParamId::noiseLevel) + value (ParamId::feedback) > 0.0f || rings;
            case Needs::amplifier:
                return std::any_of (p.patch.cables.begin(), p.patch.cables.end(), [] (const auto& c) { return c.joins ({ "env1", "out" }, { "amp", "gain" }); });
            case Needs::second:  return level (1) > 0.0f || rings;
            case Needs::pitch:   return ! runs && (tuned (0) || tuned (1) || tuned (2) || tuned (3) || rings || value (ParamId::filterTrack) >= 95.0f);
            case Needs::steps:   return runs;
        }
        return true;
    }

    std::string trimmed (std::string_view s)
    {
        const auto first = s.find_first_not_of (" \t\r\n");
        return first == std::string_view::npos ? std::string() : std::string (s.substr (first, s.find_last_not_of (" \t\r\n") - first + 1));
    }

    /** A text that takes one line in the file. */
    std::string onOneLine (std::string s)
    {
        std::replace_if (s.begin(), s.end(), [] (char c) { return static_cast<unsigned char> (c) < 32; }, ' ');
        return trimmed (s);
    }

    float between (float a, float b, float t) noexcept { return t <= 0.0f ? a : t >= 1.0f ? b : a + (b - a) * t; }

    float between (const ParameterSpec& spec, float a, float b, float t)
    {
        if (a == b || t <= 0.0f)
            return a;
        if (t >= 1.0f)
            return b;
        if (spec.scale == ParamScale::choice)
            return t < 0.5f ? a : b;
        return sanitise (spec, fromNormalised (spec, between (toNormalised (spec, a), toNormalised (spec, b), t)));
    }

    /** Everything of both patches at once; what belongs to only one of them fades with the position. */
    Patch blend (const Patch& a, Patch b, float t)
    {
        Patch result = a;
        for (auto& m : b.modules)
        {
            auto* const twin = result.findModule (m.id);
            if (twin != nullptr && twin->type == m.type && twin->shared == m.shared)
            {
                const auto* type = findModuleType (m.type);
                for (std::size_t i = 0; type != nullptr && i < type->parameters.size() && i < m.values.size() && i < twin->values.size(); ++i)
                    twin->values[i] = between (specOf (type->parameters[i]), twin->values[i], m.values[i], t);
                if (t >= 0.5f)
                    twin->controls = m.controls;
                continue;
            }

            if (twin != nullptr)
            {
                // Another module of the same name.
                const auto old = m.id;
                auto name      = old + "-b";
                while (result.typeOf (name) != nullptr || b.typeOf (name) != nullptr)
                    name += 'b';
                for (auto& c : b.cables)
                {
                    if (c.from.module == old)
                        c.from.module = name;
                    if (c.to.module == old)
                        c.to.module = name;
                }
                std::replace (b.bypassed.begin(), b.bypassed.end(), old, name);
                m.id = name;
            }
            result.modules.push_back (m);
        }

        const auto numOwn = result.cables.size();
        for (std::size_t i = 0; i < numOwn; ++i)
        {
            auto& c          = result.cables[i];
            const auto other = std::find_if (b.cables.begin(), b.cables.end(), [&] (const auto& o) { return o.joins (c.from, c.to); });
            c.gain           = between (c.gain, other != b.cables.end() ? other->gain : 0.0f, t);
        }
        for (const auto& c : b.cables)
            if (std::none_of (a.cables.begin(), a.cables.end(), [&] (const auto& o) { return o.joins (c.from, c.to); }))
                result.cables.push_back ({ c.from, c.to, between (0.0f, c.gain, t) });

        if (t >= 0.5f)
            result.bypassed = b.bypassed;
        return result;
    }

    /** An effect that only one of the sounds has does not switch over half way: it stays on and fades. */
    void blendEffects (const Preset& a, const Preset& b, float t, Preset& result)
    {
        struct Unit { ParamId on, last, mix; };
        constexpr std::array<Unit, kNumEffects - 1> units
        {{
            { ParamId::satSwitch, ParamId::satMix, ParamId::satMix }, { ParamId::distSwitch, ParamId::distMix, ParamId::distMix }, { ParamId::crushSwitch, ParamId::crushMix, ParamId::crushMix },
            { ParamId::phaserSwitch, ParamId::phaserMix, ParamId::phaserMix }, { ParamId::flangerSwitch, ParamId::flangerMix, ParamId::flangerMix }, { ParamId::chorusSwitch, ParamId::chorusMix, ParamId::chorusMix },
            { ParamId::delaySwitch, ParamId::delayMix, ParamId::delayMix }, { ParamId::reverbSwitch, ParamId::reverbMix, ParamId::reverbMix },
        }};
        const auto isOnlyInOne = [&] (ParamId on) { return a.values[indexOf (on)] != b.values[indexOf (on)]; };
        for (const auto& unit : units)
            if (isOnlyInOne (unit.on))
            {
                const bool isInB   = b.values[indexOf (unit.on)] != 0.0f;
                const auto& source = isInB ? b : a;
                for (auto i = indexOf (unit.on); i <= indexOf (unit.last); ++i)
                    result.values[i] = source.values[i];
                result.values[indexOf (unit.mix)] *= isInB ? t : 1.0f - t;
            }
        if (isOnlyInOne (ParamId::stereoSwitch))
        {
            // It has no mix, but settings at which it does nothing: the defaults.
            const bool isInB   = b.values[indexOf (ParamId::stereoSwitch)] != 0.0f;
            const auto& source = isInB ? b : a;
            result.values[indexOf (ParamId::stereoSwitch)] = 1.0f;
            for (auto i = indexOf (ParamId::stereoWidth); i <= indexOf (ParamId::stereoSpeed); ++i)
                result.values[i] = between (kParameters[i], kParameters[i].def, source.values[i], isInB ? t : 1.0f - t);
        }
    }

    MacroMap blend (const MacroMap& a, const MacroMap& b, float t)
    {
        MacroMap result;
        for (const auto& [map, share] : { std::pair { &a, 1.0f - t }, std::pair { &b, t } })
            for (std::size_t i = 0; i < map->count; ++i)
            {
                const auto& r    = map->routes[i];
                const auto begin = result.routes.begin(), end = begin + static_cast<std::ptrdiff_t> (result.count);
                const auto same  = std::find_if (begin, end, [&r] (const auto& o) { return o.macro == r.macro && o.target == r.target; });
                if (same != end)
                    same->amount += r.amount * share;
                else if (! result.add (r.macro, r.target, r.amount * share))
                    return t < 0.5f ? a : b; // no room for both
            }
        return result;
    }
}

Preset::Preset()
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        values[i] = kParameters[i].def;
    fillMacros (*this);
}

bool Preset::soundsLike (const Preset& other) const
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (! isSetup (static_cast<ParamId> (i)) && std::abs (toNormalised (kParameters[i], values[i]) - toNormalised (kParameters[i], other.values[i])) > 1.0e-4f)
            return false;
    return macros == other.macros && patch == other.patch && sequence == other.sequence;
}

void fillMacros (Preset& preset)
{
    std::size_t next = 0;
    for (std::size_t m = 0; m < kNumMacros; ++m)
        for (; preset.macroNames[m].empty() && next < kUsualMacros.size(); ++next)
        {
            const auto& usual = kUsualMacros[next];
            const bool isFull  = usual.targets[0].second > 0.0f && toNormalised (specFor (usual.targets[0].first), preset.values[indexOf (usual.targets[0].first)]) > 0.97f;
            const auto isTaken = std::any_of (preset.macros.routes.begin(), preset.macros.routes.begin() + static_cast<std::ptrdiff_t> (preset.macros.count),
                                              [&] (const auto& r) { return r.target == usual.targets[0].first; })
                              || std::find (preset.macroNames.begin(), preset.macroNames.end(), usual.name) != preset.macroNames.end();
            if (isTaken || isFull || ! has (preset, usual.needs))
                continue;
            for (const auto& [target, amount] : usual.targets)
                if (amount != 0.0f)
                    (void) preset.macros.add (m, target, amount);
            preset.macroNames[m] = usual.name;
        }
}

std::string toText (const Preset& p)
{
    std::ostringstream out;
    out.imbue (std::locale::classic());
    out.precision (9);
    out << kHeader << ' ' << kVersion << "\nname " << onOneLine (p.name) << '\n';
    const auto line = [&out] (const char* keyword, const std::string& text)
    {
        if (const auto clean = onOneLine (text); ! clean.empty())
            out << keyword << ' ' << clean << '\n';
    };
    line ("category", p.category);
    line ("author", p.author);
    line ("description", p.description);
    for (const auto& tag : p.tags)
        line ("tag", tag);
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (! isSetup (static_cast<ParamId> (i)))
            out << "set " << kParameters[i].id << ' ' << p.values[i] << '\n';
    for (std::size_t m = 0; m < kNumMacros; ++m)
        out << "macro " << m + 1 << ' ' << onOneLine (p.macroNames[m]) << '\n';
    for (std::size_t i = 0; i < p.macros.count; ++i)
        out << "route " << p.macros.routes[i].macro + 1 << ' ' << specFor (p.macros.routes[i].target).id << ' ' << p.macros.routes[i].amount << '\n';
    out << "begin patch\n" << toText (p.patch) << "end patch\nbegin sequence\n" << toText (p.sequence) << "end sequence\n";
    return out.str();
}

bool fromText (std::string_view text, Preset& preset, std::vector<std::string>& problems)
{
    std::istringstream lines { std::string (text) };
    std::string line, keyword;
    int version = 0;
    if (! std::getline (lines, line))
        return false;
    if (std::istringstream first (line); ! (first >> keyword >> version) || keyword != kHeader || version < 1)
        return false;
    if (version > kVersion)
        problems.push_back ("written by a newer release");

    Preset result;
    result.name.clear();
    result.macroNames = {};
    result.macros     = {};

    while (std::getline (lines, line))
    {
        std::istringstream words (line);
        words.imbue (std::locale::classic());
        if (! (words >> keyword))
            continue;

        const auto rest = [&] { std::string s; std::getline (words, s); return trimmed (s); };
        bool understood = true;

        if (keyword == "name")             result.name = rest();
        else if (keyword == "category")    result.category = rest();
        else if (keyword == "author")      result.author = rest();
        else if (keyword == "description") result.description = rest();
        else if (keyword == "tag")         { if (result.tags.size() < 32) result.tags.push_back (rest()); }
        else if (keyword == "set")
        {
            std::string id;
            float value = 0.0f;
            understood  = false;
            if (words >> id >> value)
                if (const auto parameter = findParameter (id); parameter && ! isSetup (*parameter))
                {
                    result.values[indexOf (*parameter)] = sanitise (specFor (*parameter), value);
                    understood = true;
                }
        }
        else if (keyword == "macro")
        {
            std::size_t number = 0;
            understood = static_cast<bool> (words >> number) && number >= 1 && number <= kNumMacros;
            if (understood)
                result.macroNames[number - 1] = rest();
        }
        else if (keyword == "route")
        {
            std::size_t number = 0;
            std::string id;
            float amount = 0.0f;
            understood   = false;
            if (words >> number >> id >> amount && number >= 1)
                if (const auto target = findParameter (id))
                    understood = result.macros.add (number - 1, *target, amount);
        }
        else if (keyword == "begin")
        {
            const auto section = rest();
            const auto end     = "end " + section;
            std::string body;
            while (std::getline (lines, line) && trimmed (line) != end)
                body += line + '\n';
            if (section == "patch")
                understood = fromText (body, result.patch, problems);
            else if (section == "sequence")
                understood = fromText (body, result.sequence, problems);
            else
                understood = false;
            line = "section " + section;
        }
        else
            understood = false;

        if (! understood)
            problems.push_back ("skipped: " + line);
    }

    if (result.name.empty())
        result.name = "Untitled";
    preset = std::move (result);
    return true;
}

Preset morph (const Preset& a, const Preset& b, float t)
{
    t = std::isfinite (t) ? std::clamp (t, 0.0f, 1.0f) : 0.0f;
    if (t <= 0.0f)
        return a;
    if (t >= 1.0f)
        return b;

    Preset result = t < 0.5f ? a : b; // names, patterns
    for (std::size_t i = 0; i < kNumParams; ++i)
        result.values[i] = between (kParameters[i], a.values[i], b.values[i], t);

    // A slot of the matrix that does something else in the other sound fades out, changes over and fades in.
    for (std::size_t slot = 0; slot < kNumMatrixSlots; ++slot)
    {
        const auto differs = [&] (MatrixParam p) { const auto i = indexOf (matrixParam (slot, p)); return a.values[i] != b.values[i]; };
        if (differs (MatrixParam::source) || differs (MatrixParam::destination) || differs (MatrixParam::scale) || differs (MatrixParam::polarity) || differs (MatrixParam::curve))
        {
            const auto amount     = indexOf (matrixParam (slot, MatrixParam::amount));
            result.values[amount] = t < 0.5f ? a.values[amount] * (1.0f - 2.0f * t) : b.values[amount] * (2.0f * t - 1.0f);
        }
    }

    blendEffects (a, b, t, result);

    if (a.macros == b.macros)
        result.macros = a.macros;
    else
        result.macros = blend (a.macros, b.macros, t);

    if (! (a.patch == b.patch))
    {
        result.patch = blend (a.patch, b.patch, t);
        if (! validate (result.patch).empty()) // both together do not fit into the cabinet
            result.patch = t < 0.5f ? a.patch : b.patch;
    }
    return result;
}

} // namespace mm
