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
#include "game/dynobj/script_pathfinder.h"

#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/walkable_area.h"
#include "gfx/sprite_cache.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;
using namespace AGS::Engine;

//-----------------------------------------------------------------------------
// ScriptMaskPathfinder
//-----------------------------------------------------------------------------

ScriptMaskPathfinder *ScriptMaskPathfinder::CreateFromMaskSprite(int mask_sprite)
{
    ScriptMaskPathfinder *pathfinder = new ScriptMaskPathfinder();
    pathfinder->_finder = Pathfinding::CreateDefaultMaskPathfinder();
    pathfinder->_maskSprite = mask_sprite;
    if (mask_sprite > 0)
        pathfinder->_finder->SetWalkableArea(EngineServices::Current().Sprites[mask_sprite]);
    ccRegisterManagedObject(pathfinder, pathfinder);
    return pathfinder;
}

IRouteFinder *ScriptMaskPathfinder::GetRouteFinder()
{
    return _finder.get();
}

void ScriptMaskPathfinder::SyncPathfinder()
{
    _finder->SetWalkableArea((_maskSprite > 0) ? EngineServices::Current().Sprites[_maskSprite] : nullptr);
}

void ScriptMaskPathfinder::SetMaskSprite(int mask_sprite)
{
    _maskSprite = mask_sprite;
    if (mask_sprite > 0)
        _finder->SetWalkableArea(EngineServices::Current().Sprites[mask_sprite]);
}

const char *ScriptMaskPathfinder::GetType()
{
    return "MaskPathfinder";
}

int ScriptMaskPathfinder::Dispose(void *address, bool force)
{
    delete this;
    return 1;
}

void ScriptMaskPathfinder::Unserialize(int index, Stream *in, size_t data_sz)
{
    // the mask is given at every use (SyncPathfinder): a dynamic sprite may not be read yet
    _maskSprite = in->ReadInt32();
    _finder = Pathfinding::CreateDefaultMaskPathfinder();
    ccRegisterUnserializedObject(index, this, this);
}

size_t ScriptMaskPathfinder::CalcSerializeSize(const void *address)
{
    return sizeof(uint32_t) * 1;
}

void ScriptMaskPathfinder::Serialize(const void *address, Stream *out)
{
    out->WriteInt32(_maskSprite);
}

//-----------------------------------------------------------------------------
// RoomPathfinder
//-----------------------------------------------------------------------------

RoomPathfinder *RoomPathfinder::Create(int source_char)
{
    RoomPathfinder *pathfinder = new RoomPathfinder();
    pathfinder->_finder = get_room_pathfinder();
    pathfinder->_sourceChar = source_char;
    ccRegisterManagedObject(pathfinder, pathfinder);
    return pathfinder;
}

IRouteFinder *RoomPathfinder::GetRouteFinder()
{
    return _finder;
}

void RoomPathfinder::SyncPathfinder()
{
    _finder->SetWalkableArea(prepare_walkable_areas(_sourceChar), Room::Current().MaskResolution);
}

const char *RoomPathfinder::GetType()
{
    return "RoomPathfinder";
}

int RoomPathfinder::Dispose(void *address, bool force)
{
    delete this;
    return 1;
}

void RoomPathfinder::Unserialize(int index, AGS::Common::Stream *in, size_t data_sz)
{
    _finder = get_room_pathfinder();
    _sourceChar = in->ReadInt32();
    if ((_sourceChar < -1) || (_sourceChar >= Game::Current().Def().CharacterCount))
        _sourceChar = -1;
    ccRegisterUnserializedObject(index, this, this);
}

size_t RoomPathfinder::CalcSerializeSize(const void *address)
{
    return sizeof(int32_t);
}

void RoomPathfinder::Serialize(const void * /*address*/, AGS::Common::Stream *out)
{
    out->WriteInt32(_sourceChar);
}
