#pragma once

#include "graph/Patch.h"

#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace mm
{

/** Where the modules stand: rows of the cabinet, filled from the left without gaps. It has no influence on the sound. */
struct CabinetLayout
{
    struct Place
    {
        std::size_t row = 0, index = 0;
        friend bool operator== (const Place&, const Place&) = default;
    };

    static constexpr std::size_t kMaxRows = 24;

    std::vector<std::vector<std::string>> rows;
    std::set<std::string> compact; ///< modules that show only their jacks

    /** The fixed modules in the order of the signal. */
    [[nodiscard]] static CabinetLayout standard();

    [[nodiscard]] bool find (std::string_view id, Place&) const noexcept;

    /** Puts a module in front of the one that stands at `place`, wherever it stood before. A row beyond the last is made. */
    void move (const std::string& id, Place place);

    /** Forgets modules that are gone and finds places for new ones: fixed ones in their own row, others where there is
        room, in the last row or a new one.
        @param widthOf  of a module as it would be drawn
        @param limit    what a row should not exceed because of a new module */
    void adapt (const Patch&, const std::function<int (const std::string&)>& widthOf, int limit);

    friend bool operator== (const CabinetLayout&, const CabinetLayout&) = default;
};

[[nodiscard]] std::string toText (const CabinetLayout&);

/** Returns false, changing nothing, if the text is something else. Modules it names need not exist. */
bool fromText (std::string_view, CabinetLayout&);

} // namespace mm
