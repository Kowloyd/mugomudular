#include "graph/Patch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <locale>
#include <sstream>
#include <utility>

namespace mm
{

namespace
{
    constexpr std::string_view kHeader = "moog-patch";
    constexpr int kVersion = 3;

    std::string describe (const Cable& c)
    {
        return c.from.module + " " + c.from.port + " -> " + c.to.module + " " + c.to.port;
    }

    bool isValidId (std::string_view id) noexcept
    {
        return ! id.empty() && id.size() <= 32 && std::all_of (id.begin(), id.end(), [] (char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        });
    }

    std::string checkModule (const Patch& patch, std::size_t index)
    {
        const auto& m    = patch.modules[index];
        const auto* type = findModuleType (m.type);

        if (index >= Patch::kMaxModules)
            return "too many modules: " + m.id;
        if (! isValidId (m.id))
            return "unusable module name: " + m.id;
        if (type == nullptr || ! type->canBeAdded)
            return "unknown module type: " + m.type;
        if (findRackModule (m.id) != nullptr)
            return "name belongs to the cabinet: " + m.id;
        for (std::size_t i = 0; i < index; ++i)
            if (patch.modules[i].id == m.id)
                return "name used twice: " + m.id;
        if (m.values.size() != type->parameters.size() || m.controls.size() != type->parameters.size())
            return "wrong number of settings: " + m.id;
        return {};
    }

    std::string checkCable (const Patch& patch, std::size_t index)
    {
        const auto& c     = patch.cables[index];
        const auto* from  = patch.typeOf (c.from.module);
        const auto* to    = patch.typeOf (c.to.module);

        if (index >= Patch::kMaxCables)
            return "too many cables: " + describe (c);
        if (from == nullptr || to == nullptr)
            return "no such module: " + describe (c);
        if (! findOutput (*from, c.from.port))
            return "no such output: " + describe (c);
        if (! findInput (*to, c.to.port))
            return "no such input: " + describe (c);
        if (! std::isfinite (c.gain) || std::abs (c.gain) > Patch::kMaxGain)
            return "gain out of range: " + describe (c);
        for (std::size_t i = 0; i < index; ++i)
            if (patch.cables[i].joins (c.from, c.to))
                return "connected twice: " + describe (c);
        return {};
    }

    std::string checkBypass (const Patch& patch, std::size_t index)
    {
        const auto& id   = patch.bypassed[index];
        const auto* type = patch.typeOf (id);
        if (type == nullptr || type->info->inputs.empty() || type->info->outputs.empty())
            return "cannot be bypassed: " + id;
        if (std::find (patch.bypassed.begin(), patch.bypassed.begin() + static_cast<std::ptrdiff_t> (index), id)
            != patch.bypassed.begin() + static_cast<std::ptrdiff_t> (index))
            return "bypassed twice: " + id;
        return {};
    }

    /** Checks every element. With `remove` set, erases the bad ones as it goes. */
    template <typename Items, typename Check>
    void sweep (Items& items, Check&& check, std::vector<std::string>& problems, bool remove)
    {
        for (std::size_t i = 0; i < items.size();)
        {
            auto problem = check (i);
            if (problem.empty())
            {
                ++i;
                continue;
            }
            problems.push_back (std::move (problem));
            if (remove)
                items.erase (items.begin() + static_cast<std::ptrdiff_t> (i));
            else
                ++i;
        }
    }

