#include "engine/Engine.h"

#include "base/Math.h"
#include "base/ScopedFlushToZero.h"

namespace mm
{

void Engine::prepare (double sampleRate)
{
    masterGain_.prepare (sampleRate, 0.010);
    readParameters();
    voice_.prepare (sampleRate);
    reset();
}

void Engine::reset() noexcept
{
    readParameters();
    voice_.reset();
    masterGain_.snapTo (masterGain_.target());
    peak_.store (0.0f, std::memory_order_relaxed);
    gateOpen_.store (false, std::memory_order_relaxed);
}

void Engine::readParameters() noexcept
{
    const auto value = [this] (ParamId id) { return static_cast<double> (parameters_.get (id)); };
    const auto index = [this] (ParamId id) { return static_cast<int> (parameters_.get (id)); };

    MonoVoice::Settings s;
    s.vco.waveform   = static_cast<VcoModule::Waveform> (index (ParamId::vco1Waveform));
    s.vco.octave     = index (ParamId::vco1Range) - 2; // 32' 16' [8'] 4' 2'
    s.vco.semitones  = index (ParamId::vco1Semitone);
    s.vco.fineCents  = value (ParamId::vco1Fine);
    s.vco.pulseWidth = value (ParamId::vco1PulseWidth) / 100.0;
    s.vco.level      = value (ParamId::vco1Level) / 100.0;
    s.glideSeconds   = value (ParamId::glideTime) / 1000.0 / 4.0; // the knob shows time to reach 98 %
    s.bendRangeVolts = value (ParamId::pitchBendRange) / 12.0;
    s.tuneVolts      = value (ParamId::masterTune) / 1200.0;
    voice_.set (s);

    masterGain_.setTarget (decibelsToGain (value (ParamId::masterLevel)));
}

template <typename Sample>
void Engine::process (Sample* const* outputs, int numChannels, int numFrames,
                      std::span<const NoteEvent> events) noexcept
{
    const ScopedFlushToZero flushDenormals;

    readParameters();

    auto next = events.begin();
    int done  = 0;
    float peak = 0.0f;

    const auto applyEventsUpTo = [&] (int position)
    {
        for (; next != events.end() && next->offset <= position; ++next)
            voice_.handle (*next);
    };

    while (done < numFrames)
    {
        applyEventsUpTo (done);

        const auto untilEvent = next != events.end() ? next->offset - done : numFrames - done;
        const auto frames     = std::min ({ kMaxModuleFrames, numFrames - done, untilEvent });

        voice_.render (buffer_.data(), frames);

        bool finite = true;
        for (std::size_t i = 0; i < static_cast<std::size_t> (frames); ++i)
        {
            buffer_[i] *= masterGain_.next();
            finite = finite && std::isfinite (buffer_[i]);
            peak   = std::max (peak, static_cast<float> (std::abs (buffer_[i])));
        }

        // Last line of defence: never hand NaN or infinity to the host.
        if (! finite)
        {
            buffer_.fill (0.0);
            voice_.reset();
            masterGain_.snapTo (masterGain_.target());
            peak = 0.0f;
            faults_.fetch_add (1, std::memory_order_relaxed);
        }

        for (int channel = 0; channel < numChannels; ++channel)
            for (int i = 0; i < frames; ++i)
                outputs[channel][done + i] = static_cast<Sample> (buffer_[static_cast<std::size_t> (i)]);

        done += frames;
    }

    // Late or zero-length-block events are applied now rather than lost.
    for (; next != events.end(); ++next)
        voice_.handle (*next);

    if (peak > peak_.load (std::memory_order_relaxed))
        peak_.store (peak, std::memory_order_relaxed);
    gateOpen_.store (voice_.isGateOpen(), std::memory_order_relaxed);
}

template void Engine::process<float> (float* const*, int, int, std::span<const NoteEvent>) noexcept;
template void Engine::process<double> (double* const*, int, int, std::span<const NoteEvent>) noexcept;

} // namespace mm
