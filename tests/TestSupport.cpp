#include "TestSupport.h"

#include "base/Math.h"

#include <cstdlib>
#include <new>
#include <stdexcept>
#include <string>

namespace
{
    thread_local bool counting = false;
    thread_local int allocations = 0;

    void* countedAllocate (std::size_t size)
    {
        if (counting)
            ++allocations;
        if (auto* p = std::malloc (size == 0 ? 1 : size))
            return p;
        throw std::bad_alloc();
    }
}

void* operator new (std::size_t size) { return countedAllocate (size); }
void* operator new[] (std::size_t size) { return countedAllocate (size); }
void* operator new (std::size_t size, const std::nothrow_t&) noexcept
{
    try { return countedAllocate (size); } catch (...) { return nullptr; }
}
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept
{
    try { return countedAllocate (size); } catch (...) { return nullptr; }
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

namespace mmtest
{

AllocationCounter::AllocationCounter()  { allocations = 0; counting = true; }
AllocationCounter::~AllocationCounter() { counting = false; }
int AllocationCounter::count() const    { return allocations; }

std::vector<double> powerSpectrum (const std::vector<double>& signal)
{
    const auto n = signal.size();
    std::vector<std::complex<double>> x (signal.begin(), signal.end());

    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        auto bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap (x[i], x[j]);
    }

    for (std::size_t length = 2; length <= n; length <<= 1)
        for (std::size_t k = 0; k < length / 2; ++k)
        {
            const auto twiddle = std::polar (1.0, -mm::kTwoPi * static_cast<double> (k) / static_cast<double> (length));
            for (std::size_t i = k; i < n; i += length)
            {
                const auto a = x[i];
                const auto b = x[i + length / 2] * twiddle;
                x[i] = a + b;
                x[i + length / 2] = a - b;
            }
        }

    std::vector<double> power (n / 2 + 1);
    for (std::size_t i = 0; i < power.size(); ++i)
    {
        const auto amplitude = 2.0 * std::abs (x[i]) / static_cast<double> (n);
        power[i] = amplitude * amplitude;
    }
    return power;
}

void set (mm::Engine& engine, const char* id, float plain)
{
    const auto found = mm::findParameter (id);
    if (! found)
        throw std::runtime_error (std::string ("no such parameter: ") + id);
    engine.parameters().set (*found, plain);
}

void makeBare (mm::Engine& engine)
{
    for (const auto* id : { "vco2.level", "vco3.level", "vco4.level", "analog.amount", "vco1.fine", "filter.resonance",
                            "filter.track", "filter.env", "env1.velocity", "env1.attack" })
        set (engine, id, 0.0f);
    set (engine, "vco1.level", 100.0f);
    set (engine, "filter.cutoff", 20000.0f);
    set (engine, "env1.sustain", 100.0f);
    set (engine, "env1.release", 20.0f);
}

std::vector<float> render (mm::Engine& engine, int numFrames, int blockSize, const std::vector<mm::NoteEvent>& events)
{
    std::vector<float> out (static_cast<std::size_t> (numFrames), 9.0f);
    std::vector<mm::NoteEvent> blockEvents;
    std::size_t next = 0;

    for (int start = 0; start < numFrames; start += blockSize)
    {
        const auto frames = std::min (blockSize, numFrames - start);
        blockEvents.clear();
        for (; next < events.size() && events[next].offset < start + frames; ++next)
        {
            blockEvents.push_back (events[next]);
            blockEvents.back().offset -= start;
        }
        float* channels[] { out.data() + start };
        engine.process (channels, 1, frames, std::span<const mm::NoteEvent> (blockEvents));
    }
    return out;
}

double measureFrequency (const std::vector<float>& x, double sampleRate)
{
    double first = -1.0, last = -1.0;
    int periods = -1;
    for (std::size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const auto a = static_cast<double> (x[i - 1]), b = static_cast<double> (x[i]);
            last = static_cast<double> (i - 1) + a / (a - b);
            if (first < 0.0)
                first = last;
            ++periods;
        }
    return periods > 0 ? sampleRate * periods / (last - first) : 0.0;
}

} // namespace mmtest
