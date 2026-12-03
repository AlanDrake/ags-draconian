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
#include "game/dynobj/cc_region.h"

#include "game/common_defines.h"
#include "game/dynobj/script_objects.h"
#include "game/game_context.h"
#include "game/world/region.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;

// return the type name of the object
const char *CCRegion::GetType()
{
    return "Region";
}

size_t CCRegion::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t);
}

void CCRegion::Serialize(const void *address, Stream *out)
{
    const ScriptRegion *region = static_cast<const ScriptRegion *>(address);
    out->WriteInt32(region->id);
}

void CCRegion::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    Game &game = Game::Current();
    int region_id = in->ReadInt32();
    RegisterRestoredStaticObject(index, game.ScRegions, game.Handles.Regions, region_id, this);
}
