#include "graph/CabinetLayout.h"

#include <algorithm>
#include <sstream>

namespace mm
{

CabinetLayout CabinetLayout::standard()
{
    CabinetLayout l;
    l.rows = { { "keyboard", "vco1", "vco2", "vco3", "vco4", "noise", "external" },
               { "vibrato", "mixer", "filter", "multimode", "bank", "amp", "output", "controls", "sequencer" },
               { "env1", "env2", "env3", "env4", "lfo1", "lfo2", "lfo3", "lfo4", "matrix" } };
    return l;
}

bool CabinetLayout::find (std::string_view id, Place& place) const noexcept
{
    for (std::size_t r = 0; r < rows.size(); ++r)
        for (std::size_t i = 0; i < rows[r].size(); ++i)
            if (rows[r][i] == id)
            {
                place = { r, i };
                return true;
            }
    return false;
}

void CabinetLayout::move (const std::string& id, Place to)
{
    to.row = std::min ({ to.row, rows.size(), kMaxRows - 1 });
    if (Place from; find (id, from))
    {
        rows[from.row].erase (rows[from.row].begin() + static_cast<std::ptrdiff_t> (from.index));
        if (from.row == to.row && from.index < to.index)
            --to.index;
    }
    if (to.row == rows.size())
        rows.emplace_back();
    auto& row = rows[to.row];
    row.insert (row.begin() + static_cast<std::ptrdiff_t> (std::min (to.index, row.size())), id);
    while (! rows.empty() && rows.back().empty())
        rows.pop_back();
}

void CabinetLayout::adapt (const Patch& patch, const std::function<int (const std::string&)>& widthOf, int limit)
{
    std::set<std::string> seen;
    for (auto& row : rows)
        std::erase_if (row, [&] (const auto& id) { return patch.typeOf (id) == nullptr || ! seen.insert (id).second; });
    std::erase_if (compact, [&] (const auto& id) { return patch.typeOf (id) == nullptr; });

    const auto usual = standard();
    for (std::size_t r = 0; r < usual.rows.size(); ++r)
        for (const auto& id : usual.rows[r])
            if (seen.insert (id).second)
                move (id, { r, r < rows.size() ? rows[r].size() : 0 });

    for (const auto& m : patch.modules)
        if (seen.insert (m.id).second)
        {
            auto row  = std::max (usual.rows.size(), rows.empty() ? 0 : rows.size() - 1); // not among the fixed ones
            int width = widthOf (m.id);
            if (row < rows.size())
                for (const auto& id : rows[row])
                    width += widthOf (id);
            if (row < rows.size() && ! rows[row].empty() && width > limit)
                ++row;
            move (m.id, { row, row < rows.size() ? rows[row].size() : 0 });
        }
    while (! rows.empty() && rows.back().empty())
        rows.pop_back();
}

std::string toText (const CabinetLayout& l)
{
    std::string text = "moog-cabinet 1\n";
    for (const auto& row : l.rows)
    {
        text += "row";
        for (const auto& id : row)
            text += ' ' + id;
        text += '\n';
    }
    if (! l.compact.empty())
    {
        text += "compact";
        for (const auto& id : l.compact)
            text += ' ' + id;
        text += '\n';
    }
    return text;
}

bool fromText (std::string_view text, CabinetLayout& layout)
{
    std::istringstream lines { std::string (text) };
    std::string line, word;
    int version = 0;
    if (! std::getline (lines, line))
        return false;
    if (std::istringstream first (line); ! (first >> word >> version) || word != "moog-cabinet" || version < 1)
        return false;
    CabinetLayout result;
    while (std::getline (lines, line))
    {
        std::istringstream words (line);
        if (! (words >> word))
            continue;
        if (word == "row" && result.rows.size() < CabinetLayout::kMaxRows)
        {
            auto& row = result.rows.emplace_back();
            while (words >> word)
                row.push_back (word);
        }
        else if (word == "compact")
            while (words >> word)
                result.compact.insert (word);
    }
    layout = std::move (result);
    return true;
}

} // namespace mm
