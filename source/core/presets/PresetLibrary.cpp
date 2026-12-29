#include "presets/PresetLibrary.h"

#include "presets/Bank.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

namespace mm
{

namespace fs = std::filesystem;

namespace
{
    constexpr std::uintmax_t kMaxFileSize = 4u << 20;
    constexpr const char* kFavouritesFile = "favourites.txt";

    std::string toUtf8 (const fs::path& p)
    {
        const auto s = p.u8string();
        return { reinterpret_cast<const char*> (s.data()), s.size() };
    }

    fs::path fromUtf8 (std::string_view s) { return fs::path (std::u8string (reinterpret_cast<const char8_t*> (s.data()), s.size())); }

    std::string lower (std::string_view s)
    {
        std::string out (s);
        for (auto& c : out)
            c = c >= 'A' && c <= 'Z' ? static_cast<char> (c - 'A' + 'a') : c;
        return out;
    }

    std::optional<std::string> readFile (const fs::path& file)
    {
        std::error_code error;
        if (! fs::is_regular_file (file, error) || fs::file_size (file, error) > kMaxFileSize || error)
            return std::nullopt;
        std::ifstream in (file, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        return in ? std::optional (text.str()) : std::nullopt;
    }

    /** Through a temporary file, so that a crash or a full disk cannot leave half a preset behind. */
    std::string writeFile (const fs::path& file, const std::string& text)
    {
        std::error_code error;
        fs::create_directories (file.parent_path(), error);
        auto temporary = file;
        temporary += ".tmp";
        {
            std::ofstream out (temporary, std::ios::binary | std::ios::trunc);
            out << text;
            out.close();
            if (! out)
            {
                fs::remove (temporary, error);
                return "could not write " + toUtf8 (file);
            }
        }
        fs::rename (temporary, file, error);
        if (error)
        {
            const auto reason = error.message();
            fs::remove (temporary, error);
            return "could not write " + toUtf8 (file) + ": " + reason;
        }
        return {};
    }

    /** A name that every file system accepts. */
    std::string fileNameFor (std::string_view name)
    {
        std::string s;
        for (const auto c : name)
            s += static_cast<unsigned char> (c) < 32 || std::string_view ("\\/:*?\"<>|").find (c) != std::string_view::npos ? '_' : c;
        if (s.size() > 100)
        {
            auto end = std::size_t { 100 };
            while (end > 0 && (static_cast<unsigned char> (s[end]) & 0xc0u) == 0x80u)
                --end; // not in the middle of a UTF-8 character
            s.resize (end);
        }
        while (! s.empty() && (s.back() == ' ' || s.back() == '.'))
            s.pop_back();
        while (! s.empty() && (s.front() == ' ' || s.front() == '.'))
            s.erase (s.begin());
        const auto stem = lower (s.substr (0, s.find ('.')));
        const bool isDevice = stem == "con" || stem == "prn" || stem == "aux" || stem == "nul"
                           || (stem.size() == 4 && (stem.starts_with ("com") || stem.starts_with ("lpt")) && stem[3] >= '0' && stem[3] <= '9');
        return s.empty() ? "Untitled" : isDevice ? "_" + s : s;
    }

    PresetInfo describe (std::string id, const Preset& p, bool isFactory)
    {
        return { std::move (id), p.name, p.category, p.author, p.description, p.tags, isFactory, false };
    }

    std::string factoryId (std::string_view category, std::string_view name) { return "factory/" + std::string (category) + '/' + std::string (name); }
}

PresetLibrary::PresetLibrary (fs::path userFolder) : folder_ (std::move (userFolder)) { refresh(); }

const PresetInfo* PresetLibrary::find (std::string_view id) const noexcept
{
    const auto found = std::find_if (presets_.begin(), presets_.end(), [id] (const auto& p) { return p.id == id; });
    return found != presets_.end() ? &*found : nullptr;
}

std::vector<std::string> PresetLibrary::categories() const
{
    std::vector<std::string> names;
    for (const auto& bank : factoryBanks())
        names.emplace_back (bank.category);
    for (const auto& p : presets_)
        if (! p.category.empty() && std::find (names.begin(), names.end(), p.category) == names.end())
            names.push_back (p.category);
    return names;
}

std::vector<const PresetInfo*> PresetLibrary::search (const Filter& filter) const
{
    std::vector<std::string> words;
    std::istringstream in (lower (filter.words));
    for (std::string word; in >> word;)
        words.push_back (word);

    std::vector<const PresetInfo*> found;
    for (const auto& p : presets_)
    {
        if ((filter.favouritesOnly && ! p.isFavourite) || (filter.from != Filter::From::all && p.isFactory != (filter.from == Filter::From::factory))
            || (! filter.category.empty() && p.category != filter.category)
            || (! filter.tag.empty() && std::find (p.tags.begin(), p.tags.end(), filter.tag) == p.tags.end()))
            continue;
        auto text = p.name + '\n' + p.category + '\n' + p.author + '\n' + p.description;
        for (const auto& tag : p.tags)
            text += '\n' + tag;
        text = lower (text);
        if (std::all_of (words.begin(), words.end(), [&text] (const auto& w) { return text.find (w) != std::string::npos; }))
            found.push_back (&p);
    }
    return found;
}

void PresetLibrary::refresh()
{
    presets_.clear();
    for (const auto& bank : factoryBanks())
        for (const auto& entry : splitBank (bank.text))
        {
            PresetInfo info { factoryId (bank.category, entry.name), std::string (entry.name), std::string (bank.category), "Factory", std::string (entry.description), {}, true, false };
            std::istringstream tags { std::string (entry.tags) };
            for (std::string tag; tags >> tag;)
                info.tags.push_back (tag);
            presets_.push_back (std::move (info));
        }

    std::vector<PresetInfo> own;
    std::error_code error;
    for (fs::directory_iterator i (folder_, error), end; ! error && i != end; i.increment (error))
    {
        const auto& file = i->path();
        if (file.extension() != kExtension)
            continue;
        Preset p;
        std::vector<std::string> problems;
        if (const auto text = readFile (file); text && fromText (*text, p, problems))
            own.push_back (describe ("user/" + toUtf8 (file.stem()), p, false));
    }
    std::sort (own.begin(), own.end(), [] (const auto& a, const auto& b) { return std::pair (lower (a.name), a.id) < std::pair (lower (b.name), b.id); });
    std::move (own.begin(), own.end(), std::back_inserter (presets_));

    const auto favourites = readFavourites();
    for (auto& p : presets_)
        p.isFavourite = favourites.count (p.id) != 0;
}

fs::path PresetLibrary::fileOf (std::string_view id) const
{
    // Only names that this library has listed, so that an ID from a project cannot point outside the folder.
    const auto* info = find (id);
    return info != nullptr && ! info->isFactory ? folder_ / fromUtf8 (info->id.substr (5) + kExtension) : fs::path();
}

std::optional<Preset> PresetLibrary::load (std::string_view id, std::vector<std::string>& problems) const
{
    for (const auto& bank : factoryBanks())
        for (const auto& entry : splitBank (bank.text))
            if (factoryId (bank.category, entry.name) == id)
                return readBankEntry (bank.category, entry, problems);

    if (const auto file = fileOf (id); ! file.empty())
    {
        Preset p;
        if (const auto text = readFile (file); text && fromText (*text, p, problems))
            return p;
        problems.push_back ("could not read " + toUtf8 (file));
    }
    return std::nullopt;
}

std::string PresetLibrary::saveAs (Preset preset, std::string& id)
{
    // Another file system may not tell "Bass" and "bass" apart, so ask it rather than the list.
    const auto stem = fileNameFor (preset.name);
    auto unique     = stem;
    std::error_code error;
    for (int n = 2; fs::exists (folder_ / fromUtf8 (unique + kExtension), error) && n < 10000; ++n)
        unique = stem + ' ' + std::to_string (n);
    if (auto problem = writeFile (folder_ / fromUtf8 (unique + kExtension), toText (preset)); ! problem.empty())
        return problem;
    refresh();
    id = "user/" + unique;
    return {};
}

std::string PresetLibrary::save (std::string_view id, const Preset& preset)
{
    const auto file = fileOf (id);
    if (file.empty())
        return "factory presets cannot be changed; save it under a new name";
    auto problem = writeFile (file, toText (preset));
    if (problem.empty())
        refresh();
    return problem;
}

std::string PresetLibrary::rename (std::string_view id, const std::string& name, std::string& newId)
{
    const std::string old (id);
    const auto file = fileOf (old);
    if (file.empty())
        return "factory presets cannot be renamed";
    if (name.find_first_not_of (" \t\r\n") == std::string::npos)
        return "a preset needs a name";
    std::vector<std::string> problems;
    auto preset = load (old, problems);
    if (! preset)
        return problems.empty() ? "could not read it" : problems.back();
    const bool wasFavourite = find (old)->isFavourite;
    preset->name            = name;

    if (fileNameFor (name) == old.substr (5))
    {
        newId = old;
        return save (old, *preset);
    }
    if (auto problem = saveAs (*preset, newId); ! problem.empty())
        return problem;
    if (wasFavourite)
        (void) setFavourite (newId, true);
    return remove (old);
}

std::string PresetLibrary::remove (std::string_view id)
{
    const std::string old (id);
    const auto file = fileOf (old);
    if (file.empty())
        return "factory presets cannot be deleted";
    std::error_code error;
    if (! fs::remove (file, error) && error)
        return "could not delete it: " + error.message();
    auto favourites = readFavourites();
    std::string problem;
    if (favourites.erase (old) != 0)
        problem = writeFavourites (favourites);
    refresh();
    return problem;
}

std::string PresetLibrary::importFile (const fs::path& file, std::string& id)
{
    Preset p;
    std::vector<std::string> problems;
    const auto text = readFile (file);
    if (! text)
        return "could not read " + toUtf8 (file.filename());
    if (! fromText (*text, p, problems))
        return toUtf8 (file.filename()) + " is not a preset";
    return saveAs (std::move (p), id);
}

std::string PresetLibrary::exportFile (std::string_view id, const fs::path& file) const
{
    std::vector<std::string> problems;
    const auto preset = load (id, problems);
    return preset ? writeFile (file, toText (*preset)) : "there is no such preset";
}

std::string PresetLibrary::setFavourite (std::string_view id, bool wanted)
{
    const auto found = std::find_if (presets_.begin(), presets_.end(), [id] (const auto& p) { return p.id == id; });
    if (found == presets_.end())
        return "there is no such preset";
    auto favourites = readFavourites(); // another instance may have changed them
    if (wanted)
        favourites.insert (found->id);
    else
        favourites.erase (found->id);
    auto problem = writeFavourites (favourites);
    if (problem.empty())
        found->isFavourite = wanted;
    return problem;
}

std::set<std::string> PresetLibrary::readFavourites() const
{
    std::set<std::string> ids;
    std::istringstream lines (readFile (folder_ / kFavouritesFile).value_or (std::string()));
    for (std::string line; std::getline (lines, line);)
        if (! line.empty())
            ids.insert (line);
    return ids;
}

std::string PresetLibrary::writeFavourites (const std::set<std::string>& ids) const
{
    std::string text;
    for (const auto& id : ids)
        text += id + '\n';
    return writeFile (folder_ / kFavouritesFile, text);
}

} // namespace mm
