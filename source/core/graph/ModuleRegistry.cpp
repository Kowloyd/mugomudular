#include "graph/ModuleRegistry.h"

#include "modules/ClockModules.h"
#include "modules/EnvelopeModule.h"
#include "modules/FilterBankModule.h"
#include "modules/KeyboardModule.h"
#include "modules/LadderFilterModule.h"
#include "modules/LfoModule.h"
#include "modules/MatrixModule.h"
#include "modules/MixerModule.h"
#include "modules/ModernModules.h"
#include "modules/ModulationModules.h"
#include "modules/MultimodeFilterModule.h"
#include "modules/NoiseModule.h"
#include "modules/StageEnvelopeModule.h"
#include "modules/UtilityModules.h"
#include "modules/VcaModule.h"
#include "modules/VcoModule.h"

#include <algorithm>
#include <array>

namespace mm
{

std::span<const ModuleType* const> moduleTypes() noexcept
{
    static const std::array types {
        &VcoModule::type(), &NoiseModule::type(), &MixerModule::type(), &LadderFilterModule::type(),
        &MultimodeFilterModule::type(), &FilterBankModule::type(), &VcaModule::type(), &EnvelopeModule::type(),
        &StageEnvelopeModule::type(), &LfoModule::type(), &RandomModule::type(), &SampleHoldModule::type(), &SlewModule::type(),
        &AttenuverterModule::type(), &FollowerModule::type(), &ClockModule::type(), &ClockDividerModule::type(), &ClockMultiplierModule::type(),
        &WavefolderModule::type(), &DigitalOscillatorModule::type(), &QuantizerModule::type(),
        &VibratoModule::type(), &MatrixModule::type(), &KeyboardModule::type(), &ControlsModule::type(), &SequencerModule::type(), &ExternalModule::type(), &OutputModule::type() };
    return types;
}

const ModuleType* findModuleType (std::string_view id) noexcept
{
    for (const auto* type : moduleTypes())
        if (type->id == id)
            return type;
    return nullptr;
}

std::span<const RackModule> rackModules() noexcept
{
    // The order decides where a feedback loop is opened: at its first module in this list.
    static const std::array<RackModule, 25> rack
    {{
        { "keyboard",  &KeyboardModule::type(),        0x20c,  0 },
        { "external",  &ExternalModule::type(),        0,      0 },
        { "noise",     &NoiseModule::type(),           0x923,  0 },
        { "vco1",      &VcoModule::type(),             0x921a, 0 },
        { "vco2",      &VcoModule::type(),             0x921b, 1 },
        { "vco3",      &VcoModule::type(),             0x921c, 2 },
        { "vco4",      &VcoModule::type(),             0x921d, 3 },
        { "vibrato",   &VibratoModule::type(),         0,      0 },
        { "env1",      &EnvelopeModule::type(),        0,      0 },
        { "env2",      &EnvelopeModule::type(),        0,      1 },
        { "env3",      &EnvelopeModule::type(),        0,      2 },
        { "env4",      &EnvelopeModule::type(),        0,      3 },
        { "mixer",     &MixerModule::type(),           0,      0 },
        { "filter",    &LadderFilterModule::type(),    0x904,  0 },
        { "multimode", &MultimodeFilterModule::type(), 0,      0 },
        { "bank",      &FilterBankModule::type(),      0,      0 },
        { "amp",       &VcaModule::type(),             0,      0 },
        { "output",    &OutputModule::type(),          0,      0 },
        { "controls",  &ControlsModule::type(),        0,      0 },
        { "lfo1",      &LfoModule::type(),             0x961a, 0 },
        { "lfo2",      &LfoModule::type(),             0x961b, 1 },
        { "lfo3",      &LfoModule::type(),             0x961c, 2 },
        { "lfo4",      &LfoModule::type(),             0x961d, 3 },
        { "matrix",    &MatrixModule::type(),          0,      0 },
        { "sequencer", &SequencerModule::type(),       0,      0 },
    }};
    return rack;
}

const RackModule* findRackModule (std::string_view id) noexcept
{
    for (const auto& module : rackModules())
        if (module.id == id)
            return &module;
    return nullptr;
}

std::optional<ParamId> rackParameter (const RackModule& module, std::size_t parameter) noexcept
{
    const auto spec  = module.type->parameters[parameter].spec;
    const auto index = indexOf (spec);

    if (module.type == &EnvelopeModule::type())
        return static_cast<ParamId> (index + module.instance * kEnvParams);

    if (module.type == &LfoModule::type())
        return static_cast<ParamId> (index + module.instance * kLfoParams);

    if (module.type == &VcoModule::type())
    {
        if (spec != ParamId::vco1Sync)
            return static_cast<ParamId> (index + module.instance * kVcoParams);
        if (module.instance < 3)
            return static_cast<ParamId> (index + module.instance);
        return std::nullopt; // the fourth oscillator has no sync switch on the panel
    }
    return spec;
}

namespace
{
    template <typename Items>
    std::optional<std::size_t> indexById (const Items& items, std::string_view id) noexcept
    {
        const auto found = std::find_if (items.begin(), items.end(), [id] (const auto& item) { return item.id == id; });
        if (found == items.end())
            return std::nullopt;
        return static_cast<std::size_t> (found - items.begin());
    }
}

std::optional<std::size_t> findInput (const ModuleType& type, std::string_view port) noexcept      { return indexById (type.info->inputs, port); }
std::optional<std::size_t> findOutput (const ModuleType& type, std::string_view port) noexcept     { return indexById (type.info->outputs, port); }
std::optional<std::size_t> findParameter (const ModuleType& type, std::string_view parameter) noexcept { return indexById (type.parameters, parameter); }

} // namespace mm
