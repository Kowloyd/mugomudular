/** Offline renderer: plays a short phrase through the engine and writes a 24-bit WAV.
    Usage: mm_render <output.wav> [sampleRate] */

#include "base/Math.h"
#include "engine/Engine.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    void writeLittleEndian (std::ostream& out, std::uint32_t value, int bytes)
    {
        for (int i = 0; i < bytes; ++i)
            out.put (static_cast<char> ((value >> (8 * i)) & 0xffu));
    }

    bool writeWav (const std::string& path, const std::vector<float>& mono, std::uint32_t rate)
    {
        std::ofstream out (path, std::ios::binary);
        const auto dataBytes = static_cast<std::uint32_t> (mono.size() * 3);

        out << "RIFF"; writeLittleEndian (out, 36 + dataBytes, 4);
        out << "WAVEfmt "; writeLittleEndian (out, 16, 4);
        writeLittleEndian (out, 1, 2);            // PCM
        writeLittleEndian (out, 1, 2);            // mono
        writeLittleEndian (out, rate, 4);
        writeLittleEndian (out, rate * 3, 4);
        writeLittleEndian (out, 3, 2);
        writeLittleEndian (out, 24, 2);
        out << "data"; writeLittleEndian (out, dataBytes, 4);

        for (const auto v : mono)
            writeLittleEndian (out, static_cast<std::uint32_t> (static_cast<std::int32_t> (
                std::lround (std::clamp (v, -1.0f, 1.0f) * 8388607.0f))), 3);

        return out.good();
    }
}

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: mm_render <output.wav> [sampleRate]\n";
        return 2;
    }

    const double rate = argc > 2 ? std::atof (argv[2]) : 48000.0;
    if (! (rate >= 8000.0 && rate <= 768000.0))
    {
        std::cerr << "sample rate must be between 8000 and 768000\n";
        return 2;
    }

    using namespace mm;
    Engine engine;
    engine.parameters().set (ParamId::glideTime, 60.0f);
    engine.parameters().set (ParamId::vco1Range, 1.0f);
    engine.prepare (rate);

    const auto stepFrames = static_cast<int> (rate * 0.16);
    constexpr int phrase[] { 36, 36, 48, 36, 43, 46, 48, 51 };
    std::vector<float> audio;

    for (int waveform = 0; waveform < 5; ++waveform)
    {
        engine.parameters().set (ParamId::vco1Waveform, static_cast<float> (waveform));
        for (const auto note : phrase)
        {
            const NoteEvent events[] {
                { 0, NoteEvent::Type::noteOn, 0, static_cast<std::uint8_t> (note), 1.0f },
                { stepFrames * 3 / 4, NoteEvent::Type::noteOff, 0, static_cast<std::uint8_t> (note), 0.0f } };
            const auto start = audio.size();
            audio.resize (start + static_cast<std::size_t> (stepFrames));
            float* out[] { audio.data() + start };
            engine.process (out, 1, stepFrames, std::span<const NoteEvent> (events));
        }
    }

    if (! writeWav (argv[1], audio, static_cast<std::uint32_t> (rate)))
    {
        std::cerr << "could not write " << argv[1] << '\n';
        return 1;
    }
    std::cout << "wrote " << argv[1] << '\n';
    return 0;
}
