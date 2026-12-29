// Plays every factory preset and prints what it measures, one line each: category, name, level, peak and so on.
// Used to set their master levels, and to look for sounds that are silent, too loud or too much alike.
#include "engine/Engine.h"
#include "presets/Bank.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <memory>

int main (int argc, char** argv)
{
    using namespace mm;
    const std::string only = argc > 1 ? argv[1] : "";
    std::ofstream recording;
    if (argc > 2) // everything as mono 32-bit floats, eight seconds each
        recording.open (argv[2], std::ios::binary);
    int problemCount = 0;

    for (const auto& bank : factoryBanks())
        for (const auto& entry : splitBank (bank.text))
        {
            if (! only.empty() && entry.name.find (only) == std::string_view::npos)
                continue;
            std::vector<std::string> problems;
            const auto preset = readBankEntry (bank.category, entry, problems);
            for (const auto& problem : problems)
                std::cerr << problem << '\n';
            problemCount += static_cast<int> (problems.size());

            constexpr double rate = 48000.0;
            auto engine           = std::make_unique<Engine>();
            for (std::size_t i = 0; i < kNumParams; ++i)
                engine->parameters().set (static_cast<ParamId> (i), preset.values[i]);
            for (const auto& problem : engine->setPatch (preset.patch))
                std::cerr << preset.name << ": " << problem << '\n';
            engine->setSequence (preset.sequence);
            engine->setMacros (preset.macros);
            engine->prepare (rate);

            // Low for basses, a chord for polyphonic sounds.
            const bool isPoly = preset.values[indexOf (ParamId::voiceMode)] != 0.0f;
            const bool isLow  = bank.category.find ("Bass") != std::string_view::npos;
            std::vector<int> notes { isLow ? 36 : 60 };
            if (isPoly)
                notes = { 48, 60, 64, 67 };
            std::vector<NoteEvent> events;
            for (const auto note : notes)
                events.push_back ({ 0, NoteEvent::Type::noteOn, 0, static_cast<std::uint8_t> (note), 0.8f });

            // Loudness: the loudest second within eight, through a crude weighting that forgives low bass.
            constexpr int block = 480;
            std::vector<float> left (block), right (block);
            float* out[] { left.data(), right.data() };
            std::vector<double> energies;
            double peak = 0.0, low = 0.0, raw = 0.0;
            for (int i = 0; i < 800; ++i)
            {
                engine->process (out, 2, block, std::span<const NoteEvent> (events));
                events.clear();
                double sum = 0.0;
                for (std::size_t n = 0; n < block; ++n)
                {
                    peak             = std::max ({ peak, std::abs (static_cast<double> (left[n])), std::abs (static_cast<double> (right[n])) });
                    const double mid = 0.5 * (static_cast<double> (left[n]) + static_cast<double> (right[n]));
                    if (recording.is_open())
                    {
                        const auto sample = static_cast<float> (mid);
                        recording.write (reinterpret_cast<const char*> (&sample), sizeof (sample));
                    }
                    low += (mid - low) * 0.013; // 100 Hz
                    sum += (mid - 0.7 * low) * (mid - 0.7 * low);
                    raw += mid * mid;
                }
                energies.push_back (sum / block);
            }
            double loudest = 0.0, running = 0.0;
            for (std::size_t i = 0; i < energies.size(); ++i)
            {
                running += energies[i] - (i >= 30 ? energies[i - 30] : 0.0); // 300 ms, about how the ear integrates
                loudest = std::max (loudest, running / 30.0);
            }
            const auto level = preset.values[indexOf (ParamId::masterLevel)];
            std::cout << bank.category << '\t' << preset.name << '\t' << 10.0 * std::log10 (loudest + 1.0e-12) << '\t' << 20.0 * std::log10 (peak + 1.0e-9) << '\t'
                      << level << '\t' << 10.0 * std::log10 (raw / (800.0 * block) + 1.0e-12) << '\t' << engine->faultCount() << '\n';
        }
    return problemCount == 0 ? 0 : 1;
}
