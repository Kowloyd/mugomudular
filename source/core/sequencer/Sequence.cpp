#include "sequencer/Sequence.h"

#include "base/Random.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace mm
{

namespace
{
    constexpr std::string_view kSequenceHeader = "moog-sequence", kPatternHeader = "moog-pattern";
    constexpr int kVersion = 1;

    float within (float value, float low, float high, float fallback) noexcept
    {
        return std::isfinite (value) ? std::clamp (value, low, high) : fallback;
    }

    void writeSteps (std::ostream& out, const Pattern& p, const std::string& prefix)
    {
        for (std::size_t i = 0; i < p.steps.size(); ++i)
        {
            const auto& s = p.steps[i];
            if (s == Step {})
                continue; // steps as they come from the factory need no line
            out << prefix << "step " << i + 1 << ' ' << s.on << ' ' << s.skip << ' ' << s.glide << ' ' << s.pitch << ' ' << s.ratchet << ' '
                << s.gate << ' ' << s.velocity << ' ' << s.probability << ' ' << s.modA << ' ' << s.modB << ' ' << s.cutoff << '\n';
        }
    }

    bool readStep (std::istream& words, Pattern& p)
    {
        std::size_t number = 0;
        Step s;
        if (! (words >> number >> s.on >> s.skip >> s.glide >> s.pitch >> s.ratchet >> s.gate >> s.velocity >> s.probability >> s.modA >> s.modB >> s.cutoff)
            || number < 1 || number > Pattern::kMaxSteps)
            return false;
        p.steps[number - 1] = s;
        return true;
    }

    /** Calls line (keyword, rest) for each statement after a valid header. */
    template <typename Line>
    bool readLines (std::string_view text, std::string_view header, std::vector<std::string>& problems, Line&& line)
    {
        std::istringstream lines { std::string (text) };
        std::string whole, word;
        int version = 0;
        if (! std::getline (lines, whole))
            return false;
        std::istringstream first (whole);
        if (! (first >> word >> version) || word != header || version < 1)
            return false;

        while (std::getline (lines, whole))
        {
            std::istringstream words (whole);
            words.imbue (std::locale::classic());
            if (words >> word && ! line (word, words))
                problems.push_back ("skipped: " + whole);
        }
        return true;
    }

    std::ostringstream writer (std::string_view header)
    {
        std::ostringstream out;
        out.imbue (std::locale::classic());
        out.precision (6);
        out << header << ' ' << kVersion << '\n';
        return out;
    }

    int patternIndex (const std::string& name) noexcept
    {
        return name.size() == 1 && name[0] >= 'A' && name[0] < 'A' + static_cast<int> (Sequence::kNumPatterns) ? name[0] - 'A' : -1;
    }
}

void sanitise (Pattern& p) noexcept
{
    p.length = std::clamp (p.length, 1, static_cast<int> (Pattern::kMaxSteps));
    for (auto& s : p.steps)
    {
        s.pitch       = std::clamp (s.pitch, -36, 36);
        s.ratchet     = std::clamp (s.ratchet, 1, 8);
        s.gate        = within (s.gate, 0.01f, 1.0f, 0.5f);
        s.velocity    = within (s.velocity, 0.0f, 1.0f, 0.8f);
        s.probability = within (s.probability, 0.0f, 1.0f, 1.0f);
        s.modA        = within (s.modA, -1.0f, 1.0f, 0.0f);
        s.modB        = within (s.modB, -1.0f, 1.0f, 0.0f);
        s.cutoff      = within (s.cutoff, -1.0f, 1.0f, 0.0f);
    }
}

void sanitise (Sequence& s) noexcept
{
    for (auto& p : s.patterns)
        sanitise (p);
    s.chainLength = std::min (s.chainLength, Sequence::kMaxChain);
    for (auto& entry : s.chain)
        entry = std::min<std::uint8_t> (entry, Sequence::kNumPatterns - 1);
}

void randomise (Pattern& p, std::uint64_t seed, const RandomLanes& lanes) noexcept
{
    Random random (seed);
    constexpr std::array<int, 5> scale { 0, 3, 5, 7, 10 };
    int degree = 0;

    for (std::size_t i = 0; i < p.steps.size(); ++i)
    {
        auto& s = p.steps[i];
        // Every value is drawn whether or not it is used, so that a lane does not depend on the others.
        const auto draw = [&random] { return random.unipolar(); };
        const auto move = draw(), leap = draw(), rest = draw(), slide = draw(), repeat = draw(), length = draw(), loud = draw(), a = draw(), b = draw(), c = draw();
        const bool isBeat = i % 4 == 0;

        if (lanes.notes)
        {
            // Mostly small steps through the scale, now and then a return to the root.
            degree = leap < 0.15 ? 0 : std::clamp (degree + static_cast<int> (std::floor (move * 5.0)) - 2, -5, 9);
            const auto octave = degree >= 0 ? degree / 5 : -((4 - degree) / 5);
            s.pitch = octave * 12 + scale[static_cast<std::size_t> (degree - octave * 5)];
        }
        if (lanes.rhythm)
        {
            s.on      = isBeat ? rest < 0.92 : rest < 0.7;
            s.glide   = slide < 0.15;
            s.ratchet = repeat < 0.08 ? 2 : repeat < 0.11 ? 3 : 1;
            s.gate    = s.glide ? 1.0f : static_cast<float> (0.25 + 0.5 * length);
            s.skip    = false;
        }
        if (lanes.dynamics)
            s.velocity = static_cast<float> (isBeat ? 0.85 + 0.15 * loud : 0.45 + 0.4 * loud);
        if (lanes.modulation)
        {
            s.modA   = static_cast<float> (2.0 * a - 1.0);
            s.modB   = static_cast<float> (2.0 * b - 1.0);
            s.cutoff = static_cast<float> (1.2 * c - 0.6);
        }
    }
    sanitise (p);
}

void rotate (Pattern& p, int steps) noexcept
{
    const auto length = p.length;
    const auto shift  = ((-steps) % length + length) % length;
    std::rotate (p.steps.begin(), p.steps.begin() + shift, p.steps.begin() + length);
}

std::string toText (const Pattern& p)
{
    auto out = writer (kPatternHeader);
    out << "length " << p.length << '\n';
    writeSteps (out, p, "");
    return out.str();
}

std::string toText (const Sequence& s)
{
    auto out = writer (kSequenceHeader);
    for (std::size_t i = 0; i < s.patterns.size(); ++i)
    {
        const std::string name (1, static_cast<char> ('A' + static_cast<int> (i)));
        out << name << " length " << s.patterns[i].length << '\n';
        writeSteps (out, s.patterns[i], name + ' ');
    }
    if (s.chainLength > 0)
        out << "chain " << chainToText (s) << '\n';
    return out.str();
}

bool fromText (std::string_view text, Pattern& pattern, std::vector<std::string>& problems)
{
    Pattern result;
    const bool isPattern = readLines (text, kPatternHeader, problems, [&] (const std::string& keyword, std::istream& words)
    {
        if (keyword == "length")
            return static_cast<bool> (words >> result.length);
        return keyword == "step" && readStep (words, result);
    });
    if (! isPattern)
        return false;
    sanitise (result);
    pattern = result;
    return true;
}

bool fromText (std::string_view text, Sequence& sequence, std::vector<std::string>& problems)
{
    Sequence result;
    const bool isSequence = readLines (text, kSequenceHeader, problems, [&] (const std::string& keyword, std::istream& words)
    {
        if (keyword == "chain")
        {
            std::string rest;
            std::getline (words, rest);
            chainFromText (rest, result);
            return true;
        }
        const auto index = patternIndex (keyword);
        std::string what;
        if (index < 0 || ! (words >> what))
            return false;
        auto& pattern = result.patterns[static_cast<std::size_t> (index)];
        if (what == "length")
            return static_cast<bool> (words >> pattern.length);
        return what == "step" && readStep (words, pattern);
    });
    if (! isSequence)
        return false;
    sanitise (result);
    sequence = result;
    return true;
}

std::string chainToText (const Sequence& s)
{
    std::string text;
    for (std::size_t i = 0; i < std::min (s.chainLength, Sequence::kMaxChain); ++i)
    {
        if (i > 0)
            text += ' ';
        text += static_cast<char> ('A' + s.chain[i]);
    }
    return text;
}

void chainFromText (std::string_view text, Sequence& s) noexcept
{
    s.chainLength = 0;
    s.chain.fill (0);
    for (auto c : text)
    {
        if (c >= 'a' && c <= 'z')
            c = static_cast<char> (c - 'a' + 'A');
        if (c >= 'A' && c < 'A' + static_cast<int> (Sequence::kNumPatterns) && s.chainLength < Sequence::kMaxChain)
            s.chain[s.chainLength++] = static_cast<std::uint8_t> (c - 'A');
    }
}

} // namespace mm
