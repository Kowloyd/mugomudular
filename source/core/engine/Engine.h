#pragma once

#include "dsp/PeakLimiter.h"
#include "dsp/Smoother.h"
#include "effects/EffectsRack.h"
#include "engine/Controllers.h"
#include "engine/KeyEngines.h"
#include "engine/Voice.h"
#include "midi/NoteEvent.h"
#include "params/MacroMap.h"
#include "params/Parameters.h"
#include "base/Handover.h"
#include "sequencer/Arpeggiator.h"
#include "sequencer/Sequencer.h"
#include "sequencer/Timeline.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace mm
{

/** The complete instrument, independent of JUCE, any plugin format and any GUI.

    Threading: prepare() and reset() must not overlap process(). parameters() may be
    written from any thread at any time. The status getters may be read from any thread.
    The patch functions are for control threads: they allocate and lock among themselves,
    and never make the audio thread wait. */
class Engine
{
public:
    Engine();
    ~Engine();
    Engine (const Engine&) = delete;
    Engine& operator= (const Engine&) = delete;

    /** Allocation is allowed here and nowhere later. */
    void prepare (double sampleRate);
    void reset() noexcept;

    /** Renders one host block, overwriting `outputs`. Events must be sorted by offset;
        each takes effect at its exact sample. One channel receives the sum of both sides;
        channels beyond two repeat them. Instantiated for float and double. */
    template <typename Sample>
    void process (Sample* const* outputs, int numChannels, int numFrames, std::span<const NoteEvent> events) noexcept
    {
        process (static_cast<const Sample* const*> (nullptr), 0, outputs, numChannels, numFrames, events);
    }

    /** As above, with audio for the mixer's external input. Channels are averaged to mono.
        Inputs may share memory with the outputs. */
    template <typename Sample>
    void process (const Sample* const* inputs, int numInputs, Sample* const* outputs, int numChannels, int numFrames,
                  std::span<const NoteEvent> events) noexcept;

    /** Audio thread, before each process(): what the host says about the song. */
    void setTransport (const Transport& transport) noexcept { transport_ = transport; }

    /** Control threads: the patterns of the sequencer. */
    void setSequence (const Sequence&);
    [[nodiscard]] Sequence sequence() const;

    /** Control threads: what the macros move. */
    void setMacros (const MacroMap&);
    [[nodiscard]] MacroMap macros() const;

    /** Audio thread, after process(): the notes that the sequencer and the arpeggiator played in that block. */
    [[nodiscard]] std::span<const NoteEvent> playedNotes() const noexcept { return { played_.data(), numPlayed_ }; }

    /** Any thread: the step now playing as pattern * 64 + step, or -1. */
    [[nodiscard]] int sequencerPosition() const noexcept { return sequencerPosition_.load (std::memory_order_relaxed); }

    [[nodiscard]] ParameterStore& parameters() noexcept { return parameters_; }
    [[nodiscard]] const ParameterStore& parameters() const noexcept { return parameters_; }

    /** Replaces the patch. Returns what is wrong with it, in which case nothing changes.
        Sounding notes carry on; a change of structure is hidden in a dip of a few milliseconds. */
    std::vector<std::string> setPatch (const Patch&);
    [[nodiscard]] Patch patch() const;

    /** Smooth, and much cheaper than setPatch(). Both return false if there is no such thing. */
    bool setCableGain (const Jack& from, const Jack& to, float gain);
    bool setModuleValue (std::string_view module, std::size_t parameter, float value);

    /** Cables that carry the one-sample delay of a feedback loop. */
    [[nodiscard]] std::vector<Cable> delayedCables() const;

    /** Frees patches that the audio thread has finished with. Also done by setPatch(). */
    void collectGarbage();

    /** Highest absolute output level since the previous call. */
    [[nodiscard]] float takePeak() noexcept { return peak_.exchange (0.0f, std::memory_order_relaxed); }
    /** The limiter's lowest gain since the previous call; 1 if it had nothing to do. */
    [[nodiscard]] float takeLimiterGain() noexcept { return limiterGain_.exchange (1.0f, std::memory_order_relaxed); }
    [[nodiscard]] bool isGateOpen() const noexcept { return gateOpen_.load (std::memory_order_relaxed); }

    /** One bit per sounding voice. */
    [[nodiscard]] std::uint32_t activeVoices() const noexcept { return active_.load (std::memory_order_relaxed); }

    /** Times a non-finite sample was caught and the voice restarted. Should stay 0. */
    [[nodiscard]] std::uint32_t faultCount() const noexcept { return faults_.load (std::memory_order_relaxed); }

private:
    void readClock() noexcept;
    void readParameters() noexcept;
    void applyParameters() noexcept;
    void receive (const NoteEvent&) noexcept;
    void playKeys (const NoteEvent&) noexcept;
    void handle (const NoteEvent&, std::uint64_t now) noexcept;
    void runSequencers() noexcept;
    void adoptPendingProgram() noexcept;
    void deleteRetired();
    [[nodiscard]] bool isAnyVoiceActive() const noexcept;

    using Buffer = std::array<double, static_cast<std::size_t> (kMaxModuleFrames)>;

    ParameterStore parameters_;
    std::array<float, kNumParams> knobs_ {};   ///< parameter values as last read
    std::array<float, kNumParams> applied_ {}; ///< values the voices are set to: the knobs, moved by the macros
    bool applyAll_ = true;

    // Control side, guarded by the mutex. The audio thread never takes it.
    mutable std::mutex controlMutex_;
    Patch patch_;
    Sequence sequence_;
    MacroMap macros_;
    PatchProgram* latest_ = nullptr; ///< newest program built; owned by whichever side holds it
    double sampleRate_    = 0.0;

    // Hand-over between the two sides.
    std::atomic<PatchProgram*> pending_ { nullptr };
    std::atomic<PatchProgram*> retired_ { nullptr }; ///< linked through PatchProgram::nextRetired
    std::atomic<std::uint32_t> revision_ { 0 };      ///< counts setModuleValue() calls

    // Audio side.
    PatchProgram* program_ = nullptr;
    std::uint32_t appliedRevision_ = 0;
    ModuleContext context_;
    Transport transport_;
    Timeline timeline_;
    Sequencer sequencer_;
    Arpeggiator arpeggiator_;

    /** Notes on their way from the arpeggiator to the sequencer or the voices, and from there on. */
    struct ArpeggiatorSink final : NoteSink
    {
        explicit ArpeggiatorSink (Engine& e) : engine (e) {}
        void play (const NoteEvent&) noexcept override;
        Engine& engine;
    } arpeggiatorSink_ { *this };

    struct SequencerSink final : NoteSink
    {
        explicit SequencerSink (Engine& e) : engine (e) {}
        void play (const NoteEvent&) noexcept override;
        Engine& engine;
    } sequencerSink_ { *this };

    static constexpr std::size_t kMaxPlayed = 1024;
    std::array<NoteEvent, kMaxPlayed> played_ {};
    std::size_t numPlayed_ = 0;
    int blockPosition_ = 0;
    std::atomic<int> sequencerPosition_ { -1 };

    Handover<Sequence> sequenceHandover_;
    Handover<Sequence>::Holder* sequenceInUse_ = new Handover<Sequence>::Holder {};
    Handover<MacroMap> macroHandover_;
    Handover<MacroMap>::Holder* macrosInUse_ = new Handover<MacroMap>::Holder {};
    double dip_ = 1.0, dipStep_ = 0.01; ///< gain that hides a change of structure

    std::array<Voice, kMaxVoices> voices_;
    Controllers controllers_;
    MonoEngine mono_;
    PolyEngine poly_;
    bool isPoly_ = false;
    std::uint64_t clock_ = 0; ///< samples since reset

    EffectsRack effects_; ///< its tails outlive the voices and a change of patch
    Smoother masterGain_;
    PeakLimiter limiter_;
    bool limits_ = true;
    Buffer left_ {}, right_ {}, external_ {};
    std::atomic<float> peak_ { 0.0f };
    std::atomic<float> limiterGain_ { 1.0f };
    std::atomic<bool> gateOpen_ { false };
    std::atomic<std::uint32_t> active_ { 0 };
    std::atomic<std::uint32_t> faults_ { 0 };
};

} // namespace mm
