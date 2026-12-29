#pragma once

#include "dsp/Smoother.h"
#include "engine/MonoVoice.h"
#include "midi/NoteEvent.h"
#include "params/Parameters.h"

#include <atomic>
#include <cstdint>
#include <span>

namespace mm
{

/** The complete instrument, independent of JUCE, any plugin format and any GUI.

    Threading: prepare() and reset() must not overlap process(). parameters() may be
    written from any thread at any time. The status getters may be read from any thread. */
class Engine
{
public:
    Engine() = default;

    /** Allocation is allowed here and nowhere later. */
    void prepare (double sampleRate);
    void reset() noexcept;

    /** Renders one host block, overwriting `outputs`. Events must be sorted by offset;
        each takes effect at its exact sample. Any channel count is accepted and every
        channel receives the same signal. Instantiated for float and double. */
    template <typename Sample>
    void process (Sample* const* outputs, int numChannels, int numFrames, std::span<const NoteEvent> events) noexcept
    {
        process (static_cast<const Sample* const*> (nullptr), 0, outputs, numChannels, numFrames, events);
    }

    /** As above, with audio for the mixer's external input. Channels are averaged to mono.
        Inputs may share memory with the outputs. */
    template <typename Sample>
    void process (const Sample* const* inputs, int numInputs, Sample* const* outputs, int numChannels, int numFrames,
                  std::span<const NoteEvent> events) noexcept;

    [[nodiscard]] ParameterStore& parameters() noexcept { return parameters_; }
    [[nodiscard]] const ParameterStore& parameters() const noexcept { return parameters_; }

    /** Highest absolute output level since the previous call. */
    [[nodiscard]] float takePeak() noexcept { return peak_.exchange (0.0f, std::memory_order_relaxed); }
    [[nodiscard]] bool isGateOpen() const noexcept { return gateOpen_.load (std::memory_order_relaxed); }

    /** Times a non-finite sample was caught and the voice restarted. Should stay 0. */
    [[nodiscard]] std::uint32_t faultCount() const noexcept { return faults_.load (std::memory_order_relaxed); }

private:
    void readParameters() noexcept;

    ParameterStore parameters_;
    MonoVoice voice_;
    Smoother masterGain_;
    std::array<double, static_cast<std::size_t> (kMaxModuleFrames)> buffer_ {}, external_ {};
    std::atomic<float> peak_ { 0.0f };
    std::atomic<bool> gateOpen_ { false };
    std::atomic<std::uint32_t> faults_ { 0 };
};

} // namespace mm
