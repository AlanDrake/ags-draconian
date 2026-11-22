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
#include "game/world/room_state.h"

#include <cstdlib> // free
#include <memory>

#include "game/customproperties.h"
#include "game/game_context.h"
#include "game/game_version.h"
#include "game/save/savegame_components.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/common.h"
#include "util/field_table.h"
#include "util/string_utils.h"

using namespace AGS;
using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// The roles of the play state of a hotspot, a region and a walkable area (the definitions' parts have their rows in
// room_def.cpp): all of it is kept between visits and saved (RoomState::WriteToSavegame)
constexpr FieldRow<RoomHotspotState> kRoomHotspotStateFields[] = {
    Field<&RoomHotspotState::IsEnabled>("IsEnabled"),
    Field<&RoomHotspotState::PropertyOverrides>("PropertyOverrides"),
};
static_assert(FieldsCoverStruct(kRoomHotspotStateFields),
              "RoomHotspotState: a field has no row in kRoomHotspotStateFields");

constexpr FieldRow<RoomRegionState> kRoomRegionStateFields[] = {
    Field<&RoomRegionState::IsEnabled>("IsEnabled"),
    Field<&RoomRegionState::PropertyOverrides>("PropertyOverrides"),
};
static_assert(FieldsCoverStruct(kRoomRegionStateFields),
              "RoomRegionState: a field has no row in kRoomRegionStateFields");

constexpr FieldRow<RoomWalkableAreaState> kRoomWalkableAreaStateFields[] = {
    Field<&RoomWalkableAreaState::PropertyOverrides>("PropertyOverrides"),
};
static_assert(FieldsCoverStruct(kRoomWalkableAreaStateFields),
              "RoomWalkableAreaState: a field has no row in kRoomWalkableAreaStateFields");

// The live entities' own tables: their parts. No FieldsCoverStruct: the classes are no aggregates, and declare no data
// of their own
constexpr FieldRow<RoomHotspot> kRoomHotspotFields[] = {
    BaseFields<RoomHotspot, RoomHotspotDef>("Def"),
    BaseFields<RoomHotspot, RoomHotspotState>("State"),
};

constexpr FieldRow<RoomRegion> kRoomRegionFields[] = {
    BaseFields<RoomRegion, RoomRegionDef>("Def"),
    BaseFields<RoomRegion, RoomRegionState>("State"),
};

constexpr FieldRow<RoomWalkableArea> kRoomWalkableAreaFields[] = {
    BaseFields<RoomWalkableArea, RoomWalkableAreaDef>("Def"),
    BaseFields<RoomWalkableArea, RoomWalkableAreaState>("State"),
};

constexpr FieldRow<RoomWalkBehind> kRoomWalkBehindFields[] = {
    BaseFields<RoomWalkBehind, RoomWalkBehindDef>("Def"),
};

// A room state is kept between visits and saved whole (RoomState::WriteToSavegame); the entities' rows say which of
// their fields the room file gives again at every load
constexpr FieldRow<RoomState> kRoomStateFields[] = {
    Field<&RoomState::IsVisited>("IsVisited"),
    Field<&RoomState::Objects>("Objects"),
    Field<&RoomState::ScriptData>("ScriptData"),
    Field<&RoomState::Hotspots>("Hotspots"),
    Field<&RoomState::Regions>("Regions"),
    Field<&RoomState::WalkBehinds>("WalkBehinds"),
    Field<&RoomState::FaceDirectionRatio>("FaceDirectionRatio"),
    Field<&RoomState::WalkAreas>("WalkAreas"),
    Field<&RoomState::PropertyOverrides>("PropertyOverrides"),
    Field<&RoomState::BgShaderID>("BgShaderID"),
    Field<&RoomState::BgShaderHandle>("BgShaderHandle"),
};
static_assert(FieldsCoverStruct(kRoomStateFields), "RoomState: a field has no row in kRoomStateFields");

} // namespace

FieldTable<RoomHotspotState> RoomHotspotState::Fields()
{
    return {"RoomHotspotState", kRoomHotspotStateFields};
}

FieldTable<RoomRegionState> RoomRegionState::Fields()
{
    return {"RoomRegionState", kRoomRegionStateFields};
}

FieldTable<RoomWalkableAreaState> RoomWalkableAreaState::Fields()
{
    return {"RoomWalkableAreaState", kRoomWalkableAreaStateFields};
}

