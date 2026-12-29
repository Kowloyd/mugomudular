#pragma once

#include "params/ParameterSpec.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>

namespace mm
{

inline constexpr std::size_t kNumVcos      = 4;
inline constexpr std::size_t kNumEnvelopes = 4;
inline constexpr std::size_t kNumBankBands = 14;

/** Host parameters without a fixed meaning. The user assigns them to parameters of added
    modules, which come and go and so cannot have host parameters of their own. */
inline constexpr std::size_t kNumPatchControls = 64;

/** Units of the effects rack. */
inline constexpr std::size_t kNumEffects = 9;

/** Controls that move several others at once; see MacroMap. */
inline constexpr std::size_t kNumMacros = 8;

/** Controls that every VCO has, in table order. */
enum class VcoParam : std::size_t
{
    waveform, range, semitone, fine, pulseWidth, level, phase, keyboard,
    fmExp, fmLin, pwmEnv, pwmOsc, pitchEnv, count
};

/** Controls that every envelope has, in table order. */
enum class EnvParam : std::size_t { attack, decay, sustain, release, velocity, type, trigger, curve, count };

inline constexpr std::size_t kVcoParams = static_cast<std::size_t> (VcoParam::count);
inline constexpr std::size_t kEnvParams = static_cast<std::size_t> (EnvParam::count);

/** Controls that every LFO has, in table order. */
enum class LfoParam : std::size_t { wave, rate, sync, phase, mode, fade, depth, polarity, count };

/** Controls of one slot of the modulation matrix, in table order. */
enum class MatrixParam : std::size_t { source, destination, amount, scale, polarity, curve, count };

inline constexpr std::size_t kNumLfos               = 4;
inline constexpr std::size_t kNumMatrixSlots        = 16;
inline constexpr std::size_t kNumMatrixSources      = 19;
inline constexpr std::size_t kNumMatrixDestinations = 16;
inline constexpr std::size_t kLfoParams    = static_cast<std::size_t> (LfoParam::count);
inline constexpr std::size_t kMatrixParams = static_cast<std::size_t> (MatrixParam::count);

/** Dense runtime index. The order may change between releases;
    ParameterSpec::id is the persistent name and may not. */
enum class ParamId : std::size_t
{
    vcoFirst,
    vcoLast = vcoFirst + kNumVcos * kVcoParams - 1,
    vco1Sync, vco2Sync, vco3Sync,

    noiseType, noiseLowPass, noiseHighPass, noiseLevel,
    ringLevel, externalLevel, feedback, saturation, mixerRouting,

    filterMode, filterCutoff, filterWidth, filterResonance, filterDrive, filterBass,
    filterTrack, filterEnv, filterFmOsc, filterFmNoise, filterGain,

    multiMode, multiCutoff, multiResonance, multiTrack, multiEnv,

    bankSwitch, bankMix,
    bankFirst,
    bankLast = bankFirst + kNumBankBands - 1,

    ampResponse, ampModulation,

    envFirst,
    envLast = envFirst + kNumEnvelopes * kEnvParams - 1,

    voiceMode, polyVoices, polyAllocation, monoPriority,
    unisonVoices, unisonDetune, unisonSpread,
    glideTime, glideType, glideMode, pitchBendRange,
    wheelVibrato, wheelCutoff, pressureVibrato, pressureCutoff, timbreCutoff,
    mpeSwitch, mpeBendRange,
    keyReset, analogAmount, analogJitter, oversampling,
    seqMode, seqNotes, seqRate, seqSwing, seqRoot, seqGlide, seqPattern, seqChain, seqCutoff,
    arpSwitch, arpMode, arpOctaves, arpRate, arpSwing, arpGate, arpHold, arpRetrigger,
    midiOutput, clockSource, tempo, masterTune, masterLevel,

    lfoFirst,
    lfoLast = lfoFirst + kNumLfos * kLfoParams - 1,
    matrixFirst,
    matrixLast = matrixFirst + kNumMatrixSlots * kMatrixParams - 1,

    controlFirst,
    controlLast = controlFirst + kNumPatchControls - 1,
    macroFirst,
    macroLast = macroFirst + kNumMacros - 1,

