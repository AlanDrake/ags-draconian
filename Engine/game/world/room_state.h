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
#pragma once

#include <cstdint>
#include <vector>

#include "game/room_def.h"
#include "game/world/room_object.h"
#include "util/string_types.h"

// The state of a room number (RoomState), kept between visits and saved for every visited room, holds the room's live
// entities: the objects (RoomObject), hotspots (RoomHotspot), regions (RoomRegion), walkable areas (RoomWalkableArea)
// and walk-behinds (RoomWalkBehind). Each is one object: its definition's fields (Common's XDef: what the room file
// says, which the entity starts as a copy of at the first visit) and, where it has one, its play state (XState: what
// exists only while the game runs). When the room is loaded again, BindRoomState rebinds each entity to the room
// file (RebindDefinition): it keeps what a save holds and takes the rest from the definition again. The definitions
// are kept as loaded in the room (Room::Def()) and are not written while the game runs.

// Forward declaration
namespace AGS
{
namespace Common
{
class Stream;
}
} // namespace AGS
using AGS::Common::Stream;

// RoomState runtime save format
// Before 4.0: 0 (3.5.0 pre-alpha, and "Room States" of 3.5.0 by mistake); 1 (3.5.0) new movelist format;
// 2 (3.6.0.16) hotspot and object names; 3 (3.6.0.25) object animation volume; 4 (3.6.0.41) room state's
// content format; 5 (3.6.1.9) removed movelists, save externally; 3060214 serialize current room's changes to
// masks; 3060304 room object's blocking rect x,y; 3060310 audio panning and speed; 3060314 arbitrary number of
// room bgs. 4000000: room object blendmodes etc.
enum RoomStatSvgVersion
{
    kRoomStatSvgVersion_40003 = 4000003, // room object flags as 32-bit, facedirratio
    kRoomStatSvgVersion_40008 = 4000008, // custom properties for regions and walk-areas
    kRoomStatSvgVersion_40016 = 4000016, // room objects expose script motion path
    kRoomStatSvgVersion_40018 = 4000018, // shaders
    kRoomStatSvgVersion_40020 = 4000020, // expanded and bit more consistent anim params serialization
    kRoomStatSvgVersion_40024 = 4000024, // sync with 3.6.2.14 (current room's changes to masks)
    kRoomStatSvgVersion_40026 = 4000026, // sync with 3.6.3.4 (room object's blocking rect x,y)
    kRoomStatSvgVersion_40028 = 4000028, // sync with 3.6.3.10 (audio panning and speed)
    kRoomStatSvgVersion_40029 = 4000029, // objects rotation pivot
    kRoomStatSvgVersion_40033 = 4000033, // sync with 3.6.3.14 (arbitrary number of room bgs)
    kRoomStatSvgVersion_40034 = 4000034, // opacity instead of transparency, full tint and light ranges
    kRoomStatSvgVersion_Current = kRoomStatSvgVersion_40034
};

// The play state of a hotspot: what exists only while the game runs. RoomHotspot holds it with its definition.
struct RoomHotspotState
{
    // Whether the hotspot answers the player (Hotspot.Enabled)
    bool IsEnabled = false;
    // The custom properties' values that the script set during play (Hotspot.SetProperty); the room file's are the
    // definition's Properties
    AGS::Common::StringIMap PropertyOverrides;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<RoomHotspotState> Fields();
};

// A hotspot of a room, as the game changes it: its definition's fields, which start as a copy of what the room file
// says, and its play state. A room state keeps its Name and its play state between visits, and a save holds them.
class RoomHotspot : public AGS::Common::RoomHotspotDef, public RoomHotspotState
{
public:
    RoomHotspot() = default;
    // Starts a hotspot from its definition
    explicit RoomHotspot(const AGS::Common::RoomHotspotDef &def) : RoomHotspotDef(def) {}

    // The rows of both parts (util/field_table.h): a list of hotspots is compared and stored element by element
    static AGS::Common::FieldTable<RoomHotspot> Fields();

    // Takes again from the definition what a room state does not keep between visits: every field of the
    // definition but the name
    void RebindDefinition(const AGS::Common::RoomHotspotDef &def);
};

// The play state of a region: what exists only while the game runs. RoomRegion holds it with its definition.
struct RoomRegionState
{
    // Whether the region answers the player (Region.Enabled): 1 or 0. A char, as the save's byte is read into it whole
    char IsEnabled = 0;
    // The custom properties' values that the script set during play (Region.SetProperty); the room file's are the
    // definition's Properties
    AGS::Common::StringIMap PropertyOverrides;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<RoomRegionState> Fields();
};

// A region of a room, as the game changes it: its definition's fields, which start as a copy of what the room file
// says, and its play state. A room state keeps the play state between visits, and a save holds it. The light level and
// the tint that the script sets last while the room is loaded: the next visit takes them from the room file again.
class RoomRegion : public AGS::Common::RoomRegionDef, public RoomRegionState
{
public:
    RoomRegion() = default;
    // Starts a region from its definition
    explicit RoomRegion(const AGS::Common::RoomRegionDef &def) : RoomRegionDef(def) {}