FieldTable<RoomHotspot> RoomHotspot::Fields()
{
    return {"RoomHotspot", kRoomHotspotFields};
}

FieldTable<RoomRegion> RoomRegion::Fields()
{
    return {"RoomRegion", kRoomRegionFields};
}

FieldTable<RoomWalkableArea> RoomWalkableArea::Fields()
{
    return {"RoomWalkableArea", kRoomWalkableAreaFields};
}

FieldTable<RoomWalkBehind> RoomWalkBehind::Fields()
{
    return {"RoomWalkBehind", kRoomWalkBehindFields};
}

FieldTable<RoomState> RoomState::Fields()
{
    return {"RoomState", kRoomStateFields};
}

void RoomHotspot::RebindDefinition(const RoomHotspotDef &def)
{
    String name = std::move(Name); // kept
    RoomHotspotDef::operator=(def);
    Name = std::move(name);
}

void RoomRegion::RebindDefinition(const RoomRegionDef &def)
{
    RoomRegionDef::operator=(def);
}

void RoomWalkableArea::RebindDefinition(const RoomWalkableAreaDef &def)
{
    const float face_direction_ratio = FaceDirectionRatio; // kept
    RoomWalkableAreaDef::operator=(def);
    FaceDirectionRatio = face_direction_ratio;
}

void RoomWalkBehind::RebindDefinition(const RoomWalkBehindDef &def)
{
    const int32_t baseline = Baseline; // kept
    RoomWalkBehindDef::operator=(def);
    Baseline = baseline;
}


void RoomState::ReadFromSavegame(Stream *in, RoomStatSvgVersion cmp_ver)
{
    // the script data and the custom properties' values are read into empty lists; a list of entities that the save
    // holds fewer of keeps its others' values, but for those
    ScriptData.clear();
    PropertyOverrides.clear();
    for (RoomHotspot &hotspot : Hotspots)
        hotspot.PropertyOverrides.clear();
    for (RoomRegion &region : Regions)
        region.PropertyOverrides.clear();
    for (RoomWalkableArea &area : WalkAreas)
        area.PropertyOverrides.clear();

    IsVisited = in->ReadInt8() != 0;
    const uint32_t object_count = static_cast<uint32_t>(in->ReadInt32());

    const int num_hotspots = in->ReadInt32();
    const int num_regions = in->ReadInt32();
    const int num_walkareas = in->ReadInt32();
    const int num_walkbehinds = in->ReadInt32();

    Objects.resize(object_count);
    for (uint32_t i = 0; i < object_count; ++i)
    {
        Objects[i].ReadFromSavegame(in, cmp_ver);
        Objects[i].ID = static_cast<int>(i); // not saved: the object's index
        Objects[i].PropertyOverrides.clear();
        Properties::ReadValues(Objects[i].PropertyOverrides, in);
    }
    // Of the hotspots, regions, walk-behinds and walkable areas only the fields a room state keeps between visits;
    // the room's definition gives the others when the room is loaded (BindRoomState)
    for (int i = 0; i < num_hotspots; ++i)
    {
        Hotspots[i].IsEnabled = in->ReadInt8() != 0;
        Hotspots[i].Name = StrUtil::ReadString(in);
        Properties::ReadValues(Hotspots[i].PropertyOverrides, in);
    }
    for (int i = 0; i < num_regions; ++i)
    {
        Regions[i].IsEnabled = in->ReadInt8();
    }
    for (int i = 0; i < num_walkbehinds; ++i)
    {
        WalkBehinds[i].Baseline = static_cast<int16_t>(in->ReadInt32()); // 16 bits, as before
    }
    for (int i = 0; i < num_walkareas; ++i)
    {
        // reserve 3 int32 for existing older WA properties:
        // enabled (or rather flags?), scaling min & max, anything else?
        in->ReadInt32();
        in->ReadInt32();
        in->ReadInt32();
        WalkAreas[i].FaceDirectionRatio = in->ReadFloat32();
    }

    Properties::ReadValues(PropertyOverrides, in);

    const uint32_t script_data_size = static_cast<uint32_t>(in->ReadInt32());
    if (script_data_size)
    {
        ScriptData.resize(script_data_size);
        in->Read(ScriptData.data(), script_data_size);
    }

    in->ReadInt32(); // the content format: the version of the engine's state format, which nothing reads
    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();

    FaceDirectionRatio = in->ReadFloat32();
    BgShaderID = in->ReadInt32(); // used since kRoomStatSvgVersion_40018
    BgShaderHandle = in->ReadInt32();
    in->ReadInt32(); // reserved

    if (cmp_ver >= kRoomStatSvgVersion_40008)
    {
        for (int i = 0; i < num_regions; ++i)
        {
            Properties::ReadValues(Regions[i].PropertyOverrides, in);
        }
        for (int i = 0; i < num_walkareas; ++i)
        {
            Properties::ReadValues(WalkAreas[i].PropertyOverrides, in);
        }
    }
}

