#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"
#include "midi/NoteEvent.h"
#include "midi/NoteStack.h"
#include "modules/VcaModule.h"
#include "modules/VcoModule.h"

#include <array>

namespace mm
{

/** One monophonic voice: key logic, glide, VCO, VCA and a short fixed gate contour
    that keeps note edges click-free.

    Phase 1 wires VCO -> VCA directly. Phase 2 adds mixer, ladder filter and ADSRs;
    Phase 4 replaces the fixed wiring with the patch graph. */
class MonoVoice
{
public:
    struct Settings
    {
        VcoModule::Settings vco;
        double glideSeconds    = 0.0;
        double bendRangeVolts  = 2.0 / 12.0;
        double tuneVolts       = 0.0;
    };

    void prepare (double sampleRate);
    void reset() noexcept;
    void set (const Settings&) noexcept;
    void handle (const NoteEvent&) noexcept;
    void render (double* out, int numFrames) noexcept;

    [[nodiscard]] bool isGateOpen() const noexcept { return gateOpen_; }

private:
    void followStack() noexcept;
    void openGate() noexcept;
    void closeGate (double seconds) noexcept;

    using Buffer = std::array<double, static_cast<std::size_t> (kMaxModuleFrames)>;

    VcoModule vco_;
    VcaModule vca_;
    NoteStack keys_;
    Smoother pitch_, bend_, tune_, contour_;
    double glideSeconds_   = 0.0;
    double bendRangeVolts_ = 2.0 / 12.0;
    double bendPosition_   = 0.0;
    bool gateOpen_         = false;
    bool hasPlayed_        = false;
    Buffer pitchCv_ {}, gainCv_ {}, audio_ {};
};

} // namespace mm
