// Plays every factory preset and prints what it measures, one line each: category, name, loudness, peak, volume, average, faults.
// Used to set their master levels, and to look for sounds that are silent, too loud or too much alike.
// "mm_presets generate 20" does the same with sounds from the patch generator.
#include "presets/Audition.h"
#include "presets/Bank.h"
#include "presets/PatchGenerator.h"

#include <cstdlib>
#include <fstream>
#include <iostream>

namespace
{
    void print (const mm::Preset& p, const mm::Audition& a)
    {
        std::cout << p.category << '\t' << p.name << '\t' << a.loudness << '\t' << a.peak << '\t' << p.values[mm::indexOf (mm::ParamId::masterLevel)] << '\t' << a.average << '\t' << a.faults
                  << '\t' << p.patch.modules.size() << '\n';
    }
}

int main (int argc, char** argv)
{
    using namespace mm;
    const std::string only = argc > 1 ? argv[1] : "";

    // Low for basses, a chord for polyphonic sounds.
    const auto notesFor = [] (const Preset& p)
    {
        return p.values[indexOf (ParamId::voiceMode)] != 0.0f ? std::vector<int> { 48, 60, 64, 67 }
                                                              : std::vector<int> { p.category.find ("Bass") != std::string::npos ? 36 : 60 };
    };

    if (only == "generate")
    {
        const int count = argc > 2 ? std::atoi (argv[2]) : 10;
        for (std::size_t kind = 0; kind < kPatchKinds.size(); ++kind)
            for (int i = 0; i < count; ++i)
            {
                const auto p = generatePreset (static_cast<PatchKind> (kind), static_cast<double> (i) / std::max (1, count - 1), static_cast<std::uint64_t> (i) * 977 + 5);
                print (p, audition (p, notesFor (p), 8.0));
            }
        return 0;
    }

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

            std::vector<float> sound;
            print (preset, audition (preset, notesFor (preset), 8.0, recording.is_open() ? &sound : nullptr));
            recording.write (reinterpret_cast<const char*> (sound.data()), static_cast<std::streamsize> (sound.size() * sizeof (float)));
        }
    return problemCount == 0 ? 0 : 1;
}