    // The rows of both parts (util/field_table.h): a list of regions is compared and stored element by element
    static AGS::Common::FieldTable<RoomRegion> Fields();

    // Takes again from the definition what a room state does not keep between visits: every field of the definition
    void RebindDefinition(const AGS::Common::RoomRegionDef &def);

    // Gets if the region has a light level set
    bool HasLightLevel() const { return Tint == 0; }
    // Gets if the region has a tint set
    bool HasTint() const { return Tint != 0; }
    // Gets the region's light level in -255 to 255 range value; returns 0 (default level) if the region's tint is set
    int GetLightLevel() const { return HasLightLevel() ? Light : 0; }
    // Gets the region's tint luminance in 0 to 255 range value; returns 0 if the region's light level is set
    int GetTintLuminance() const { return HasTint() ? Light : 0; }
};

// The play state of a walkable area: what exists only while the game runs. RoomWalkableArea holds it with its
// definition.
struct RoomWalkableAreaState
{
    // The custom properties' values that the script set during play (WalkableArea.SetProperty); the room file's are the
    // definition's Properties
    AGS::Common::StringIMap PropertyOverrides;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<RoomWalkableAreaState> Fields();
};

// A walkable area of a room, as the game changes it: its definition's fields, which start as a copy of what the room
// file says, and its play state. A room state keeps its FaceDirectionRatio and its play state between visits, and a
// save holds them; the scaling that the script sets lasts while the room is loaded. Whether the area is enabled is
// Room::WalkableAreasOn.
class RoomWalkableArea : public AGS::Common::RoomWalkableAreaDef, public RoomWalkableAreaState
{
public:
    RoomWalkableArea() = default;
    // Starts a walkable area from its definition
    explicit RoomWalkableArea(const AGS::Common::RoomWalkableAreaDef &def) : RoomWalkableAreaDef(def) {}

    // The rows of both parts (util/field_table.h): a list of walkable areas is compared and stored element by element
    static AGS::Common::FieldTable<RoomWalkableArea> Fields();

    // Takes again from the definition what a room state does not keep between visits: every field of the definition
    // but the face direction ratio
    void RebindDefinition(const AGS::Common::RoomWalkableAreaDef &def);
};

// A walk-behind of a room, as the game changes it: its definition's fields, which start as a copy of what the room
// file says. A room state keeps its Baseline between visits, and a save holds it, in 16 bits (PLAN.md 5.12).
class RoomWalkBehind : public AGS::Common::RoomWalkBehindDef
{
public:
    RoomWalkBehind() = default;
    // Starts a walk-behind from its definition
    explicit RoomWalkBehind(const AGS::Common::RoomWalkBehindDef &def) : RoomWalkBehindDef(def) {}

    // The rows of the definition (util/field_table.h), the walk-behind's own table: a list of walk-behinds is compared
    // and stored element by element
    static AGS::Common::FieldTable<RoomWalkBehind> Fields();

    // Takes again from the definition what a room state does not keep between visits: every field of the
    // definition but the baseline
    void RebindDefinition(const AGS::Common::RoomWalkBehindDef &def);
};

// RoomState is the state of one room number, kept between visits and saved for every visited room. Each list of
// entities has the room's number of them: the objects the room file's (BindRoomState sizes the list), the others
// their engine's maximum.
struct RoomState
{
    bool IsVisited = false; // false until the room has been entered once
    std::vector<RoomObject> Objects;
    std::vector<uint8_t> ScriptData; // the room script's global data, kept between visits

    // The live entities of the room, by number; Room::Hotspots... point at them while the room is loaded
    RoomHotspot Hotspots[MAX_ROOM_HOTSPOTS];
    RoomRegion Regions[MAX_ROOM_REGIONS];
    RoomWalkBehind WalkBehinds[MAX_WALK_BEHINDS];
    float FaceDirectionRatio = 0.f; // the room's ratio for turning a walking character left/right or up/down
    RoomWalkableArea WalkAreas[MAX_WALK_AREAS];

    // The room's custom properties' values that the script set during play (Room.SetProperty); the room file's are the
    // definition's Properties
    AGS::Common::StringIMap PropertyOverrides;

    // The background's script shader
    // TODO: a RAII wrapper over managed handle, that auto releases the reference
    int BgShaderID = 0;
    int BgShaderHandle = 0;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<RoomState> Fields();

    // Read and write a state in the legacy save format (the "Room States" component, and the temporary room's state in
    // "Loaded Room State"); the reader first clears the lists that it reads into
    void ReadFromSavegame(AGS::Common::Stream *in, RoomStatSvgVersion cmp_ver);
    void WriteToSavegame(AGS::Common::Stream *out) const;
};

// Retrieves a given room's runtime state. *Allocates* one if it does not exist
RoomState *GetRoomState(int room);
// Retrieves a existing room's runtime state; returns null if one was not allocated
RoomState *GetRoomStateIfExists(int room);
// Deletes particular room's runtime state. This will make the game forget about
// what happened in that room, and make it start anew whenever player enters it again.
void ResetRoomState(int room);
// Deletes all room runtime states.
void ResetRoomStates();