void RoomState::WriteToSavegame(Stream *out) const
{
    const uint32_t object_count = static_cast<uint32_t>(Objects.size());
    out->WriteInt8(IsVisited);
    out->WriteInt32(object_count);
    // -- kRoomStatSvgVersion_40003
    out->WriteInt32(MAX_ROOM_HOTSPOTS);
    out->WriteInt32(MAX_ROOM_REGIONS);
    out->WriteInt32(MAX_WALK_AREAS);
    out->WriteInt32(MAX_WALK_BEHINDS);
    // --
    for (uint32_t i = 0; i < object_count; ++i)
    {
        Objects[i].WriteToSavegame(out);
        Properties::WriteValues(Objects[i].PropertyOverrides, out);
    }
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        out->WriteInt8(Hotspots[i].IsEnabled);
        StrUtil::WriteString(Hotspots[i].Name, out);
        Properties::WriteValues(Hotspots[i].PropertyOverrides, out);
    }
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        out->WriteInt8(Regions[i].IsEnabled);
    }
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
    {
        out->WriteInt32(WalkBehinds[i].Baseline);
    }
    // -- kRoomStatSvgVersion_40003
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        // reserve 3 int32 for existing older WA properties:
        // enabled (or rather flags?), scaling min & max, anything else?
        out->WriteInt32(0);
        out->WriteInt32(0);
        out->WriteInt32(0);
        // The live ratio, which a room state keeps between visits; earlier engines wrote here the first visit's copy of
        // the definition's, which nothing read
        out->WriteFloat32(WalkAreas[i].FaceDirectionRatio);
    }
    // --

    Properties::WriteValues(PropertyOverrides, out);

    out->WriteInt32(static_cast<int32_t>(ScriptData.size()));
    if (!ScriptData.empty())
        out->Write(ScriptData.data(), ScriptData.size());

    // since 3.6.0.41: the content format, the version of the state's format
    out->WriteInt32(kRoomStatSvgVersion_Current);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);

    // -- kRoomStatSvgVersion_40003
    out->WriteFloat32(FaceDirectionRatio);
    out->WriteInt32(BgShaderID); // used since kRoomStatSvgVersion_40018
    out->WriteInt32(BgShaderHandle);
    out->WriteInt32(0); // reserved

    // -- kRoomStatSvgVersion_40008
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        Properties::WriteValues(Regions[i].PropertyOverrides, out);
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        Properties::WriteValues(WalkAreas[i].PropertyOverrides, out);
    }
}

RoomState *GetRoomState(int room)
{
    if (room < 0 || room >= MAX_ROOMS)
        return nullptr;

    std::unique_ptr<RoomState> &room_state = Game::Current().RoomStates[room];
    if (!room_state)
    {
        // First access, allocate and initialise the status
        room_state = std::make_unique<RoomState>();
    }
    return room_state.get();
}

RoomState *GetRoomStateIfExists(int room)
{
    if (room < 0 || room >= MAX_ROOMS)
        return nullptr;
    return Game::Current().RoomStates[room].get();
}

// Frees the state of the room, with the references it holds to the script shaders
static void FreeRoomState(std::unique_ptr<RoomState> &room_state)
{
    RoomState *roomstat = room_state.get();
    if (roomstat)
    {
        ccRemoveObjectHandle(roomstat->BgShaderHandle);
        for (auto &obj : roomstat->Objects)
            ccRemoveObjectHandle(obj.ShaderHandle);
        room_state.reset();
    }
}

void ResetRoomState(int room)
{
    if (room < 0 || room >= MAX_ROOMS)
        return;
    FreeRoomState(Game::Current().RoomStates[room]);
}

void ResetRoomStates()
{
    Game &game = Game::Current();
    for (int i = 0; i < MAX_ROOMS; ++i)
    {
        FreeRoomState(game.RoomStates[i]);
    }
}
