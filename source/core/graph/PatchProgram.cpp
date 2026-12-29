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
        for (std::size_t v = 0; v < kMaxVoices; ++v)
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
                links_.push_back (link);
            }
            input.count = links_.size() - input.first;
        }

    buildSchedule (patch);

    needed_.assign (nodes_.size(), 0);
    for (std::size_t v = 0; v < kMaxVoices; ++v)
    {
        auto& m = memory_[v];
        m.buffers.assign (outputUsed_.size() * kFrames, 0.0);
        m.mixes.assign (inputs_.size() * kFrames, 0.0);
        m.previous.assign (outputUsed_.size(), 0.0);
        m.lastInput.assign (links_.size(), 0.0);
        m.running.assign (nodes_.size(), 0);
        m.unneededFor.assign (nodes_.size(), 0);
        keyboards_[v] = static_cast<KeyboardModule*> (states_[indexOfNode ("keyboard")]->modules[v].get());
        externals_[v] = static_cast<ExternalModule*> (states_[indexOfNode ("external")]->modules[v].get());
    }
    outputNode_ = indexOfNode ("output");
}

/** Groups the modules into loops (strongly connected components, after Tarjan) and puts the groups
    into dependency order. Inside a loop, a depth-first search from its first module finds the cables
    that lead back; these get the one-sample delay, and what is left has an order. */
void PatchProgram::buildSchedule (const Patch&)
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

    std::vector<int> state (count, 0); // 0 new, 1 on the current path, 2 done
    for (auto& component : components)
    {
        std::sort (component.begin(), component.end());
        std::vector<char> inside (count, 0);
        for (const auto n : component)
            inside[n] = 1;

        bool loops = false;
        std::vector<std::size_t> finished;

        // Forwards this time, so that the loop opens where it returns to its first module.
        std::function<void (std::size_t)> walk = [&] (std::size_t n)
        {
            state[n] = 1;
            for (const auto target : component)
                eachSource (target, [&] (Link& link)
                {
                    if (link.node != n)
                        return;
                    if (state[target] == 1)
                        link.delayed = loops = true;
                    else if (state[target] == 0)
                        walk (target);
                });
            state[n] = 2;
            finished.push_back (n);
        };
        for (const auto n : component)
            if (state[n] == 0)
                walk (n);

        groups_.push_back ({ order_.size(), component.size(), loops });
        order_.insert (order_.end(), finished.rbegin(), finished.rend());
    }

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
                values[i]     = id ? host[indexOf (*id)] : specFor (params[i].spec).def;
            }
            else if (node.controls[i] >= 0)
            {
                const auto& control = host[indexOf (controlParam (static_cast<std::size_t> (node.controls[i])))];
                values[i] = fromNormalised (specFor (params[i].spec), control / 100.0f);
            }
            else
            {
                values[i] = state.values[i].load (std::memory_order_relaxed);
            }
        }

        const auto& old = state.appliedContext;
        const bool sameContext = old.character == context.character && old.jitter == context.jitter
                              && old.keyReset == context.keyReset && old.oversampling == context.oversampling;
        if (state.wasApplied && sameContext && values == state.applied)
            continue;

        for (auto& module : state.modules)
            module->apply (std::span<const float> (values.data(), params.size()), context);
        state.applied        = values;
        state.appliedContext = context;
        state.wasApplied     = true;
    }
    findNeeded();
}

bool PatchProgram::isInputActive (const Node& node, std::size_t input) const noexcept
{
    return node.bypassed ? input == 0 : node.state->modules[0]->isInputActive (input);
}

/** Works backwards from the output: a module is needed if it feeds an input in use of a needed module. */
void PatchProgram::findNeeded() noexcept
{
    std::fill (needed_.begin(), needed_.end(), char { 0 });
    needed_[outputNode_] = 1;
    needed_[0]           = 1; // the keyboard keeps track of glide and gate

    // Against the running order one pass settles everything outside loops; loops need a few more.
    for (bool changed = true; changed;)
    {
        changed = false;
        for (auto it = order_.rbegin(); it != order_.rend(); ++it)
        {
            if (! needed_[*it])
                continue;
            const auto& node = nodes_[*it];
            for (std::size_t i = 0; i < node.numInputs; ++i)
            {
                const auto& input = inputs_[node.firstInput + i];
                if (input.count == 0 || ! isInputActive (node, i))
                    continue;
                for (auto l = input.first; l < input.first + input.count; ++l)
                    if (! needed_[links_[l].node])
                        needed_[links_[l].node] = changed = true;
            }
        }
    }
}

