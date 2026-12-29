#pragma once

#include <array>
#include <cstddef>

namespace mm
{

/** One 2x stage: polyphase half-band filter made of two all-pass chains. */
template <std::size_t NumCoeffs>
class HalfBand
{
public:
    /** @param transition  width of the transition band as a fraction of the higher sample rate */
    explicit HalfBand (double transition);

    void reset() noexcept { up_ = {}; down_ = {}; }

    /** One low-rate sample in, two high-rate samples out. */
    void up (double in, double& first, double& second) noexcept
    {
        first  = run (up_, 0, in);
        second = run (up_, 1, in);
    }

    /** Two high-rate samples in, one low-rate sample out. */
    double down (double first, double second) noexcept
    {
        return 0.5 * (run (down_, 0, second) + run (down_, 1, first));
    }

private:
    struct State { std::array<double, NumCoeffs> x {}, y {}; };

    double run (State& state, std::size_t branch, double value) noexcept
    {
        for (auto i = branch; i < NumCoeffs; i += 2)
        {
            const auto out = coeffs_[i] * (value - state.y[i]) + state.x[i];
            state.x[i] = value;
            state.y[i] = out;
            value      = out;
        }
        return value;
    }

    std::array<double, NumCoeffs> coeffs_ {};
    State up_, down_;
};

/** 1x, 2x, 4x or 8x oversampling around a nonlinearity, one base-rate sample at a time.
    The factor may change while running; nothing is allocated. */
class Oversampler
{
public:
    static constexpr int kMaxFactor = 8;
    using Frame = std::array<double, static_cast<std::size_t> (kMaxFactor)>;

    Oversampler();

    void reset() noexcept;
    void setFactor (int factor) noexcept; ///< 1, 2, 4 or 8
    [[nodiscard]] int factor() const noexcept { return 1 << stages_; }

    /** Fills the first factor() entries of `frame`. */
    void up (double in, Frame& frame) noexcept;

    /** Consumes the first factor() entries of `frame`. */
    double down (Frame& frame) noexcept;

private:
    HalfBand<10> first_;
    HalfBand<6> second_;
    HalfBand<5> third_;
    int stages_ = 1;
};

} // namespace mm
