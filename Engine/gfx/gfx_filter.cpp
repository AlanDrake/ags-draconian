//=============================================================================
//
// Adventure Game Studio (AGS)
//
// Copyright (C) 1999-2011 Chris Jones and 2011-2026 various contributors
// The full list of copyright holders can be found in the Copyright.txt
// file, which is part of this source code distribution.
//
// The AGS source code is provided under the Artistic License 2.0.
// A copy of this license can be found in the file License.txt and at
// https://opensource.org/license/artistic-2-0/
//
//=============================================================================
#include "gfx/gfx_filter.h"

#include <iterator>

namespace AGS
{
namespace Engine
{

// The first one is the default
static const GfxFilterInfo kGfxFilters[] = {
    {"StdScale", "Nearest-neighbour", false},
    {"Linear", "Linear interpolation", true},
};

size_t GetGfxFilterCount()
{
    return std::size(kGfxFilters);
}

const GfxFilterInfo *GetGfxFilterInfo(size_t index)
{
    return index < std::size(kGfxFilters) ? &kGfxFilters[index] : nullptr;
}

const GfxFilterInfo *FindGfxFilter(const String &id)
{
    for (const GfxFilterInfo &filter : kGfxFilters)
    {
        if (filter.Id.CompareNoCase(id) == 0)
            return &filter;
    }
    return nullptr;
}

} // namespace Engine
} // namespace AGS
