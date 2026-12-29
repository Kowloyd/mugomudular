#pragma once

#include "presets/Preset.h"

#include <filesystem>
#include <optional>
#include <set>

namespace mm
{

/** What the browser shows about a preset without loading it. */
struct PresetInfo
{
    std::string id;           ///< "factory/Category/Name" or "user/file name"
    std::string name, category, author, description;
    std::vector<std::string> tags;
    bool isFactory   = false;
    bool isFavourite = false;
};

/** Factory presets, the user's own in a folder, and favourites. For control threads; not thread-safe.
    Several instances may share the folder: every change is written at once, and refresh() picks up those of others.
    Functions that can fail return the reason, or an empty string. */
class PresetLibrary
{
public:
    static constexpr const char* kExtension = ".mmpreset";

    explicit PresetLibrary (std::filesystem::path userFolder);

    [[nodiscard]] const std::vector<PresetInfo>& all() const noexcept { return presets_; }
    [[nodiscard]] const PresetInfo* find (std::string_view id) const noexcept;

    /** The fifteen of the factory, then others that the user has made up. */
    [[nodiscard]] std::vector<std::string> categories() const;

    struct Filter
    {
        enum class From { all, factory, user };
        std::string words {};    ///< each must occur in name, category, tags, author or description
        std::string category {}; ///< empty for any
        std::string tag {};      ///< empty for any
        bool favouritesOnly = false;
        From from           = From::all;
    };
    [[nodiscard]] std::vector<const PresetInfo*> search (const Filter&) const;

    void refresh();

    [[nodiscard]] std::optional<Preset> load (std::string_view id, std::vector<std::string>& problems) const;

    /** Saves under a new file name. `id` receives the new preset's. */
    std::string saveAs (Preset, std::string& id);

    /** Writes over one of the user's presets. */
    std::string save (std::string_view id, const Preset&);
    std::string rename (std::string_view id, const std::string& name, std::string& newId);
    std::string remove (std::string_view id);
    std::string importFile (const std::filesystem::path&, std::string& id);
    std::string exportFile (std::string_view id, const std::filesystem::path&) const;
    std::string setFavourite (std::string_view id, bool);

    [[nodiscard]] const std::filesystem::path& folder() const noexcept { return folder_; }

private:
    [[nodiscard]] std::filesystem::path fileOf (std::string_view id) const;
    [[nodiscard]] std::set<std::string> readFavourites() const;
    std::string writeFavourites (const std::set<std::string>&) const;

    std::filesystem::path folder_;
    std::vector<PresetInfo> presets_;
};

} // namespace mm