    std::vector<std::string> examine (Patch& patch, bool remove)
    {
        std::vector<std::string> problems;
        sweep (patch.modules, [&] (std::size_t i) { return checkModule (patch, i); }, problems, remove);
        sweep (patch.cables, [&] (std::size_t i) { return checkCable (patch, i); }, problems, remove);
        sweep (patch.bypassed, [&] (std::size_t i) { return checkBypass (patch, i); }, problems, remove);
        return problems;
    }
}

namespace
{
    /** Cables of the modules that joined the cabinet with version 2 of the text form. */
    void addModulationWiring (Patch& p)
    {
        const auto cable = [&] (const char* from, const char* out, const char* to, const char* in)
        {
            p.cables.push_back ({ { from, out }, { to, in }, 1.0f });
        };

        for (const auto* lfo : { "lfo1", "lfo2", "lfo3", "lfo4" })
        {
            cable ("keyboard", "trigger", lfo, "reset");
            cable (lfo, "out", "matrix", lfo);
        }
        for (const auto* env : { "env1", "env2", "env3", "env4" })
            cable (env, "out", "matrix", env);
        for (const auto* port : { "velocity", "wheel", "pressure", "bend", "timbre", "pedal", "random" })
            cable ("keyboard", port, "matrix", port);
        cable ("keyboard", "pitch", "matrix", "key");
        cable ("noise", "out", "matrix", "noise");

        constexpr std::array<std::array<const char*, 2>, 4> vcos {{ { "vco1", "pitch1" }, { "vco2", "pitch2" }, { "vco3", "pitch3" }, { "vco4", "pitch4" } }};
        for (const auto& [vco, own] : vcos)
        {
            cable ("matrix", "pitch", vco, "tune");
            cable ("matrix", own, vco, "tune");
            cable ("matrix", "width", vco, "width");
        }
        cable ("matrix", "cutoff", "filter", "cutoff");
        cable ("matrix", "resonance", "filter", "resonance");
        cable ("matrix", "drive", "filter", "drive");
        cable ("matrix", "multi", "multimode", "cutoff");
        cable ("matrix", "level", "amp", "level");
        cable ("matrix", "pan", "output", "pan");
        cable ("matrix", "rate1", "lfo1", "rate");
        cable ("matrix", "rate2", "lfo2", "rate");
        cable ("matrix", "rate3", "lfo3", "rate");
        cable ("matrix", "rate4", "lfo4", "rate");
    }
}

namespace
{
    /** Likewise for version 3. */
    void addSequencerWiring (Patch& p)
    {
        p.cables.push_back ({ { "sequencer", "a" }, { "matrix", "seqa" }, 1.0f });
        p.cables.push_back ({ { "sequencer", "b" }, { "matrix", "seqb" }, 1.0f });
        p.cables.push_back ({ { "sequencer", "cutoff" }, { "filter", "cutoff" }, 1.0f });
    }
}

Patch Patch::classic()
{
    Patch p;
    const auto cable = [&] (const char* from, const char* out, const char* to, const char* in)
    {
        p.cables.push_back ({ { from, out }, { to, in }, 1.0f });
    };

    for (const auto* env : { "env1", "env2", "env3", "env4" })
        for (const auto* port : { "gate", "trigger", "velocity" })
            cable ("keyboard", port, env, port);

    for (const auto* vco : { "vco1", "vco2", "vco3", "vco4" })
    {
        cable ("keyboard", "pitch", vco, "pitch");
        cable ("keyboard", "tune", vco, "tune");
        cable ("keyboard", "trigger", vco, "reset");
        cable ("env3", "out", vco, "pitch.mod");
        cable ("env3", "out", vco, "pwm.env");
    }

    constexpr std::array<std::array<const char*, 2>, 4> modulators {{ { "vco3", "vco1" }, { "vco3", "vco2" }, { "vco4", "vco3" }, { "noise", "vco4" } }};
    for (const auto& [source, vco] : modulators)
        for (const auto* port : { "fm.exp", "fm.lin", "pwm.osc" })
            cable (source, "out", vco, port);

    cable ("vco3", "sync", "vco1", "sync");
    cable ("vco1", "sync", "vco2", "sync");
    cable ("vco4", "sync", "vco3", "sync");

    cable ("vco3", "out", "vibrato", "osc");
    cable ("keyboard", "wheel", "vibrato", "wheel");
    cable ("keyboard", "pressure", "vibrato", "pressure");
    cable ("vibrato", "out", "vco1", "tune");
    cable ("vibrato", "out", "vco2", "tune");

    for (const auto* source : { "vco1", "vco2", "vco3", "vco4", "noise", "external" })
        cable (source, "out", "mixer", source);
    cable ("amp", "out", "mixer", "feedback");

    cable ("mixer", "out", "filter", "in");
    cable ("keyboard", "pitch", "filter", "pitch");
    cable ("keyboard", "tune", "filter", "pitch");
    cable ("keyboard", "cutoff", "filter", "cutoff");
    cable ("env2", "out", "filter", "env");
    cable ("vco3", "out", "filter", "fm.osc");
    cable ("noise", "out", "filter", "fm.noise");

    cable ("filter", "out", "multimode", "in");
    cable ("keyboard", "pitch", "multimode", "pitch");
    cable ("keyboard", "tune", "multimode", "pitch");
    cable ("env4", "out", "multimode", "env");

    cable ("multimode", "out", "bank", "in");
    cable ("bank", "out", "amp", "in");
    cable ("mixer", "direct", "amp", "in");
    cable ("env1", "out", "amp", "gain");
    cable ("vco3", "out", "amp", "mod");
    cable ("amp", "out", "output", "in");
    addModulationWiring (p);
    addSequencerWiring (p);
    return p;
}

const PatchModule* Patch::findModule (std::string_view id) const noexcept
{
    const auto found = std::find_if (modules.begin(), modules.end(), [id] (const auto& m) { return m.id == id; });
    return found != modules.end() ? &*found : nullptr;
}

PatchModule* Patch::findModule (std::string_view id) noexcept
{
    return const_cast<PatchModule*> (std::as_const (*this).findModule (id));
}

const ModuleType* Patch::typeOf (std::string_view id) const noexcept
{
    if (const auto* rack = findRackModule (id))
        return rack->type;
    const auto* added = findModule (id);
    return added != nullptr ? findModuleType (added->type) : nullptr;
}

bool Patch::isBypassed (std::string_view id) const noexcept
{
    return std::find (bypassed.begin(), bypassed.end(), id) != bypassed.end();
}

PatchModule* Patch::addModule (std::string_view typeId)
{
    const auto* type = findModuleType (typeId);
    if (type == nullptr || ! type->canBeAdded || modules.size() >= kMaxModules)
        return nullptr;

    // "filter.904" becomes "filter-904-1"; dots would be confusing next to port names.
    std::string stem (typeId);
    std::replace (stem.begin(), stem.end(), '.', '-');
    if (stem.back() >= '0' && stem.back() <= '9')
        stem += '-';
    int number = 1;
    while (typeOf (stem + std::to_string (number)) != nullptr)
        ++number;

    PatchModule m { stem + std::to_string (number), std::string (typeId), {}, {}, false };
    for (const auto& parameter : type->parameters)
        m.values.push_back (specOf (parameter).def);
    m.controls.assign (type->parameters.size(), -1);
    modules.push_back (std::move (m));
    return &modules.back();
}

bool Patch::removeModule (std::string_view id)
{
    const auto count = modules.size();
    std::erase_if (modules, [id] (const auto& m) { return m.id == id; });
    if (modules.size() == count)
        return false;
    std::erase_if (cables, [id] (const auto& c) { return c.from.module == id || c.to.module == id; });
    std::erase_if (bypassed, [id] (const auto& b) { return b == id; });
    return true;
}

std::vector<std::string> validate (const Patch& patch)
{
    auto copy = patch;
    return examine (copy, false);
}

std::vector<std::string> repair (Patch& patch)
{
    return examine (patch, true);
}

std::string toText (const Patch& patch)
{
    std::ostringstream out;
    out.imbue (std::locale::classic());
    out.precision (9);
    out << kHeader << ' ' << kVersion << '\n';

    for (const auto& m : patch.modules)
    {
        out << "module " << m.id << ' ' << m.type << '\n';
        const auto* type = findModuleType (m.type);
        for (std::size_t i = 0; type != nullptr && i < type->parameters.size() && i < m.values.size(); ++i)
        {
            out << "value " << m.id << ' ' << type->parameters[i].id << ' ' << m.values[i] << '\n';
            if (i < m.controls.size() && m.controls[i] >= 0)
                out << "control " << m.id << ' ' << type->parameters[i].id << ' ' << m.controls[i] + 1 << '\n';
        }
    }
    for (const auto& m : patch.modules)
        if (m.shared)
            out << "shared " << m.id << '\n';
    for (const auto& c : patch.cables)
        out << "cable " << c.from.module << ' ' << c.from.port << ' ' << c.to.module << ' ' << c.to.port << ' ' << c.gain << '\n';
    for (const auto& id : patch.bypassed)
        out << "bypass " << id << '\n';
    return out.str();
}

bool fromText (std::string_view text, Patch& patch, std::vector<std::string>& problems)
{
    std::istringstream lines { std::string (text) };
    std::string line;
    std::string header;
    int version = 0;

    if (! std::getline (lines, line))
        return false;
    std::istringstream first (line);
    if (! (first >> header >> version) || header != kHeader || version < 1)
        return false;

    Patch result;
    while (std::getline (lines, line))
    {
        std::istringstream words (line);
        words.imbue (std::locale::classic());
        std::string keyword, id;
        if (! (words >> keyword))
            continue;

        bool understood = false;
        if (keyword == "module")
        {
            std::string typeId;
            if (words >> id >> typeId)
            {
                understood = true;
                PatchModule m { id, typeId, {}, {}, false };
                if (const auto* type = findModuleType (typeId))
                {
                    for (const auto& parameter : type->parameters)
                        m.values.push_back (specOf (parameter).def);
                    m.controls.assign (type->parameters.size(), -1);
                }
                result.modules.push_back (std::move (m));
            }
        }
        else if (keyword == "value" || keyword == "control")
        {
            std::string parameterId;
            float number = 0.0f;
            if (words >> id >> parameterId >> number)
                if (auto* m = result.findModule (id))
                    if (const auto* type = findModuleType (m->type))
                        if (const auto index = findParameter (*type, parameterId))
                        {
                            understood = true;
                            if (keyword == "value")
                                m->values[*index] = sanitise (specOf (type->parameters[*index]), number);
                            else if (number >= 1.0f && number <= static_cast<float> (kNumPatchControls))
                                m->controls[*index] = static_cast<int> (number) - 1;
                        }
        }
        else if (keyword == "cable")
        {
            Cable c;
            if (words >> c.from.module >> c.from.port >> c.to.module >> c.to.port >> c.gain)
            {
                understood = true;
                result.cables.push_back (std::move (c));
            }
        }
        else if (keyword == "shared" && words >> id)
        {
            if (auto* m = result.findModule (id))
                understood = m->shared = true;
        }
        else if (keyword == "bypass" && words >> id)
        {
            understood = true;
            result.bypassed.push_back (id);
        }

        if (! understood)
            problems.push_back ("skipped: " + line);
    }

    // Older versions did not have these modules, so they cannot have meant to leave them unconnected.
    if (version < 2)
        addModulationWiring (result);
    if (version < 3)
        addSequencerWiring (result);

    for (auto& problem : repair (result))
        problems.push_back (std::move (problem));
    patch = std::move (result);
    return true;
}

} // namespace mm
