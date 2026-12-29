#include "engine/MonoVoice.h"

#include "base/Math.h"

namespace mm
{

namespace
{
    constexpr double kAttack       = 0.0010;
    constexpr double kRelease      = 0.0060;
    constexpr double kFastRelease  = 0.0010;
    constexpr double kBendSmoothing = 0.003;
    constexpr double kTuneSmoothing = 0.005;
}

void MonoVoice::prepare (double sampleRate)
{
    vco_.prepare (sampleRate);
    vca_.prepare (sampleRate);
    pitch_.prepare (sampleRate, glideSeconds_);
    bend_.prepare (sampleRate, kBendSmoothing);
    tune_.prepare (sampleRate, kTuneSmoothing);
    contour_.prepare (sampleRate, kRelease);
    reset();
}

void MonoVoice::reset() noexcept
{
    vco_.reset();
    vca_.reset();
    keys_.clear();
    bendPosition_ = 0.0;
    gateOpen_     = false;
    hasPlayed_    = false;
    pitch_.snapTo (0.0);
    bend_.snapTo (0.0);
    tune_.snapTo (tune_.target());
    contour_.snapTo (0.0);
}

void MonoVoice::set (const Settings& s) noexcept
{
    vco_.set (s.vco);
    glideSeconds_   = s.glideSeconds;
    bendRangeVolts_ = s.bendRangeVolts;
    pitch_.setTimeConstant (glideSeconds_);
    bend_.setTarget (bendPosition_ * bendRangeVolts_);
    tune_.setTarget (s.tuneVolts);
}

void MonoVoice::handle (const NoteEvent& e) noexcept
{
    switch (e.type)
    {
        case NoteEvent::Type::noteOn:
            keys_.press (e.note);
            followStack();
            break;

        case NoteEvent::Type::noteOff:
            keys_.release (e.note);
            followStack();
            break;

        case NoteEvent::Type::pitchBend:
            bendPosition_ = e.value;
            bend_.setTarget (bendPosition_ * bendRangeVolts_);
            break;

        case NoteEvent::Type::allNotesOff:
            keys_.clear();
            closeGate (kRelease);
            break;

        case NoteEvent::Type::allSoundOff:
            keys_.clear();
            closeGate (kFastRelease);
            break;
    }
}

void MonoVoice::followStack() noexcept
{
    const auto note = keys_.current();

    if (! note)
    {
        closeGate (kRelease);
        return;
    }

    const auto volts = noteToVolts (*note);

    // The very first note has nothing to glide from.
    if (hasPlayed_)
        pitch_.setTarget (volts);
    else
        pitch_.snapTo (volts);

    hasPlayed_ = true;
    openGate();
}

void MonoVoice::openGate() noexcept
{
    gateOpen_ = true;
    contour_.setTimeConstant (kAttack);
    contour_.setTarget (1.0);
}

void MonoVoice::closeGate (double seconds) noexcept
{
    gateOpen_ = false;
    contour_.setTimeConstant (seconds);
    contour_.setTarget (0.0);
}

void MonoVoice::render (double* out, int numFrames) noexcept
{
    for (std::size_t i = 0; i < static_cast<std::size_t> (numFrames); ++i)
    {
        pitchCv_[i] = pitch_.next() + bend_.next() + tune_.next();
        gainCv_[i]  = contour_.next();
    }

    // The oscillator runs even while the gate is closed, as in the hardware:
    // each note picks up the waveform wherever its phase happens to be.
    const std::array<const double*, VcoModule::numInputs> vcoIn { pitchCv_.data() };
    const std::array<double*, VcoModule::numOutputs> vcoOut { audio_.data(), nullptr, nullptr, nullptr, nullptr };
    vco_.process ({ vcoIn, vcoOut, numFrames });

    const std::array<const double*, VcaModule::numInputs> vcaIn { audio_.data(), gainCv_.data() };
    const std::array<double*, VcaModule::numOutputs> vcaOut { out };
    vca_.process ({ vcaIn, vcaOut, numFrames });
}

} // namespace mm
