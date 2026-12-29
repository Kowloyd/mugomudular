#pragma once

#include "params/Parameters.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

namespace mm
{

/** Upper bound on the frames passed to Module::process(). Modules may size stack
    or member scratch buffers with it. The graph may also call with a single frame,
    which is how patches containing feedback will be run. */
inline constexpr int kMaxModuleFrames = 32;

enum class SignalType
{
    audio,   ///< nominal -1..+1
    cv,      ///< volts; pitch is 1 V/octave
    gate,    ///< 0 or 1, level-sensitive
    trigger  ///< 1 for exactly one sample, edge-sensitive
};

struct PortInfo
{
    std::string_view id;    ///< Stable: patch cables are saved by module ID and port ID.
    std::string_view name;
    SignalType type;
};

/** Jacks per module and direction. */
inline constexpr std::size_t kMaxPorts = 24;

/** Parameters per module. */
inline constexpr std::size_t kMaxModuleParams = 96;

/** Instrument-wide settings that several modules share. */
struct ModuleContext
{
    double character = 0.0; ///< 0..1, analogue instability
    bool jitter      = false;
    bool keyReset    = false;
    int oversampling = 2;
    double tempo     = 120.0; ///< beats per minute, from the host or the panel

    friend bool operator== (const ModuleContext&, const ModuleContext&) = default;
};

struct ModuleInfo
{
    std::string_view typeId; ///< Stable, e.g. "vco".
    std::string_view name;
    std::span<const PortInfo> inputs;
    std::span<const PortInfo> outputs;
};

/** Buffers for one process() call, in the order given by ModuleInfo.
    A null input is an unpatched jack. A null output need not be computed. */
struct ProcessArgs
{
    std::span<const double* const> inputs;
    std::span<double* const> outputs;
    int numFrames = 0;
};

/** Contract for every DSP module.

    prepare() may allocate and runs off the audio thread. Everything marked noexcept
    runs on the audio thread and must not allocate, lock, block or throw.
    Output must depend only on the sample stream, never on how it is cut into blocks. */
class Module
{
public:
    virtual ~Module() = default;

    [[nodiscard]] virtual const ModuleInfo& info() const noexcept = 0;
    virtual void prepare (double sampleRate) = 0;
    virtual void reset() noexcept = 0;
    virtual void process (const ProcessArgs&) noexcept = 0;

    /** Takes plain parameter values in the order of ModuleType::parameters. */
    virtual void apply (std::span<const float>, const ModuleContext&) noexcept {}

    /** Resumes after a pause in which the module was not computed. `moment` is the absolute sample
        position; free-running modules derive their state from it, so equal moments give equal results. */
    virtual void wake (std::uint64_t) noexcept { reset(); }

    /** Follows wake() when the module joins something that is already sounding. A module whose effect
        would otherwise appear all at once fades it in from here. */
    virtual void joinLate() noexcept {}

    /** Called on shared modules before each run of frames while a song is playing outside, with its position in
        beats. Whatever repeats in musical lengths can fall into step with it. */
    virtual void followSong (double) noexcept {}

    /** False if a signal on this input can have no effect at the present settings. The graph
        does not compute what only feeds such inputs. */
    [[nodiscard]] virtual bool isInputActive (std::size_t) const noexcept { return true; }

    /** False if this output is zero whatever arrives at the inputs, at the present settings. */
    [[nodiscard]] virtual bool isOutputActive (std::size_t) const noexcept { return true; }

    /** True if the settings ask for one instance that serves all voices, such as a free-running LFO. */
    [[nodiscard]] virtual bool isShared() const noexcept { return false; }

protected:
    Module() = default;
    Module (const Module&) = delete;
    Module& operator= (const Module&) = delete;
};

/** A parameter as one module sees it. Range, default and scaling come from the main table. */
struct ModuleParameter
{
    std::string_view id;   ///< Stable, unique within the module type.
    std::string_view name;
    ParamId spec = ParamId::count;        ///< the host parameter that defines it, or
    const ParameterSpec* own = nullptr;   ///< its own definition, for modules that the cabinet does not have
};

[[nodiscard]] inline const ParameterSpec& specOf (const ModuleParameter& p) noexcept
{
    return p.own != nullptr ? *p.own : specFor (p.spec);
}

/** Everything needed to list, describe and create one kind of module. */
struct ModuleType
{
    std::string_view id;
    const ModuleInfo* info = nullptr;
    std::span<const ModuleParameter> parameters {};
    std::unique_ptr<Module> (*create) (std::uint64_t seed) = nullptr;
    bool canBeAdded = true; ///< false for parts that exist exactly once, such as the keyboard

    /** Runs once per voice and, where shared modules listen to it, once more for them. */
    bool servesBoth = false;
};

} // namespace mm
