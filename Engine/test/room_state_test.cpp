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
// The state of a room against its definition: what BindRoomState makes of a
// new state, of a state kept from an earlier visit and of a restored one with
// another number of objects, and what a restored state takes from the room
// file again; a room object's and a room state's save round
// trip, through the "Room States" block; the region and walkable-area values
// that the script changes, in the live entities and not in the definition, and
// the "Loaded Room State" block that saves them; what the hotspots, regions, walk-behinds and
// walkable areas keep between visits and take from the room file again; the
// lists a room reads with no state bound; the 16-bit limits of an
// object's sprite, baseline, blocking width and animation wait and of a
// walk-behind's baseline; the setters of an object's blocking rectangle; an
// object's frame offset after the update (the offset of the view frame it shows,
// animating, set or restored, none for a plain sprite or a frame the views do
// not have); a later
// visit's round trip of every field of the five entities, by their field tables;
// a room state's table, every saved field at every depth, and the record round
// trip of a room state, a move list and an overlay's and an animation's states.
// PLAN.md 5.10's pins, as they are: a room object's tint, light, scaling, audio
// speed, blocking rectangle, move along a path and view animation (its frame
// events through a room script that records them, RecordingScripts), and a
// region's light level.
// The room is made by hand: no room file is read.
//
// The room's pathfinders: what Room.PathFinder and Character.PathFinder see of
// two solid characters, and their restore; a walk in a direction
// (Character.WalkDirection) through the update: its end without a call, a wall
// of another character, the walks it replaces and that replace it, a change of
// speed and of view during it.
// Not tested: load_new_room itself (it reads the room file and the room
// script), RoomObject::RunFrameEvent, and a move that needs the pathfinder or
// the walkable areas (Object.Move, a path that is not ignwal).
//
//=============================================================================
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "game/customproperties.h"
#include "game/dynobj/cc_serializer.h"
#include "game/dynobj/script_motion_path.h"
#include "game/dynobj/script_objects.h"
#include "game/dynobj/script_pathfinder.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_struct_defines.h"
#include "game/navigation/pathfinder_script.h"
#include "game/render/screen_overlay.h"
#include "game/save/savegame.h"
#include "game/save/savegame_blocks.h"
#include "game/save/savegame_internal.h"
#include "game/view_def.h"
#include "game/world/character.h"
#include "game/world/hotspot.h"
#include "game/world/move_list.h"
#include "game/world/object.h"
#include "game/world/region.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_object.h"
#include "game/world/room_state.h"
#include "game/world/view_frame.h"
#include "game/world/walk_behind.h"
#include "game/world/walkable_area.h"
#include "gfx/bitmap.h"
#include "gtest/gtest.h"
#include "script/cc_common.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/script_user_object.h"
#include "test_game.h"
#include "util/field_record.h"
#include "util/field_table.h"
#include "util/memory.h"
#include "util/memorystream.h"
#include "util/stream.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// Compares two event tables or interaction lists: the script module and every handler
void ExpectSameHandlers(const ScriptEventsBase &expected, const ScriptEventsBase &actual, const char *what)
{
    SCOPED_TRACE(what);
    EXPECT_STREQ(expected.GetScriptModule().GetCStr(), actual.GetScriptModule().GetCStr());
    const std::vector<ScriptEventHandler> expected_handlers = expected.GetHandlers();
    const std::vector<ScriptEventHandler> actual_handlers = actual.GetHandlers();
    ASSERT_EQ(expected_handlers.size(), actual_handlers.size());
    for (size_t i = 0; i < expected_handlers.size(); ++i)
    {
        EXPECT_STREQ(expected_handlers[i].FunctionName.GetCStr(), actual_handlers[i].FunctionName.GetCStr())
            << "handler " << i;
        EXPECT_EQ(expected_handlers[i].Enabled, actual_handlers[i].Enabled) << "handler " << i;
        EXPECT_EQ(expected_handlers[i].Checked, actual_handlers[i].Checked) << "handler " << i;
    }
}

// Compares two room objects field by field: the definition part, then the play state. The fields that a save does
// not hold are compared only with with_unsaved: of the definition the id, the script name, the room number, the
// events, the interactions and the custom properties; of the play state the frame offsets of the view frame (set by
// the update). The graphic space is derived from the other fields by UpdateGraphicSpace, and not compared at all.
void ExpectSameObject(const RoomObject &expected, const RoomObject &actual, bool with_unsaved)
{
    // the definition
    if (with_unsaved)
    {
        EXPECT_EQ(expected.ID, actual.ID);
        EXPECT_STREQ(expected.ScriptName.GetCStr(), actual.ScriptName.GetCStr());
        EXPECT_EQ(expected.Room, actual.Room);
        ExpectSameHandlers(expected.GetEvents(), actual.GetEvents(), "events");
        ExpectSameHandlers(expected.Interactions, actual.Interactions, "interactions");
        EXPECT_EQ(expected.Properties, actual.Properties);
    }
    EXPECT_EQ(expected.X, actual.X);
    EXPECT_EQ(expected.Y, actual.Y);
    EXPECT_EQ(expected.Sprite, actual.Sprite);
    EXPECT_EQ(expected.BlendMode, actual.BlendMode);
    EXPECT_EQ(expected.Baseline, actual.Baseline);
    EXPECT_EQ(expected.Opacity, actual.Opacity);
    EXPECT_EQ(expected.Flags, actual.Flags);
    EXPECT_STREQ(expected.Name.GetCStr(), actual.Name.GetCStr());
    EXPECT_EQ(expected.BlockingRect.GetWidth(), actual.BlockingRect.GetWidth());
    EXPECT_EQ(expected.BlockingRect.GetHeight(), actual.BlockingRect.GetHeight());
    EXPECT_EQ(expected.BlockingRect.Left, actual.BlockingRect.Left);
    EXPECT_EQ(expected.BlockingRect.Top, actual.BlockingRect.Top);
    EXPECT_EQ(expected.GraphicAnchor, actual.GraphicAnchor);
    EXPECT_EQ(expected.GraphicOffset, actual.GraphicOffset);
    // the play state
    if (with_unsaved)
    {
        EXPECT_EQ(expected.FrameOffsetX, actual.FrameOffsetX);
        EXPECT_EQ(expected.FrameOffsetY, actual.FrameOffsetY);
    }
    EXPECT_EQ(expected.TintRed, actual.TintRed);
    EXPECT_EQ(expected.TintGreen, actual.TintGreen);
    EXPECT_EQ(expected.TintBlue, actual.TintBlue);
    EXPECT_EQ(expected.TintLevel, actual.TintLevel);
    EXPECT_EQ(expected.TintLight, actual.TintLight);
    EXPECT_EQ(expected.Scale, actual.Scale);
    EXPECT_EQ(expected.Pivot, actual.Pivot);
    EXPECT_EQ(expected.PivotOffset, actual.PivotOffset);
    EXPECT_EQ(expected.SpriteWidth, actual.SpriteWidth);
    EXPECT_EQ(expected.SpriteHeight, actual.SpriteHeight);
    EXPECT_EQ(expected.Width, actual.Width);
    EXPECT_EQ(expected.Height, actual.Height);
    EXPECT_EQ(expected.View, actual.View);
    EXPECT_EQ(expected.Loop, actual.Loop);
    EXPECT_EQ(expected.Frame, actual.Frame);
    EXPECT_EQ(expected.AnimWait, actual.AnimWait);
    EXPECT_EQ(expected.MoveListID, actual.MoveListID);
    for (const String &line : DiffFields(expected.Anim, actual.Anim))
        ADD_FAILURE() << "anim: " << line.GetCStr();
    EXPECT_EQ(expected.AnimationVolume, actual.AnimationVolume);
    EXPECT_EQ(expected.AudioPanning, actual.AudioPanning);
    EXPECT_EQ(expected.AudioSpeed, actual.AudioSpeed);
    EXPECT_EQ(expected.ShaderID, actual.ShaderID);
    EXPECT_EQ(expected.ShaderHandle, actual.ShaderHandle);
    EXPECT_EQ(expected.Rotation, actual.Rotation);
    EXPECT_EQ(expected.MoveListHandle, actual.MoveListHandle);
}

// Gives every field that a save holds of an object a value of its own, different for each seed; the width and height
// also make the sprite size that the read derives from them
void SetSavedFields(RoomObject &obj, int seed)
{
    obj.X = 100 + seed;
    obj.Y = 200 + seed;
    obj.Opacity = 120 + seed;
    obj.TintRed = static_cast<int16_t>(11 + seed);
    obj.TintGreen = static_cast<int16_t>(12 + seed);
    obj.TintBlue = static_cast<int16_t>(13 + seed);
    obj.TintLevel = static_cast<int16_t>(14 + seed);
    obj.TintLight = static_cast<int16_t>(15 + seed);
    obj.Scale = ScaleFromPercent(80 + seed);
    obj.Width = static_cast<int16_t>(33 + seed);
    obj.Height = static_cast<int16_t>(44 + seed);
    obj.SpriteWidth = obj.Width;
    obj.SpriteHeight = obj.Height;
    obj.Sprite = 555 + seed;
    obj.Baseline = static_cast<int16_t>(66 + seed);
    obj.View = static_cast<uint16_t>(2 + seed);
    obj.Loop = static_cast<uint16_t>(1 + seed);
    obj.Frame = static_cast<uint16_t>(3 + seed);
    obj.AnimWait = static_cast<int16_t>(4 + seed);
    obj.MoveListID = static_cast<int16_t>(5 + seed);
    // a delay above 8 bits: the save has an 8-bit and a 16-bit copy, the read takes the second
    obj.Anim = ViewAnimateParams(kAnimFlow_RepeatAlternate, kAnimDirBackward, kAnimDirForward, 300 + seed, 60 + seed);
    obj.Flags = OBJF_ENABLED | OBJF_VISIBLE | OBJF_HASTINT | (seed << 16);
    obj.BlockingRect = RectWH(-23 - seed, 24 + seed, 21 + seed, 22 + seed);
    obj.AnimationVolume = 70 + seed;
    obj.AudioPanning = -40 + seed;
    obj.AudioSpeed = 1500 + seed;
    obj.Name = String::FromFormat("Saved thing %d", seed);
    obj.BlendMode = kBlend_Multiply;
    obj.ShaderID = 3 + seed;
    obj.ShaderHandle = 14 + seed;
    obj.Rotation = 45.5f + seed;
    obj.Pivot = Pointf(0.25f, 0.75f + seed);
    obj.GraphicAnchor = Pointf(0.5f, 0.125f + seed);
    obj.MoveListHandle = 12 + seed;
    obj.GraphicOffset = Point(-7 - seed, 9 + seed);
    obj.PivotOffset = Point(2 + seed, -3 - seed);
}

// Gives the current game, for its lifetime, views and sprites that the tests' objects show (SetSavedFields', the
// definition's, SpriteAboveInt16RoundTrips' 40000): a restore gives an object that shows a view frame or a sprite that
// the game lacks a new object's view and sprite 0 (FinishRestoredRoomObject)
class GameWithTheObjectsContent
{
public:
    GameWithTheObjectsContent()
    {
        Game &game = Game::Current();
        _wasViews.swap(game.Views);
        _wasSpriteInfos.swap(game.SpriteInfos);
        game.Views.resize(4);
        for (View &view : game.Views)
        {
            view.Initialize(3);
            for (ViewLoop &loop : view.Loops)
                loop.Initialize(5);
        }
        game.SpriteInfos.assign(40001, SpriteInfo(10, 20, 32, 0u));
    }
    ~GameWithTheObjectsContent()
    {
        Game &game = Game::Current();
        game.Views.swap(_wasViews);
        game.SpriteInfos.swap(_wasSpriteInfos);
    }
    GameWithTheObjectsContent(const GameWithTheObjectsContent &) = delete;
    GameWithTheObjectsContent &operator=(const GameWithTheObjectsContent &) = delete;

    // Gives an object whose fields AlterFields changed (the view to NoView's neighbour) a view frame and a sprite that
    // the game has, other than a new object's
    static void Show(RoomObject &obj)
    {
        obj.View = 1;
        obj.Loop = 2;
        obj.Frame = 4;
        obj.Sprite = 555;
    }

private:
    std::vector<View> _wasViews;
    std::vector<SpriteInfo> _wasSpriteInfos;
};

// The room number under which WriteState and ReadState save and restore a state in the current game
const int kSavedRoom = 7;

// Saves a visited room state as a save holds it: the "Room States" block (SavegameBlocks::WriteAll) of the current
// game with the state as its room kSavedRoom's (the block holds the visited rooms only); the game's own state of that
// room is put back
std::vector<uint8_t> WriteState(const RoomState &state)
{
    EXPECT_TRUE(state.IsVisited) << "a save holds the states of the rooms visited";
    Game &game = Game::Current();
    std::unique_ptr<RoomState> was = std::move(game.RoomStates[kSavedRoom]);
    game.RoomStates[kSavedRoom] = std::make_unique<RoomState>(state);
    std::vector<uint8_t> buf;
    {
        Stream out(std::make_unique<VectorStream>(buf, kStream_Write));
        HSaveError err = SavegameBlocks::WriteAll(&out, kSaveCmp_Rooms, false, 0u, nullptr);
        EXPECT_TRUE(static_cast<bool>(err)) << (err ? "" : err->FullMessage().GetCStr());
    }
    game.RoomStates[kSavedRoom] = std::move(was);
    return buf;
}

// Reads a room state that WriteState saved into state, by the block's reader (SavegameBlocks::ReadAll); returns whether
// the read succeeded, which requires it to take the whole block
bool ReadState(const std::vector<uint8_t> &buf, RoomState &state)
{
    Game &game = Game::Current();
    std::unique_ptr<RoomState> was = std::move(game.RoomStates[kSavedRoom]);
    Stream in(std::make_unique<VectorStream>(buf));
    PreservedParams pp;
    RestoredData r_data;
    HSaveError err = SavegameBlocks::ReadAll(&in, kSaveRev_Current, kSaveCmp_Rooms, pp, r_data);
    EXPECT_TRUE(static_cast<bool>(err)) << (err ? "" : err->FullMessage().GetCStr());
    const bool read = err && game.RoomStates[kSavedRoom];
    if (read)
        state = std::move(*game.RoomStates[kSavedRoom]);
    game.RoomStates[kSavedRoom] = std::move(was);
    return read;
}

// A visited room state that holds the object alone
RoomState StateOfObject(const RoomObject &obj)
{
    RoomState state;
    state.IsVisited = true;
    state.Objects.push_back(obj);
    return state;
}

// Gives the definition fields that a save does not hold, but for the id and the room number, values made of the
// name and the index: the script name o<name><i>, an event handler, an interaction, a custom property
void SetUnsavedFields(RoomObjectDef &def, const char *name, int i)
{
    def.ScriptName = String::FromFormat("o%s%d", name, i);
    def.GetEvents().SetScriptModule(String::FromFormat("%s.asc", name));
    def.GetEvents().SetHandler(kRoomObjectEvent_OnFrameEvent, String::FromFormat("o%s%d_OnFrame", name, i));
    def.Interactions.SetScriptModule(String::FromFormat("%s.asc", name));
    def.Interactions.SetHandlers(std::vector<ScriptEventHandler>{
        ScriptEventHandler(), ScriptEventHandler(String::FromFormat("o%s%d_Look", name, i))});
    def.Properties["Weight"] = String::FromFormat("%d", i);
}

const int kObjectCount = 3;

// Compares the live hotspots, regions, walk-behinds and walkable areas of a state with their definitions, field by
// field, but for the fields that a room state keeps between visits (a hotspot's name, a walk-behind's baseline, a
// walkable area's face direction ratio) and the play state
void ExpectEntitiesTakeTheDefinition(const RoomState &state, const RoomDef &def)
{
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        SCOPED_TRACE(testing::Message() << "hotspot " << i);
        const RoomHotspotDef &expected = def.Hotspots[i];
        const RoomHotspot &actual = state.Hotspots[i];
        EXPECT_EQ(expected.ID, actual.ID);
        EXPECT_STREQ(expected.ScriptName.GetCStr(), actual.ScriptName.GetCStr());
        ExpectSameHandlers(expected.GetEvents(), actual.GetEvents(), "events");
        ExpectSameHandlers(expected.Interactions, actual.Interactions, "interactions");
        EXPECT_EQ(expected.Properties, actual.Properties);
        EXPECT_EQ(expected.WalkTo, actual.WalkTo);
    }
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        SCOPED_TRACE(testing::Message() << "region " << i);
        const RoomRegionDef &expected = def.Regions[i];
        const RoomRegion &actual = state.Regions[i];
        EXPECT_EQ(expected.ID, actual.ID);
        EXPECT_STREQ(expected.ScriptName.GetCStr(), actual.ScriptName.GetCStr());
        ExpectSameHandlers(expected.GetEvents(), actual.GetEvents(), "events");
        ExpectSameHandlers(expected.Interactions, actual.Interactions, "interactions");
        EXPECT_EQ(expected.Properties, actual.Properties);
        EXPECT_EQ(expected.Light, actual.Light);
        EXPECT_EQ(expected.Tint, actual.Tint);
    }
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
    {
        SCOPED_TRACE(testing::Message() << "walk-behind " << i);
        EXPECT_EQ(def.WalkBehinds[i].ID, state.WalkBehinds[i].ID);
        EXPECT_STREQ(def.WalkBehinds[i].ScriptName.GetCStr(), state.WalkBehinds[i].ScriptName.GetCStr());
    }
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        SCOPED_TRACE(testing::Message() << "walkable area " << i);
        const RoomWalkableAreaDef &expected = def.WalkAreas[i];
        const RoomWalkableArea &actual = state.WalkAreas[i];
        EXPECT_EQ(expected.ID, actual.ID);
        EXPECT_STREQ(expected.ScriptName.GetCStr(), actual.ScriptName.GetCStr());
        EXPECT_EQ(expected.CharacterView, actual.CharacterView);
        EXPECT_EQ(expected.ScalingFar, actual.ScalingFar);
        EXPECT_EQ(expected.ScalingNear, actual.ScalingNear);
        EXPECT_EQ(expected.PlayerView, actual.PlayerView);
        EXPECT_EQ(expected.Top, actual.Top);
        EXPECT_EQ(expected.Bottom, actual.Bottom);
        EXPECT_EQ(expected.Properties, actual.Properties);
    }
}

