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
// room_def.cpp): all of it is kept between visits and saved (the "Room States" block)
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

// A room state is kept between visits and saved whole (the "Room States" block); the entities' rows say which of their
// fields the room file gives again at every load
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