void PatchProgram::takeOver (std::size_t voice, const PatchProgram& old, std::uint64_t now) noexcept
{
    auto& m = memory_[voice];
    std::fill (m.lastInput.begin(), m.lastInput.end(), 1.0); // a signal that is already high is not an edge
    for (std::size_t n = 0; n < nodes_.size(); ++n)
        for (std::size_t o = 0; o < old.nodes_.size(); ++o)
            if (nodes_[n].state == old.nodes_[o].state)
            {
                m.running[n]     = old.memory_[voice].running[o];
                m.unneededFor[n] = old.memory_[voice].unneededFor[o];
                for (std::size_t k = 0; k < nodes_[n].numOutputs; ++k)
                    m.previous[nodes_[n].firstOutput + k] = old.memory_[voice].previous[old.nodes_[o].firstOutput + k];
            }
    wakeNeeded (voice, now);
}

void PatchProgram::wake (std::size_t voice, std::uint64_t now) noexcept
{
    auto& m = memory_[voice];
    std::fill (m.previous.begin(), m.previous.end(), 0.0);
    std::fill (m.lastInput.begin(), m.lastInput.end(), 0.0);
    std::fill (m.unneededFor.begin(), m.unneededFor.end(), 0);
    for (std::size_t n = 0; n < nodes_.size(); ++n)
    {
        m.running[n] = needed_[n];
        if (needed_[n])
            nodes_[n].state->modules[voice]->wake (now);
    }
    for (const auto& cable : cableStates_)
        cable->smoothed[voice].snapTo (static_cast<double> (cable->gain.load (std::memory_order_relaxed)));
}

void PatchProgram::wakeNeeded (std::size_t voice, std::uint64_t now) noexcept
{
    auto& m = memory_[voice];
    for (std::size_t n = 0; n < nodes_.size(); ++n)
        if (needed_[n])
        {
            m.unneededFor[n] = 0;
            if (! m.running[n])
            {
                m.running[n] = 1;
                nodes_[n].state->modules[voice]->wake (now);
            }
        }
}

const double* PatchProgram::gather (std::size_t voice, std::size_t inputIndex, std::size_t at, std::size_t frames, bool sampleWise) noexcept
{
    auto& m           = memory_[voice];
    const auto& input = inputs_[inputIndex];
    auto* const mix   = m.mixes.data() + inputIndex * kFrames + at;
    bool mixed        = false;

    for (auto l = input.first; l < input.first + input.count; ++l)
    {
        const auto& link = links_[l];
        if (! m.running[link.node] || (link.delayed && ! sampleWise))
            continue;

        const auto* const source = link.delayed ? &m.previous[link.output] : m.buffers.data() + link.output * kFrames + at;
        auto& gain = link.cable->smoothed[voice];
        gain.setTarget (static_cast<double> (link.cable->gain.load (std::memory_order_relaxed)));

        // The usual case, a single plain cable, costs nothing.
        if (input.count == 1 && gain.isSettled() && gain.value() == 1.0 && link.toTrigger == link.fromTrigger)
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

    if (! needed_[index])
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

bool PatchProgram::loopIsClosed (const Group& group) const noexcept
{
    for (auto k = group.first; k < group.first + group.count; ++k)
    {
        const auto& node = nodes_[order_[k]];
        for (std::size_t i = 0; i < node.numInputs; ++i)
        {
            const auto& input = inputs_[node.firstInput + i];
            for (auto l = input.first; l < input.first + input.count; ++l)
                if (links_[l].delayed && isInputActive (node, i))
                    return true;
        }
    }
    return false;
}

void PatchProgram::render (std::size_t voice, const double* external, int numFrames) noexcept
{
    const auto frames = static_cast<std::size_t> (numFrames);
    externals_[voice]->setSource (external);

    for (const auto& group : groups_)
    {
        if (group.loops && loopIsClosed (group))
        {
            for (std::size_t i = 0; i < frames; ++i)
                for (auto k = group.first; k < group.first + group.count; ++k)
                    renderNode (voice, order_[k], i, 1, true);
        }
        else
        {
            for (auto k = group.first; k < group.first + group.count; ++k)
                renderNode (voice, order_[k], 0, frames, false);
        }
    }
}

const double* PatchProgram::output (std::size_t voice, OutputModule::Input port, int numFrames) noexcept
{
    return gather (voice, nodes_[outputNode_].firstInput + port, 0, static_cast<std::size_t> (numFrames), false);
}

} // namespace mm
