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
//
// Graphics filters: the texture sampling modes every driver offers
//
//=============================================================================

#pragma once

#include "util/string.h"

namespace AGS
{
namespace Engine
{

using Common::String;

// The id is the value of the engine configuration, the name is shown in the setup dialog
struct GfxFilterInfo
{
    String Id;
    String Name;
    bool Linear = false; // samples with linear interpolation, nearest texel otherwise
};

size_t GetGfxFilterCount();
// Returns nullptr when the index is out of range
const GfxFilterInfo *GetGfxFilterInfo(size_t index);
// Case-insensitive; returns nullptr when there is no such filter
const GfxFilterInfo *FindGfxFilter(const String &id);

} // namespace Engine
} // namespace AGS