// The fields in which a live entity of a room differs from the expected one, a line each, by the tables of its two
// parts: every field but the opaque and the derived ones (computed by the update). State is void for an entity without
// a play state.
template <typename Def, typename State = void, typename Entity>
std::string LostFields(const Entity &expected, const Entity &actual)
{
    std::string lines;
    for (const String &line : DiffFields<Def>(expected, actual, false))
        lines += std::string(line.GetCStr()) + "\n";
    if constexpr (!std::is_void_v<State>)
    {
        for (const String &line : DiffFields<State>(expected, actual, false))
            lines += std::string(line.GetCStr()) + "\n";
    }
    return lines;
}

// Changes the fields of a role in both parts of a live entity of a room (AlterFields)
template <typename Def, typename State = void, typename Entity>
void AlterEntity(Entity &entity, FieldRole role)
{
    AlterFields<Def>(entity, role);
    if constexpr (!std::is_void_v<State>)
        AlterFields<State>(entity, role);
}

} // namespace

// Fixture: a room of its own as Room::Current(), with a definition made by hand (MakeDefinition) and a new state
// as room.State. The engine globals it touches, all reset in TearDown or by the fixture's destruction:
// - Room::Current(): the fixture's room
// - Game::DisplayedRoom: set by the tests of the "Loaded Room State" component
// - Game::Views, Game::SpriteInfos: GameWithTheObjectsContent's
class LoadedRoom : public ::testing::Test
{
protected:
    void SetUp() override
    {
        _wasRoom = Room::SetCurrent(&_room);
        _wasDisplayedRoom = Game::Current().DisplayedRoom;
        MakeDefinition(kObjectCount);
        _room.SetState(&_state);
    }

    void TearDown() override
    {
        Game::Current().DisplayedRoom = _wasDisplayedRoom;
        Room::SetCurrent(_wasRoom);
    }

    // The room's definition, which the test writes as the room file reader would (the engine reads it through
    // Room::Def(), which is const)
    RoomDef &Definition() { return _room; }

    // The room's definition: object_count objects, and in every hotspot, region, walk-behind and walkable area values
    // of its own; walkable area 2 spans the mask rows 10 to 30
    void MakeDefinition(int object_count)
    {
        Definition().Objects.clear();
        Definition().Objects.resize(object_count);
        for (int i = 0; i < object_count; ++i)
        {
            RoomObjectDef &def = Definition().Objects[i];
            def.ID = i;
            def.Room = 7;
            SetUnsavedFields(def, "Thing", i);
            def.X = 10 + i;
            def.Y = 20 + i;
            def.Sprite = 30 + i;
            def.BlendMode = kBlend_Add;
            def.Baseline = 40 + i;
            def.Opacity = 50 + i;
            def.Flags = OBJF_ENABLED | OBJF_VISIBLE | (i << 16);
            def.Name = String::FromFormat("Thing %d", i);
            def.BlockingRect = RectWH(60 + i, 70 + i, 80 + i, 90 + i);
            def.GraphicAnchor = Pointf(0.5f, 0.25f * i);
            def.GraphicOffset = Point(-3 - i, 7 + i);
        }
        for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        {
            RoomHotspotDef &def = Definition().Hotspots[i];
            def.ID = i;
            def.ScriptName = String::FromFormat("hHotspot%d", i);
            def.GetEvents().SetScriptModule("room.asc");
            def.GetEvents().SetHandler(kHotspotEvent_MouseOver, String::FromFormat("hHotspot%d_MouseOver", i));
            def.Interactions.SetScriptModule("room.asc");
            def.Interactions.SetHandlers(
                std::vector<ScriptEventHandler>{ScriptEventHandler(String::FromFormat("hHotspot%d_Look", i))});
            def.Properties["Smell"] = String::FromFormat("%d", i);
            def.Name = String::FromFormat("Hotspot %d", i);
            def.WalkTo = Point(5 + i, 6 + i);
        }
        for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        {
            RoomRegionDef &def = Definition().Regions[i];
            def.ID = i;
            def.ScriptName = String::FromFormat("region%d", i);
            def.GetEvents().SetScriptModule("room.asc");
            def.GetEvents().SetHandler(kRegionEvent_WalkOn, String::FromFormat("region%d_WalkOn", i));
            def.Properties["Wet"] = String::FromFormat("%d", i);
            // a light level in the even regions, a tint in the odd ones
            def.Light = (i % 2) == 0 ? -20 - i : 30 + i;
            def.Tint = (i % 2) == 0 ? 0 : (10 + i) | (20 << 8) | (30 << 16) | (40 << 24);
        }
        for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        {
            RoomWalkBehindDef &def = Definition().WalkBehinds[i];
            def.ID = i;
            def.ScriptName = String::FromFormat("walkbehind%d", i);
            def.Baseline = 500 + i;
        }
        for (int i = 0; i < MAX_WALK_AREAS; ++i)
        {
            RoomWalkableAreaDef &def = Definition().WalkAreas[i];
            def.ID = i;
            def.ScriptName = String::FromFormat("walkarea%d", i);
            def.CharacterView = 2 + i;
            def.ScalingFar = -10 - i;
            def.ScalingNear = 10 + i;
            def.PlayerView = 3 + i;
            def.FaceDirectionRatio = 0.5f + i;
            def.Properties["Slippery"] = String::FromFormat("%d", i);
        }
        Definition().WalkAreas[2].Top = 10;
        Definition().WalkAreas[2].Bottom = 30;
        _room.Options.FaceDirectionRatio = 1.25f;
    }

    // The object the first visit makes of object i of MakeDefinition
    static RoomObject FirstVisitObject(int i)
    {
        RoomObject obj;
        obj.ID = i;
        obj.Room = 7;
        SetUnsavedFields(obj, "Thing", i);
        obj.X = 10 + i;
        obj.Y = 20 + i;
        obj.Sprite = 30 + i;
        obj.BlendMode = kBlend_Add;
        obj.Baseline = static_cast<int16_t>(40 + i);
        obj.Opacity = 50 + i;
        obj.Flags = OBJF_ENABLED | OBJF_VISIBLE | (i << 16);
        obj.Name = String::FromFormat("Thing %d", i);
        obj.BlockingRect = RectWH(60 + i, 70 + i, 80 + i, 90 + i);
        obj.GraphicAnchor = Pointf(0.5f, 0.25f * i);
        obj.GraphicOffset = Point(-3 - i, 7 + i);
        return obj;
    }

    // A later visit's round trip of the entity that pick finds in a room state: the entity of a new state bound to the
    // definition (the first visit) gets the saved fields and the fields from the definition of its two parts altered
    // (AlterFields: what the game changed during the visit), the state is saved and restored into a second one, which
    // is bound to the definition, unaltered, as a later visit does. Returns the fields of the restored entity that
    // differ from the expected one (LostFields), which has the altered values in its saved fields and the definition's
    // in its fields from the definition: a saved field the save lost, or a field from the definition that the bind did
    // not give again.
    template <typename Entity, typename Def, typename State = void, typename Pick>
    std::string RoundTripLosses(Pick pick)
    {
        BindRoomState(_room);
        Entity &entity = pick(_state);
        Entity expected = entity;
        AlterEntity<Def, State>(expected, FieldRole::Saved);
        EXPECT_NE("", (LostFields<Def, State>(entity, expected))) << "the entity has no saved field to alter";
        AlterEntity<Def, State>(entity, FieldRole::Saved);
        AlterEntity<Def, State>(entity, FieldRole::FromDefinition);
        EXPECT_NE("", (LostFields<Def, State>(expected, entity))) << "the entity has no field from the definition";
        if constexpr (std::is_same_v<Entity, RoomObject>)
        {
            GameWithTheObjectsContent::Show(expected);
            GameWithTheObjectsContent::Show(entity);
        }

        RoomState restored;
        EXPECT_TRUE(ReadState(WriteState(_state), restored)) << "the read did not take the whole stream";
        _room.SetState(&restored);
        EXPECT_FALSE(BindRoomState(_room));
        const std::string lost = LostFields<Def, State>(expected, pick(restored));
        _room.SetState(&_state);
        return lost;
    }

    // the views and sprites that the objects show (a test fixture below may give the game others)
    GameWithTheObjectsContent _content;
    Room _room;
    RoomState _state;
    Room *_wasRoom = nullptr;
    int _wasDisplayedRoom = 0;
};

TEST_F(LoadedRoom, FirstVisitTakesTheDefinition)
{
    EXPECT_TRUE(BindRoomState(_room));

    ASSERT_EQ(static_cast<size_t>(kObjectCount), _state.Objects.size());
    EXPECT_EQ(&_state.Objects[0], _room.Objects);
    for (int i = 0; i < kObjectCount; ++i)
    {
        SCOPED_TRACE(testing::Message() << "object " << i);
        const RoomObject &obj = _state.Objects[i];
        ExpectSameObject(FirstVisitObject(i), obj, true);
        // the play state starts as a new object's
        EXPECT_EQ(RoomObject::NoView, obj.View);
        EXPECT_FALSE(obj.IsMoving());
        EXPECT_FALSE(obj.is_animating());
        EXPECT_EQ(1.f, obj.Scale);
        EXPECT_TRUE(obj.PropertyOverrides.empty());
    }
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        EXPECT_TRUE(_state.Hotspots[i].IsEnabled) << "hotspot " << i;
        EXPECT_STREQ(String::FromFormat("Hotspot %d", i).GetCStr(), _state.Hotspots[i].Name.GetCStr());
        EXPECT_TRUE(_state.Hotspots[i].PropertyOverrides.empty()) << "hotspot " << i;
    }
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        EXPECT_EQ(1, _state.Regions[i].IsEnabled) << "region " << i;
        EXPECT_TRUE(_state.Regions[i].PropertyOverrides.empty()) << "region " << i;
    }
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        EXPECT_EQ(500 + i, _state.WalkBehinds[i].Baseline) << "walk-behind " << i;
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        EXPECT_EQ(0.5f + i, _state.WalkAreas[i].FaceDirectionRatio) << "walkable area " << i;
        EXPECT_TRUE(_state.WalkAreas[i].PropertyOverrides.empty()) << "walkable area " << i;
    }
    EXPECT_TRUE(_state.PropertyOverrides.empty());
    ExpectEntitiesTakeTheDefinition(_state, _room.Def());
    // the room reads the lists of the bound state
    EXPECT_EQ(&_state.Hotspots[0], _room.Hotspots);
    EXPECT_EQ(&_state.Regions[0], _room.Regions);
    EXPECT_EQ(&_state.WalkAreas[0], _room.WalkAreas);
    EXPECT_EQ(&_state.WalkBehinds[0], _room.WalkBehinds);
    EXPECT_EQ(1.25f, _state.FaceDirectionRatio);
    EXPECT_TRUE(_state.IsVisited);
}

TEST_F(LoadedRoom, SpriteOutsideTheInternalRangeBecomesZero)
{
    Definition().Objects[0].Sprite = 65535;
    Definition().Objects[1].Sprite = 65536;
    Definition().Objects[2].Sprite = -5;
    BindRoomState(_room);
    EXPECT_EQ(65535, _state.Objects[0].Sprite);
    EXPECT_EQ(0, _state.Objects[1].Sprite);
    EXPECT_EQ(0, _state.Objects[2].Sprite);
}

TEST_F(LoadedRoom, LaterVisitKeepsTheState)
{
    BindRoomState(_room);
    // what the game changed during the first visit
    ScriptObject obj1;
    obj1.id = 1;
    Object_SetPosition(&obj1, 111, 222);
    Object_SetName(&obj1, "Moved thing");
    Object_SetVisible(&obj1, false);
    ScriptHotspot hotspot4;
    hotspot4.id = 4;
    Hotspot_SetEnabled(&hotspot4, 0);
    Hotspot_SetName(&hotspot4, "Renamed hotspot");
    ScriptRegion region5;
    region5.id = 5;
    Region_SetEnabled(&region5, 0);
    ScriptWalkbehind walkbehind6;
    walkbehind6.id = 6;
    Walkbehind_SetBaseline(&walkbehind6, 333);
    // the custom properties' values that the script set
    _state.Objects[1].PropertyOverrides["Weight"] = "9";
    _state.Hotspots[4].PropertyOverrides["Smell"] = "sweet";
    _state.Regions[5].PropertyOverrides["Wet"] = "1";
    _state.WalkAreas[2].PropertyOverrides["Slippery"] = "yes";
    _state.PropertyOverrides["Mood"] = "gloomy";
    const RoomObject changed = _state.Objects[1];
    // what the state must save after the next load: the same, the walkable areas' face direction ratio included,
    // although the room file below gives another one (9): a room state keeps it between visits (the user's decision
    // of 2026-11-16)
    const std::vector<uint8_t> before = WriteState(_state);

    // the room is loaded again, from a file that says otherwise for every value the state keeps
    MakeDefinition(kObjectCount);
    for (RoomObjectDef &def : Definition().Objects)
    {
        def.X += 1000;
        def.Y += 1000;
        def.Sprite += 1000;
        def.BlendMode = kBlend_Darken;
        def.Baseline += 1000;
        def.Opacity = 1;
        def.Flags = OBJF_ENABLED | OBJF_VISIBLE | OBJF_SOLID;
        def.Name = "Other";
        def.BlockingRect = RectWH(1, 2, 3, 4);
        def.GraphicAnchor = Pointf(1.f, 1.f);
        def.GraphicOffset = Point(1, 1);
    }
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        Definition().Hotspots[i].Name = "Other";
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        Definition().WalkBehinds[i].Baseline = 9;
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
        Definition().WalkAreas[i].FaceDirectionRatio = 9.f;
    _room.Options.FaceDirectionRatio = 9.f;
    _room.Objects = nullptr;
    EXPECT_FALSE(BindRoomState(_room));

    ASSERT_EQ(static_cast<size_t>(kObjectCount), _state.Objects.size());
    EXPECT_EQ(&_state.Objects[0], _room.Objects);
    EXPECT_TRUE(before == WriteState(_state)) << "the state changed";
    ExpectSameObject(changed, _state.Objects[1], true);
    EXPECT_EQ(111, _state.Objects[1].X);
    EXPECT_FALSE(_state.Objects[1].is_visible());
    EXPECT_FALSE(_state.Hotspots[4].IsEnabled);
    EXPECT_STREQ("Renamed hotspot", _state.Hotspots[4].Name.GetCStr());
    EXPECT_EQ(0, _state.Regions[5].IsEnabled);
    EXPECT_EQ(333, _state.WalkBehinds[6].Baseline);
    EXPECT_TRUE(_state.IsVisited);
    EXPECT_STREQ("9", _state.Objects[1].PropertyOverrides["Weight"].GetCStr());
    EXPECT_TRUE(_state.Objects[0].PropertyOverrides.empty());
    EXPECT_STREQ("sweet", _state.Hotspots[4].PropertyOverrides["Smell"].GetCStr());
    EXPECT_STREQ("1", _state.Regions[5].PropertyOverrides["Wet"].GetCStr());
    EXPECT_STREQ("yes", _state.WalkAreas[2].PropertyOverrides["Slippery"].GetCStr());
    EXPECT_STREQ("gloomy", _state.PropertyOverrides["Mood"].GetCStr());
}

