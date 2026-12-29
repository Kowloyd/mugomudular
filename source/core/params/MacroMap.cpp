#include "params/MacroMap.h"

#include <cmath>

namespace mm
{

bool MacroMap::add (std::size_t macro, ParamId target, float amount) noexcept
{
    const bool isMacro = target >= ParamId::macroFirst && target <= ParamId::macroLast;
    if (count >= kMaxRoutes || macro >= kNumMacros || ! std::isfinite (amount) || isMacro || isSetup (target) || target == ParamId::tempo || target >= ParamId::count)
        return false;
    routes[count++] = { macro, target, std::clamp (amount, -1.0f, 1.0f) };
    return true;
}

void MacroMap::apply (const std::array<float, kNumParams>& base, std::array<float, kNumParams>& result) const noexcept
{
    result = base;
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto target = routes[i].target;
        const auto isSame = [target] (const Route& r) { return r.target == target; };
        const auto begin  = routes.begin(), here = begin + static_cast<std::ptrdiff_t> (i), end = begin + static_cast<std::ptrdiff_t> (count);
        if (std::any_of (begin, here, isSame))
            continue; // done with the first route to it, so that the order of the routes does not matter

        float shift = 0.0f;
        for (auto r = here; r != end; ++r)
            if (isSame (*r))
                shift += r->amount * base[indexOf (macroParam (r->macro))] / 100.0f;
        if (shift != 0.0f)
        {
            const auto& spec = specFor (target);
            const auto index = indexOf (target);
            result[index]    = sanitise (spec, fromNormalised (spec, std::clamp (toNormalised (spec, base[index]) + shift, 0.0f, 1.0f)));
        }
    }
}

} // namespace mm
