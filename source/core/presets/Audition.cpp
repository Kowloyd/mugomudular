#include "presets/Audition.h"

#include "engine/Engine.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace mm
{

Audition audition (const Preset& preset, std::span<const int> notes, double seconds, std::vector<float>* recording)
{
    constexpr double rate = 48000.0;
    const auto engine     = std::make_unique<Engine>();
    for (std::size_t i = 0; i < kNumParams; ++i)
        engine->parameters().set (static_cast<ParamId> (i), preset.values[i]);
    engine->parameters().set (ParamId::masterLimiter, 0.0f); // the true peak is wanted
    (void) engine->setPatch (preset.patch);
    engine->setSequence (preset.sequence);
    engine->setMacros (preset.macros);
    engine->prepare (rate);

    std::vector<NoteEvent> events;
    for (const auto note : notes)
        events.push_back ({ 0, NoteEvent::Type::noteOn, 0, static_cast<std::uint8_t> (note), 0.8f });

    constexpr std::size_t block = 480;
    const auto blocks = static_cast<std::size_t> (seconds * rate) / block;
    std::vector<float> left (block), right (block);
    float* out[] { left.data(), right.data() };
    std::vector<double> energies;
    double peak = 0.0, low = 0.0, raw = 0.0;
    for (std::size_t i = 0; i < blocks; ++i)
    {
        engine->process (out, 2, static_cast<int> (block), std::span<const NoteEvent> (events));
        events.clear();
        double sum = 0.0;
        for (std::size_t n = 0; n < block; ++n)
        {
            const auto l = static_cast<double> (left[n]), r = static_cast<double> (right[n]), mid = 0.5 * (l + r);
            peak = std::max ({ peak, std::abs (l), std::abs (r) });
            if (recording != nullptr)
                recording->push_back (static_cast<float> (mid));
            low += (mid - low) * 0.013; // 100 Hz
            sum += (mid - 0.7 * low) * (mid - 0.7 * low);
            raw += mid * mid;
        }
        energies.push_back (sum / static_cast<double> (block));
    }

    double loudest = 0.0, running = 0.0;
    for (std::size_t i = 0; i < energies.size(); ++i)
    {
        running += energies[i] - (i >= 30 ? energies[i - 30] : 0.0); // 300 ms, about how the ear integrates
        loudest = std::max (loudest, running / 30.0);
    }
    return { 10.0 * std::log10 (loudest + 1.0e-12), 20.0 * std::log10 (peak + 1.0e-9),
             10.0 * std::log10 (raw / static_cast<double> (std::max<std::size_t> (1, blocks) * block) + 1.0e-12), static_cast<int> (engine->faultCount()) };
}

} // namespace mm
