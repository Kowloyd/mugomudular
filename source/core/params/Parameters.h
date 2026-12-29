#pragma once

#include "params/ParameterSpec.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <optional>

namespace mm
{

/** Dense runtime index. The order may change between releases;
    ParameterSpec::id is the persistent name and may not. */
enum class ParamId : std::size_t
{
    vco1Waveform,
    vco1Range,
    vco1Semitone,
    vco1Fine,
    vco1PulseWidth,
    vco1Level,
    glideTime,
    pitchBendRange,
    masterTune,
    masterLevel,
    count
};

inline constexpr std::size_t kNumParams = static_cast<std::size_t> (ParamId::count);

[[nodiscard]] constexpr std::size_t indexOf (ParamId id) noexcept { return static_cast<std::size_t> (id); }

inline constexpr std::array<std::string_view, 5> kWaveformNames { "Sawtooth", "Square", "Triangle", "Pulse", "Sine" };
inline constexpr std::array<std::string_view, 5> kRangeNames { "32'", "16'", "8'", "4'", "2'" };

inline constexpr std::array<ParameterSpec, kNumParams> kParameters
{{
    { .id = "vco1.waveform",   .name = "VCO 1 Waveform",    .unit = "",   .min = 0.0f,    .max = 4.0f,   .def = 0.0f,
      .scale = ParamScale::choice, .choices = kWaveformNames },
    { .id = "vco1.range",      .name = "VCO 1 Range",       .unit = "",   .min = 0.0f,    .max = 4.0f,   .def = 2.0f,
      .scale = ParamScale::choice, .choices = kRangeNames },
    { .id = "vco1.semitone",   .name = "VCO 1 Semitone",    .unit = "st", .min = -12.0f,  .max = 12.0f,  .def = 0.0f,
      .scale = ParamScale::integer },
    { .id = "vco1.fine",       .name = "VCO 1 Fine Tune",   .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f,
      .decimals = 1 },
    { .id = "vco1.pulsewidth", .name = "VCO 1 Pulse Width", .unit = "%",  .min = 3.0f,    .max = 97.0f,  .def = 25.0f,
      .decimals = 1 },
    { .id = "vco1.level",      .name = "VCO 1 Level",       .unit = "%",  .min = 0.0f,    .max = 100.0f, .def = 100.0f,
      .decimals = 0 },
    { .id = "glide.time",      .name = "Glide",             .unit = "ms", .min = 0.0f,    .max = 5000.0f, .def = 0.0f,
      .scale = ParamScale::power, .curve = 3.0f, .decimals = 0 },
    { .id = "bend.range",      .name = "Pitch Bend Range",  .unit = "st", .min = 0.0f,    .max = 24.0f,  .def = 2.0f,
      .scale = ParamScale::integer },
    { .id = "master.tune",     .name = "Master Tune",       .unit = "ct", .min = -100.0f, .max = 100.0f, .def = 0.0f,
      .decimals = 1 },
    { .id = "master.level",    .name = "Master Level",      .unit = "dB", .min = -60.0f,  .max = 6.0f,   .def = -12.0f,
      .decimals = 1 },
}};

[[nodiscard]] constexpr const ParameterSpec& specFor (ParamId id) noexcept { return kParameters[indexOf (id)]; }

[[nodiscard]] constexpr std::optional<ParamId> findParameter (std::string_view id) noexcept
{
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (kParameters[i].id == id)
            return static_cast<ParamId> (i);
    return std::nullopt;
}

namespace detail
{
    constexpr bool parameterTableIsValid() noexcept
    {
        for (std::size_t i = 0; i < kNumParams; ++i)
        {
            const auto& p = kParameters[i];

            if (p.id.empty() || p.name.empty() || ! (p.min < p.max) || p.def < p.min || p.def > p.max)
                return false;
            if (p.scale == ParamScale::power && ! (p.curve > 0.0f))
                return false;
            if (p.scale == ParamScale::choice && p.choices.size() != static_cast<std::size_t> (p.max) + 1)
                return false;
            for (std::size_t j = i + 1; j < kNumParams; ++j)
                if (p.id == kParameters[j].id)
                    return false;
        }
        return true;
    }
}

static_assert (detail::parameterTableIsValid(), "Parameter table: duplicate ID, bad range, default or choice list");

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
