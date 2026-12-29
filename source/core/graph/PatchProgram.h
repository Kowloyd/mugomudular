#pragma once

#include "dsp/Smoother.h"
#include "graph/Patch.h"
#include "modules/KeyboardModule.h"
#include "modules/UtilityModules.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace mm
{

inline constexpr std::size_t kMaxVoices = 16;

/** Modules exist once per voice, and once more for the time that they are shared by all voices. */
inline constexpr std::size_t kSharedInstance = kMaxVoices;
inline constexpr std::size_t kNumInstances   = kMaxVoices + 1;

/** One node's modules in all instances, and its settings. Shared between the successive programs
    in which the node exists, so an edited patch keeps playing where it was. */
struct NodeState
{
    std::string id;
    const ModuleType* type = nullptr;
    const RackModule* rack = nullptr; ///< null for added modules
    std::array<std::unique_ptr<Module>, kNumInstances> modules;

    /** Added modules only: written by the control thread, read by the audio thread. */
    std::array<std::atomic<float>, kMaxModuleParams> values {};

    // Audio thread only: what the modules are set to.
    std::array<float, kMaxModuleParams> applied {};
    ModuleContext appliedContext;
    bool wasApplied = false;
};

/** Gain of one cable, shared in the same way. */
struct CableState
{
    std::atomic<float> gain { 1.0f };
    std::array<Smoother, kNumInstances> smoothed;
};

/** A patch made ready for the audio thread. Its structure never changes; building it allocates and
    runs on a control thread, while everything marked noexcept is safe for the audio thread.

    Modules that do not feed back run in dependency order, a block at a time. Modules in a loop form a
    group, in which one cable per loop reads the previous sample, and which runs one sample at a time,
    but only while the delayed cables feed inputs that are actually in use.

    Shared modules, such as free-running LFOs, are computed once, before the voices, and the voices read
    their buffers. They hear only each other: a signal that differs between voices has no meaning for them. */
class PatchProgram
{
public:
    /** @param patch     must be valid
        @param previous  program whose modules are taken over where the patch still has them, or null */
    PatchProgram (const Patch& patch, const PatchProgram* previous, double sampleRate);

    /** Host parameter values in, module settings out. Only what has changed is applied. */
    void apply (const std::array<float, kNumParams>&, const ModuleContext&) noexcept;

    /** Continues the voice from the program it was playing until now. */
    void takeOver (std::size_t instance, const PatchProgram& previous, std::uint64_t now) noexcept;

    /** Starts every module of an idle voice. */
    void wake (std::size_t instance, std::uint64_t now) noexcept;

    /** Starts modules that have become needed in a voice that is already sounding. */
    void wakeNeeded (std::size_t instance, std::uint64_t now) noexcept;

    /** Tells the shared modules where the song is. */
    void followSong (double beat) noexcept;

    /** Computes the shared modules for the frames that the voices will render next. */
    void renderShared (int numFrames) noexcept;

    /** To be called when all voices have rendered those frames. */
    void finishShared() noexcept;

    /** @param at  position within the frames of renderShared() */
    void render (std::size_t voice, const double* external, int at, int numFrames) noexcept;

    /** As render(), but with shared signals standing still at the value they have just before `at`. */
    void renderAhead (std::size_t voice, int at, int numFrames) noexcept;

    /** After render(): what arrives at the output module, or null if nothing is patched there. */
    const double* output (std::size_t voice, OutputModule::Input, int numFrames) noexcept;

    [[nodiscard]] SequencerModule& sequencer() const noexcept { return *sequencer_; }
    [[nodiscard]] ControlsModule& controls() const noexcept { return *controls_; }
    [[nodiscard]] KeyboardModule& keyboard (std::size_t voice) const noexcept { return *keyboards_[voice]; }

    /** Cables that carry the one-sample delay of a feedback loop. */
    [[nodiscard]] const std::vector<Cable>& delayedCables() const noexcept { return delayedCables_; }

    [[nodiscard]] NodeState* findNode (std::string_view id) const noexcept;
    [[nodiscard]] CableState* findCable (const Jack& from, const Jack& to) const noexcept;

    PatchProgram* nextRetired = nullptr; ///< used by the engine's list of replaced programs

private:
    struct Link
    {
        std::size_t node = 0, output = 0;   ///< source; output counts over the whole program
        CableState* cable = nullptr;
        std::size_t sharedNode = 0, sharedOutput = 0; ///< source as heard by a module that serves both sides
        bool toTrigger = false, fromTrigger = false, delayed = false;
    };

    struct Node
    {
        NodeState* state = nullptr;
        std::size_t firstOutput = 0, numOutputs = 0;
        std::size_t firstInput = 0, numInputs = 0; ///< inputs also count over the whole program
        std::array<int, kMaxModuleParams> controls {};
        bool bypassed = false, sharedByPatch = false;
    };

    struct InputLinks { std::size_t first = 0, count = 0; };
    struct Group { std::size_t first = 0, count = 0; bool loops = false; };

    /** Working memory of one voice, all allocated up front. */
    struct VoiceMemory
    {
        std::vector<double> buffers;     ///< outputs x frames
        std::vector<double> mixes;       ///< inputs x frames
        std::vector<double> previous;    ///< last sample of each output
        std::vector<double> lastInput;   ///< per link, for edge detection
        std::vector<char> running;
        std::vector<int> unneededFor;
    };

    void buildSchedule();
    void findNeeded() noexcept;
    [[nodiscard]] bool isInputActive (const Node&, std::size_t input) const noexcept;
    [[nodiscard]] bool canServe (std::size_t node, bool toShared) const noexcept;
    [[nodiscard]] bool isLive (const Node&, std::size_t input, const Link&, bool forShared) const noexcept;
    [[nodiscard]] bool loopIsClosed (const Group&, std::size_t instance) const noexcept;
    void run (std::size_t instance, std::size_t frames) noexcept;
    const double* gather (std::size_t voice, std::size_t input, std::size_t at, std::size_t frames, bool sampleWise) noexcept;
    void renderNode (std::size_t voice, std::size_t node, std::size_t at, std::size_t frames, bool sampleWise) noexcept;

    std::vector<std::shared_ptr<NodeState>> states_;
    std::vector<std::shared_ptr<CableState>> cableStates_;
    std::vector<Cable> cables_, delayedCables_;
    std::vector<Node> nodes_;
    std::vector<InputLinks> inputs_;
    std::vector<Link> links_;
    std::vector<std::size_t> order_;
    std::vector<Group> groups_;
    std::vector<char> outputUsed_, shared_;
    std::array<std::vector<char>, 2> needed_; ///< by voices, by shared modules
    std::vector<double> sharedBefore_;        ///< last sample of each shared output before the current frames
    std::array<VoiceMemory, kNumInstances> memory_;
    std::array<KeyboardModule*, kMaxVoices> keyboards_ {};
    std::array<ExternalModule*, kMaxVoices> externals_ {};
    ControlsModule* controls_ = nullptr;
    SequencerModule* sequencer_ = nullptr;
    std::size_t outputNode_ = 0, sharedAt_ = 0;
    bool sharedStandsStill_ = false;
    std::array<double, static_cast<std::size_t> (kMaxModuleFrames)> standStill_ {};
    int stopAfter_ = 0; ///< frames for which a module no longer needed keeps running, so that fades finish
};

} // namespace mm
