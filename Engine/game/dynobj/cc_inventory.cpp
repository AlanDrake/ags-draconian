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
#include "game/dynobj/cc_inventory.h"

#include "game/dynobj/script_objects.h"
#include "game/game_context.h"
#include "game/game_init.h"
#include "game/world/inventory_item.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;

// return the type name of the object
const char *CCInventory::GetType()
{
    return "Inventory";
}

size_t CCInventory::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t);
}

void CCInventory::Serialize(const void *address, Stream *out)
{
    const ScriptInvItem *item = static_cast<const ScriptInvItem *>(address);
    out->WriteInt32(item->id);
}

void CCInventory::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    Game &game = Game::Current();
    const int item_id = in->ReadInt32();
    RegisterRestoredStaticObject(index, game.ScInvItems, game.Handles.InvItems, item_id, this);
}
