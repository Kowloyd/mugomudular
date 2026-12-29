/** Offline renderer: plays ten short patches through the engine and writes a 24-bit WAV.
    Usage: mm_render <output.wav> [sampleRate] */

#include "base/Math.h"
#include "engine/Engine.h"
#include "presets/Bank.h"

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

    bool writeWav (const std::string& path, const std::vector<float>& stereo, std::uint32_t rate)
    {
        std::ofstream out (path, std::ios::binary);
        const auto dataBytes = static_cast<std::uint32_t> (stereo.size() * 3);

        out << "RIFF"; writeLittleEndian (out, 36 + dataBytes, 4);
        out << "WAVEfmt "; writeLittleEndian (out, 16, 4);
        writeLittleEndian (out, 1, 2);            // PCM
        writeLittleEndian (out, 2, 2);            // stereo, interleaved
        writeLittleEndian (out, rate, 4);
        writeLittleEndian (out, rate * 6, 4);
        writeLittleEndian (out, 6, 2);
        writeLittleEndian (out, 24, 2);
        out << "data"; writeLittleEndian (out, dataBytes, 4);

        for (const auto v : stereo)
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

    const double rate = argc > 2 && std::string_view (argv[2]) != "presets" ? std::atof (argv[2]) : 48000.0;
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
        std::vector<std::vector<int>> chords {}; ///< played one per step, after the notes
        const char* patch = nullptr;             ///< statements added to the classic patch
        std::vector<std::vector<Step>> patterns {}; ///< for the sequencer, chained one after another
    };

    // One held chord that plays itself: an added slow oscillator triggers an added envelope, which opens an
    // added filter; another oscillator is modulated by its own output through a feedback cable.
    static constexpr const char* selfPlaying =
        "module lfo vco\nvalue lfo range 0\nvalue lfo keyboard 0\nvalue lfo semitone 12\nvalue lfo waveform 4\n"
        "module bell vco\nvalue bell waveform 4\nvalue bell semitone 12\nvalue bell fmlin 45\n"
        "module pluck env\nvalue pluck attack 1\nvalue pluck decay 420\nvalue pluck sustain 0\nvalue pluck velocity 0\n"
        "module door vca\n"
        "module wah filter.multimode\nvalue wah mode 2\nvalue wah cutoff 500\nvalue wah resonance 60\n"
        "cable lfo out pluck trigger 1\ncable keyboard pitch bell pitch 1\ncable keyboard tune bell tune 1\n"
        "cable bell out bell fm.lin 0.8\ncable bell out door in 1\ncable pluck out door gain 1\n"
        "cable lfo triangle wah cutoff 1.5\ncable vco1 saw wah in 0.15\ncable wah out amp in 1\ncable door out amp in 0.8\n";

    // A clock and a random voltage shared by all voices; each voice has its own envelope, filter and oscillator.
    static constexpr const char* clocked =
        "module tick clock\nvalue tick length 6\nmodule tock multiplier\nvalue tock multiply 2\nmodule dice random\nvalue dice smooth 40\n"
        "shared tick\nshared tock\nshared dice\ncable tick out tock clock 1\ncable tick out dice trigger 1\n"
        "module osc vco\nvalue osc waveform 3\nvalue osc pulsewidth 30\nmodule pluck stages\nvalue pluck time1 2\nvalue pluck time2 90\nvalue pluck level2 35\n"
        "value pluck time3 260\nvalue pluck level3 0\nmodule tone filter.904\nvalue tone cutoff 420\nvalue tone resonance 55\nvalue tone env 3\nvalue tone track 60\nmodule door vca\n"
        "cable keyboard pitch osc pitch 1\ncable keyboard tune osc tune 1\ncable tick out pluck trigger 1\ncable osc out tone in 0.8\ncable pluck out tone env 1\n"
        "cable dice smooth tone cutoff 1.3\ncable tone out door in 1\ncable pluck out door gain 1\ncable door out amp in 1\ncable dice out output pan 0.6\n";

    // Three bars of an acid line: on, skip, glide, pitch, ratchet, gate, velocity, probability, lane A, lane B, cutoff.
    const std::vector<Step> line {
        { true, false, false, 0, 1, 0.55f, 1.0f, 1.0f, 0, 0, 0.0f }, { true, false, false, 0, 1, 0.3f, 0.6f, 1.0f, 0, 0, 0.05f },
        { true, false, false, 12, 1, 1.0f, 0.9f, 1.0f, 0, 0, 0.1f }, { true, false, true, 15, 1, 0.5f, 0.8f, 1.0f, 0, 0, 0.2f },
        { false }, { true, false, false, 0, 1, 0.4f, 0.7f, 1.0f, 0, 0, 0.1f }, { true, false, false, 10, 1, 1.0f, 1.0f, 1.0f, 0, 0, 0.3f },
        { true, false, true, 12, 1, 0.6f, 0.8f, 1.0f, 0, 0, 0.35f }, { true, false, false, 0, 1, 0.5f, 1.0f, 1.0f, 0, 0, 0.2f }, { false },
        { true, false, false, 3, 1, 0.3f, 0.7f, 1.0f, 0, 0, 0.3f }, { true, false, false, 0, 2, 0.4f, 0.8f, 1.0f, 0, 0, 0.35f },
        { true, false, false, 7, 1, 1.0f, 0.9f, 1.0f, 0, 0, 0.4f }, { true, false, true, 10, 1, 0.5f, 0.8f, 1.0f, 0, 0, 0.45f },
        { true, false, false, -2, 1, 0.4f, 0.8f, 1.0f, 0, 0, 0.3f }, { true, false, false, 0, 4, 0.5f, 1.0f, 1.0f, 0, 0, 0.5f } };
    auto answer = line;
    answer[2].pitch = 10;
    answer[6].pitch = 19;
    answer[7].pitch = 17;
    answer[12].pitch = 15;
    answer[14].pitch = -5;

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
        { "unison lead", { { "unison.voices", 6 }, { "unison.detune", 28 }, { "unison.spread", 90 }, { "glide.time", 120 }, { "glide.mode", 1 },
                    { "filter.cutoff", 1400 }, { "filter.env", 2.2f }, { "filter.resonance", 20 }, { "env1.release", 350 }, { "master.level", -10 } },
          { 57, 60, 64, 69, 67, 64, 62, 64 }, 0.28, 1.0 },
        { "polyphonic strings", { { "voice.mode", 1 }, { "vco1.waveform", 3 }, { "vco1.pulsewidth", 45 }, { "vco3.range", 0 }, { "vco3.keyboard", 0 }, { "vco3.semitone", -11 },
                    { "vco1.pwmosc", 50 }, { "vco2.fine", 7 }, { "analog.amount", 70 }, { "filter.cutoff", 900 }, { "filter.env", 1.6f }, { "filter.resonance", 12 },
                    { "env2.attack", 700 }, { "env2.sustain", 60 }, { "env1.attack", 350 }, { "env1.release", 1400 }, { "master.level", -13 } },
          {}, 1.5, 1.0, { { 45, 57, 60, 64, 71 }, { 41, 57, 60, 65, 69 }, { 48, 55, 60, 64, 67 }, { 43, 55, 59, 62, 69 }, { 45, 52, 57, 60, 64 } } },
        { "self-playing patch", { { "voice.mode", 1 }, { "vco1.level", 0 }, { "vco2.level", 0 }, { "env1.attack", 200 }, { "env1.release", 1500 },
                    { "analog.amount", 80 }, { "master.level", -8 } },
          {}, 6.0, 1.0, { { 45, 52, 60, 67, 71 } }, selfPlaying },
        { "tempo-synced matrix", { { "voice.mode", 1 }, { "clock.tempo", 112 }, { "vco4.level", 35 }, { "filter.cutoff", 350 }, { "filter.resonance", 45 }, { "filter.env", 1 },
                    { "env1.release", 900 }, { "env1.attack", 30 }, { "analog.amount", 60 }, { "master.level", -10 },
                    { "lfo1.sync", 8 }, { "lfo1.wave", 3 }, { "matrix.1.source", 1 }, { "matrix.1.target", 7 }, { "matrix.1.amount", 28 },
                    { "lfo2.sync", 7 }, { "lfo2.wave", 6 }, { "matrix.2.source", 2 }, { "matrix.2.target", 12 }, { "matrix.2.amount", 70 },
                    { "lfo3.sync", 3 }, { "matrix.3.source", 3 }, { "matrix.3.target", 8 }, { "matrix.3.amount", 30 },
                    { "lfo4.rate", 5.2f }, { "lfo4.mode", 1 }, { "lfo4.fade", 900 }, { "matrix.4.source", 4 }, { "matrix.4.target", 1 }, { "matrix.4.amount", 12 }, { "matrix.4.scale", 2 } },
          {}, 2.143, 1.0, { { 38, 57, 60, 65 }, { 34, 57, 62, 65 }, { 41, 57, 60, 64 }, { 36, 55, 60, 64 } } },
        { "shared clock and random", { { "voice.mode", 1 }, { "clock.tempo", 126 }, { "vco1.level", 0 }, { "vco2.level", 0 }, { "env1.release", 1200 }, { "analog.amount", 50 }, { "master.level", -6 } },
          {}, 7.6, 1.0, { { 33, 45, 52, 57, 60, 64 } }, clocked },
        { "step sequencer", { { "seq.mode", 1 }, { "seq.chain", 1 }, { "seq.root", 36 }, { "seq.swing", 54 }, { "seq.cutoff", 3.5f }, { "seq.glide", 70 }, { "clock.tempo", 126 },
                    { "vco2.level", 0 }, { "filter.cutoff", 260 }, { "filter.resonance", 72 }, { "filter.env", 2.4f }, { "filter.drive", 8 }, { "env2.decay", 190 }, { "env2.sustain", 0 },
                    { "env1.sustain", 90 }, { "env1.release", 60 }, { "master.level", -7 } },
          {}, 7.62, 1.0, { {} }, nullptr, { line, answer, line, answer } },
        { "sequence transposed by the keys", { { "seq.mode", 2 }, { "seq.root", 48 }, { "clock.tempo", 126 }, { "filter.cutoff", 500 }, { "filter.env", 2 }, { "filter.resonance", 35 },
                    { "env2.decay", 160 }, { "env2.sustain", 10 }, { "env1.release", 120 }, { "master.level", -3 } },
          {}, 1.905, 1.0, { { 48 }, { 51 }, { 46 }, { 53 } }, nullptr, { line } },
        { "arpeggiator", { { "voice.mode", 1 }, { "arp.on", 1 }, { "arp.mode", 2 }, { "arp.octaves", 3 }, { "arp.gate", 45 }, { "clock.tempo", 118 }, { "vco1.waveform", 3 }, { "vco2.fine", 8 },
                    { "filter.cutoff", 700 }, { "filter.env", 2.6f }, { "filter.resonance", 25 }, { "env2.decay", 220 }, { "env2.sustain", 10 }, { "env1.decay", 500 }, { "env1.sustain", 30 },
                    { "env1.release", 700 }, { "analog.amount", 60 }, { "master.level", -5 } },
          {}, 2.034, 1.0, { { 45, 48, 52, 55 }, { 41, 45, 48, 52 }, { 48, 52, 55, 59 }, { 43, 47, 50, 53 } } },
    };

    std::vector<float> audio;

    // "mm_render out.wav presets": a walk through the factory library, two sounds of each category.
    if (argc > 2 && std::string_view (argv[2]) == "presets")
    {
        for (const auto& bank : factoryBanks())
        {
            const auto entries = splitBank (bank.text);
            for (const auto pick : { entries.size() / 4, entries.size() * 3 / 4 })
            {
                std::vector<std::string> problems;
                const auto p      = readBankEntry (bank.category, entries[pick], problems);
                const auto preset = std::make_unique<Engine>();
                for (std::size_t i = 0; i < kNumParams; ++i)
                    preset->parameters().set (static_cast<ParamId> (i), p.values[i]);
                (void) preset->setPatch (p.patch);
                preset->setSequence (p.sequence);
                preset->setMacros (p.macros);
                preset->prepare (48000.0);

                // A phrase that suits the kind of sound: held for whatever moves by itself, otherwise some notes.
                const bool isPoly  = p.values[indexOf (ParamId::voiceMode)] != 0.0f;
                const bool isLow   = bank.category.find ("Bass") != std::string_view::npos;
                const bool isLead  = bank.category.find ("Leads") != std::string_view::npos;
                const bool runs    = p.values[indexOf (ParamId::seqMode)] != 0.0f || p.values[indexOf (ParamId::arpSwitch)] != 0.0f;
                const int seconds  = isLow || isLead ? 4 : 6;
                const std::vector<int> bass { 36, 36, 48, 39, 41, 34 }, lead { 60, 63, 67, 70, 67, 72 };
                const std::vector<int> chord = isPoly ? std::vector<int> { 48, 60, 63, 67 } : std::vector<int> { 48 };
                std::cout << audio.size() / 96000 << " s  " << p.category << ": " << p.name << '\n';
                std::vector<float> left (4800), right (4800);
                float* out[] { left.data(), right.data() };
                int held = 0;
                for (int tenth = 0; tenth < seconds * 10 + 8; ++tenth)
                {
                    std::vector<NoteEvent> events;
                    const auto add = [&events] (NoteEvent::Type type, int note) { events.push_back ({ 0, type, 0, static_cast<std::uint8_t> (note), 0.85f }); };
                    if (tenth == seconds * 10)
                        add (NoteEvent::Type::allNotesOff, 0);
                    else if ((isLow || isLead) && ! runs)
                    {
                        const auto& phrase = isLow ? bass : lead;
                        if (tenth % 6 == 0 && tenth / 6 < static_cast<int> (phrase.size()))
                        {
                            add (NoteEvent::Type::noteOn, phrase[static_cast<std::size_t> (tenth / 6)]);
                            if (held != 0)
                                add (NoteEvent::Type::noteOff, held);
                            held = phrase[static_cast<std::size_t> (tenth / 6)];
                        }
                    }
                    else if (tenth == 0)
                        for (const auto note : chord)
                            add (NoteEvent::Type::noteOn, isLow ? note - 12 : note);
                    preset->process (out, 2, 4800, std::span<const NoteEvent> (events));
                    const auto fade = static_cast<float> (tenth < seconds * 10 ? 1.0 : 1.0 - 0.125 * (tenth - seconds * 10));
                    for (std::size_t i = 0; i < left.size(); ++i)
                    {
                        const auto g = fade - static_cast<float> (tenth >= seconds * 10 ? 0.125 * static_cast<double> (i) / 4800.0 : 0.0);
                        audio.push_back (g * left[i]);
                        audio.push_back (g * right[i]);
                    }
                }
            }
        }
        if (! writeWav (argv[1], audio, 48000))
        {
            std::cerr << "could not write " << argv[1] << '\n';
            return 1;
        }
        return 0;
    }

    for (const auto& scene : scenes)
    {
        Engine engine;
        for (const auto& [id, value] : scene.changes)
            if (const auto found = findParameter (id))
                engine.parameters().set (*found, value);
            else
                std::cerr << "unknown parameter " << id << '\n';
        engine.prepare (rate);

        if (scene.patch != nullptr)
        {
            Patch patch;
            std::vector<std::string> problems;
            fromText (toText (Patch::classic()) + scene.patch, patch, problems);
            for (const auto& problem : engine.setPatch (patch))
                problems.push_back (problem);
            for (const auto& problem : problems)
                std::cerr << scene.name << ": " << problem << '\n';
        }

        if (! scene.patterns.empty())
        {
            Sequence sequence;
            for (std::size_t i = 0; i < scene.patterns.size(); ++i)
            {
                std::copy (scene.patterns[i].begin(), scene.patterns[i].end(), sequence.patterns[i].steps.begin());
                sequence.patterns[i].length = static_cast<int> (scene.patterns[i].size());
                sequence.chain[i]           = static_cast<std::uint8_t> (i);
            }
            sequence.chainLength = scene.patterns.size();
            engine.setSequence (sequence);
        }

        const auto stepFrames = static_cast<int> (rate * scene.stepSeconds);
        const auto play = [&] (int frames, std::vector<NoteEvent> events)
        {
            const auto start = audio.size();
            std::vector<float> left (static_cast<std::size_t> (frames)), right (left);
            float* out[] { left.data(), right.data() };
            engine.process (out, 2, frames, std::span<const NoteEvent> (events));
            audio.resize (start + 2 * left.size());
            for (std::size_t i = 0; i < left.size(); ++i)
            {
                audio[start + 2 * i]     = left[i];
                audio[start + 2 * i + 1] = right[i];
            }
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
        std::vector<int> down;
        for (const auto& chord : scene.chords)
        {
            std::vector<NoteEvent> events;
            for (const auto note : down)
                events.push_back ({ 0, NoteEvent::Type::noteOff, 0, static_cast<std::uint8_t> (note), 0.0f });
            for (const auto note : chord)
                events.push_back ({ 0, NoteEvent::Type::noteOn, 0, static_cast<std::uint8_t> (note), 0.8f });
            down = chord;
            play (stepFrames, events);
        }
        engine.parameters().set (ParamId::seqMode, 0.0f);
        play (static_cast<int> (rate * (scene.chords.empty() ? 0.6 : 2.0)), { { 0, NoteEvent::Type::allNotesOff, 0, 0, 0.0f } });
    }

    if (! writeWav (argv[1], audio, static_cast<std::uint32_t> (rate)))
    {
        std::cerr << "could not write " << argv[1] << '\n';
        return 1;
    }
    std::cout << "wrote " << argv[1] << '\n';
    return 0;
}
