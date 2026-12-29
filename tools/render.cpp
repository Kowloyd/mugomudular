/** Offline renderer: plays five short patches through the engine and writes a 24-bit WAV.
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

    struct Change { const char* id; float value; };
    struct Scene
    {
        const char* name;
        std::vector<Change> changes;
        std::vector<int> notes; ///< 0 is a rest
        double stepSeconds;
        double gate;            ///< fraction of a step
    };

    const std::vector<Scene> scenes {
        { "bass", { { "vco1.range", 2 }, { "vco2.range", 2 }, { "vco4.level", 50 }, { "vco4.range", 1 }, { "filter.cutoff", 180 },
                    { "filter.resonance", 40 }, { "filter.env", 3.6f }, { "filter.drive", 9 }, { "env2.decay", 260 }, { "env2.sustain", 8 },
                    { "env1.release", 90 }, { "master.level", -9 } },
          { 36, 36, 48, 36, 39, 0, 43, 46, 36, 36, 48, 51, 50, 46, 43, 34 }, 0.15, 0.7 },
        { "sync lead", { { "vco1.level", 0 }, { "vco2.sync", 1 }, { "vco2.level", 90 }, { "vco2.range", 4 }, { "vco2.pitchenv", 19 }, { "env3.attack", 5 },
                    { "env3.decay", 900 }, { "env3.sustain", 15 }, { "master.level", -5 }, { "filter.cutoff", 2600 }, { "filter.env", 1.5f }, { "glide.time", 90 }, { "env1.sustain", 90 } },
          { 48, 55, 58, 60, 63, 62, 58, 55 }, 0.32, 0.95 },
        { "pulse-width strings", { { "vco1.waveform", 3 }, { "vco2.waveform", 3 }, { "vco1.pulsewidth", 50 }, { "vco2.pulsewidth", 40 }, { "vco3.range", 0 },
                    { "vco3.keyboard", 0 }, { "vco3.semitone", -10 }, { "vco1.pwmosc", 45 }, { "vco2.pwmosc", 60 }, { "vco2.fine", 9 }, { "filter.cutoff", 1500 }, { "filter.resonance", 5 },
                    { "env1.attack", 280 }, { "env1.release", 500 }, { "bank.on", 1 }, { "bank.mix", 60 }, { "bank.500", 20 }, { "bank.2000", 100 }, { "env1.trigger", 1 }, { "master.level", -8 } },
          { 55, 58, 62, 60 }, 0.9, 1.0 },
        { "ladder whistle", { { "vco1.level", 0 }, { "vco2.level", 0 }, { "noise.level", 6 }, { "noise.type", 1 }, { "filter.resonance", 100 }, { "filter.track", 100 },
                    { "filter.cutoff", 1046.5f }, { "filter.env", 0 }, { "glide.time", 160 }, { "env1.attack", 60 }, { "env1.release", 300 }, { "vco3.range", 0 }, { "vco3.keyboard", 0 }, { "filter.fmosc", 0.6f }, { "master.level", 0 } },
          { 60, 67, 65, 63, 67, 72 }, 0.45, 0.95 },
        { "metallic percussion", { { "vco1.level", 0 }, { "vco2.level", 0 }, { "mixer.ring", 90 }, { "vco1.waveform", 2 }, { "vco2.waveform", 2 }, { "vco2.semitone", 6 }, { "vco2.range", 5 },
                    { "vco1.fmlin", 45 }, { "vco3.range", 4 }, { "vco3.semitone", 7 }, { "filter.cutoff", 6000 }, { "env1.decay", 380 }, { "env1.sustain", 0 }, { "env1.release", 380 }, { "amp.response", 1 }, { "master.level", 6 } },
          { 60, 0, 67, 63, 0, 72, 60, 55 }, 0.22, 0.4 },
    };

    std::vector<float> audio;

    for (const auto& scene : scenes)
    {
        Engine engine;
        for (const auto& [id, value] : scene.changes)
            if (const auto found = findParameter (id))
                engine.parameters().set (*found, value);
            else
                std::cerr << "unknown parameter " << id << '\n';
        engine.prepare (rate);

        const auto stepFrames = static_cast<int> (rate * scene.stepSeconds);
        const auto play = [&] (int frames, std::vector<NoteEvent> events)
        {
            const auto start = audio.size();
            audio.resize (start + static_cast<std::size_t> (frames));
            float* out[] { audio.data() + start };
            engine.process (out, 1, frames, std::span<const NoteEvent> (events));
        };

        int held = 0;
        for (const auto note : scene.notes)
        {
            std::vector<NoteEvent> events;
            const auto add = [&] (int offset, NoteEvent::Type type, int which)
            {
                events.push_back ({ offset, type, 0, static_cast<std::uint8_t> (which), 0.9f });
            };
            if (note != 0)
                add (0, NoteEvent::Type::noteOn, note);
            if (held != 0 && held != note)
                add (0, NoteEvent::Type::noteOff, held);
            held = note;
            if (note != 0 && scene.gate < 1.0)
            {
                add (static_cast<int> (stepFrames * scene.gate), NoteEvent::Type::noteOff, note);
                held = 0;
            }
            play (stepFrames, events);
        }
        play (static_cast<int> (rate * 0.6), { { 0, NoteEvent::Type::allNotesOff, 0, 0, 0.0f } });
    }

    if (! writeWav (argv[1], audio, static_cast<std::uint32_t> (rate)))
    {
        std::cerr << "could not write " << argv[1] << '\n';
        return 1;
    }
    std::cout << "wrote " << argv[1] << '\n';
    return 0;
}
