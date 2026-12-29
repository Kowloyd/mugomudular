#pragma once

#include "graph/ModuleRegistry.h"

#include <string>
#include <string_view>
#include <vector>

namespace mm
{

struct Jack
{
    std::string module, port;
    friend bool operator== (const Jack&, const Jack&) = default;
};

/** A connection. The gain attenuates, inverts (negative) or amplifies the signal. */
struct Cable
{
    Jack from, to;
    float gain = 1.0f;
    [[nodiscard]] bool joins (const Jack& a, const Jack& b) const { return from == a && to == b; }
    friend bool operator== (const Cable&, const Cable&) = default;
};

/** A module the user has added to the cabinet. */
struct PatchModule
{
    std::string id, type;
    std::vector<float> values;  ///< plain values in the order of the type's parameters
    std::vector<int> controls;  ///< patch control (0-based) driving each parameter, or -1
    bool shared = false;        ///< one instance for all voices; it hears only other shared modules
    friend bool operator== (const PatchModule&, const PatchModule&) = default;
};

/** What is patched to what: a plain description, edited off the audio thread.
    The rack modules are always present and are not listed. */
struct Patch
{
    static constexpr std::size_t kMaxModules = 32;
    static constexpr std::size_t kMaxCables  = 256;
    static constexpr float kMaxGain          = 10.0f;

    std::vector<PatchModule> modules;
    std::vector<Cable> cables;
    std::vector<std::string> bypassed; ///< IDs of modules, rack or added, that pass their first input through

    friend bool operator== (const Patch&, const Patch&) = default;

    /** The instrument's normal wiring, including the matrix. */
    [[nodiscard]] static Patch classic();

    [[nodiscard]] const PatchModule* findModule (std::string_view id) const noexcept;
    [[nodiscard]] PatchModule* findModule (std::string_view id) noexcept;

    /** Type of a rack or added module, or null. */
    [[nodiscard]] const ModuleType* typeOf (std::string_view id) const noexcept;
    [[nodiscard]] bool isBypassed (std::string_view id) const noexcept;

    /** Adds a module with default values and a free ID such as "vco5". Returns null if the type
        is unknown or cannot be added, or the cabinet is full. */
    PatchModule* addModule (std::string_view type);

    /** Removes an added module together with its cables. */
    bool removeModule (std::string_view id);
};

/** Everything wrong with a patch, in words for the user. Empty means that it can be played. */
[[nodiscard]] std::vector<std::string> validate (const Patch&);

/** Removes exactly what validate() objects to, so that a damaged or newer file still loads. */
std::vector<std::string> repair (Patch&);

/** Versioned plain-text form, one statement per line. */
[[nodiscard]] std::string toText (const Patch&);

/** Reads toText() output. Statements it does not know are skipped and reported, and the result is
    repaired. Returns false, leaving `patch` alone, if the text is not a patch at all. */
bool fromText (std::string_view text, Patch& patch, std::vector<std::string>& problems);

} // namespace mm
