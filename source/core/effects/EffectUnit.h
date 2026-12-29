#pragma once

#include "dsp/Smoother.h"
#include "params/Parameters.h"

#include <array>
#include <span>

namespace mm
{

/** What the units need to know besides their own controls. */
struct EffectContext
{
    double tempo = 120.0;
    int oversampling = 2;
};

/** One effect of the rack. Switching it on or off is a short crossfade; changing its type passes through its dry sound.
    An effect that is off costs nothing and starts empty when it is switched on. */
class EffectUnit
{
public:
    virtual ~EffectUnit() = default;

    /** Allocation is allowed here and nowhere later. */
    void prepare (double sampleRate);

    /** Reads the controls. `values` holds every parameter, plain. */
    void apply (std::span<const float> values, const EffectContext&) noexcept;

    /** Silences it and jumps to the present settings. */
    void reset() noexcept;

    /** Replaces both channels, at most kMaxModuleFrames long. */
    void process (double* left, double* right, int numFrames) noexcept;

    [[nodiscard]] bool isRunning() const noexcept { return wanted_ || amount_ > 0.0; }

protected:
    struct Settings { bool on = false; int type = 0; };

    virtual void allocate (double sampleRate) = 0;
    virtual Settings read (std::span<const float> values, const EffectContext&) noexcept = 0;
    virtual void setType (int) noexcept {}
    virtual void clear() noexcept = 0;                             ///< forgets all sound; quick
    virtual void settle() noexcept = 0;                            ///< smoothed controls jump to where they are going
    virtual void render (double* left, double* right, int) noexcept = 0; ///< the mix of dry and wet

    double sampleRate_ = 44100.0;

private:
    bool wanted_ = false;
    int type_ = 0, wantedType_ = 0;
    double amount_ = 0.0, step_ = 0.01; ///< how much of the effect is heard
};

} // namespace mm
