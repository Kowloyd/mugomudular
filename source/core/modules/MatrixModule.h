#pragma once

#include "dsp/Smoother.h"
#include "graph/Module.h"

#include <array>

namespace mm
{

/** Modulation matrix: sixteen slots, each sending one source to one destination.

    Sources and destinations are ordinary jacks. The classic patch connects them to what their
    names say, and the user may repatch them. Slots without an effect cost nothing. */
class MatrixModule final : public Module
{
public:
    [[nodiscard]] const ModuleInfo& info() const noexcept override;
    void prepare (double sampleRate) override;
    void reset() noexcept override;
    void joinLate() noexcept override;
    void process (const ProcessArgs&) noexcept override;
    void apply (std::span<const float>, const ModuleContext&) noexcept override;
    [[nodiscard]] bool isInputActive (std::size_t) const noexcept override;
    [[nodiscard]] bool isOutputActive (std::size_t) const noexcept override;
    static const ModuleType& type() noexcept;

private:
    enum class Polarity { normal, unipolar, bipolar, inverted };
    enum class Curve { linear, exponential, logarithmic, sCurve };

    struct Routing
    {
        int source = -1, destination = -1; ///< jack numbers, -1 for off
        Polarity polarity = Polarity::normal;
        Curve curve = Curve::linear;
        friend bool operator== (const Routing&, const Routing&) = default;
    };

    struct Slot
    {
        Routing active, wanted; ///< they differ while the slot fades out to be switched over
        double amount = 0.0;    ///< in units of the destination
        Smoother gain;
        [[nodiscard]] bool isUsed() const noexcept { return amount != 0.0 && wanted.source >= 0 && wanted.destination >= 0; }
    };

    static double shape (double x, const Routing&) noexcept;

    /** Level and pan act on the sound directly, where a step of a square wave or of the sequencer would be a click.
        Rounded off within about a millisecond. */
    struct Rounded
    {
        std::size_t output;
        std::array<double, 2> state {};
    };
    std::array<Rounded, 2> rounded_ {{ { 10 }, { 11 } }}; ///< numbers of the jacks "level" and "pan"
    double rounding_ = 1.0;
    bool isFresh_    = true;

    std::array<Slot, kNumMatrixSlots> slots_;
};

} // namespace mm