// What a room state does not keep between visits is taken from the room file again at the next load: a region's light
// level and tint and a walkable area's scaling, which the script changed during the visit (they live as long as the
// room is loaded); what it keeps stays: a hotspot's name and flag, a region's flag, a walk-behind's baseline, and a
// walkable area's face direction ratio (taken from the room file again before the user's decision of 2026-11-16)
TEST_F(LoadedRoom, LaterVisitTakesTheRegionsAndWalkableAreasFromTheDefinitionAgain)
{
    BindRoomState(_room);
    // region 2 has a light level in the room file, region 3 a tint
    ScriptRegion region2;
    region2.id = 2;
    Region_SetLightLevel(&region2, 100);
    ScriptRegion region3;
    region3.id = 3;
    Region_Tint(&region3, 1, 2, 3, 4, 5);
    ScriptRegion region5;
    region5.id = 5;
    Region_SetEnabled(&region5, 0);
    SetAreaScaling(2, 50, 150);
    ScriptWalkableArea area3;
    area3.id = 3;
    Walkarea_SetFaceDirectionRatio(&area3, 7.5f);
    ScriptHotspot hotspot4;
    hotspot4.id = 4;
    Hotspot_SetEnabled(&hotspot4, 0);
    Hotspot_SetName(&hotspot4, "Renamed hotspot");
    ScriptWalkbehind walkbehind6;
    walkbehind6.id = 6;
    Walkbehind_SetBaseline(&walkbehind6, 333);
    ASSERT_EQ(100, Region_GetLightLevel(&region2));
    ASSERT_EQ(1, Region_GetTintRed(&region3));
    ASSERT_EQ(-50, _room.WalkAreas[2].ScalingFar);
    ASSERT_EQ(7.5f, _room.WalkAreas[3].FaceDirectionRatio);

    // the room is left, and entered again
    _room.SetState(nullptr);
    _room.SetState(&_state);
    EXPECT_FALSE(BindRoomState(_room));

    ExpectEntitiesTakeTheDefinition(_state, _room.Def());
    EXPECT_EQ(-22, Region_GetLightLevel(&region2));
    EXPECT_EQ(0, Region_GetTintEnabled(&region2));
    EXPECT_EQ(1, Region_GetTintEnabled(&region3));
    EXPECT_EQ(13, Region_GetTintRed(&region3));
    EXPECT_EQ(40, Region_GetTintSaturation(&region3));
    EXPECT_EQ(33, Region_GetTintLuminance(&region3));
    EXPECT_EQ(0, Region_GetLightLevel(&region3));
    ScriptWalkableArea area2;
    area2.id = 2;
    EXPECT_EQ(-12, Walkarea_GetScalingMin(&area2));
    EXPECT_EQ(12, Walkarea_GetScalingMax(&area2));
    // kept
    EXPECT_EQ(7.5f, Walkarea_GetFaceDirectionRatio(&area3));
    EXPECT_FALSE(_state.Hotspots[4].IsEnabled);
    EXPECT_STREQ("Renamed hotspot", _state.Hotspots[4].Name.GetCStr());
    EXPECT_EQ(0, Region_GetEnabled(&region5));
    EXPECT_EQ(333, Walkbehind_GetBaseline(&walkbehind6));
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        EXPECT_EQ(i != 4, _state.Hotspots[i].IsEnabled) << "hotspot " << i;
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        EXPECT_EQ(i != 5 ? 1 : 0, _state.Regions[i].IsEnabled) << "region " << i;
}

// A walkable area's face direction ratio is kept by the room state between visits, as a hotspot's name is (the user's
// decision of 2026-11-16): the value a script set, and for the other areas the first visit's, whatever the room file
// says at the next load
TEST_F(LoadedRoom, LaterVisitKeepsTheWalkableAreasFaceDirectionRatio)
{
    BindRoomState(_room);
    ScriptWalkableArea area3;
    area3.id = 3;
    Walkarea_SetFaceDirectionRatio(&area3, 7.5f);

    // the room is left, and entered again, its file giving other ratios
    Definition().WalkAreas[3].FaceDirectionRatio = 9.f;
    Definition().WalkAreas[4].FaceDirectionRatio = 9.f;
    _room.SetState(nullptr);
    _room.SetState(&_state);
    EXPECT_FALSE(BindRoomState(_room));

    EXPECT_EQ(7.5f, Walkarea_GetFaceDirectionRatio(&area3));
    EXPECT_EQ(4.5f, _state.WalkAreas[4].FaceDirectionRatio);
    EXPECT_EQ(2.5f, _state.WalkAreas[2].FaceDirectionRatio);
}

// The ratio a script set comes back from a save made in the room: the state restored and bound to the room keeps it
TEST_F(LoadedRoom, RestoredStateKeepsTheWalkableAreasFaceDirectionRatio)
{
    BindRoomState(_room);
    ScriptWalkableArea area3;
    area3.id = 3;
    Walkarea_SetFaceDirectionRatio(&area3, 7.5f);
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));

    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));

    EXPECT_EQ(7.5f, Walkarea_GetFaceDirectionRatio(&area3));
    EXPECT_EQ(2.5f, restored.WalkAreas[2].FaceDirectionRatio);
}

// A state restored from a save holds of the hotspots, regions, walk-behinds and walkable areas what a room state keeps,
// and their script names, which a restore checks against the room file's; bound to the room, each takes the rest from
// the definition: events, interactions, properties
TEST_F(LoadedRoom, RestoredStateTakesTheEntitiesDefinitions)
{
    BindRoomState(_room);
    ScriptHotspot hotspot4;
    hotspot4.id = 4;
    Hotspot_SetName(&hotspot4, "Renamed hotspot");
    ScriptWalkbehind walkbehind6;
    walkbehind6.id = 6;
    Walkbehind_SetBaseline(&walkbehind6, 333);
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        EXPECT_STREQ(String::FromFormat("hHotspot%d", i).GetCStr(), restored.Hotspots[i].ScriptName.GetCStr())
            << "hotspot " << i << " as restored";
        EXPECT_FALSE(restored.Hotspots[i].GetEvents().HasHandler(kHotspotEvent_MouseOver));
    }
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        EXPECT_STREQ(String::FromFormat("region%d", i).GetCStr(), restored.Regions[i].ScriptName.GetCStr())
            << "region " << i << " as restored";

    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));

    ExpectEntitiesTakeTheDefinition(restored, _room.Def());
    EXPECT_STREQ("hHotspot4", restored.Hotspots[4].ScriptName.GetCStr());
    EXPECT_STREQ("hHotspot4_MouseOver",
                 restored.Hotspots[4].GetEvents().GetHandler(kHotspotEvent_MouseOver).FunctionName.GetCStr());
    EXPECT_STREQ("region7_WalkOn",
                 restored.Regions[7].GetEvents().GetHandler(kRegionEvent_WalkOn).FunctionName.GetCStr());
    // the saved values are kept
    EXPECT_STREQ("Renamed hotspot", restored.Hotspots[4].Name.GetCStr());
    EXPECT_STREQ("Hotspot 5", restored.Hotspots[5].Name.GetCStr());
    EXPECT_EQ(333, restored.WalkBehinds[6].Baseline);
    EXPECT_EQ(507, restored.WalkBehinds[7].Baseline);
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        EXPECT_TRUE(restored.Hotspots[i].IsEnabled) << "hotspot " << i;
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        EXPECT_EQ(1, restored.Regions[i].IsEnabled) << "region " << i;
}

// With no state bound the four lists are those of TempState, never nullptr; the placeholder room, used while no room
// is loaded, makes them copies of its definition without marking the state visited
TEST_F(LoadedRoom, UnboundRoomReadsTheListsOfTheTemporaryState)
{
    BindRoomState(_room);
    _room.SetState(nullptr);
    EXPECT_EQ(nullptr, _room.State);
    EXPECT_EQ(nullptr, _room.Objects);
    EXPECT_EQ(&_room.TempState.Hotspots[0], _room.Hotspots);
    EXPECT_EQ(&_room.TempState.Regions[0], _room.Regions);
    EXPECT_EQ(&_room.TempState.WalkAreas[0], _room.WalkAreas);
    EXPECT_EQ(&_room.TempState.WalkBehinds[0], _room.WalkBehinds);
    ScriptRegion region3;
    region3.id = 3;
    EXPECT_EQ(0, Region_GetLightLevel(&region3));
    EXPECT_EQ(0, Region_GetEnabled(&region3));

    set_room_placeholder();
    EXPECT_EQ(&_room.TempState, _room.State);
    EXPECT_EQ(nullptr, _room.Objects);
    EXPECT_EQ(&_room.TempState.Hotspots[0], _room.Hotspots);
    EXPECT_FALSE(_room.TempState.IsVisited);
    ExpectEntitiesTakeTheDefinition(_room.TempState, _room.Def());
    // the placeholder's definition has the defaults
    EXPECT_TRUE(_room.Def().Hotspots[1].ScriptName.IsEmpty());
    EXPECT_EQ(NOT_VECTOR_SCALED, _room.WalkAreas[1].ScalingNear);
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        EXPECT_FALSE(_room.Hotspots[i].IsEnabled) << "hotspot " << i;
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        EXPECT_EQ(0, _room.Regions[i].IsEnabled) << "region " << i;
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        EXPECT_EQ(0, _room.WalkBehinds[i].Baseline) << "walk-behind " << i;
}

// The script functions that change a region's light level and tint and a walkable area's scaling and face direction
// ratio write the live entity: the room's definition stays as loaded
TEST_F(LoadedRoom, ScriptFunctionsLeaveTheDefinitionUntouched)
{
    BindRoomState(_room);
    // region 2 has a light level in the room file, region 3 a tint
    ScriptRegion region2;
    region2.id = 2;
    Region_SetLightLevel(&region2, 100); // SetAreaLightLevel
    ScriptRegion region3;
    region3.id = 3;
    Region_Tint(&region3, 1, 2, 3, 4, 5); // SetRegionTint
    SetAreaScaling(2, 50, 150);
    ScriptWalkableArea area3;
    area3.id = 3;
    Walkarea_SetFaceDirectionRatio(&area3, 7.5f);
    ScriptHotspot hotspot4;
    hotspot4.id = 4;
    Hotspot_SetName(&hotspot4, "Renamed hotspot");
    SetWalkBehindBase(6, 333);

    const RoomDef &def = _room.Def();
    EXPECT_EQ(100, _room.Regions[2].Light);
    EXPECT_EQ(-22, def.Regions[2].Light);
    EXPECT_EQ(0, def.Regions[2].Tint);
    EXPECT_EQ(5, _room.Regions[3].Light);
    EXPECT_EQ(1 | (2 << 8) | (3 << 16) | (4 << 24), _room.Regions[3].Tint);
    EXPECT_EQ(33, def.Regions[3].Light);
    EXPECT_EQ(13 | (20 << 8) | (30 << 16) | (40 << 24), def.Regions[3].Tint);
    EXPECT_EQ(-50, _room.WalkAreas[2].ScalingFar);
    EXPECT_EQ(-12, def.WalkAreas[2].ScalingFar);
    EXPECT_EQ(12, def.WalkAreas[2].ScalingNear);
    EXPECT_EQ(7.5f, _room.WalkAreas[3].FaceDirectionRatio);
    EXPECT_EQ(3.5f, def.WalkAreas[3].FaceDirectionRatio);
    EXPECT_STREQ("Hotspot 4", def.Hotspots[4].Name.GetCStr());
    EXPECT_EQ(333, _room.WalkBehinds[6].Baseline);
    EXPECT_EQ(506, def.WalkBehinds[6].Baseline);
}

TEST_F(LoadedRoom, RestoredStateWithFewerObjectsIsGrown)
{
    // a state saved when the room had one object, restored into a game whose room has three
    MakeDefinition(1);
    BindRoomState(_room);
    ScriptObject obj0;
    obj0.id = 0;
    Object_SetPosition(&obj0, 111, 222);
    _state.Objects[0].PropertyOverrides["Weight"] = "9";
    const RoomObject kept = _state.Objects[0];
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));

    MakeDefinition(kObjectCount);
    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));

    ASSERT_EQ(static_cast<size_t>(kObjectCount), restored.Objects.size());
    EXPECT_EQ(&restored.Objects[0], _room.Objects);
    ExpectSameObject(kept, restored.Objects[0], false);
    EXPECT_STREQ("9", restored.Objects[0].PropertyOverrides["Weight"].GetCStr());
    for (int i = 1; i < kObjectCount; ++i)
    {
        SCOPED_TRACE(testing::Message() << "object " << i);
        ExpectSameObject(FirstVisitObject(i), restored.Objects[i], true);
        EXPECT_TRUE(restored.Objects[i].PropertyOverrides.empty());
    }
}

TEST_F(LoadedRoom, RestoredStateWithMoreObjectsIsCut)
{
    BindRoomState(_room);
    ScriptObject obj0;
    obj0.id = 0;
    Object_SetPosition(&obj0, 111, 222);
    const RoomObject kept = _state.Objects[0];
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));

    MakeDefinition(1);
    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));

    ASSERT_EQ(1u, restored.Objects.size());
    EXPECT_EQ(&restored.Objects[0], _room.Objects);
    ExpectSameObject(kept, restored.Objects[0], false);
}

TEST(RoomObjectSave, EverySavedFieldIsRestored)
{
    const GameWithTheObjectsContent content;
    RoomObject obj;
    SetSavedFields(obj, 0);
    const std::vector<uint8_t> saved = WriteState(StateOfObject(obj));

    RoomState restored_state;
    ASSERT_TRUE(ReadState(saved, restored_state));
    ASSERT_EQ(1u, restored_state.Objects.size());
    const RoomObject &restored = restored_state.Objects[0];
    ExpectSameObject(obj, restored, false);
    // the sprite size is derived from the scaled size
    EXPECT_EQ(33, restored.SpriteWidth);
    EXPECT_EQ(44, restored.SpriteHeight);
    EXPECT_TRUE(saved == WriteState(restored_state));
}

// An object starts not moving, with MoveListID kNoMoveList from either constructor, as a character does
TEST(RoomObjectStart, StartsWithNoMoveList)
{
    EXPECT_EQ(MoveState::kNoMoveList, RoomObject().MoveListID);
    EXPECT_EQ(MoveState::kNoMoveList, RoomObject(RoomObjectDef()).MoveListID);
    EXPECT_FALSE(RoomObject().IsMoving());
    EXPECT_FALSE(RoomObject(RoomObjectDef()).IsMoving());
    EXPECT_EQ(MoveState::kNoMoveList, MoveState().MoveListID);
}

// A sprite number above INT16_MAX comes back from a save as it was (the legacy format held it in 16 bits, unsigned)
TEST(RoomObjectSave, SpriteAboveInt16RoundTrips)
{
    const GameWithTheObjectsContent content;
    RoomObject obj;
    SetSavedFields(obj, 0);
    obj.Sprite = 40000;
    const std::vector<uint8_t> saved = WriteState(StateOfObject(obj));

    RoomState restored;
    ASSERT_TRUE(ReadState(saved, restored));
    ASSERT_EQ(1u, restored.Objects.size());
    EXPECT_EQ(40000, restored.Objects[0].Sprite);
    EXPECT_TRUE(saved == WriteState(restored));
}

TEST(RoomStateSave, EverySavedFieldIsRestored)
{
    const GameWithTheObjectsContent content;
    RoomState state;
    state.IsVisited = true;
    state.Objects.resize(2);
    SetSavedFields(state.Objects[0], 0);
    SetSavedFields(state.Objects[1], 1);
    state.Objects[1].PropertyOverrides["Weight"] = "12";
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        state.Hotspots[i].IsEnabled = (i % 2) == 0;
        state.Hotspots[i].Name = String::FromFormat("Hotspot %d", i);
    }
    state.Hotspots[2].PropertyOverrides["Smell"] = "sweet";
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        state.Regions[i].IsEnabled = static_cast<char>(i % 3 == 0);
    state.Regions[3].PropertyOverrides["Wet"] = "1";
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        state.WalkBehinds[i].Baseline = static_cast<short>(700 + i);
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
        state.WalkAreas[i].FaceDirectionRatio = 0.75f + i;
    state.WalkAreas[4].PropertyOverrides["Slippery"] = "yes";
    state.PropertyOverrides["Mood"] = "gloomy";
    state.FaceDirectionRatio = 2.5f;
    state.BgShaderID = 5;
    state.BgShaderHandle = 6;
    state.ScriptData = {1, 2, 3};

    const std::vector<uint8_t> saved = WriteState(state);
    RoomState restored;
    EXPECT_TRUE(ReadState(saved, restored)) << "the read did not take the whole stream";

    EXPECT_TRUE(restored.IsVisited);
    ASSERT_EQ(2u, restored.Objects.size());
    for (int i = 0; i < 2; ++i)
    {
        SCOPED_TRACE(testing::Message() << "object " << i);
        ExpectSameObject(state.Objects[i], restored.Objects[i], false);
        EXPECT_EQ(state.Objects[i].PropertyOverrides, restored.Objects[i].PropertyOverrides);
    }
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        EXPECT_EQ(state.Hotspots[i].IsEnabled, restored.Hotspots[i].IsEnabled) << "hotspot " << i;
        EXPECT_STREQ(state.Hotspots[i].Name.GetCStr(), restored.Hotspots[i].Name.GetCStr());
        EXPECT_EQ(state.Hotspots[i].PropertyOverrides, restored.Hotspots[i].PropertyOverrides) << "hotspot " << i;
    }
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        EXPECT_EQ(state.Regions[i].IsEnabled, restored.Regions[i].IsEnabled) << "region " << i;
        EXPECT_EQ(state.Regions[i].PropertyOverrides, restored.Regions[i].PropertyOverrides) << "region " << i;
    }
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
        EXPECT_EQ(state.WalkBehinds[i].Baseline, restored.WalkBehinds[i].Baseline) << "walk-behind " << i;
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        EXPECT_EQ(state.WalkAreas[i].FaceDirectionRatio, restored.WalkAreas[i].FaceDirectionRatio) << "area " << i;
        EXPECT_EQ(state.WalkAreas[i].PropertyOverrides, restored.WalkAreas[i].PropertyOverrides)
            << "walkable area " << i;
    }
    EXPECT_EQ(state.PropertyOverrides, restored.PropertyOverrides);
    EXPECT_EQ(2.5f, restored.FaceDirectionRatio);
    EXPECT_EQ(5, restored.BgShaderID);
    EXPECT_EQ(6, restored.BgShaderHandle);
    EXPECT_EQ(state.ScriptData, restored.ScriptData);
    EXPECT_TRUE(saved == WriteState(restored)) << "saving the restored state gives other bytes";
}

