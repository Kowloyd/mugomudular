#pragma once

#include "dsp/Smoother.h"
#include "graph/PatchProgram.h"

#include <array>
#include <cstdint>

namespace mm
{

/** One voice: plays the current patch for one note. It knows nothing about keys or MIDI;
    MonoEngine and PolyEngine decide what it plays.

    A voice is idle once its gate is closed and it has been silent for a moment, whatever the patch.
    An idle voice costs nothing. When it is started again it wakes with the phase and drift that a
    free-running instrument might have at that moment, derived from the sample clock. */
class Voice
{
public:
    using Start     = KeyboardModule::Start;
    using PitchMove = KeyboardModule::PitchMove;

    explicit Voice (std::size_t index = 0) : index_ (index) {}

    void prepare (double sampleRate);

    /** The program must have been applied. It replaces the present one without interrupting the note. */
    void setProgram (PatchProgram*, std::uint64_t now) noexcept;
    void reset() noexcept;

    /** Place in a unison stack. */
    void setPlace (double detuneVolts, double pan, double gain) noexcept;

    /** Starts or retriggers a note. @param now  absolute sample position */
    void start (const Start&, std::uint64_t now) noexcept;

    /** Fades the current note out in about 2 ms, then starts the new one. */
    void steal (const Start&) noexcept;

    void release() noexcept;
    void silence() noexcept; ///< fades out in about 2 ms
    void moveTo (double volts, bool glide) noexcept { keyboard().moveTo (volts, glide); }
    void express (const Expression& e) noexcept     { keyboard().express (e); }

    /** Adds this voice to the two outputs. @param external  external input, or null */
    void renderAdding (const double* external, double* left, double* right, int numFrames, std::uint64_t now) noexcept;

    [[nodiscard]] bool isIdle() const noexcept
    {
        return fadeLeft_ == 0 && silentFor_ >= silenceNeeded_ && ! program_->keyboard (index_).isGateOpen();
    }

private:
    using Buffer = std::array<double, static_cast<std::size_t> (kMaxModuleFrames)>;

    [[nodiscard]] KeyboardModule& keyboard() noexcept { return program_->keyboard (index_); }
    void wake (std::uint64_t now, int at) noexcept;

    std::size_t index_;
    PatchProgram* program_ = nullptr;
    Smoother left_, right_;
    double detuneVolts_ = 0.0;

    int silentFor_ = 0, silenceNeeded_ = 0;
    int fadeLeft_ = 0, fadeLength_ = 1; ///< frames of the fade before a stolen or silenced voice stops
    bool startAfterFade_ = false, releaseAfterStart_ = false;
    Start pending_;
};

} // namespace mm
