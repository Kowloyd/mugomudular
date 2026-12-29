#include "graph/PatchProgram.h"

#include "base/Random.h"

#include <algorithm>
#include <functional>

namespace mm
{

namespace
{
    constexpr std::size_t kFrames = static_cast<std::size_t> (kMaxModuleFrames);

    /** Longer than any control needs to fade to exactly zero. */
    constexpr double kStopAfterSeconds = 0.15;

    std::uint64_t seedFor (std::size_t voice, std::uint64_t component) noexcept
    {
        return Random (component + 0x10000 * voice).next();
    }

    std::uint64_t hash (std::string_view text) noexcept
    {
        std::uint64_t h = 0xcbf29ce484222325ull;
        for (const auto c : text)
            h = (h ^ static_cast<unsigned char> (c)) * 0x100000001b3ull;
        return h;
    }

    std::shared_ptr<NodeState> makeNode (std::string_view id, const ModuleType& type, const RackModule* rack, double sampleRate)
    {
        auto state  = std::make_shared<NodeState>();
        state->id   = id;
        state->type = &type;
        state->rack = rack;
        for (std::size_t v = 0; v < kNumInstances; ++v)
        {
            state->modules[v] = type.create (seedFor (v, rack != nullptr ? rack->seed : hash (id)));
            state->modules[v]->prepare (sampleRate);
        }
        return state;
    }
}

PatchProgram::PatchProgram (const Patch& patch, const PatchProgram* previous, double sampleRate)
    : stopAfter_ (static_cast<int> (kStopAfterSeconds * sampleRate))
{
    const auto addNode = [&] (std::string_view id, const ModuleType& type, const RackModule* rack)
    {
        std::shared_ptr<NodeState> state;
        if (previous != nullptr)
            for (const auto& old : previous->states_)
                if (old->id == id && old->type == &type)
                    state = old;
        if (state == nullptr)
            state = makeNode (id, type, rack, sampleRate);

        Node node;
        node.state       = state.get();
        node.firstOutput = outputUsed_.size();
        node.numOutputs  = type.info->outputs.size();
        node.firstInput  = inputs_.size();
        node.numInputs   = type.info->inputs.size();
        node.bypassed    = patch.isBypassed (id);
        node.controls.fill (-1);
        outputUsed_.resize (outputUsed_.size() + node.numOutputs, 0);
        inputs_.resize (inputs_.size() + node.numInputs);
        nodes_.push_back (node);
        states_.push_back (std::move (state));
    };

    for (const auto& rack : rackModules())
        addNode (rack.id, *rack.type, &rack);

    for (const auto& m : patch.modules)
    {
        const auto& type = *findModuleType (m.type);
        addNode (m.id, type, nullptr);
        for (std::size_t i = 0; i < type.parameters.size(); ++i)
        {
            states_.back()->values[i].store (m.values[i], std::memory_order_relaxed);
            nodes_.back().controls[i] = m.controls[i];
        }
        nodes_.back().sharedByPatch = m.shared;
    }

    for (const auto& cable : patch.cables)
    {
        std::shared_ptr<CableState> state;
        if (previous != nullptr)
            for (std::size_t i = 0; i < previous->cables_.size(); ++i)
                if (previous->cables_[i].joins (cable.from, cable.to))
                    state = previous->cableStates_[i];
        const bool isNew = state == nullptr;
        if (isNew)
            state = std::make_shared<CableState>();
        state->gain.store (cable.gain, std::memory_order_relaxed);
        if (isNew)
            for (auto& s : state->smoothed)
            {
                s.prepare (sampleRate, 0.005);
                s.snapTo (static_cast<double> (cable.gain));
            }
        cables_.push_back (cable);
        cableStates_.push_back (std::move (state));
    }

    const auto indexOfNode = [&] (const std::string& id)
    {
        return static_cast<std::size_t> (std::find_if (states_.begin(), states_.end(), [&] (const auto& s) { return s->id == id; }) - states_.begin());
    };

    // Links are stored input by input, in cable order.
    for (std::size_t n = 0; n < nodes_.size(); ++n)
        for (std::size_t port = 0; port < nodes_[n].numInputs; ++port)
        {
            auto& input = inputs_[nodes_[n].firstInput + port];
            input.first = links_.size();
            const auto& info = nodes_[n].state->type->info->inputs[port];
            for (std::size_t c = 0; c < cables_.size(); ++c)
            {
                if (cables_[c].to.module != states_[n]->id || cables_[c].to.port != info.id)
                    continue;
                Link link;
                link.node        = indexOfNode (cables_[c].from.module);
                const auto from  = *findOutput (*nodes_[link.node].state->type, cables_[c].from.port);
                link.output      = nodes_[link.node].firstOutput + from;
                link.cable       = cableStates_[c].get();
                link.toTrigger   = info.type == SignalType::trigger;
                link.fromTrigger = nodes_[link.node].state->type->info->outputs[from].type == SignalType::trigger;
                outputUsed_[link.output] = 1;

                // A module that serves both sides hears, on the shared side, the controls in place of the keyboard.
                link.sharedNode   = link.node;
                link.sharedOutput = link.output;
                if (nodes_[n].state->type->servesBoth && cables_[c].from.module == "keyboard")
                    if (const auto common = findOutput (ControlsModule::type(), cables_[c].from.port))
                    {
                        link.sharedNode   = indexOfNode ("controls");
                        link.sharedOutput = nodes_[link.sharedNode].firstOutput + *common;
                        outputUsed_[link.sharedOutput] = 1;
                    }
                links_.push_back (link);
            }
            input.count = links_.size() - input.first;
        }

    buildSchedule();

    for (auto& needed : needed_)
        needed.assign (nodes_.size(), 0);
    shared_.assign (nodes_.size(), 0);
    sharedBefore_.assign (outputUsed_.size(), 0.0);
    for (std::size_t v = 0; v < kNumInstances; ++v)
    {
        auto& m = memory_[v];
        m.buffers.assign (outputUsed_.size() * kFrames, 0.0);
        m.mixes.assign (inputs_.size() * kFrames, 0.0);
        m.previous.assign (outputUsed_.size(), 0.0);
        m.lastInput.assign (links_.size(), 0.0);
        m.running.assign (nodes_.size(), 0);
        m.unneededFor.assign (nodes_.size(), 0);
        if (v == kSharedInstance)
            break;
        keyboards_[v] = static_cast<KeyboardModule*> (states_[indexOfNode ("keyboard")]->modules[v].get());
        externals_[v] = static_cast<ExternalModule*> (states_[indexOfNode ("external")]->modules[v].get());
    }
    outputNode_ = indexOfNode ("output");
    sequencer_  = static_cast<SequencerModule*> (states_[indexOfNode ("sequencer")]->modules[kSharedInstance].get());
    controls_   = static_cast<ControlsModule*> (states_[indexOfNode ("controls")]->modules[kSharedInstance].get());
}

/** Groups the modules into loops (strongly connected components, after Tarjan) and puts the groups
    into dependency order. Modules within a loop are ordered so that few cables lead backwards, by the greedy
    method of Eades, Lin and Smyth: sources first, sinks last, and otherwise the module that sends more than
    it receives, or the first in the cabinet. The cables that still lead back get the one-sample delay. */
void PatchProgram::buildSchedule()
{
    const auto count = nodes_.size();

    const auto eachSource = [&] (std::size_t node, const auto& visit)
    {
        for (std::size_t i = 0; i < nodes_[node].numInputs; ++i)
        {
            const auto& input = inputs_[nodes_[node].firstInput + i];
            for (auto l = input.first; l < input.first + input.count; ++l)
                visit (links_[l]);
        }
    };

    // Following cables backwards, Tarjan's algorithm completes sources first, which is the order needed.
    std::vector<int> index (count, -1), low (count, 0);
    std::vector<char> onStack (count, 0);
    std::vector<std::size_t> stack;
    std::vector<std::vector<std::size_t>> components;
    int counter = 0;

    std::function<void (std::size_t)> connect = [&] (std::size_t n)
    {
        index[n] = low[n] = counter++;
        stack.push_back (n);
        onStack[n] = 1;
        eachSource (n, [&] (Link& link)
        {
            if (index[link.node] < 0)
            {
                connect (link.node);
                low[n] = std::min (low[n], low[link.node]);
            }
            else if (onStack[link.node])
            {
                low[n] = std::min (low[n], index[link.node]);
            }
        });
        if (low[n] == index[n])
        {
            auto& component = components.emplace_back();
            std::size_t member;
            do
            {
                member = stack.back();
                stack.pop_back();
                onStack[member] = 0;
                component.push_back (member);
            } while (member != n);
        }
    };
    for (std::size_t n = 0; n < count; ++n)
        if (index[n] < 0)
            connect (n);

    for (auto& component : components)
    {
        std::sort (component.begin(), component.end());
        std::vector<char> left (count, 0);
        for (const auto n : component)
            left[n] = 1;

        std::vector<std::size_t> head, tail; // the tail is built backwards
        while (head.size() + tail.size() < component.size())
        {
            std::vector<int> in (count, 0), out (count, 0);
            for (const auto n : component)
                if (left[n])
                    eachSource (n, [&] (Link& link)
                    {
                        if (left[link.node] && link.node != n)
                        {
                            ++in[n];
                            ++out[link.node];
                        }
                    });

            auto chosen = count;
            bool isSink = false;
            for (const auto n : component)
            {
                if (! left[n])
                    continue;
                if (in[n] == 0 || out[n] == 0)
                {
                    chosen = n;
                    isSink = in[n] != 0;
                    break;
                }
                if (chosen == count || out[n] - in[n] > out[chosen] - in[chosen])
                    chosen = n;
            }
            (isSink ? tail : head).push_back (chosen);
            left[chosen] = 0;
        }
        head.insert (head.end(), tail.rbegin(), tail.rend());

        std::vector<std::size_t> position (count, count);
        for (std::size_t i = 0; i < head.size(); ++i)
            position[head[i]] = i;
        bool loops = false;
        for (const auto n : component)
            eachSource (n, [&] (Link& link)
            {
                if (position[link.node] < count && position[link.node] >= position[n])
                    link.delayed = loops = true;
            });

        groups_.push_back ({ order_.size(), component.size(), loops });
        order_.insert (order_.end(), head.begin(), head.end());
    }

    // Modules without inputs may run first, and the controls must: shared listeners hear them through
    // cables that name the keyboard, which the order above knows nothing about.
    std::stable_partition (groups_.begin(), groups_.end(), [this] (const Group& g) { return g.count == 1 && nodes_[order_[g.first]].numInputs == 0; });

    for (std::size_t n = 0; n < count; ++n)
        for (std::size_t i = 0; i < nodes_[n].numInputs; ++i)
        {
            const auto& input = inputs_[nodes_[n].firstInput + i];
            for (auto l = input.first; l < input.first + input.count; ++l)
                if (links_[l].delayed)
                    for (std::size_t c = 0; c < cables_.size(); ++c)
                        if (cableStates_[c].get() == links_[l].cable)
                            delayedCables_.push_back (cables_[c]);
        }
}

NodeState* PatchProgram::findNode (std::string_view id) const noexcept
{
    for (const auto& s : states_)
        if (s->id == id)
            return s.get();
    return nullptr;
}

CableState* PatchProgram::findCable (const Jack& from, const Jack& to) const noexcept
{
    for (std::size_t i = 0; i < cables_.size(); ++i)
        if (cables_[i].joins (from, to))
            return cableStates_[i].get();
    return nullptr;
}

void PatchProgram::apply (const std::array<float, kNumParams>& host, const ModuleContext& context) noexcept
{
    for (auto& node : nodes_)
    {
        auto& state       = *node.state;
        const auto params = state.type->parameters;
        std::array<float, kMaxModuleParams> values {};

        for (std::size_t i = 0; i < params.size(); ++i)
        {
            if (state.rack != nullptr)
            {
                const auto id = rackParameter (*state.rack, i);
                values[i]     = id ? host[indexOf (*id)] : specOf (params[i]).def;
            }
            else if (node.controls[i] >= 0)
            {
                const auto& control = host[indexOf (controlParam (static_cast<std::size_t> (node.controls[i])))];
                values[i] = fromNormalised (specOf (params[i]), control / 100.0f);
            }
            else
            {
                values[i] = state.values[i].load (std::memory_order_relaxed);
            }
        }

        if (state.wasApplied && state.appliedContext == context && values == state.applied)
            continue;

        for (auto& module : state.modules)
            module->apply (std::span<const float> (values.data(), params.size()), context);
        state.applied        = values;
        state.appliedContext = context;
        state.wasApplied     = true;
    }

    for (std::size_t n = 0; n < nodes_.size(); ++n)
        shared_[n] = nodes_[n].sharedByPatch || nodes_[n].state->modules[0]->isShared();
    findNeeded();
}

bool PatchProgram::isInputActive (const Node& node, std::size_t input) const noexcept
{
    return node.bypassed ? input == 0 : node.state->modules[0]->isInputActive (input);
}

/** Does this module exist on the given side? */
bool PatchProgram::canServe (std::size_t node, bool toShared) const noexcept
{
    return toShared ? shared_[node] || nodes_[node].state->type->servesBoth : ! shared_[node];
}

/** Can this cable carry anything to a module on the given side, at the present settings? */
bool PatchProgram::isLive (const Node& node, std::size_t input, const Link& link, bool forShared) const noexcept
{
    const auto source = forShared ? link.sharedNode : link.node;
    if (! isInputActive (node, input) || (forShared && ! canServe (source, true)))
        return false;
    const auto& sender = nodes_[source];
    const auto output  = (forShared ? link.sharedOutput : link.output) - sender.firstOutput;
    return sender.bypassed ? output == 0 : sender.state->modules[0]->isOutputActive (output);
}

/** Works backwards from the output: a module is needed if it feeds an input in use of a needed module. */
void PatchProgram::findNeeded() noexcept
{
    for (auto& needed : needed_)
        std::fill (needed.begin(), needed.end(), char { 0 });
    needed_[0][outputNode_] = 1;
    needed_[0][0]           = 1; // the keyboard keeps track of glide and gate

    // Against the running order one pass settles everything outside loops; loops need a few more.
    for (bool changed = true; changed;)
    {
        changed = false;
        for (auto it = order_.rbegin(); it != order_.rend(); ++it)
            for (const auto side : { std::size_t { 0 }, std::size_t { 1 } })
            {
                if (! needed_[side][*it])
                    continue;
                const auto& node = nodes_[*it];
                for (std::size_t i = 0; i < node.numInputs; ++i)
                {
                    const auto& input = inputs_[node.firstInput + i];
                    for (auto l = input.first; l < input.first + input.count; ++l)
                    {
                        if (! isLive (node, i, links_[l], side == 1))
                            continue;
                        const auto source     = side == 1 ? links_[l].sharedNode : links_[l].node;
                        auto& needed          = needed_[side == 1 || shared_[source] ? 1 : 0][source];
                        changed               = changed || ! needed;
                        needed                = 1;
                    }
                }
            }
    }
}

void PatchProgram::takeOver (std::size_t instance, const PatchProgram& old, std::uint64_t now) noexcept
{
    auto& m = memory_[instance];
    std::fill (m.lastInput.begin(), m.lastInput.end(), 1.0); // a signal that is already high is not an edge
    for (std::size_t n = 0; n < nodes_.size(); ++n)
        for (std::size_t o = 0; o < old.nodes_.size(); ++o)
            if (nodes_[n].state == old.nodes_[o].state)
            {
                m.running[n]     = old.memory_[instance].running[o];
                m.unneededFor[n] = old.memory_[instance].unneededFor[o];
                for (std::size_t k = 0; k < nodes_[n].numOutputs; ++k)
                    m.previous[nodes_[n].firstOutput + k] = old.memory_[instance].previous[old.nodes_[o].firstOutput + k];
            }
    if (instance == kSharedInstance)
        sharedBefore_ = m.previous;
    wakeNeeded (instance, now);
}

void PatchProgram::wake (std::size_t instance, std::uint64_t now) noexcept
{
    auto& m            = memory_[instance];
    const auto& needed = needed_[instance == kSharedInstance ? 1 : 0];
    std::fill (m.previous.begin(), m.previous.end(), 0.0);
    std::fill (m.lastInput.begin(), m.lastInput.end(), 0.0);
    std::fill (m.unneededFor.begin(), m.unneededFor.end(), 0);
    if (instance == kSharedInstance)
        std::fill (sharedBefore_.begin(), sharedBefore_.end(), 0.0);
    for (std::size_t n = 0; n < nodes_.size(); ++n)
    {
        m.running[n] = needed[n];
        if (needed[n])
            nodes_[n].state->modules[instance]->wake (now);
    }
    for (const auto& cable : cableStates_)
        cable->smoothed[instance].snapTo (static_cast<double> (cable->gain.load (std::memory_order_relaxed)));
}

void PatchProgram::wakeNeeded (std::size_t instance, std::uint64_t now) noexcept
{
    auto& m            = memory_[instance];
    const auto& needed = needed_[instance == kSharedInstance ? 1 : 0];
    for (std::size_t n = 0; n < nodes_.size(); ++n)
        if (needed[n])
        {
            m.unneededFor[n] = 0;
            if (! m.running[n])
            {
                m.running[n] = 1;
                nodes_[n].state->modules[instance]->wake (now);
                nodes_[n].state->modules[instance]->joinLate();
            }
        }
}

const double* PatchProgram::gather (std::size_t voice, std::size_t inputIndex, std::size_t at, std::size_t frames, bool sampleWise) noexcept
{
    auto& m           = memory_[voice];
    const auto& input = inputs_[inputIndex];
    auto* const mix   = m.mixes.data() + inputIndex * kFrames + at;
    const bool isShared = voice == kSharedInstance;
    bool mixed          = false;

    // Where each cable's signal is, or null if it carries none at the moment.
    const auto sourceOf = [&] (const Link& link) -> const double*
    {
        if (link.delayed && ! sampleWise)
            return nullptr;
        if (isShared)
        {
            if (! canServe (link.sharedNode, true) || ! m.running[link.sharedNode])
                return nullptr;
            return link.delayed ? &m.previous[link.sharedOutput] : m.buffers.data() + link.sharedOutput * kFrames + at;
        }
        if (! shared_[link.node])
        {
            if (! m.running[link.node])
                return nullptr;
            return link.delayed ? &m.previous[link.output] : m.buffers.data() + link.output * kFrames + at;
        }

        const auto& common = memory_[kSharedInstance];
        if (! common.running[link.node])
            return nullptr;
        const auto* const buffer = common.buffers.data() + link.output * kFrames;
        if (! sharedStandsStill_)
            return buffer + sharedAt_ + at;
        std::fill_n (standStill_.begin(), frames, link.fromTrigger ? 0.0 : sharedAt_ > 0 ? buffer[sharedAt_ - 1] : sharedBefore_[link.output]);
        return standStill_.data();
    };

    // Most cables of the cabinet are silent, so this question is asked far more often than any other.
    const auto sounds = [&] (const Link& link)
    {
        if (link.delayed && ! sampleWise)
            return false;
        if (isShared)
            return canServe (link.sharedNode, true) && m.running[link.sharedNode] != 0;
        return (shared_[link.node] != 0 ? memory_[kSharedInstance] : m).running[link.node] != 0;
    };
    const auto end = input.first + input.count;
    auto first     = input.first;
    while (first < end && ! sounds (links_[first]))
        ++first;
    if (first == end)
        return nullptr;
    auto second = first + 1;
    while (second < end && ! sounds (links_[second]))
        ++second;
    const bool isSingle = second == end;

    for (auto l = first; l < end; ++l)
    {
        const auto& link         = links_[l];
        const auto* const source = sourceOf (link);
        if (source == nullptr)
            continue;

        auto& gain = link.cable->smoothed[voice];
        gain.setTarget (static_cast<double> (link.cable->gain.load (std::memory_order_relaxed)));

        // The usual case, a single plain cable, costs nothing.
        if (isSingle && source != standStill_.data() && gain.isSettled() && gain.value() == 1.0 && link.toTrigger == link.fromTrigger)
            return source;

        if (! mixed)
            std::fill_n (mix, frames, 0.0);
        mixed = true;

        if (link.toTrigger && link.fromTrigger)
        {
            // The value of a trigger says when it happened, so a gain can only pass or block it.
            const bool passes = gain.target() != 0.0;
            for (std::size_t i = 0; i < frames; ++i)
                mix[i] = std::max (mix[i], passes ? source[i] : 0.0);
        }
        else if (link.toTrigger)
        {
            // Any other signal triggers when it rises through one half.
            for (std::size_t i = 0; i < frames; ++i)
            {
                const auto now = gain.next() * source[i];
                if (now >= 0.5 && m.lastInput[l] < 0.5)
                    mix[i] = 1.0;
                m.lastInput[l] = now;
            }
        }
        else if (gain.isSettled())
        {
            const auto g = gain.value();
            for (std::size_t i = 0; i < frames; ++i)
                mix[i] += g * source[i];
        }
        else
        {
            for (std::size_t i = 0; i < frames; ++i)
                mix[i] += gain.next() * source[i];
        }
    }
    return mixed ? mix : nullptr;
}

void PatchProgram::renderNode (std::size_t voice, std::size_t index, std::size_t at, std::size_t frames, bool sampleWise) noexcept
{
    auto& m    = memory_[voice];
    auto& node = nodes_[index];
    if (! m.running[index])
        return;

    if (! needed_[voice == kSharedInstance ? 1 : 0][index])
    {
        m.unneededFor[index] += static_cast<int> (frames);
        if (m.unneededFor[index] > stopAfter_)
        {
            m.running[index] = 0;
            return;
        }
    }

    std::array<const double*, kMaxPorts> in {};
    std::array<double*, kMaxPorts> out {};
    for (std::size_t i = 0; i < node.numInputs; ++i)
        in[i] = gather (voice, node.firstInput + i, at, frames, sampleWise);
    for (std::size_t o = 0; o < node.numOutputs; ++o)
        if (outputUsed_[node.firstOutput + o])
            out[o] = m.buffers.data() + (node.firstOutput + o) * kFrames + at;

    if (node.bypassed)
    {
        for (std::size_t o = 0; o < node.numOutputs; ++o)
            if (out[o] != nullptr)
            {
                if (o == 0 && in[0] != nullptr)
                    std::copy_n (in[0], frames, out[o]);
                else
                    std::fill_n (out[o], frames, 0.0);
            }
    }
    else
    {
        node.state->modules[voice]->process ({ std::span<const double* const> (in.data(), node.numInputs),
                                               std::span<double* const> (out.data(), node.numOutputs), static_cast<int> (frames) });
    }

    for (std::size_t o = 0; o < node.numOutputs; ++o)
        if (out[o] != nullptr)
            m.previous[node.firstOutput + o] = out[o][frames - 1];
}

bool PatchProgram::loopIsClosed (const Group& group, std::size_t instance) const noexcept
{
    const bool isShared = instance == kSharedInstance;
    for (auto k = group.first; k < group.first + group.count; ++k)
    {
        const auto& node = nodes_[order_[k]];
        if (! memory_[instance].running[order_[k]])
            continue;
        for (std::size_t i = 0; i < node.numInputs; ++i)
        {
            const auto& input = inputs_[node.firstInput + i];
            for (auto l = input.first; l < input.first + input.count; ++l)
                if (links_[l].delayed && canServe (isShared ? links_[l].sharedNode : links_[l].node, isShared) && isLive (node, i, links_[l], isShared))
                    return true;
        }
    }
    return false;
}

void PatchProgram::run (std::size_t instance, std::size_t frames) noexcept
{
    for (const auto& group : groups_)
    {
        if (group.loops && loopIsClosed (group, instance))
        {
            for (std::size_t i = 0; i < frames; ++i)
                for (auto k = group.first; k < group.first + group.count; ++k)
                    renderNode (instance, order_[k], i, 1, true);
        }
        else
        {
            for (auto k = group.first; k < group.first + group.count; ++k)
                renderNode (instance, order_[k], 0, frames, false);
        }
    }
}

void PatchProgram::followSong (double beat) noexcept
{
    for (std::size_t n = 0; n < nodes_.size(); ++n)
        if (memory_[kSharedInstance].running[n])
            nodes_[n].state->modules[kSharedInstance]->followSong (beat);
}

void PatchProgram::renderShared (int numFrames) noexcept
{
    run (kSharedInstance, static_cast<std::size_t> (numFrames));
}

void PatchProgram::finishShared() noexcept
{
    sharedBefore_ = memory_[kSharedInstance].previous; // same size, so nothing is allocated
}

void PatchProgram::render (std::size_t voice, const double* external, int at, int numFrames) noexcept
{
    externals_[voice]->setSource (external);
    sharedAt_ = static_cast<std::size_t> (at);
    run (voice, static_cast<std::size_t> (numFrames));
}

void PatchProgram::renderAhead (std::size_t voice, int at, int numFrames) noexcept
{
    sharedStandsStill_ = true;
    render (voice, nullptr, at, numFrames);
    sharedStandsStill_ = false;
}

const double* PatchProgram::output (std::size_t voice, OutputModule::Input port, int numFrames) noexcept
{
    return gather (voice, nodes_[outputNode_].firstInput + port, 0, static_cast<std::size_t> (numFrames), false);
}

} // namespace mm