TEST_F(LoadedRoom, ScriptChangesRegionsAndWalkableAreas)
{
    // the live regions and walkable areas take the definition's values (the walkable area's rows) when bound
    BindRoomState(_room);
    ScriptRegion region3;
    region3.id = 3;
    Region_SetLightLevel(&region3, 100);
    EXPECT_EQ(100, Region_GetLightLevel(&region3));
    EXPECT_EQ(0, Region_GetTintEnabled(&region3));
    Region_SetLightLevel(&region3, 300);
    EXPECT_EQ(255, Region_GetLightLevel(&region3));
    Region_SetLightLevel(&region3, -300);
    EXPECT_EQ(-255, Region_GetLightLevel(&region3));

    ScriptRegion region4;
    region4.id = 4;
    Region_Tint(&region4, 10, 20, 30, 40, 50);
    EXPECT_EQ(1, Region_GetTintEnabled(&region4));
    EXPECT_EQ(10, Region_GetTintRed(&region4));
    EXPECT_EQ(20, Region_GetTintGreen(&region4));
    EXPECT_EQ(30, Region_GetTintBlue(&region4));
    EXPECT_EQ(40, Region_GetTintSaturation(&region4));
    EXPECT_EQ(50, Region_GetTintLuminance(&region4));
    EXPECT_EQ(0, Region_GetLightLevel(&region4));
    // a light level replaces the tint
    Region_SetLightLevel(&region4, 7);
    EXPECT_EQ(0, Region_GetTintEnabled(&region4));
    EXPECT_EQ(7, Region_GetLightLevel(&region4));

    ScriptWalkableArea area2;
    area2.id = 2;
    SetAreaScaling(2, 50, 150);
    // the getters return the stored values, which are the percentages minus 100
    EXPECT_EQ(-50, Walkarea_GetScalingMin(&area2));
    EXPECT_EQ(50, Walkarea_GetScalingMax(&area2));
    EXPECT_EQ(50, get_area_scaling(_room, 2, 10));
    EXPECT_EQ(100, get_area_scaling(_room, 2, 20));
    EXPECT_EQ(150, get_area_scaling(_room, 2, 30));
    EXPECT_EQ(150, get_area_scaling(_room, 2, 99));
    SetAreaScaling(2, 80, 80);
    EXPECT_EQ(-20, Walkarea_GetScalingMin(&area2));
    EXPECT_EQ(NOT_VECTOR_SCALED, Walkarea_GetScalingMax(&area2));
    EXPECT_EQ(80, get_area_scaling(_room, 2, 20));

    Walkarea_SetFaceDirectionRatio(&area2, 1.5f);
    EXPECT_EQ(1.5f, Walkarea_GetFaceDirectionRatio(&area2));
}

TEST_F(LoadedRoom, LoadedRoomStateHoldsRegionsAndWalkableAreas)
{
    Game::Current().DisplayedRoom = 5;
    BindRoomState(_room);
    ScriptRegion region3;
    region3.id = 3;
    Region_SetLightLevel(&region3, -100);
    ScriptRegion region4;
    region4.id = 4;
    Region_Tint(&region4, 10, 20, 30, 40, 50);
    SetAreaScaling(2, 50, 150);
    SetAreaScaling(5, 120, 120);

    std::vector<uint8_t> saved;
    {
        Stream out(std::make_unique<VectorStream>(saved, kStream_Write));
        HSaveError err = SavegameBlocks::WriteAll(&out, kSaveCmp_ThisRoom, false, 0u, nullptr);
        ASSERT_TRUE(static_cast<bool>(err)) << err->FullMessage().GetCStr();
    }
    RestoredData r_data;
    {
        Stream in(std::make_unique<VectorStream>(saved));
        PreservedParams pp;
        HSaveError err = SavegameBlocks::ReadAll(&in, kSaveRev_Current, kSaveCmp_ThisRoom, pp, r_data);
        ASSERT_TRUE(static_cast<bool>(err)) << err->FullMessage().GetCStr();
    }
    EXPECT_EQ(5, r_data.Room);
    EXPECT_EQ(-100, r_data.RoomLightLevels[3]);
    EXPECT_EQ(0, r_data.RoomTintLevels[3]);
    EXPECT_EQ(50, r_data.RoomLightLevels[4]);
    EXPECT_EQ(10 | (20 << 8) | (30 << 16) | (40 << 24), r_data.RoomTintLevels[4]);
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        EXPECT_EQ(_room.Regions[i].Light, r_data.RoomLightLevels[i]) << "region " << i;
        EXPECT_EQ(_room.Regions[i].Tint, r_data.RoomTintLevels[i]) << "region " << i;
    }
    EXPECT_EQ(-50, r_data.RoomZoomLevels1[2]);
    EXPECT_EQ(50, r_data.RoomZoomLevels2[2]);
    EXPECT_EQ(20, r_data.RoomZoomLevels1[5]);
    EXPECT_EQ(NOT_VECTOR_SCALED, r_data.RoomZoomLevels2[5]);
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
    {
        EXPECT_EQ(_room.WalkAreas[i].ScalingFar, r_data.RoomZoomLevels1[i]) << "walkable area " << i;
        EXPECT_EQ(_room.WalkAreas[i].ScalingNear, r_data.RoomZoomLevels2[i]) << "walkable area " << i;
    }
}

// The values that do not fit the 16 bits of the live fields, as they are today: they wrap (int16 today),
// also through a save.
TEST_F(LoadedRoom, NarrowFieldsWrapAt16Bits)
{
    BindRoomState(_room);
    ScriptObject obj0;
    obj0.id = 0;
    ScriptObject obj1;
    obj1.id = 1;
    // Object.Baseline: 40000 is stored as -25536, which the getter reports as 0 (no baseline);
    // -40000 is stored as 25536
    Object_SetBaseline(&obj0, 40000);
    Object_SetBaseline(&obj1, -40000);
    EXPECT_EQ(0, Object_GetBaseline(&obj0));
    EXPECT_EQ(25536, Object_GetBaseline(&obj1));
    // Object.BlockingWidth
    Object_SetBlockingWidth(&obj0, 40000);
    Object_SetBlockingWidth(&obj1, -40000);
    EXPECT_EQ(-25536, Object_GetBlockingWidth(&obj0));
    EXPECT_EQ(25536, Object_GetBlockingWidth(&obj1));
    // the walk-behind's baseline
    SetWalkBehindBase(1, 40000);
    SetWalkBehindBase(2, -40000);
    EXPECT_EQ(-25536, GetWalkBehindBase(1));
    EXPECT_EQ(25536, GetWalkBehindBase(2));

    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    _room.SetState(&restored);
    BindRoomState(_room);
    EXPECT_EQ(0, Object_GetBaseline(&obj0));
    EXPECT_EQ(25536, Object_GetBaseline(&obj1));
    EXPECT_EQ(-25536, Object_GetBlockingWidth(&obj0));
    EXPECT_EQ(25536, Object_GetBlockingWidth(&obj1));
    EXPECT_EQ(-25536, GetWalkBehindBase(1));
    EXPECT_EQ(25536, GetWalkBehindBase(2));
}

// Each of the four values of the blocking rectangle is set alone: the three others read back as they were, also
// when the size is zero or negative (a size below 1 means "from the sprite")
TEST_F(LoadedRoom, BlockingRectSettersKeepTheOtherValues)
{
    BindRoomState(_room);
    ScriptObject obj0;
    obj0.id = 0;
    // object 0's rectangle is RectWH(60, 70, 80, 90)
    int left = 60, top = 70, width = 80, height = 90;
    auto expect_rect = [&](const char *what)
    {
        SCOPED_TRACE(what);
        EXPECT_EQ(left, Object_GetBlockingRectX(&obj0));
        EXPECT_EQ(top, Object_GetBlockingRectY(&obj0));
        EXPECT_EQ(width, Object_GetBlockingWidth(&obj0));
        EXPECT_EQ(height, Object_GetBlockingHeight(&obj0));
    };
    expect_rect("as bound");
    for (int value : {37, 0, -5})
    {
        SCOPED_TRACE(testing::Message() << "value " << value);
        Object_SetBlockingWidth(&obj0, value);
        width = value;
        expect_rect("width");
        Object_SetBlockingHeight(&obj0, value);
        height = value;
        expect_rect("height");
        Object_SetBlockingRectX(&obj0, value - 1);
        left = value - 1;
        expect_rect("x");
        Object_SetBlockingRectY(&obj0, value - 2);
        top = value - 2;
        expect_rect("y");
    }
    // a size set before the position, and a position set before the size
    Object_SetBlockingWidth(&obj0, 12);
    Object_SetBlockingRectX(&obj0, 300);
    Object_SetBlockingHeight(&obj0, -7);
    Object_SetBlockingRectY(&obj0, -300);
    Object_SetBlockingWidth(&obj0, -9);
    left = 300;
    top = -300;
    width = -9;
    height = -7;
    expect_rect("mixed");
}

// The room file's baseline is 32 bits; the object keeps 16 of them, as the save does
TEST_F(LoadedRoom, DefinitionBaselineWrapsAt16Bits)
{
    Definition().Objects[0].Baseline = 40000;
    Definition().Objects[1].Baseline = -40000;
    BindRoomState(_room);
    EXPECT_EQ(-25536, _state.Objects[0].Baseline);
    EXPECT_EQ(25536, _state.Objects[1].Baseline);
}

// A walk-behind's baseline is 32 bits in the room file; the room state keeps 16 of them, as the save does, both from
// the definition and from the script's Walkbehind.Baseline
TEST_F(LoadedRoom, WalkBehindBaselineWrapsAt16Bits)
{
    Definition().WalkBehinds[1].Baseline = 40000;
    Definition().WalkBehinds[2].Baseline = -40000;
    BindRoomState(_room);
    EXPECT_EQ(-25536, GetWalkBehindBase(1));
    EXPECT_EQ(25536, GetWalkBehindBase(2));
    ScriptWalkbehind walkbehind3;
    walkbehind3.id = 3;
    Walkbehind_SetBaseline(&walkbehind3, 40000);
    EXPECT_EQ(-25536, Walkbehind_GetBaseline(&walkbehind3));
    EXPECT_EQ(-25536, GetWalkBehindBase(3));
}

// Fixture: LoadedRoom with one view for the objects to animate in: one loop of two frames, of speeds 3 and 5. The engine
// globals it touches besides LoadedRoom's, reset in TearDown: Game::Views and game.ViewCount.
class LoadedRoomWithView : public LoadedRoom
{
protected:
    void SetUp() override
    {
        LoadedRoom::SetUp();
        Game &game = Game::Current();
        GameDef &game_def = game.MutableDef();
        _wasNumViews = game_def.ViewCount;
        _wasViews.swap(game.Views);
        game.Views.resize(1);
        game.Views[0].Initialize(1);
        game.Views[0].Loops[0].Initialize(2);
        game.Views[0].Loops[0].Frames[0].Delay = 3;
        game.Views[0].Loops[0].Frames[1].Delay = 5;
        game_def.ViewCount = 1;
    }

    void TearDown() override
    {
        Game &game = Game::Current();
        game.Views.swap(_wasViews);
        game.MutableDef().ViewCount = _wasNumViews;
        LoadedRoom::TearDown();
    }

    std::vector<View> _wasViews;
    int _wasNumViews = 0;
};

// D9: an object's animation wait is an int, as every type's: a delay above INT16_MAX is kept when the animation starts
// and at every frame, and the save keeps it
TEST_F(LoadedRoomWithView, ObjectAnimWaitHoldsAnInt)
{
    BindRoomState(_room);
    RoomObject &obj = _state.Objects[0];
    obj.View = 0;
    ScriptObject obj0;
    obj0.id = 0;
    Object_Animate(&obj0, 0, 40000, kAnimFlow_Repeat, 0 /* not blocking */, kAnimDirForward, 0, 100);
    EXPECT_EQ(0, obj.Frame);
    EXPECT_EQ(40000 + 3, obj.AnimWait);
    // the wait counts down one per game loop; at 0 the next update shows the next frame and takes its wait
    obj.UpdateCyclingView(Game::Current(), 0);
    EXPECT_EQ(0, obj.Frame);
    EXPECT_EQ(40000 + 2, obj.AnimWait);
    obj.AnimWait = 0;
    obj.UpdateCyclingView(Game::Current(), 0);
    EXPECT_EQ(1, obj.Frame);
    EXPECT_EQ(40000 + 5, obj.AnimWait);

    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    EXPECT_EQ(40000 + 5, restored.Objects[0].AnimWait);
}

// Fixture: LoadedRoomWithView whose two frames have offsets of their own (kFrame0Offset, kFrame1Offset) and show sprite
// kFrameSprite, with a sprite table that has the objects' sprites, for update_object_scale. The engine globals it
// touches besides LoadedRoomWithView's, reset in TearDown: Game::SpriteInfos.
class ObjectFrameOffset : public LoadedRoomWithView
{
protected:
    static constexpr int kFrameSprite = 30;
    static constexpr int kSpriteCount = 40;
    static inline const Point kFrame0Offset = Point(3, -4);
    static inline const Point kFrame1Offset = Point(7, -8);

    void SetUp() override
    {
        LoadedRoomWithView::SetUp();
        Game &game = Game::Current();
        auto &loop = game.Views[0].Loops[0];
        loop.Frames[0].Sprite = kFrameSprite;
        loop.Frames[0].OffsetX = static_cast<int16_t>(kFrame0Offset.X);
        loop.Frames[0].OffsetY = static_cast<int16_t>(kFrame0Offset.Y);
        loop.Frames[1].Sprite = kFrameSprite;
        loop.Frames[1].OffsetX = static_cast<int16_t>(kFrame1Offset.X);
        loop.Frames[1].OffsetY = static_cast<int16_t>(kFrame1Offset.Y);
        _wasSpriteInfos.swap(game.SpriteInfos);
        game.SpriteInfos.assign(kSpriteCount, SpriteInfo(10, 20, 32, 0u));
    }

    void TearDown() override
    {
        Game::Current().SpriteInfos.swap(_wasSpriteInfos);
        LoadedRoomWithView::TearDown();
    }

    // The frame offset of object 0 after the update (update_object_scale), as a point
    Point OffsetAfterUpdate()
    {
        update_object_scale(Game::Current(), _room, 0);
        const RoomObject &obj = _room.Objects[0];
        return Point(obj.FrameOffsetX, obj.FrameOffsetY);
    }

    std::vector<SpriteInfo> _wasSpriteInfos;
};

// An animating object has the offset of the frame it shows after each update, the first frame's and then the next one's
TEST_F(ObjectFrameOffset, AnimatingObjectHasTheOffsetOfItsFrame)
{
    BindRoomState(_room);
    RoomObject &obj = _state.Objects[0];
    obj.View = 0;
    ScriptObject obj0;
    obj0.id = 0;
    Object_Animate(&obj0, 0, 0, kAnimFlow_Repeat, 0 /* not blocking */, kAnimDirForward, 0, 100);
    ASSERT_TRUE(obj.is_animating());
    EXPECT_EQ(kFrame0Offset, OffsetAfterUpdate());
    obj.AnimWait = 0;
    obj.UpdateCyclingView(Game::Current(), 0);
    ASSERT_EQ(1, obj.Frame);
    EXPECT_EQ(kFrame1Offset, OffsetAfterUpdate());
}

// A room state read from a save holds an object's view, loop and frame and no offset: an object that showed a frame
// with an offset, not animating, has that frame's offset again at the first update
TEST_F(ObjectFrameOffset, RestoredObjectOnAFrameHasItsOffsetAtTheUpdate)
{
    BindRoomState(_room);
    ScriptObject obj0;
    obj0.id = 0;
    Object_SetView(&obj0, 1, 0, 1);
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));
    const RoomObject &obj = restored.Objects[0];
    ASSERT_FALSE(obj.is_animating());
    ASSERT_EQ(0, obj.View);
    ASSERT_EQ(1, obj.Frame);
    EXPECT_EQ(0, obj.FrameOffsetX);
    EXPECT_EQ(kFrame1Offset, OffsetAfterUpdate());
    _room.SetState(&_state);
}