    fxSwitch, fxInput, fxOutput, fxMix,
    fxPlaceFirst,
    fxPlaceLast = fxPlaceFirst + kNumEffects - 1,
    satSwitch, satType, satDrive, satOutput, satMix,
    distSwitch, distType, distDrive, distTone, distOutput, distMix,
    crushSwitch, crushBits, crushRate, crushMix,
    phaserSwitch, phaserStages, phaserRate, phaserDepth, phaserCentre, phaserFeedback, phaserSpread, phaserMix,
    flangerSwitch, flangerRate, flangerDepth, flangerDelay, flangerFeedback, flangerSpread, flangerMix,
    chorusSwitch, chorusRate, chorusDepth, chorusDelay, chorusMix,
    delaySwitch, delayType, delaySync, delayTime, delayOffset, delayFeedback, delayLowCut, delayHighCut, delayMix,
    reverbSwitch, reverbType, reverbDecay, reverbSize, reverbPreDelay, reverbDamping, reverbLowCut, reverbShimmer, reverbMix,
    stereoSwitch, stereoWidth, stereoPan, stereoRotation, stereoSpeed,
    masterLimiter,

    count
};

inline constexpr std::size_t kNumParams = static_cast<std::size_t> (ParamId::count);

[[nodiscard]] constexpr std::size_t indexOf (ParamId id) noexcept { return static_cast<std::size_t> (id); }

/** @param vco  0..3 */
[[nodiscard]] constexpr ParamId vcoParam (std::size_t vco, VcoParam p) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::vcoFirst) + vco * kVcoParams + static_cast<std::size_t> (p));
}

/** @param env  0..3 */
[[nodiscard]] constexpr ParamId envParam (std::size_t env, EnvParam p) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::envFirst) + env * kEnvParams + static_cast<std::size_t> (p));
}

[[nodiscard]] constexpr ParamId bankParam (std::size_t band) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::bankFirst) + band);
}

/** @param lfo  0..3 */
[[nodiscard]] constexpr ParamId lfoParam (std::size_t lfo, LfoParam p) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::lfoFirst) + lfo * kLfoParams + static_cast<std::size_t> (p));
}

/** @param slot  0..15 */
[[nodiscard]] constexpr ParamId matrixParam (std::size_t slot, MatrixParam p) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::matrixFirst) + slot * kMatrixParams + static_cast<std::size_t> (p));
}

[[nodiscard]] constexpr ParamId controlParam (std::size_t slot) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::controlFirst) + slot);
}

/** @param macro  0..7 */
[[nodiscard]] constexpr ParamId macroParam (std::size_t macro) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::macroFirst) + macro);
}

/** @param place  0..8, the first being the one next to the voices */
[[nodiscard]] constexpr ParamId fxPlaceParam (std::size_t place) noexcept
{
    return static_cast<ParamId> (indexOf (ParamId::fxPlaceFirst) + place);
}

/** Settings of the studio rather than of the sound. Presets neither contain nor change them. */
[[nodiscard]] constexpr bool isSetup (ParamId id) noexcept
{
    return id == ParamId::oversampling || id == ParamId::midiOutput || id == ParamId::clockSource || id == ParamId::masterTune || id == ParamId::masterLimiter
        || id == ParamId::mpeSwitch || id == ParamId::mpeBendRange;
}

using ParameterTable = std::array<ParameterSpec, kNumParams>;
extern const ParameterTable kParameters;

[[nodiscard]] inline const ParameterSpec& specFor (ParamId id) noexcept { return kParameters[indexOf (id)]; }
[[nodiscard]] std::optional<ParamId> findParameter (std::string_view id) noexcept;

/** Plain (denormalised) values shared between the control threads and the audio
    thread. Values are independent, so relaxed atomics are sufficient. */
class ParameterStore
{
public:
    ParameterStore() noexcept { resetToDefaults(); }

    void set (ParamId id, float plain) noexcept
    {
        values_[indexOf (id)].store (sanitise (specFor (id), plain), std::memory_order_relaxed);
    }

    [[nodiscard]] float get (ParamId id) const noexcept
    {
        return values_[indexOf (id)].load (std::memory_order_relaxed);
    }

    void resetToDefaults() noexcept
    {
        for (std::size_t i = 0; i < kNumParams; ++i)
            values_[i].store (kParameters[i].def, std::memory_order_relaxed);
    }

private:
    static_assert (std::atomic<float>::is_always_lock_free);
    std::array<std::atomic<float>, kNumParams> values_;
};

} // namespace mm
