#pragma once

#include "graph/Module.h"

#include <optional>
#include <span>
#include <string_view>

namespace mm
{

/** Every kind of module there is. */
[[nodiscard]] std::span<const ModuleType* const> moduleTypes() noexcept;
[[nodiscard]] const ModuleType* findModuleType (std::string_view id) noexcept;

/** The standard cabinet: modules that always exist and own permanent host parameters. */
struct RackModule
{
    std::string_view id;
    const ModuleType* type;
    std::uint64_t seed;
    std::size_t instance; ///< 0-based number among rack modules of the same type
};

[[nodiscard]] std::span<const RackModule> rackModules() noexcept;
[[nodiscard]] const RackModule* findRackModule (std::string_view id) noexcept;

/** Host parameter behind a rack module's parameter, or nothing where the cabinet has no such control. */
[[nodiscard]] std::optional<ParamId> rackParameter (const RackModule&, std::size_t parameter) noexcept;

[[nodiscard]] std::optional<std::size_t> findInput (const ModuleType&, std::string_view port) noexcept;
[[nodiscard]] std::optional<std::size_t> findOutput (const ModuleType&, std::string_view port) noexcept;
[[nodiscard]] std::optional<std::size_t> findParameter (const ModuleType&, std::string_view parameter) noexcept;

} // namespace mm