// Object.SetView shows the frame without animating it: the next update gives the object the frame's offset
TEST_F(ObjectFrameOffset, ViewFrameSetWithoutAnimatingHasItsOffsetAtTheNextUpdate)
{
    BindRoomState(_room);
    ScriptObject obj0;
    obj0.id = 0;
    Object_SetView(&obj0, 1, 0, 1);
    ASSERT_FALSE(_state.Objects[0].is_animating());
    EXPECT_EQ(kFrame1Offset, OffsetAfterUpdate());
    Object_SetView(&obj0, 1, 0, 0);
    EXPECT_EQ(kFrame0Offset, OffsetAfterUpdate());
}

// D21: an object not yet scaled (Width 0) has the blocking rectangle of its sprite's width (10 here: 6 wide by
// default, centred on X + 5), as a character without a size has its frame's
TEST_F(ObjectFrameOffset, UnscaledObjectBlockingRectHasItsSpriteWidth)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    room_obj.X = 100;
    room_obj.Y = 50;
    room_obj.Sprite = kFrameSprite;
    room_obj.Width = 0;
    room_obj.BlockingRect = RectWH(0, 0, 0, 0);
    EXPECT_EQ(Rect(102, 48, 107, 53), get_object_blocking_rect(_room, 0));
    room_obj.BlockingRect = RectWH(0, 0, 4, 0);
    EXPECT_EQ(Rect(103, 48, 106, 53), get_object_blocking_rect(_room, 0));
}

// Object.Graphic shows a plain sprite (the object has no view any more): no frame offset, after an animation too
TEST_F(ObjectFrameOffset, GraphicSetAfterAViewFrameHasNoOffset)
{
    BindRoomState(_room);
    RoomObject &obj = _state.Objects[0];
    obj.View = 0;
    ScriptObject obj0;
    obj0.id = 0;
    Object_Animate(&obj0, 0, 0, kAnimFlow_Repeat, 0 /* not blocking */, kAnimDirForward, 0, 100);
    ASSERT_EQ(kFrame0Offset, OffsetAfterUpdate());
    Object_SetGraphic(&obj0, kFrameSprite);
    ASSERT_EQ(RoomObject::NoView, obj.View);
    EXPECT_EQ(Point(), OffsetAfterUpdate());
}

// A view, loop or frame that the game's views do not have (a save's, read into a game whose views a patch made
// shorter) gives no offset, animating or not, and the update reads nothing past the views
TEST_F(ObjectFrameOffset, FrameThatTheViewsDoNotHaveHasNoOffset)
{
    BindRoomState(_room);
    RoomObject &obj = _state.Objects[0];
    ScriptObject obj0;
    obj0.id = 0;
    const struct
    {
        uint16_t View, Loop, Frame;
    } cases[] = {{1, 0, 0}, {500, 0, 0}, {0, 1, 0}, {0, 0, 2}, {0, 0, 900}};
    for (const bool animating : {false, true})
    {
        for (const auto &bad : cases)
        {
            SCOPED_TRACE(testing::Message() << "view " << bad.View << " loop " << bad.Loop << " frame " << bad.Frame
                                            << (animating ? " animating" : ""));
            Object_SetView(&obj0, 1, 0, 1);
            ASSERT_EQ(kFrame1Offset, OffsetAfterUpdate());
            obj.View = bad.View;
            obj.Loop = bad.Loop;
            obj.Frame = bad.Frame;
            if (animating)
                obj.set_animating(kAnimFlow_Repeat, kAnimDirForward, 0);
            EXPECT_EQ(Point(), OffsetAfterUpdate());
        }
    }
}

// A restored object whose view, loop or frame the game's views do not have (a patch made them shorter) shows its sprite
// without a view or an animation, as a new object; one whose sprite the game does not have shows sprite 0; what the
// game has is kept. The engine indexed the views with them (GetObjectIDAtRoom, construct_object_gfx,
// UpdateCyclingView) and the sprite table with the sprite (update_object_scale, RoomObject::get_width).
TEST_F(ObjectFrameOffset, RestoredFrameOrSpriteThatTheGameLacksIsANewObjects)
{
    BindRoomState(_room);
    RoomObject &obj = _state.Objects[0];
    const struct
    {
        uint16_t View, Loop, Frame;
        bool Kept;
    } cases[] = {{0, 0, 1, true}, {1, 0, 0, false}, {500, 0, 0, false}, {0, 1, 0, false}, {0, 0, 2, false}};
    for (const auto &c : cases)
    {
        SCOPED_TRACE(testing::Message() << "view " << c.View << " loop " << c.Loop << " frame " << c.Frame);
        obj.View = c.View;
        obj.Loop = c.Loop;
        obj.Frame = c.Frame;
        obj.set_animating(kAnimFlow_Repeat, kAnimDirForward, 0);
        obj.Sprite = c.Kept ? kFrameSprite : kSpriteCount;
        RoomState restored;
        ASSERT_TRUE(ReadState(WriteState(_state), restored));
        const RoomObject &read = restored.Objects[0];
        EXPECT_EQ(c.Kept ? c.View : RoomObject::NoView, read.View);
        EXPECT_EQ(c.Kept ? c.Loop : 0, read.Loop);
        EXPECT_EQ(c.Kept ? c.Frame : 0, read.Frame);
        EXPECT_EQ(c.Kept, read.is_animating());
        EXPECT_EQ(c.Kept ? kFrameSprite : 0, read.Sprite);
    }
    obj.Sprite = -1;
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    EXPECT_EQ(0, restored.Objects[0].Sprite);
}

// An object that has not moved since the room was entered has no move list; its destination is where it stands.
// A save of an earlier engine holds -1 for such an object, and it must keep working
TEST_F(LoadedRoom, ObjectDestinationOfAnObjectThatHasNotMoved)
{
    BindRoomState(_room);
    RoomObject &obj = _state.Objects[1];
    ASSERT_EQ(MoveState::kNoMoveList, obj.MoveListID);
    ScriptObject obj1;
    obj1.id = 1;
    EXPECT_EQ(obj.X, Object_GetDestinationX(&obj1));
    EXPECT_EQ(obj.Y, Object_GetDestinationY(&obj1));

    obj.MoveListID = -1; // what a save of an earlier engine restores
    EXPECT_FALSE(obj.IsMoving());
    EXPECT_EQ(obj.X, Object_GetDestinationX(&obj1));
    EXPECT_EQ(obj.Y, Object_GetDestinationY(&obj1));

    obj.MoveListID = MoveState::kNoMoveList;
    EXPECT_EQ(obj.X, Object_GetDestinationX(&obj1));
    EXPECT_EQ(obj.Y, Object_GetDestinationY(&obj1));
}

// The id is not saved; CheckViewFrame and RunFrameEvent find the object's script object and events by it
TEST_F(LoadedRoom, RestoredObjectsKeepTheirIds)
{
    BindRoomState(_room);
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));
    ASSERT_EQ(static_cast<size_t>(kObjectCount), restored.Objects.size());
    for (int i = 0; i < kObjectCount; ++i)
        EXPECT_EQ(i, restored.Objects[i].ID) << "object " << i;
}

// A state restored from a save holds the objects' script names (a check: the restore compares them with the room
// file's) and no event, interaction, custom property defaults nor id: a later visit takes them all from the room file
// again, and each object keeps what the save gave it
TEST_F(LoadedRoom, LaterVisitTakesTheUnsavedDefinitionFieldsAgain)
{
    BindRoomState(_room);
    ScriptObject obj1;
    obj1.id = 1;
    Object_SetPosition(&obj1, 111, 222);
    Object_SetName(&obj1, "Moved thing");
    const std::vector<RoomObject> saved_objects = _state.Objects;
    RoomState restored;
    ASSERT_TRUE(ReadState(WriteState(_state), restored));
    ASSERT_EQ(static_cast<size_t>(kObjectCount), restored.Objects.size());
    for (int i = 0; i < kObjectCount; ++i)
    {
        SCOPED_TRACE(testing::Message() << "object " << i << " as restored");
        EXPECT_STREQ(String::FromFormat("oThing%d", i).GetCStr(), restored.Objects[i].ScriptName.GetCStr());
        EXPECT_FALSE(restored.Objects[i].GetEvents().HasHandler(kRoomObjectEvent_OnFrameEvent));
        EXPECT_TRUE(restored.Objects[i].Interactions.GetHandlers().empty());
        EXPECT_TRUE(restored.Objects[i].Properties.empty());
        EXPECT_EQ(-1, restored.Objects[i].Room);
        // the id is the index (the block's reader): wiped here, so that the test sees where the bind takes it from
        restored.Objects[i].ID = -1;
    }

    // the room file says other things now for what a save does not hold
    for (int i = 0; i < kObjectCount; ++i)
    {
        SetUnsavedFields(Definition().Objects[i], "Other", i);
        Definition().Objects[i].Room = 8;
    }
    _room.SetState(&restored);
    EXPECT_FALSE(BindRoomState(_room));

    ASSERT_EQ(static_cast<size_t>(kObjectCount), restored.Objects.size());
    for (int i = 0; i < kObjectCount; ++i)
    {
        SCOPED_TRACE(testing::Message() << "object " << i);
        const RoomObject &obj = restored.Objects[i];
        EXPECT_EQ(i, obj.ID);
        EXPECT_STREQ(String::FromFormat("oOther%d", i).GetCStr(), obj.ScriptName.GetCStr());
        EXPECT_EQ(8, obj.Room);
        ExpectSameHandlers(Definition().Objects[i].GetEvents(), obj.GetEvents(), "events");
        EXPECT_STREQ(String::FromFormat("oOther%d_OnFrame", i).GetCStr(),
                     obj.GetEvents().GetHandler(kRoomObjectEvent_OnFrameEvent).FunctionName.GetCStr());
        ExpectSameHandlers(Definition().Objects[i].Interactions, obj.Interactions, "interactions");
        EXPECT_EQ(Definition().Objects[i].Properties, obj.Properties);
        // the saved values are kept
        ExpectSameObject(saved_objects[i], obj, false);
    }
    EXPECT_EQ(111, restored.Objects[1].X);
    EXPECT_STREQ("Moved thing", restored.Objects[1].Name.GetCStr());
}

// SetAreaLightLevel rejects the region number MAX_ROOM_REGIONS with a quit, as SetRegionTint does; a quit ends
// the process and no test here observes one, so this checks the other side of the bound: the last region is
// taken by both
TEST_F(LoadedRoom, RegionFunctionsTakeTheLastRegion)
{
    ScriptRegion last;
    last.id = MAX_ROOM_REGIONS - 1;
    Region_SetLightLevel(&last, 20);
    EXPECT_EQ(20, Region_GetLightLevel(&last));
    Region_Tint(&last, 1, 2, 3, 4, 5);
    EXPECT_EQ(1, Region_GetTintRed(&last));
    EXPECT_EQ(5, Region_GetTintLuminance(&last));
}

// Two solid characters in the room, with 3x3 blocking rectangles centered on (4, 5) and (14, 5), on a 60x20 walkable
// mask at the room's resolution; both on view 0 (two views of 8 loops of 4 frames), with a walk speed of 2
class LoadedRoomWithCharacters : public LoadedRoom
{
protected:
    void SetUp() override
    {
        LoadedRoom::SetUp();
        BindRoomState(_room);
        _room.Width = 60;
        _room.Height = 20;
        _room.MaskResolution = 1;
        _room.WalkAreaMask = std::make_shared<Bitmap>(60, 20, 8);
        _room.WalkAreaMask->Clear(1);
        _walkableTemp = std::make_unique<Bitmap>(60, 20, 8);
        _room.WalkableAreasTemp = _walkableTemp.get();
        init_room_pathfinder();
        Game &game = Game::Current();
        _wasViews.swap(game.Views);
        _wasViewCount = game.Def().ViewCount;
        game.Views.resize(2);
        for (View &view : game.Views)
        {
            view.Initialize(8);
            for (int loop = 0; loop < 8; ++loop)
                view.Loops[loop].Initialize(4);
        }
        game.MutableDef().ViewCount = 2;
        _wasCharacters.swap(game.Characters);
        _wasCharacterCount = game.Def().CharacterCount;
        game.Characters.resize(2);
        game.MutableDef().CharacterCount = 2;
        game.DisplayedRoom = 7;
        for (int i = 0; i < 2; ++i)
        {
            Character &ch = game.Characters[i];
            ch.ID = i;
            ch.Room = 7;
            ch.Flags = CHF_ENABLED;
            ch.X = 4 + 10 * i;
            ch.Y = 5;
            ch.BlockingWidth = 3;
            ch.BlockingHeight = 3;
            ch.View = 0;
            ch.WalkSpeedX = 2;
            ch.WalkSpeedY = 2;
            ch.FullStepX = INVALID_X; // no half step pending, as StartGame gives it
        }
    }

    void TearDown() override
    {
        Game &game = Game::Current();
        for (Character &ch : game.Characters)
        {
            if (ch.IsMoving())
                remove_movelist(ch.MoveListID);
        }
        game.Characters.swap(_wasCharacters);
        game.MutableDef().CharacterCount = _wasCharacterCount;
        game.Views.swap(_wasViews);
        game.MutableDef().ViewCount = _wasViewCount;
        _room.WalkableAreasTemp = nullptr;
        LoadedRoom::TearDown();
    }

    // n updates of character 0's move, as update_character_move_and_anim runs them; with a direction, each after a
    // call of Character.WalkDirection
    static void Tick(int n, const Pointf *dir = nullptr)
    {
        Game &game = Game::Current();
        for (int i = 0; i < n; ++i)
        {
            if (dir)
                Character_WalkDirection(&game.Characters[0], dir->X, dir->Y);
            int doing_nothing = 1;
            UpdateCharacterMoving(game, &game.Characters[0], doing_nothing);
        }
    }

    // Row 5 of the room as the pathfinder sees it, '.' walkable and '#' not
    static std::string SeenRow(ScriptPathfinder *pathfinder)
    {
        std::string row;
        for (int x = 0; x < 20; ++x)
            row += Pathfinder_IsWalkableAt(pathfinder, x, 5) ? '.' : '#';
        return row;
    }

    // Disposes a script object that no script holds, as the release of the last reference does
    static void Dispose(void *object)
    {
        const int32_t handle = ccGetObjectHandleFromAddress(object);
        ccAddObjectReference(handle);
        ccReleaseObjectReference(handle);
    }

    // The pathfinder read from the data that a save holds for it, at the handle of the disposed original; nullptr if
    // the read refused it
    static ScriptPathfinder *Restored(const char *type_name, const std::vector<uint8_t> &data, int32_t handle)
    {
        AGSDeSerializer reader;
        if (!reader.Unserialize(handle, type_name, reinterpret_cast<const char *>(data.data()),
                                static_cast<int>(data.size())))
            return nullptr;
        return static_cast<ScriptPathfinder *>(ccGetObjectAddressFromHandle(handle));
    }

    // The data that a save holds for the pathfinder, which is disposed; its handle in handle
    static std::vector<uint8_t> Saved(ScriptPathfinder *pathfinder, int32_t &handle)
    {
        std::vector<uint8_t> data(16);
        data.resize(pathfinder->Serialize(pathfinder, data.data(), static_cast<int>(data.size())));
        handle = ccGetObjectHandleFromAddress(pathfinder);
        Dispose(pathfinder);
        return data;
    }

    std::unique_ptr<Bitmap> _walkableTemp;
    std::vector<View> _wasViews;
    int _wasViewCount = 0;
    std::vector<Character> _wasCharacters;
    int _wasCharacterCount = 0;
};

// Character.PathFinder sees the room as the character's walks do (prepare_walkable_areas with its ID): its own blocking
// rectangle is no obstacle, the other solid character's is; Room.PathFinder has both as obstacles, so that a character
// that asks it stands in a hole of the mask. A character that is not solid passes through everyone.
TEST_F(LoadedRoomWithCharacters, CharacterPathFinderSeesTheRoomAsItsWalksDo)
{
    Game &game = Game::Current();
    const std::pair<ScriptPathfinder *, const char *> cases[] = {
        {Room_GetPathFinder(), "...###.......###...."},
        {Character_GetPathFinder(&game.Characters[0]), ".............###...."},
        {Character_GetPathFinder(&game.Characters[1]), "...###.............."},
    };
    for (const auto &[pathfinder, row] : cases)
    {
        EXPECT_EQ(row, SeenRow(pathfinder));
        Dispose(pathfinder);
    }
    game.Characters[0].Flags |= CHF_NOBLOCKING;
    ScriptPathfinder *not_solid = Character_GetPathFinder(&game.Characters[0]);
    EXPECT_EQ("....................", SeenRow(not_solid));
    Dispose(not_solid);
}

