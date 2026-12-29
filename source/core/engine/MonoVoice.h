#pragma once

#include "dsp/Drift.h"
#include "dsp/Envelope.h"
#include "dsp/Smoother.h"
#include "graph/Module.h"
#include "midi/NoteEvent.h"
#include "midi/NoteStack.h"
#include "modules/FilterBankModule.h"
#include "modules/LadderFilterModule.h"
#include "modules/MixerModule.h"
#include "modules/MultimodeFilterModule.h"
#include "modules/NoiseModule.h"
#include "modules/VcaModule.h"
#include "modules/VcoModule.h"

#include <array>

namespace mm
{

/** One monophonic voice with a fixed, classic patch:

      noise -> VCO 4 -> VCO 3 -> VCO 1 -> VCO 2     (modulation and sync, in this order)
      VCOs + noise + ring + external + feedback -> mixer -> 904 section -> multimode -> 914 bank -> VCA
      envelope 1: VCA   2: 904 cutoff   3: VCO pitch and width   4: multimode cutoff

    FM and PWM sources: VCO 3 drives VCO 1 and 2, VCO 4 drives VCO 3, noise drives VCO 4.
    Sync sources: VCO 3 -> 1, VCO 1 -> 2, VCO 4 -> 3.
    Phase 4 replaces the fixed wiring with the patch graph. */
class MonoVoice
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
        double glideSeconds    = 0.0;
        double bendRangeVolts  = 2.0 / 12.0;
        double tuneVolts       = 0.0;
        double temperatureVolts = 0.0; ///< limit of the drift shared by all oscillators
        bool keyReset          = false;
    };

    MonoVoice();

    void prepare (double sampleRate);
    void reset() noexcept;
    void set (const Settings&) noexcept;
    void handle (const NoteEvent&) noexcept;

    /** @param external  audio for the mixer's external input, or null */
    void render (const double* external, double* out, int numFrames) noexcept;

    [[nodiscard]] bool isGateOpen() const noexcept { return ! keys_.empty(); }

private:
    using Buffer = std::array<double, static_cast<std::size_t> (kMaxModuleFrames)>;

    void follow (bool newKey, double velocity, bool legato) noexcept;
    void renderVco (std::size_t index, const double* modulator, const double* sync, int numFrames) noexcept;
    void renderChain (const double* external, double* out, std::size_t offset, int numFrames) noexcept;

    std::array<VcoModule, kNumVcos> vcos_;
    NoiseModule noise_;
    MixerModule mixer_;
    LadderFilterModule filter_;
    MultimodeFilterModule multimode_;
    FilterBankModule bank_;
    VcaModule vca_;
    std::array<Envelope, kNumEnvelopes> envelopes_;
    Drift temperature_;

    Settings settings_;
    NoteStack keys_;
    Smoother pitch_, bend_, tune_, temperatureVolts_;
    Smoother filterEnv_, filterFmOsc_, filterFmNoise_, multimodeEnv_, ampModulation_;
    std::array<Smoother, kNumVcos> pwmEnv_, pwmOsc_, pitchEnv_;
    double bendPosition_ = 0.0;
    double feedback_     = 0.0;
    bool hasPlayed_      = false;

    std::array<Buffer, kNumVcos> audio_ {}, sync_ {};
    std::array<Buffer, kNumEnvelopes> env_ {};
    Buffer keyCv_ {}, freeCv_ {}, noiseAudio_ {}, vcoPitch_ {}, vcoWidth_ {};
    Buffer filterCv_ {}, multimodeCv_ {}, ampMod_ {}, mix_ {}, direct_ {}, work_ {};
};

} // namespace mm
