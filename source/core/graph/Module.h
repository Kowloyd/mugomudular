#pragma once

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

protected:
    Module() = default;
    Module (const Module&) = delete;
    Module& operator= (const Module&) = delete;
};

} // namespace mm