// The pathfinders are restored, which no save could do before revision 6 ("unknown object type"): a RoomPathfinder with
// its character, none if the save names one outside the game's list; a MaskPathfinder with its mask sprite. A
// RoomPathfinder without data, as revision 5 wrote it, refuses the read.
TEST_F(LoadedRoomWithCharacters, RestoredPathFinderKeepsItsCharacter)
{
    Game &game = Game::Current();
    int32_t handle = 0;
    std::vector<uint8_t> data = Saved(Character_GetPathFinder(&game.Characters[1]), handle);
    ASSERT_EQ(sizeof(int32_t), data.size());
    ScriptPathfinder *restored = Restored("RoomPathfinder", data, handle);
    ASSERT_NE(nullptr, restored) << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ("...###..............", SeenRow(restored));
    Dispose(restored);

    data = Saved(Room_GetPathFinder(), handle);
    Memory::WriteInt32LE(data.data(), 2); // the game has two characters
    restored = Restored("RoomPathfinder", data, handle);
    ASSERT_NE(nullptr, restored) << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ("...###.......###....", SeenRow(restored));
    Dispose(restored);

    data = Saved(MaskPathfinder_Create(42), handle);
    restored = Restored("MaskPathfinder", data, handle);
    ASSERT_NE(nullptr, restored) << cc_get_error().ErrorString.GetCStr();
    EXPECT_STREQ("MaskPathfinder", restored->GetType());
    std::vector<uint8_t> resaved(16);
    resaved.resize(restored->Serialize(restored, resaved.data(), static_cast<int>(resaved.size())));
    EXPECT_EQ(data, resaved);
    Dispose(restored);

    data = Saved(Room_GetPathFinder(), handle);
    cc_clear_error();
    EXPECT_EQ(nullptr, Restored("RoomPathfinder", std::vector<uint8_t>(), handle));
    EXPECT_NE(std::string::npos, std::string(cc_get_error().ErrorString.GetCStr()).find("a RoomPathfinder of 0 bytes"))
        << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ(nullptr, ccGetObjectAddressFromHandle(handle));
    cc_clear_error();
}

// Character.WalkDirection moves the character at its walk speed, with its walking animation, while a call asks for
// every update; the first update that no call asked for ends the walk, with the standing frame (a restored walk in a
// direction too: the call is not saved). The walking loop is the direction's. From standing, the first update shows
// the first walking frame and the steps follow, as a walk's do.
TEST_F(LoadedRoomWithCharacters, WalkDirectionMovesWhileAskedAndEndsWithoutACall)
{
    Character &ch = Game::Current().Characters[0];
    ch.Y = 12;
    const Pointf right(1.f, 0.f);
    Character_WalkDirection(&ch, right.X, right.Y);
    EXPECT_TRUE(is_char_steered(&ch));
    EXPECT_EQ(2, ch.Loop); // right
    Tick(1);
    EXPECT_EQ(Point(4, 12), Point(ch.X, ch.Y));
    EXPECT_EQ(1, ch.Frame);
    Tick(2, &right);
    EXPECT_EQ(Point(8, 12), Point(ch.X, ch.Y));
    EXPECT_NE(0, ch.Frame);
    EXPECT_EQ(8, Character_GetDestinationX(&ch));
    EXPECT_EQ(nullptr, Character_GetMotionPath(&ch));
    Tick(1);
    EXPECT_FALSE(ch.IsMoving());
    EXPECT_EQ(Point(8, 12), Point(ch.X, ch.Y));
    EXPECT_EQ(0, ch.Frame);
    // a diagonal at the walk speed for its angle, facing its loop
    const Pointf down_left(-1.f, 1.f);
    Tick(3, &down_left);
    EXPECT_EQ(6, ch.Loop); // down and left
    EXPECT_LT(ch.X, 8);
    EXPECT_GT(ch.Y, 12);
}

// With MovementLinkedToAnimation a walk in a direction from standing starts as a walk does: its first step comes when
// the first walking frame has been shown for its time, so a short tap of the stick turns the character and moves it
// by nothing
TEST_F(LoadedRoomWithCharacters, WalkDirectionStartsAsAWalkDoes)
{
    Character &ch = Game::Current().Characters[0];
    ch.Y = 12;
    ch.Flags |= CHF_ANTIGLIDE;
    ch.AnimationDelay = 8;
    const Pointf left(-1.f, 0.f);
    Tick(2, &left);
    EXPECT_EQ(Point(4, 12), Point(ch.X, ch.Y));
    EXPECT_EQ(1, ch.Loop); // left
    EXPECT_EQ(1, ch.Frame);
    Tick(1);
    EXPECT_FALSE(ch.IsMoving());
    EXPECT_EQ(Point(4, 12), Point(ch.X, ch.Y));
    // held: the first step after the first frame's time, then one at every frame
    Tick(9, &left);
    EXPECT_EQ(Point(4, 12), Point(ch.X, ch.Y));
    Tick(1, &left);
    EXPECT_EQ(Point(2, 12), Point(ch.X, ch.Y));
    EXPECT_EQ(2, ch.Frame);
}

// Another solid character is a wall to the walk, which stops there showing the standing frame and stays a walk;
// a direction away from it walks on
TEST_F(LoadedRoomWithCharacters, WalkDirectionStopsAtAnotherCharacter)
{
    Character &ch = Game::Current().Characters[0];
    const Pointf right(1.f, 0.f);
    Tick(10, &right);
    // character 1's rectangle starts at x 13
    EXPECT_EQ(Point(12, 5), Point(ch.X, ch.Y));
    EXPECT_TRUE(ch.IsMoving());
    EXPECT_TRUE(ch.SteerBlocked);
    EXPECT_EQ(0, ch.Frame);
    Tick(3, &right);
    EXPECT_EQ(0, ch.Frame);
    const Pointf down(0.f, 1.f);
    Tick(2, &down);
    EXPECT_EQ(Point(12, 9), Point(ch.X, ch.Y));
    EXPECT_FALSE(ch.SteerBlocked);
}

// Walk replaces a walk in a direction, keeping its frame; WalkDirection replaces a walk the same way; StopMoving and
// (0, 0) end a walk in a direction, and (0, 0) leaves another walk alone
TEST_F(LoadedRoomWithCharacters, WalkDirectionAndOtherWalksReplaceEachOther)
{
    Character &ch = Game::Current().Characters[0];
    ch.Y = 12;
    const Pointf right(1.f, 0.f);
    Tick(2, &right);
    const int frame = ch.Frame;
    ASSERT_NE(0, frame);
    Character_Walk(&ch, 40, 12, IN_BACKGROUND, WALKABLE_AREAS);
    EXPECT_TRUE(ch.IsMoving());
    EXPECT_FALSE(is_char_steered(&ch));
    EXPECT_EQ(frame, ch.Frame);
    Character_WalkDirection(&ch, 0.f, 0.f);
    EXPECT_TRUE(ch.IsMoving());
    Tick(1);
    const int walk_frame = ch.Frame;
    const Pointf down(0.f, 1.f);
    Character_WalkDirection(&ch, down.X, down.Y);
    EXPECT_TRUE(is_char_steered(&ch));
    EXPECT_EQ(walk_frame, ch.Frame);
    const int y = ch.Y;
    Tick(1);
    EXPECT_EQ(y + 2, ch.Y);
    Character_WalkDirection(&ch, 0.f, 0.f);
    EXPECT_FALSE(ch.IsMoving());
    Tick(1, &down);
    Character_StopMoving(&ch);
    EXPECT_FALSE(ch.IsMoving());
}

// A change of the walk speed applies at the next step; a change of view keeps the walk going, its frames advancing
// from the standing frame through the walking ones (1 to 3) at every update, the position with them
TEST_F(LoadedRoomWithCharacters, WalkDirectionTakesSpeedAndViewChanges)
{
    Character &ch = Game::Current().Characters[0];
    ch.Y = 12;
    const Pointf right(1.f, 0.f);
    Tick(2, &right);
    EXPECT_EQ(6, ch.X);
    Character_SetSpeed(&ch, 4, 4);
    Tick(1, &right);
    EXPECT_EQ(10, ch.X);
    Character_ChangeView(&ch, 2);
    EXPECT_EQ(1, ch.View);
    EXPECT_TRUE(is_char_steered(&ch));
    EXPECT_EQ(0, ch.Frame);
    std::vector<int> frames;
    std::vector<int> xs;
    for (int i = 0; i < 4; ++i)
    {
        Tick(1, &right);
        frames.push_back(ch.Frame);
        xs.push_back(ch.X);
    }
    EXPECT_EQ((std::vector<int>{1, 2, 3, 1}), frames);
    EXPECT_EQ((std::vector<int>{14, 18, 22, 26}), xs);
}

// The loop of a walk in a direction changes only when a turn of the direction by 10 degrees either way would not keep
// it: a stick held near the border of two loops (right and down-right, at about 26.6 degrees) does not flicker
TEST_F(LoadedRoomWithCharacters, WalkDirectionKeepsTheLoopNearTheBorderOfTwo)
{
    Character &ch = Game::Current().Characters[0];
    ch.Y = 12;
    ch.FaceDirectionRatio = 1.f; // the fixture's walkable area has a ratio of its own, which moves the border
    const auto walk_at = [&ch](float degrees)
    {
        const float radians = degrees * 3.14159265f / 180.f;
        Character_WalkDirection(&ch, std::cos(radians), std::sin(radians));
        return ch.Loop;
    };
    EXPECT_EQ(2, walk_at(0.f)); // right
    EXPECT_EQ(2, walk_at(30.f));
    EXPECT_EQ(4, walk_at(40.f)); // down and right
    EXPECT_EQ(4, walk_at(20.f));
    EXPECT_EQ(2, walk_at(10.f));
}

// A character off the walkable areas does not start a walk in a direction
TEST_F(LoadedRoomWithCharacters, WalkDirectionOffTheWalkableAreasDoesNotStart)
{
    Character &ch = Game::Current().Characters[0];
    ch.Y = 12;
    _room.WalkAreaMask->PutPixel(ch.X, ch.Y, 0);
    Character_WalkDirection(&ch, 1.f, 0.f);
    EXPECT_FALSE(ch.IsMoving());
    Tick(1);
    EXPECT_EQ(Point(4, 12), Point(ch.X, ch.Y));
}

// The walk-behind mask has the room's size, whatever the mask resolution of the other masks
TEST_F(LoadedRoom, WalkbehindAtRoomXYReadsTheWalkBehindMask)
{
    Game &game = Game::Current();
    _room.Width = 40;
    _room.Height = 20;
    _room.MaskResolution = 2;
    _room.WalkBehindMask = std::make_shared<Bitmap>(40, 20, 8);
    _room.WalkAreaMask = std::make_shared<Bitmap>(20, 10, 8);
    _room.WalkBehindMask->Clear(0);
    _room.WalkAreaMask->Clear(0);
    _room.WalkBehindMask->GetScanLineForWriting(6)[12] = 3;
    _room.WalkAreaMask->GetScanLineForWriting(3)[6] = 5;
    _room.WalkBehindMask->GetScanLineForWriting(16)[30] = 4;
    EXPECT_EQ(&game.ScWalkBehinds[3], Walkbehind_GetAtRoomXY(12, 6));
    EXPECT_EQ(&game.ScWalkBehinds[0], Walkbehind_GetAtRoomXY(13, 6));
    EXPECT_EQ(&game.ScWalkBehinds[4], Walkbehind_GetAtRoomXY(30, 16));
}

// Every field of a live room entity comes back from a later visit: a saved field with the value the game gave it, a
// field from the definition, which the game changed too, with the room file's. The roles in the field tables of the
// entity's definition and play state say which fields those are, so a field added to either struct is checked here
// without a line changing. Alter
// adds one to a number: from the fixture's values, every saved field stays within what the legacy save holds (the
// sprite, the baselines and the blocking rectangle in 16 bits, the volumes in 8).
TEST_F(LoadedRoom, EveryObjectFieldIsRestoredOrTakenAgain)
{
    auto object1 = [](RoomState &state) -> RoomObject & { return state.Objects[1]; };
    EXPECT_EQ("", (RoundTripLosses<RoomObject, RoomObjectDef, RoomObjectState>(object1)));
}

TEST_F(LoadedRoom, EveryHotspotFieldIsRestoredOrTakenAgain)
{
    auto hotspot4 = [](RoomState &state) -> RoomHotspot & { return state.Hotspots[4]; };
    EXPECT_EQ("", (RoundTripLosses<RoomHotspot, RoomHotspotDef, RoomHotspotState>(hotspot4)));
}

TEST_F(LoadedRoom, EveryRegionFieldIsRestoredOrTakenAgain)
{
    auto region3 = [](RoomState &state) -> RoomRegion & { return state.Regions[3]; };
    EXPECT_EQ("", (RoundTripLosses<RoomRegion, RoomRegionDef, RoomRegionState>(region3)));
}

TEST_F(LoadedRoom, EveryWalkableAreaFieldIsRestoredOrTakenAgain)
{
    auto area2 = [](RoomState &state) -> RoomWalkableArea & { return state.WalkAreas[2]; };
    EXPECT_EQ("", (RoundTripLosses<RoomWalkableArea, RoomWalkableAreaDef, RoomWalkableAreaState>(area2)));
}

TEST_F(LoadedRoom, EveryWalkBehindFieldIsRestoredOrTakenAgain)
{
    auto walkbehind6 = [](RoomState &state) -> RoomWalkBehind & { return state.WalkBehinds[6]; };
    EXPECT_EQ("", (RoundTripLosses<RoomWalkBehind, RoomWalkBehindDef>(walkbehind6)));
}

// The definitions' tables name each member once
TEST(RoomFieldTables, EveryRowNamesItsOwnMember)
{
    EXPECT_TRUE(FieldsAreDistinct(RoomObjectBase()));
    EXPECT_TRUE(FieldsAreDistinct(RoomHotspotDef()));
    EXPECT_TRUE(FieldsAreDistinct(RoomObjectDef()));
    EXPECT_TRUE(FieldsAreDistinct(RoomRegionDef()));
    EXPECT_TRUE(FieldsAreDistinct(RoomWalkableAreaDef()));
    EXPECT_TRUE(FieldsAreDistinct(RoomWalkBehindDef()));
    EXPECT_TRUE(FieldsAreDistinct(RoomOptions()));
    EXPECT_TRUE(FieldsAreDistinct(RoomEdges()));
    EXPECT_TRUE(FieldsAreDistinct<RoomObjectState>(RoomObject()));
    EXPECT_TRUE(FieldsAreDistinct(RoomHotspotState()));
    EXPECT_TRUE(FieldsAreDistinct(RoomRegionState()));
    EXPECT_TRUE(FieldsAreDistinct(RoomWalkableAreaState()));
    EXPECT_TRUE(FieldsAreDistinct(RoomObject()));
    EXPECT_TRUE(FieldsAreDistinct(RoomHotspot()));
    EXPECT_TRUE(FieldsAreDistinct(RoomRegion()));
    EXPECT_TRUE(FieldsAreDistinct(RoomWalkableArea()));
    EXPECT_TRUE(FieldsAreDistinct(RoomWalkBehind()));
    EXPECT_TRUE(FieldsAreDistinct(RoomState()));
}

// The room's tables have names of their own, which are their record types' names in a save
TEST(RoomFieldTables, EveryTableHasANameOfItsOwn)
{
    std::vector<std::string> names = {
        RoomObjectBase::Fields().Name,   RoomHotspotDef::Fields().Name,      RoomObjectDef::Fields().Name,
        RoomRegionDef::Fields().Name,    RoomWalkableAreaDef::Fields().Name, RoomWalkBehindDef::Fields().Name,
        RoomOptions::Fields().Name,      RoomEdges::Fields().Name,           RoomObjectState::Fields().Name,
        RoomHotspotState::Fields().Name, RoomRegionState::Fields().Name,     RoomWalkableAreaState::Fields().Name,
        RoomObject::Fields().Name,       RoomHotspot::Fields().Name,         RoomRegion::Fields().Name,
        RoomWalkableArea::Fields().Name, RoomWalkBehind::Fields().Name,      RoomState::Fields().Name,
        MoveList::Fields().Name,         ScreenOverlayState::Fields().Name,  AnimatedOverlayState::Fields().Name};
    std::sort(names.begin(), names.end());
    EXPECT_EQ(names.end(), std::adjacent_find(names.begin(), names.end()));
}

