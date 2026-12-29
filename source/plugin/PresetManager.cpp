#include "PresetManager.h"

#include "PluginProcessor.h"

namespace mm
{

namespace
{
    const juce::Identifier kTag { "PRESETS" }, kSlotTag { "SLOT" }, kPosition { "position" }, kId { "id" }, kSound { "sound" }, kLoaded { "loaded" };

    std::filesystem::path toPath (const juce::File& f)
    {
        const auto s = f.getFullPathName().toStdString();
        return std::filesystem::path (std::u8string (s.begin(), s.end()));
    }

    /** Whether two patches differ in nothing but numbers. */
    bool haveSameStructure (const Patch& a, const Patch& b)
    {
        const auto sameModule = [] (const auto& m, const auto& n) { return m.id == n.id && m.type == n.type && m.shared == n.shared && m.controls == n.controls && m.values.size() == n.values.size(); };
        return a.bypassed == b.bypassed && std::equal (a.modules.begin(), a.modules.end(), b.modules.begin(), b.modules.end(), sameModule)
            && std::equal (a.cables.begin(), a.cables.end(), b.cables.begin(), b.cables.end(), [] (const auto& c, const auto& d) { return c.joins (d.from, d.to); });
    }
}

juce::File PresetManager::defaultFolder()
{
    auto root = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    root = root.getChildFile ("Application Support");
   #endif
    return root.getChildFile (JucePlugin_Manufacturer).getChildFile (JucePlugin_Name).getChildFile ("Presets");
}

PresetManager::PresetManager (PluginProcessor& processor, const juce::File& folder)
    : processor_ (processor), library_ (toPath (folder == juce::File() ? defaultFolder() : folder))
{
    processor_.engine().setMacros (slots_[0].sound.macros);
}

Preset PresetManager::current() const
{
    const juce::ScopedLock lock (lock_);
    auto p = morph (slots_[0].sound, slots_[1].sound, position_); // for the texts and macros
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (const auto id = static_cast<ParamId> (i); ! isSetup (id))
            p.values[i] = processor_.knob (id);
    p.patch    = processor_.engine().patch();
    p.sequence = processor_.engine().sequence();
    return p;
}

std::string PresetManager::name() const
{
    const juce::ScopedLock lock (lock_);
    return slots_[nearer()].sound.name;
}

std::string PresetManager::id() const
{
    const juce::ScopedLock lock (lock_);
    return slots_[nearer()].id;
}

std::string PresetManager::slotName (std::size_t slot) const
{
    const juce::ScopedLock lock (lock_);
    return slots_[slot].sound.name;
}

float PresetManager::position() const
{
    const juce::ScopedLock lock (lock_);
    return position_;
}

bool PresetManager::isModified() const
{
    const juce::ScopedLock lock (lock_);
    return ! current().soundsLike (slots_[nearer()].loaded);
}

void PresetManager::keepChanges()
{
    if (! isBlend_)
        slots_[nearer()].sound = current();
}

void PresetManager::applyPatch (const Patch& next)
{
    auto& engine   = processor_.engine();
    const auto now = engine.patch();
    if (! haveSameStructure (now, next))
    {
        for (const auto& problem : engine.setPatch (next))
            juce::Logger::writeToLog ("Preset: " + juce::String (problem));
        return;
    }
    for (std::size_t i = 0; i < next.cables.size(); ++i)
        if (! juce::exactlyEqual (now.cables[i].gain, next.cables[i].gain))
            engine.setCableGain (next.cables[i].from, next.cables[i].to, next.cables[i].gain);
    for (std::size_t m = 0; m < next.modules.size(); ++m)
        for (std::size_t i = 0; i < next.modules[m].values.size(); ++i)
            if (! juce::exactlyEqual (now.modules[m].values[i], next.modules[m].values[i]))
                engine.setModuleValue (next.modules[m].id, i, next.modules[m].values[i]);
}

void PresetManager::apply (const Preset& p)
{
    applyPatch (p.patch);
    if (! (processor_.engine().sequence() == p.sequence))
        processor_.engine().setSequence (p.sequence);
    processor_.engine().setMacros (p.macros);
    for (std::size_t i = 0; i < kNumParams; ++i)
        if (const auto id = static_cast<ParamId> (i); ! isSetup (id))
            processor_.turnKnob (id, p.values[i]);
    processor_.soundReplaced();
}

void PresetManager::put (const Preset& p, const std::string& id)
{
    const auto slot = nearer();
    slots_[slot]    = { p, p, id };
    position_       = static_cast<float> (slot);
    isBlend_        = false;
    apply (p);
    sendChangeMessage();
}

std::string PresetManager::load (std::string_view id)
{
    const juce::ScopedLock lock (lock_);
    std::vector<std::string> problems;
    const auto preset = library_.load (id, problems);
    for (const auto& problem : problems)
        juce::Logger::writeToLog ("Preset: " + juce::String (problem));
    if (! preset)
        return problems.empty() ? "there is no such preset" : problems.back();
    put (*preset, std::string (id));
    return {};
}

void PresetManager::loadInit() { use (Preset()); }

void PresetManager::use (const Preset& sound)
{
    const juce::ScopedLock lock (lock_);
    put (sound, {});
}

std::string PresetManager::save()
{
    const juce::ScopedLock lock (lock_);
    auto& slot       = slots_[nearer()];
    const auto p     = current();
    const auto problem = library_.save (slot.id, p);
    if (problem.empty())
        slot.loaded = p;
    sendChangeMessage();
    return problem;
}

std::string PresetManager::saveAs (const std::string& name, const std::string& category, const std::string& tags, const std::string& description)
{
    const juce::ScopedLock lock (lock_);
    auto p        = current();
    p.name        = juce::String::fromUTF8 (name.c_str()).trim().toStdString();
    p.category    = category;
    p.description = description;
    p.author      = juce::SystemStats::getFullUserName().toStdString();
    p.tags.clear();
    for (const auto& tag : juce::StringArray::fromTokens (juce::String::fromUTF8 (tags.c_str()), " ,;", ""))
        if (tag.isNotEmpty())
            p.tags.push_back (tag.toLowerCase().toStdString());
    if (p.name.empty())
        return "a preset needs a name";

    std::string id;
    const auto problem = library_.saveAs (p, id);
    if (problem.empty())
    {
        // A blend that has been saved is a sound of its own from then on.
        const auto slot = nearer();
        slots_[slot]    = { p, p, id };
        if (isBlend_)
        {
            position_ = static_cast<float> (slot);
            isBlend_  = false;
            apply (p);
        }
    }
    sendChangeMessage();
    return problem;
}

std::string PresetManager::rename (std::string id, const std::string& name)
{
    const juce::ScopedLock lock (lock_);
    std::string newId;
    const auto problem = library_.rename (id, name, newId);
    if (problem.empty())
        for (auto& slot : slots_)
            if (slot.id == id)
            {
                slot.id         = newId;
                slot.sound.name = slot.loaded.name = name;
            }
    sendChangeMessage();
    return problem;
}

std::string PresetManager::remove (std::string id)
{
    const juce::ScopedLock lock (lock_);
    const auto problem = library_.remove (id);
    if (problem.empty())
        for (auto& slot : slots_)
            if (slot.id == id)
                slot.id.clear(); // the sound itself stays
    sendChangeMessage();
    return problem;
}

void PresetManager::step (const std::vector<std::string>& ids, int direction)
{
    if (ids.empty())
        return;
    const auto count = static_cast<int> (ids.size());
    const auto found = std::find (ids.begin(), ids.end(), id());
    const auto index = found != ids.end() ? static_cast<int> (found - ids.begin()) + direction : direction > 0 ? 0 : count - 1;
    (void) load (ids[static_cast<std::size_t> ((index % count + count) % count)]);
}

void PresetManager::moveTo (float position, bool isStillDragging)
{
    const juce::ScopedLock lock (lock_);
    keepChanges();
    position_ = juce::jlimit (0.0f, 1.0f, position);
    const bool plugsBoth = isStillDragging && ! (slots_[0].sound.patch == slots_[1].sound.patch);
    isBlend_ = plugsBoth || (position_ > 0.0f && position_ < 1.0f);
    apply (morph (slots_[0].sound, slots_[1].sound, plugsBoth ? juce::jlimit (1.0e-6f, 1.0f - 1.0e-6f, position_) : position_));
    sendChangeMessage();
}

void PresetManager::copyToOther()
{
    const juce::ScopedLock lock (lock_);
    const auto from = nearer();
    slots_[from].sound = current();
    position_          = static_cast<float> (from);
    isBlend_           = false;
    slots_[1 - from]   = slots_[from];
    apply (slots_[from].sound);
    sendChangeMessage();
}

juce::ValueTree PresetManager::toState() const
{
    const juce::ScopedLock lock (lock_);
    juce::ValueTree state { kTag, { { kPosition, position_ } } };
    for (std::size_t i = 0; i < slots_.size(); ++i)
    {
        const bool isHeard = ! isBlend_ && nearer() == i;
        const auto sound   = isHeard ? current() : slots_[i].sound;
        juce::ValueTree slot { kSlotTag, { { kId, juce::String::fromUTF8 (slots_[i].id.c_str()) }, { kSound, juce::String::fromUTF8 (toText (sound).c_str()) } } };
        if (! sound.soundsLike (slots_[i].loaded))
            slot.setProperty (kLoaded, juce::String::fromUTF8 (toText (slots_[i].loaded).c_str()), nullptr);
        state.appendChild (slot, nullptr);
    }
    return state;
}

void PresetManager::fromState (const juce::ValueTree& state)
{
    const juce::ScopedLock lock (lock_);
    std::vector<Slot> slots (slots_.size()); // on the heap: hosts call this with little stack left
    std::vector<std::string> problems;
    std::size_t read = 0;
    for (const auto& child : state)
        if (read < slots.size() && fromText (child.getProperty (kSound).toString().toStdString(), slots[read].sound, problems))
        {
            slots[read].loaded = slots[read].sound;
            (void) fromText (child.getProperty (kLoaded).toString().toStdString(), slots[read].loaded, problems);
            slots[read].id = child.getProperty (kId).toString().toStdString();
            ++read;
        }

    position_ = read == slots.size() ? juce::jlimit (0.0f, 1.0f, static_cast<float> (state.getProperty (kPosition, 0.0f))) : 0.0f;
    isBlend_  = position_ > 0.0f && position_ < 1.0f;
    if (read != slots.size())
        slots = std::vector<Slot> (slots_.size());
    std::move (slots.begin(), slots.end(), slots_.begin());

    // The knobs, the patch and the patterns that the project itself contains are what was heard.
    processor_.engine().setMacros (morph (slots_[0].sound, slots_[1].sound, position_).macros);
    if (read != slots.size())
    {
        // A project from before there were presets.
        slots_[0].sound      = current();
        slots_[0].sound.name = "Untitled";
        slots_[0].loaded     = slots_[0].sound;
    }
    sendChangeMessage();
}

} // namespace mm
