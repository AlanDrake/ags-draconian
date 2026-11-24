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
#include "game/inventory_item_def.h"

#include <type_traits>

#include "game/common_defines.h"
#include "game/script_event_fields.h"
#include "util/field_table.h"
#include "util/stream.h"

using namespace AGS::Common;

// The struct gets a field table, so it must stay an aggregate (util/field_table.h)
static_assert(std::is_aggregate_v<InventoryItemDef>, "InventoryItemDef must stay an aggregate");

namespace
{

// The roles are those of the live item, the engine's copy of the definition made when the game starts
// (StartFromDefinitions). Saved: the save's "Inventory Items" component holds it. FromDefinition: a save does not
// hold it, the game's start gives the definition's; nothing writes it during play. The event tables are among them.
constexpr FieldRow<InventoryItemDef> kInventoryItemDefFields[] = {
    Field<&InventoryItemDef::Name>("Name"),
    Field<&InventoryItemDef::Sprite>("Sprite"),
    Field<&InventoryItemDef::CursorSprite>("CursorSprite"),
    // in 16 bits in the save
    Field<&InventoryItemDef::CursorHotspotX>("CursorHotspotX"),
    Field<&InventoryItemDef::CursorHotspotY>("CursorHotspotY"),
    Field<&InventoryItemDef::CursorHotspotAlignment>("CursorHotspotAlignment"),
    Field<&InventoryItemDef::Flags>("Flags", FieldRole::FromDefinition),
    Field<&InventoryItemDef::Properties>("Properties", FieldRole::FromDefinition),
    Field<&InventoryItemDef::Interactions>("Interactions", FieldRole::FromDefinition),
    Field<&InventoryItemDef::Events>("Events", FieldRole::FromDefinition),
};
static_assert(FieldsCoverStruct(kInventoryItemDefFields),
              "InventoryItemDef: a field has no row in kInventoryItemDefFields");

} // namespace

FieldTable<InventoryItemDef> InventoryItemDef::Fields()
{
    return {"InventoryItemDef", kInventoryItemDefFields};
}

/* static */ ScriptEventSchema InventoryItemDef::_eventSchema = {{{"OnAnyClick", kInventoryEvent_AnyClick}}};

void InventoryItemDef::RemapOldInteractions()
{
    std::vector<ScriptEventHandler> old_interactions = Interactions.GetHandlers();
    std::vector<ScriptEventHandler> new_interactions;
    // this is just for safety, it's supposed to be that large
    old_interactions.resize(NUM_STANDARD_VERBS);
    new_interactions.resize(NUM_STANDARD_VERBS);
    new_interactions[STD_MODE_WALK] = {};
    new_interactions[STD_MODE_LOOK] = old_interactions[0];
    new_interactions[STD_MODE_HAND] = old_interactions[1];
    new_interactions[STD_MODE_TALK] = old_interactions[2];
    new_interactions[STD_MODE_USE] = old_interactions[3];
    // "Other click" event handler is assigned to any other standard interaction
    new_interactions[STD_MODE_PICKUP] = old_interactions[4];
    new_interactions[STD_MODE_CUSTOM1] = old_interactions[4];
    new_interactions[STD_MODE_CUSTOM2] = old_interactions[4];

    Interactions.SetScriptModule(Events.GetScriptModule());
    Interactions.SetHandlers(std::move(new_interactions));
}

void InventoryItemDef::ReadFromFile(Stream *in, GameDataVersion /*game_ver*/)
{
    Name.ReadCount(in, LEGACY_MAX_INVENTORY_NAME_LENGTH);
    in->Seek(3); // alignment padding to int32
    Sprite = in->ReadInt32();
    CursorSprite = in->ReadInt32();
    CursorHotspotX = in->ReadInt32();
    CursorHotspotY = in->ReadInt32();
    CursorHotspotAlignment = static_cast<FrameAlignment>(in->ReadInt32()); // since 3.6.3.14
    in->Seek(sizeof(int32_t) * 4);                                         // reserved
    Flags = in->ReadInt8();
    in->Seek(3); // alignment padding to int32
}

void InventoryItemDef::WriteToFile(Stream *out) const
{
    Name.WriteCount(out, LEGACY_MAX_INVENTORY_NAME_LENGTH);
    out->WriteByteCount(0, 3); // alignment padding to int32
    out->WriteInt32(Sprite);
    out->WriteInt32(CursorSprite);
    out->WriteInt32(CursorHotspotX);
    out->WriteInt32(CursorHotspotY);
    out->WriteInt32(CursorHotspotAlignment);     // since 3.6.3.14
    out->WriteByteCount(0, sizeof(int32_t) * 4); // reserved
    out->WriteInt8(Flags);
    out->WriteByteCount(0, 3); // alignment padding to int32
}