namespace
{

// The count of the values that a record of the type holds, at every depth: a nested record counts its own values, any
// other field one. A list of records counts the items that the object has: the lengths of such lists are given by
// their field's name (lengths), and a list of records without one fails the test.
size_t SavedValueCount(const RecordSchema &schema, const String &type_name, const std::map<String, size_t> &lengths)
{
    const RecordType *type = schema.Find(type_name);
    if (!type)
    {
        ADD_FAILURE() << "no record type " << type_name.GetCStr();
        return 0;
    }
    size_t count = 0;
    for (const RecordType::Field &field : type->Fields)
    {
        if (field.Shape.Kind == FieldKind::Record)
        {
            count += SavedValueCount(schema, field.Shape.Type, lengths);
        }
        else if (field.Shape.Kind == FieldKind::List && field.Shape.Parts[0].Kind == FieldKind::Record)
        {
            const auto length = lengths.find(field.Name);
            if (length == lengths.end())
                ADD_FAILURE() << "no length for the list " << type_name.GetCStr() << "." << field.Name.GetCStr();
            else
                count += length->second * SavedValueCount(schema, field.Shape.Parts[0].Type, lengths);
        }
        else
        {
            count += 1;
        }
    }
    return count;
}

// Writes an object as a record of its type, after the schema, and reads the record into another object, as a block of
// records does (field_record.h); returns the reader's error, empty if there is none
template <typename T>
std::string RecordRoundTrip(const T &saved, T &read)
{
    std::vector<uint8_t> bytes;
    {
        RecordOutput out(bytes);
        RecordSchema schema;
        AddRecordType<T>(schema);
        out.WriteSchema(schema);
        WriteRecord(saved, out);
    }
    RecordInput record(bytes);
    if (!record.ReadSchema())
        return "the schema does not read";
    const RecordType *type = record.FindType(T::Fields().Name);
    if (!type)
        return "the schema has no record type of the table's name";
    ReadRecord(read, record, *type);
    if (record.Ok() && record.Remaining() != 0)
        return "the read did not take the whole record";
    return record.Error().GetCStr();
}

std::string Lines(const std::vector<String> &lines)
{
    std::string text;
    for (const String &line : lines)
        text += std::string(line.GetCStr()) + "\n";
    return text;
}

} // namespace

// AlterFields changes every saved field of a room state, at every depth: each value that its record holds (the
// entities' parts included) gives one line of DiffFields; each saved row of the state's table, changed alone, makes
// the state differ
TEST(RoomStateFields, AlterChangesEverySavedFieldAtEveryDepth)
{
    RoomState state;
    state.Objects.resize(1);
    RoomState altered = state;
    AlterFields(altered);
    RecordSchema schema;
    AddRecordType<RoomState>(schema);
    const std::map<String, size_t> lengths = {{"Objects", 1},
                                              {"Hotspots", MAX_ROOM_HOTSPOTS},
                                              {"Regions", MAX_ROOM_REGIONS},
                                              {"WalkBehinds", MAX_WALK_BEHINDS},
                                              {"WalkAreas", MAX_WALK_AREAS}};
    const std::vector<String> lines = DiffFields(state, altered);
    EXPECT_EQ(SavedValueCount(schema, RoomState::Fields().Name, lengths), lines.size()) << Lines(lines);
    EXPECT_FALSE(SavedFieldsEqual(state, altered));
    for (const FieldRow<RoomState> &row : RoomState::Fields())
    {
        SCOPED_TRACE(row.Name);
        RoomState one_changed = state;
        AlterField(one_changed, row);
        EXPECT_FALSE(DiffFields(state, one_changed).empty());
        EXPECT_FALSE(SavedFieldsEqual(state, one_changed));
    }
}

// A room state comes back from a record into a state whose object list has the same length, every saved field at
// every depth; a record holds no field of another role (the entities' definition parts that the room file gives)
TEST(RoomStateFields, RecordRoundTripGivesEverySavedField)
{
    RoomState saved;
    saved.Objects.resize(1);
    AlterFields(saved);
    RoomState read;
    read.Objects.resize(1);
    EXPECT_EQ("", RecordRoundTrip(saved, read));
    EXPECT_EQ("", Lines(DiffFields(saved, read)));

    RoomState other_roles = saved;
    AlterFields(other_roles, FieldRole::FromDefinition);
    AlterFields(other_roles, FieldRole::Derived);
    RoomState read_again;
    read_again.Objects.resize(1);
    EXPECT_EQ("", RecordRoundTrip(other_roles, read_again));
    EXPECT_EQ("", Lines(DiffFields(saved, read_again)));
    EXPECT_FALSE(DiffFields(other_roles, read_again).empty());
}

// The structs of the other blocks that become records (PLAN.md 5.12 step 4) come back from a record the same: a move
// list, an overlay's state and an overlay animation's state, every saved field; the derived ones are not in the record
TEST(RoomStateFields, MoveListAndOverlayRecordsRoundTrip)
{
    MoveList list;
    AlterFields(list);
    AlterFields(list, FieldRole::Derived);
    MoveList read_list;
    EXPECT_EQ("", RecordRoundTrip(list, read_list));
    EXPECT_EQ("CurrentPos: (1, 1) != (0, 0)\n", Lines(DiffFields(list, read_list)));

    ScreenOverlayState over;
    AlterFields(over);
    AlterFields(over, FieldRole::Derived);
    ScreenOverlayState read_over;
    EXPECT_EQ("", RecordRoundTrip(over, read_over));
    EXPECT_EQ("ScaledSize: (1, 1) != (0, 0)\n", Lines(DiffFields(over, read_over)));

    AnimatedOverlayState anim;
    AlterFields(anim);
    AnimatedOverlayState read_anim;
    EXPECT_EQ("", RecordRoundTrip(anim, read_anim));
    EXPECT_EQ("", Lines(DiffFields(anim, read_anim)));
}

//=============================================================================
// PLAN.md 5.10: the graphic properties, the blocking rectangle, the move and the view animation of room objects, and
// a region's light, pinned as they are; the characters', buttons' and GUIs' are in game_entities_test.cpp, the
// overlays' in overlay_test.cpp. The differences between the types are numbered D<n> as PLAN.md 5.10 lists them.
//=============================================================================

namespace
{

// Calls Object.Tint with argument arg (red, green, blue, saturation, luminance) made value and the others 10 to 50
void ObjectTintWithOne(ScriptObject *obj, int arg, int value)
{
    int args[5] = {10, 20, 30, 40, 50};
    args[arg] = value;
    Object_Tint(obj, args[0], args[1], args[2], args[3], args[4]);
}

} // namespace

// Object.Tint takes each of its five values in 0..255; a value just outside (-1, 256) makes it ignore the call: a
// warning, no value stored, no flag changed. The same rule for characters and overlays (their tests).
TEST_F(LoadedRoom, ObjectTintIgnoresAValueOutside0To255)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    for (int arg = 0; arg < 5; ++arg)
    {
        SCOPED_TRACE(testing::Message() << "argument " << arg);
        for (int value : {-1, 256})
        {
            room_obj.Flags &= ~(OBJF_HASTINT | OBJF_HASLIGHT);
            room_obj.TintRed = room_obj.TintGreen = room_obj.TintBlue = room_obj.TintLevel = room_obj.TintLight = 0;
            ObjectTintWithOne(&obj, arg, value);
            EXPECT_EQ(0, room_obj.Flags & (OBJF_HASTINT | OBJF_HASLIGHT)) << value;
            EXPECT_EQ(0, room_obj.TintRed + room_obj.TintGreen + room_obj.TintBlue + room_obj.TintLevel +
                             room_obj.TintLight)
                << value;
        }
        for (int value : {0, 255})
        {
            room_obj.Flags &= ~(OBJF_HASTINT | OBJF_HASLIGHT);
            ObjectTintWithOne(&obj, arg, value);
            EXPECT_EQ(OBJF_HASTINT, room_obj.Flags & (OBJF_HASTINT | OBJF_HASLIGHT)) << value;
            const int stored[5] = {room_obj.TintRed, room_obj.TintGreen, room_obj.TintBlue, room_obj.TintLevel,
                                   room_obj.TintLight};
            EXPECT_EQ(value, stored[arg]);
        }
    }
}

// Object.Tint stores the five values, sets the tint's flag and clears the light's; the getters give the values while
// the tint is on, LightLevel 0
TEST_F(LoadedRoom, ObjectTintStoresTheValuesAndTakesTheTintFlag)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    Object_SetLightLevel(&obj, 60);
    Object_Tint(&obj, 1, 2, 3, 4, 5);
    EXPECT_EQ(OBJF_HASTINT, room_obj.Flags & (OBJF_HASTINT | OBJF_HASLIGHT));
    EXPECT_TRUE(Object_HasExplicitTint(&obj));
    EXPECT_FALSE(Object_HasExplicitLight(&obj));
    EXPECT_EQ(1, room_obj.TintRed);
    EXPECT_EQ(5, room_obj.TintLight);
    EXPECT_EQ(1, Object_GetTintRed(&obj));
    EXPECT_EQ(2, Object_GetTintGreen(&obj));
    EXPECT_EQ(3, Object_GetTintBlue(&obj));
    EXPECT_EQ(4, Object_GetTintSaturation(&obj));
    EXPECT_EQ(5, Object_GetTintLuminance(&obj));
    EXPECT_EQ(0, Object_GetLightLevel(&obj));
}

// Object.SetLightLevel stores the light in TintLight, sets the light's flag and clears the tint's; the tint's other
// values stay (D16: the overlay zeroes them), and the tint getters give 0
TEST_F(LoadedRoom, ObjectLightLevelTakesTheLightFlagAndKeepsTheTintValues)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    Object_Tint(&obj, 1, 2, 3, 4, 5);
    Object_SetLightLevel(&obj, 60);
    EXPECT_EQ(OBJF_HASLIGHT, room_obj.Flags & (OBJF_HASTINT | OBJF_HASLIGHT));
    EXPECT_FALSE(Object_HasExplicitTint(&obj));
    EXPECT_TRUE(Object_HasExplicitLight(&obj));
    EXPECT_EQ(60, room_obj.TintLight);
    EXPECT_EQ(1, room_obj.TintRed);
    EXPECT_EQ(2, room_obj.TintGreen);
    EXPECT_EQ(3, room_obj.TintBlue);
    EXPECT_EQ(4, room_obj.TintLevel);
    EXPECT_EQ(60, Object_GetLightLevel(&obj));
    EXPECT_EQ(0, Object_GetTintRed(&obj));
    EXPECT_EQ(0, Object_GetTintGreen(&obj));
    EXPECT_EQ(0, Object_GetTintBlue(&obj));
    EXPECT_EQ(0, Object_GetTintSaturation(&obj));
    EXPECT_EQ(0, Object_GetTintLuminance(&obj));
}

// D15: Object.SetLightLevel clamps to -255..255, as the character's, the overlay's and the region's do
TEST_F(LoadedRoom, ObjectLightLevelIsClamped)
{
    BindRoomState(_room);
    ScriptObject obj;
    obj.id = 0;
    const std::pair<int, int> cases[] = {{-70000, -255}, {-256, -255}, {-255, -255}, {255, 255},
                                         {256, 255},     {300, 255},   {70000, 255}};
    for (const auto &c : cases)
    {
        Object_SetLightLevel(&obj, c.first);
        EXPECT_EQ(c.second, Object_GetLightLevel(&obj)) << c.first;
    }
}

// Object.RemoveTint clears the tint's and the light's flags and keeps the values; on an object without either it
// changes nothing (a warning)
TEST_F(LoadedRoom, ObjectRemoveTintClearsBothFlags)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    Object_Tint(&obj, 1, 2, 3, 4, 5);
    Object_RemoveTint(&obj);
    EXPECT_EQ(0, room_obj.Flags & (OBJF_HASTINT | OBJF_HASLIGHT));
    EXPECT_EQ(1, room_obj.TintRed);
    EXPECT_EQ(5, room_obj.TintLight);
    Object_SetLightLevel(&obj, 60);
    Object_RemoveTint(&obj);
    EXPECT_EQ(0, room_obj.Flags & (OBJF_HASTINT | OBJF_HASLIGHT));
    EXPECT_EQ(60, room_obj.TintLight);
    const int flags = room_obj.Flags;
    Object_RemoveTint(&obj);
    EXPECT_EQ(flags, room_obj.Flags);
}

// D17: Object.Scaling is refused without ManualScaling (a warning); with it, it is clamped to 1..32767 with a warning,
// as the character's. Object.ManualScaling is the negative flag OBJF_USEROOMSCALING (D18: setting it also marks the
// object changed for the software renderer's cache, which no test here sees).
TEST_F(LoadedRoom, ObjectScalingNeedsManualScalingAndIsClamped)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    Object_SetManualScaling(&obj, false);
    EXPECT_FALSE(Object_GetManualScaling(&obj));
    EXPECT_NE(0, room_obj.Flags & OBJF_USEROOMSCALING);
    room_obj.Scale = 1.f;
    Object_SetScaling(&obj, 50);
    EXPECT_EQ(100, Object_GetScaling(&obj));
    Object_SetManualScaling(&obj, true);
    EXPECT_TRUE(Object_GetManualScaling(&obj));
    EXPECT_EQ(0, room_obj.Flags & OBJF_USEROOMSCALING);
    const std::pair<int, int> cases[] = {{50, 50}, {0, 1}, {1, 1}, {-5, 1}, {32767, 32767}, {32768, 32767}};
    for (const auto &c : cases)
    {
        Object_SetScaling(&obj, c.first);
        EXPECT_EQ(c.second, Object_GetScaling(&obj)) << c.first;
    }
}

// D7: Object.AudioSpeed below 0 becomes 0, as the character's does
TEST_F(LoadedRoom, ObjectAudioSpeedBelowZeroIsZero)
{
    BindRoomState(_room);
    ScriptObject obj;
    obj.id = 0;
    Object_SetAudioSpeed(&obj, -5);
    EXPECT_EQ(0, Object_GetAudioSpeed(&obj));
    Object_SetAudioSpeed(&obj, 0);
    EXPECT_EQ(0, Object_GetAudioSpeed(&obj));
    Object_SetAudioSpeed(&obj, 1500);
    EXPECT_EQ(1500, Object_GetAudioSpeed(&obj));
}

// D15: Region.LightLevel clamps to -255..255, as the character's, the object's and the overlay's do
TEST_F(LoadedRoom, RegionLightLevelIsClamped)
{
    BindRoomState(_room);
    ScriptRegion region;
    region.id = 1;
    const std::pair<int, int> cases[] = {{-256, -255}, {-255, -255}, {255, 255}, {256, 255}, {300, 255}, {70000, 255}};
    for (const auto &c : cases)
    {
        Region_SetLightLevel(&region, c.first);
        EXPECT_EQ(c.second, Region_GetLightLevel(&region)) << c.first;
    }
}

// The blocking rectangle of an object (D20): the rows of a character's, BlockingRect's height from Y - height / 2 (for
// an odd height too), or 6 rows (Y - 2 to Y + 3) when the height is below 1; BlockingRect's width wide or, below 1,
// the object's Width minus 4; centred on X + Width / 2 (under the sprite drawn with the object's default anchor; the
// character's is centred on X); moved by BlockingRect's left and top.
TEST_F(LoadedRoom, ObjectBlockingRectRows)
{
    BindRoomState(_room);
    RoomObject &room_obj = _state.Objects[0];
    room_obj.X = 100;
    room_obj.Y = 50;
    room_obj.Width = 20;
    struct Case
    {
        const char *What;
        Rect Blocking; // offsets and size
        Rect Expected;
    };
    const Case cases[] = {
        {"default", RectWH(0, 0, 0, 0), Rect(102, 48, 117, 53)},
        {"even height", RectWH(0, 0, 0, 10), Rect(102, 45, 117, 54)},
        {"odd height", RectWH(0, 0, 0, 11), Rect(102, 45, 117, 55)},
        {"one row", RectWH(0, 0, 0, 1), Rect(102, 50, 117, 50)},
        {"even width", RectWH(0, 0, 30, 0), Rect(95, 48, 124, 53)},
        {"odd width", RectWH(0, 0, 31, 0), Rect(95, 48, 125, 53)},
        {"offsets", RectWH(3, -2, 0, 0), Rect(105, 46, 120, 51)},
    };
    for (const Case &c : cases)
    {
        room_obj.BlockingRect = c.Blocking;
        EXPECT_EQ(c.Expected, get_object_blocking_rect(_room, 0)) << c.What;
    }
}

// D12: an object's move along a path starts on the path's first point forwards and on its last point backwards, as a
// character's does; the first game loop steps from there (a speed of 2)
TEST_F(LoadedRoom, ObjectPathMoveStartsOnItsFirstPoint)
{
    BindRoomState(_room);
    ScriptObject obj;
    obj.id = 0;
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    const std::vector<Point> path = {{10, 20}, {20, 20}};
    move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    EXPECT_TRUE(room_obj.IsMoving());
    EXPECT_EQ(Point(10, 20), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(20, Object_GetDestinationX(&obj));
    room_obj.UpdateCyclingView(game, 0);
    EXPECT_EQ(Point(12, 20), Point(room_obj.X, room_obj.Y));
    Object_StopMoving(&obj);
    move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirBackward));
    EXPECT_TRUE(room_obj.IsMoving());
    EXPECT_EQ(Point(20, 20), Point(room_obj.X, room_obj.Y));
    room_obj.UpdateCyclingView(game, 0);
    EXPECT_EQ(Point(18, 20), Point(room_obj.X, room_obj.Y));
    Object_StopMoving(&obj);
}

