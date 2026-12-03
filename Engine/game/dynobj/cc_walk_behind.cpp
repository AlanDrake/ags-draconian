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
#include "game/dynobj/cc_walk_behind.h"

#include "game/common_defines.h"
#include "game/dynobj/script_objects.h"
#include "game/game_context.h"
#include "game/world/walk_behind.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;

// return the type name of the object
const char *CCWalkbehind::GetType()
{
    return "Walkbehind";
}

size_t CCWalkbehind::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t);
}

void CCWalkbehind::Serialize(const void *address, Stream *out)
{
    const ScriptWalkbehind *walkbehind = static_cast<const ScriptWalkbehind *>(address);
    out->WriteInt32(walkbehind->id);
}

void CCWalkbehind::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    Game &game = Game::Current();
    int walkbehind_id = in->ReadInt32();
    RegisterRestoredStaticObject(index, game.ScWalkBehinds, game.Handles.WalkBehinds, walkbehind_id, this);
}
