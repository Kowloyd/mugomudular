#pragma once

#include "dsp/Drift.h"
#include "dsp/Envelope.h"
#include "dsp/PitchGlide.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"
#include "modules/FilterBankModule.h"
#include "modules/LadderFilterModule.h"
#include "modules/MixerModule.h"
#include "modules/MultimodeFilterModule.h"
#include "modules/NoiseModule.h"
#include "modules/VcaModule.h"
#include "modules/VcoModule.h"

#include <array>
#include <cstdint>

namespace mm
{

/** What the player's hands add to a sounding note. */
struct Expression
{
    double bendVolts = 0.0;
    double pressure = 0.0, timbre = 0.0, wheel = 0.0; ///< 0..1
};

/** One complete voice with a fixed, classic patch. It knows nothing about keys or MIDI:
    MonoEngine and PolyEngine decide what it plays.

      noise -> VCO 4 -> VCO 3 -> VCO 1 -> VCO 2     (modulation and sync, in this order)
      VCOs + noise + ring + external + feedback -> mixer -> 904 section -> multimode -> 914 bank -> VCA
      envelope 1: VCA   2: 904 cutoff   3: VCO pitch and width   4: multimode cutoff

    FM and PWM sources: VCO 3 drives VCO 1 and 2, VCO 4 drives VCO 3, noise drives VCO 4.
    Sync sources: VCO 3 -> 1, VCO 1 -> 2, VCO 4 -> 3.
    Phase 4 replaces the fixed wiring with the patch graph.

    An idle voice costs nothing. When it is started again it wakes with the phase and drift that
    a free-running instrument might have at that moment, derived from the sample clock. */
class Voice
{
public:
    struct Settings
    {
        struct Vco
        {
            VcoModule::Settings module;
            bool keyboard    = true;
            double pwmEnv    = 0.0;  ///< -1..1, half a cycle of width at full scale
            double pwmOsc    = 0.0;
            double pitchEnv  = 0.0;  ///< volts
        };

        std::array<Vco, kNumVcos> vcos;
        NoiseModule::Settings noise;
        MixerModule::Settings mixer;
        LadderFilterModule::Settings filter;
        double filterEnv = 0.0, filterFmOsc = 0.0, filterFmNoise = 0.0; ///< volts
        MultimodeFilterModule::Settings multimode;
        double multimodeEnv = 0.0;                                      ///< volts
        FilterBankModule::Settings bank;
        VcaModule::Response response = VcaModule::Response::linear;
        double ampModulation = 0.0;
        std::array<Envelope::Settings, kNumEnvelopes> envelopes;
        PitchGlide::Type glideType = PitchGlide::Type::glide;
        double glideSeconds     = 0.0;
        double tuneVolts        = 0.0;
        double temperatureVolts = 0.0; ///< limit of the drift shared by all oscillators
        bool keyReset           = false;
        double wheelVibrato = 0.0, pressureVibrato = 0.0;                   ///< volts of VCO 3 at full scale
        double wheelCutoff = 0.0, pressureCutoff = 0.0, timbreCutoff = 0.0; ///< volts at full scale
    };

    enum class PitchMove { jump, glideFromHere, glideFromLast };

    struct Start
    {
        double volts     = 0.0;
        double velocity  = 1.0;
        bool legato      = false;
        PitchMove move   = PitchMove::jump;
        double lastVolts = 0.0; ///< for PitchMove::glideFromLast
        Expression expression;
    };

    /** Voices with different indices have different component tolerances. */
    explicit Voice (std::size_t index = 0);

    void prepare (double sampleRate);
    void reset() noexcept;
    void set (const Settings&, std::uint64_t now) noexcept;

    /** Place in a unison stack. */
    void setPlace (double detuneVolts, double pan, double gain) noexcept;

    /** Starts or retriggers a note. @param now  absolute sample position */
    void start (const Start&, std::uint64_t now) noexcept;

    /** Fades the current note out in about 2 ms, then starts the new one. */
    void steal (const Start&) noexcept;

    void release() noexcept;
    void silence() noexcept;
    void moveTo (double volts, bool glide) noexcept;
    void express (const Expression&) noexcept;

    /** Adds this voice to the two outputs. @param external  mixer's external input, or null */
    void renderAdding (const double* external, double* left, double* right, int numFrames) noexcept;

    [[nodiscard]] bool isIdle() const noexcept { return stealCountdown_ == 0 && envelopes_[0].isIdle(); }

private:
    using Buffer = std::array<double, static_cast<std::size_t> (kMaxModuleFrames)>;

    void wake (std::uint64_t now) noexcept;
    void begin (const Start&) noexcept;
    void snapControls() noexcept;
    void renderVco (std::size_t index, const double* modulator, const double* sync, int numFrames) noexcept;
    void renderChain (const double* external, double* out, std::size_t offset, int numFrames, bool withFeedback) noexcept;
    void renderSection (const double* external, double* out, int numFrames) noexcept;

    std::array<VcoModule, kNumVcos> vcos_;
    NoiseModule noise_;
    MixerModule mixer_;
    LadderFilterModule filter_;
    MultimodeFilterModule multimode_;
    FilterBankModule bank_;
    VcaModule vca_;
    std::array<Envelope, kNumEnvelopes> envelopes_;
    Drift temperature_;
    std::uint64_t seed_;

    Settings settings_;
    PitchGlide pitch_;
    Smoother tune_, temperatureVolts_, filterEnv_, filterFmOsc_, filterFmNoise_, multimodeEnv_, ampModulation_;
    std::array<Smoother, kNumVcos> pwmEnv_, pwmOsc_, pitchEnv_;
    Smoother bend_, vibrato_, expressionCutoff_, detune_, left_, right_;
    Expression expression_;

    double sampleRate_ = 44100.0;
    double feedback_   = 0.0;

    // Oscillators that nothing listens to are not computed.
    std::array<bool, kNumVcos> needed_ {}, running_ {};
    std::array<int, kNumVcos> unneededFor_ {};

    Start pending_;
    int stealCountdown_ = 0;
    bool releasePending_ = false;

    std::array<Buffer, kNumVcos> audio_ {}, sync_ {};
    std::array<Buffer, kNumEnvelopes> env_ {};
    Buffer keyCv_ {}, freeCv_ {}, noiseAudio_ {}, vcoPitch_ {}, vcoWidth_ {}, vibratoCv_ {};
    Buffer filterCv_ {}, multimodeCv_ {}, ampMod_ {}, mix_ {}, direct_ {}, work_ {}, output_ {};
};

} // namespace mm