// D12: a backward move along a path of three points starts on the last one and ends on the first, through the middle
TEST_F(LoadedRoom, ObjectBackwardPathMoveEndsOnTheFirstPoint)
{
    BindRoomState(_room);
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    const std::vector<Point> path = {{10, 20}, {20, 20}, {20, 30}};
    move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirBackward));
    EXPECT_EQ(Point(20, 30), Point(room_obj.X, room_obj.Y));
    bool passed_middle = false;
    for (int i = 0; i < 20 && room_obj.IsMoving(); ++i)
    {
        room_obj.UpdateCyclingView(game, 0);
        passed_middle |= (Point(room_obj.X, room_obj.Y) == Point(20, 20));
    }
    EXPECT_FALSE(room_obj.IsMoving());
    EXPECT_TRUE(passed_middle);
    EXPECT_EQ(Point(10, 20), Point(room_obj.X, room_obj.Y));
}

// An object's move runs to the path's end; then the move list and the script's MotionPath are released
TEST_F(LoadedRoom, ObjectPathMoveEndsAndReleasesItsList)
{
    BindRoomState(_room);
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    const int lists_before = MoveListsInUse();
    const std::vector<Point> path = {{10, 20}, {20, 20}};
    move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    ASSERT_NE(nullptr, Object_GetMotionPath(&obj));
    EXPECT_GT(room_obj.MoveListHandle, 0);
    EXPECT_EQ(lists_before + 1, MoveListsInUse());
    for (int i = 0; i < 4; ++i)
        room_obj.UpdateCyclingView(game, 0);
    EXPECT_TRUE(room_obj.IsMoving());
    room_obj.UpdateCyclingView(game, 0);
    EXPECT_FALSE(room_obj.IsMoving());
    EXPECT_EQ(Point(20, 20), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(MoveState::kNoMoveList, room_obj.MoveListID);
    EXPECT_EQ(0, room_obj.MoveListHandle);
    EXPECT_EQ(lists_before, MoveListsInUse());
}

// D13: a request that goes nowhere starts nothing and stops the move in progress, as a character's: an empty path (the
// object stays where it is), a path of one point or of two equal points (the object put on the point, by the
// direction's start), and a destination where the object stands; the list is released, the script's MotionPath of it
// reads Valid false
TEST_F(LoadedRoom, ObjectDegeneratePathStopsTheMove)
{
    BindRoomState(_room);
    ScriptObject obj;
    obj.id = 0;
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    const int lists_before = MoveListsInUse();
    const std::vector<Point> moving = {{10, 20}, {20, 20}};
    const auto start_moving = [&]()
    {
        move_object(0, &moving, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
        room_obj.UpdateCyclingView(game, 0);
        ASSERT_TRUE(room_obj.IsMoving());
        ASSERT_EQ(Point(12, 20), Point(room_obj.X, room_obj.Y));
    };

    start_moving();
    ScriptMotionPath *motion_path = Object_GetMotionPath(&obj);
    ASSERT_NE(nullptr, motion_path);
    // the script's variable holds the MotionPath beyond the move
    const int motion_handle = ccGetObjectHandleFromAddress(motion_path);
    ccAddObjectReference(motion_handle);
    const std::vector<Point> empty;
    move_object(0, &empty, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    EXPECT_FALSE(room_obj.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(lists_before, MoveListsInUse());
    EXPECT_FALSE(MotionPath_GetValid(motion_path));
    ccReleaseObjectReference(motion_handle);

    // a destination where the object stands: no route is asked for
    start_moving();
    move_object(0, nullptr, 12, 20, 2, true, RunPathParams::DefaultOnce());
    EXPECT_FALSE(room_obj.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(lists_before, MoveListsInUse());

    const std::vector<std::vector<Point>> degenerate = {{{15, 25}}, {{15, 25}, {15, 25}}};
    for (const std::vector<Point> &path : degenerate)
    {
        for (AnimFlowDirection dir : {kAnimDirForward, kAnimDirBackward})
        {
            start_moving();
            move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, dir));
            EXPECT_FALSE(room_obj.IsMoving()) << path.size() << " " << dir;
            EXPECT_EQ(Point(15, 25), Point(room_obj.X, room_obj.Y)) << path.size() << " " << dir;
            EXPECT_EQ(lists_before, MoveListsInUse()) << path.size() << " " << dir;
        }
    }
}

// D14: a second move during a move starts on the new path and releases the first, as the character's does: its list
// is removed and the script's MotionPath of it reads Valid false. A MotionPath that the script made itself
// (MotionPath.Create) is no object's move and stays as it is.
TEST_F(LoadedRoom, ObjectSecondMoveReleasesTheFirst)
{
    BindRoomState(_room);
    ScriptObject obj;
    obj.id = 0;
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    const int lists_before = MoveListsInUse();
    const std::vector<Point> first = {{10, 20}, {20, 20}};
    const std::vector<Point> second = {{30, 40}, {40, 40}};
    ScriptMotionPath *own_path = MotionPath_Create(ScriptStructHelpers::CreateArrayOfPoints({{1, 2}, {3, 4}}).Obj(),
                                                   1.f, 1.f, kAnimFlow_Once, kAnimDirForward);
    ASSERT_NE(nullptr, own_path);
    ASSERT_EQ(lists_before + 1, MoveListsInUse());

    move_object(0, &first, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    room_obj.UpdateCyclingView(game, 0);
    ScriptMotionPath *first_path = Object_GetMotionPath(&obj);
    ASSERT_NE(nullptr, first_path);
    // the script's variable holds the MotionPath beyond the move
    const int first_handle = ccGetObjectHandleFromAddress(first_path);
    ccAddObjectReference(first_handle);
    EXPECT_TRUE(MotionPath_GetValid(first_path));
    EXPECT_EQ(lists_before + 2, MoveListsInUse());

    move_object(0, &second, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    EXPECT_TRUE(room_obj.IsMoving());
    EXPECT_EQ(Point(30, 40), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(lists_before + 2, MoveListsInUse());
    EXPECT_FALSE(MotionPath_GetValid(first_path));
    ScriptMotionPath *second_path = Object_GetMotionPath(&obj);
    ASSERT_NE(nullptr, second_path);
    EXPECT_NE(first_handle, ccGetObjectHandleFromAddress(second_path));
    EXPECT_TRUE(MotionPath_GetValid(second_path));
    EXPECT_EQ(30, MotionPath_GetStageX(second_path, 0));
    EXPECT_TRUE(MotionPath_GetValid(own_path));
    EXPECT_EQ(1, MotionPath_GetStageX(own_path, 0));

    Object_StopMoving(&obj);
    ccReleaseObjectReference(first_handle);
    EXPECT_EQ(lists_before + 1, MoveListsInUse());
    // the script's own list stays after its MotionPath goes (not released here: the test removes it)
    std::vector<MoveList> &lists = get_movelists();
    for (size_t i = 0; i < lists.size(); ++i)
    {
        if (&lists[i] == own_path->GetMoveList())
            remove_movelist(static_cast<uint32_t>(i));
    }
}

// Object.StopMoving ends a move where the object is, and releases the list
TEST_F(LoadedRoom, ObjectStopMovingStopsWhereItIs)
{
    BindRoomState(_room);
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    const int lists_before = MoveListsInUse();
    const std::vector<Point> path = {{10, 20}, {20, 20}};
    move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    room_obj.UpdateCyclingView(game, 0);
    Object_StopMoving(&obj);
    EXPECT_FALSE(room_obj.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(lists_before, MoveListsInUse());
}

// Fixture: LoadedRoomWithView whose view is the animation view of the 5.10 tests (MakeAnimationView, sprites 10 to
// 12), with object 0 on it after the first visit; the object's frame events are a function of a room script that
// records them (RecordingScripts). The engine globals it touches besides LoadedRoomWithView's: those of
// RecordingScripts, put back by its destruction.
class ObjectAnimation : public LoadedRoomWithView
{
protected:
    static constexpr int kFirstSprite = 10;
    // The game loops from the start of an animation of loop 0 with no delay of its own to its end: the first frame's
    // wait, the step, the second frame's wait, the step that ends it
    static constexpr int kLoopsToTheEnd = kAnimFrameDelay0 + 1 + kAnimFrameDelay1 + 1;

    void SetUp() override
    {
        LoadedRoomWithView::SetUp();
        Game &game = Game::Current();
        MakeAnimationView(game.Views[0], kFirstSprite);
        BindRoomState(_room);
        _state.Objects[0].View = 0;
        _state.Objects[0].GetEvents().SetHandler(kRoomObjectEvent_OnFrameEvent, "oThing0_FrameEvent");
        _scripts = std::make_unique<RecordingScripts>(game, std::vector<std::string>{},
                                                      std::vector<std::string>{"oThing0_FrameEvent"});
        _obj.id = 0;
    }

    void TearDown() override
    {
        _scripts.reset();
        LoadedRoomWithView::TearDown();
    }

    void Animate(int loop, int delay, AnimFlowStyle flow)
    {
        Object_Animate(&_obj, loop, delay, flow, 0 /* not blocking */, kAnimDirForward, 0, 100);
    }

    // n game loops of the object's animation, as update_cycling_views runs them
    void Tick(int n)
    {
        for (int i = 0; i < n; ++i)
            _state.Objects[0].UpdateCyclingView(Game::Current(), 0);
    }

    std::vector<std::string> Calls() const { return _scripts->Calls(); }

    ScriptObject _obj;
    std::unique_ptr<RecordingScripts> _scripts;
};

// The start of an object's animation: the first frame, its wait (the delay plus the frame's, an int: D9, pinned by
// LoadedRoomWithView.ObjectAnimWaitHoldsAnInt), its sprite as the object's Graphic (D10), and the frame's event
TEST_F(ObjectAnimation, StartsOnItsFirstFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    const RoomObject &room_obj = _state.Objects[0];
    Animate(0, 2, kAnimFlow_Once);
    EXPECT_EQ(1, Object_GetAnimating(&_obj));
    EXPECT_EQ(0, room_obj.Loop);
    EXPECT_EQ(0, room_obj.Frame);
    EXPECT_EQ(2 + kAnimFrameDelay0, room_obj.AnimWait);
    EXPECT_EQ(kFirstSprite, Object_GetGraphic(&_obj));
    EXPECT_EQ((std::vector<std::string>{"oThing0_FrameEvent(0,0)"}), Calls());
}

// A game loop of an object's animation counts the wait down; at 0 the next loop steps to the next frame, sets the next
// wait, shows the frame and runs its event
TEST_F(ObjectAnimation, WaitsThenSteps)
{
    ASSERT_TRUE(_scripts->IsReady());
    const RoomObject &room_obj = _state.Objects[0];
    Animate(0, 0, kAnimFlow_Once);
    Tick(kAnimFrameDelay0);
    EXPECT_EQ(0, room_obj.Frame);
    EXPECT_EQ(0, room_obj.AnimWait);
    Tick(1);
    EXPECT_EQ(1, room_obj.Frame);
    EXPECT_EQ(kAnimFrameDelay1, room_obj.AnimWait);
    EXPECT_EQ(kFirstSprite + 1, Object_GetGraphic(&_obj));
    EXPECT_EQ((std::vector<std::string>{"oThing0_FrameEvent(0,0)", "oThing0_FrameEvent(0,1)"}), Calls());
}

// D1: an object's Once animation ends on its last frame, which View, Loop, Frame and Graphic keep; no event at the end
TEST_F(ObjectAnimation, OnceEndsOnTheLastFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Animate(0, 0, kAnimFlow_Once);
    Tick(kLoopsToTheEnd - 1);
    EXPECT_EQ(1, Object_GetAnimating(&_obj));
    Tick(1);
    EXPECT_EQ(0, Object_GetAnimating(&_obj));
    EXPECT_EQ(1, Object_GetView(&_obj));
    EXPECT_EQ(0, Object_GetLoop(&_obj));
    EXPECT_EQ(1, Object_GetFrame(&_obj));
    EXPECT_EQ(kFirstSprite + 1, Object_GetGraphic(&_obj));
    EXPECT_EQ((std::vector<std::string>{"oThing0_FrameEvent(0,0)", "oThing0_FrameEvent(0,1)"}), Calls());
}

// D1: an object's OnceAndReset animation ends on its first frame, which is shown (Frame, Graphic), without its event,
// as a button's and an overlay's; the character also runs the event
TEST_F(ObjectAnimation, OnceAndResetEndsOnTheFirstFrame)
{
    ASSERT_TRUE(_scripts->IsReady());
    Animate(0, 0, kAnimFlow_OnceAndReset);
    Tick(kLoopsToTheEnd);
    EXPECT_EQ(0, Object_GetAnimating(&_obj));
    EXPECT_EQ(1, Object_GetView(&_obj));
    EXPECT_EQ(0, Object_GetLoop(&_obj));
    EXPECT_EQ(0, Object_GetFrame(&_obj));
    EXPECT_EQ(kFirstSprite, Object_GetGraphic(&_obj));
    EXPECT_EQ((std::vector<std::string>{"oThing0_FrameEvent(0,0)", "oThing0_FrameEvent(0,1)"}), Calls());
}

// An object's Repeat animation goes on from the first frame, with its wait, its sprite and its event
TEST_F(ObjectAnimation, RepeatStartsAgain)
{
    ASSERT_TRUE(_scripts->IsReady());
    const RoomObject &room_obj = _state.Objects[0];
    Animate(0, 0, kAnimFlow_Repeat);
    Tick(kLoopsToTheEnd);
    EXPECT_EQ(1, Object_GetAnimating(&_obj));
    EXPECT_EQ(0, room_obj.Frame);
    EXPECT_EQ(kAnimFrameDelay0, room_obj.AnimWait);
    EXPECT_EQ(kFirstSprite, Object_GetGraphic(&_obj));
    EXPECT_EQ(
        (std::vector<std::string>{"oThing0_FrameEvent(0,0)", "oThing0_FrameEvent(0,1)", "oThing0_FrameEvent(0,0)"}),
        Calls());
}

// D2: an object's repeating animation of a one-frame loop runs the frame's event (and asks for its sound) only at the
// start: a step that keeps the frame number does not, as for a character
TEST_F(ObjectAnimation, OneFrameLoopRunsItsEventOnlyAtTheStart)
{
    ASSERT_TRUE(_scripts->IsReady());
    Animate(1, 0, kAnimFlow_Repeat);
    Tick(3);
    EXPECT_EQ(1, Object_GetAnimating(&_obj));
    EXPECT_EQ(0, Object_GetFrame(&_obj));
    EXPECT_EQ((std::vector<std::string>{"oThing0_FrameEvent(1,0)"}), Calls());
}

// D2: a step from a one-frame loop into the next loop (RunNextLoop) keeps the frame number 0: the next loop's frame is
// shown and its event does not run, as for a character
TEST_F(ObjectAnimation, StepIntoTheNextLoopOnTheSameFrameNumberRunsNoEvent)
{
    ASSERT_TRUE(_scripts->IsReady());
    auto &first_loop = Game::Current().Views[0].Loops[0];
    first_loop.FrameCount = 1;
    first_loop.Flags = LOOPFLAG_RUNNEXTLOOP;
    Animate(0, 0, kAnimFlow_Once);
    Tick(kAnimFrameDelay0 + 1);
    EXPECT_EQ(1, Object_GetAnimating(&_obj));
    EXPECT_EQ(1, Object_GetLoop(&_obj));
    EXPECT_EQ(0, Object_GetFrame(&_obj));
    EXPECT_EQ(kFirstSprite + 2, Object_GetGraphic(&_obj));
    EXPECT_EQ((std::vector<std::string>{"oThing0_FrameEvent(0,0)"}), Calls());
}

// D6: a disabled object, or one without a view, does not animate (a warning, before the loop is checked), as a
// character
TEST_F(ObjectAnimation, DisabledOrViewlessObjectDoesNotAnimate)
{
    ASSERT_TRUE(_scripts->IsReady());
    RoomObject &room_obj = _state.Objects[0];
    room_obj.Flags &= ~OBJF_ENABLED;
    Animate(0, 0, kAnimFlow_Once);
    EXPECT_FALSE(room_obj.is_animating());
    room_obj.Flags |= OBJF_ENABLED;
    room_obj.View = RoomObject::NoView;
    Animate(0, 0, kAnimFlow_Once);
    EXPECT_FALSE(room_obj.is_animating());
    EXPECT_TRUE(Calls().empty());
}

// D13: Object.MovePath with no path (null, or an array that does not resolve to points) warns and stops the move in
// progress where the object is, as Character.MovePath does
TEST_F(LoadedRoom, ObjectMovePathWithoutAPathStopsTheMove)
{
    BindRoomState(_room);
    Game &game = Game::Current();
    RoomObject &room_obj = _state.Objects[0];
    ScriptObject obj;
    obj.id = 0;
    const int lists_before = MoveListsInUse();
    const std::vector<Point> path = {{10, 20}, {20, 20}};
    move_object(0, &path, 0, 0, 2, true, RunPathParams(kAnimFlow_Once, kAnimDirForward));
    room_obj.UpdateCyclingView(game, 0);
    Object_MovePath(&obj, nullptr, 2, 0 /* not blocking */, kAnimFlow_Once, kAnimDirForward);
    EXPECT_FALSE(room_obj.IsMoving());
    EXPECT_EQ(Point(12, 20), Point(room_obj.X, room_obj.Y));
    EXPECT_EQ(lists_before, MoveListsInUse());
}
