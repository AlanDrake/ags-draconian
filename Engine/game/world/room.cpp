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
#include "game/world/room.h"

#include <algorithm>
#include <cctype> // for toupper

#include "data/assetmanager.h"
#include "debug/debug_log.h"
#include "debug/debugger.h"
#include "debug/out.h"
#include "device/sys_events.h"
#include "game/dialog/dialog.h"
#include "game/dynobj/script_objects.h"
#include "game/dynobj/script_pathfinder.h"
#include "game/dynobj/script_shader.h"
#include "game/event.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_init.h"
#include "game/game_state.h"
#include "game/lib/string.h"
#include "game/render/draw.h"
#include "game/render/overlay.h"
#include "game/render/screen.h"
#include "game/room_file.h"
#include "game/room_version.h"
#include "game/script.h"
#include "game/system.h"
#include "game/ui/gui.h"
#include "game/ui/mouse.h"
#include "game/world/character.h"
#include "game/world/hotspot.h"
#include "game/world/move_list.h"
#include "game/world/object.h"
#include "game/world/properties.h"
#include "game/world/region.h"
#include "game/world/room_context.h"
#include "game/world/room_object.h"
#include "game/world/room_state.h"
#include "game/world/walk_behind.h"
#include "game/world/walkable_area.h"
#include "gfx/bitmap.h"
#include "gfx/gfxfilter.h"
#include "gfx/graphicsdriver.h"
#include "gfx/sprite_cache.h"
#include "gui/guimain.h"
#include "main/game_run.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "platform/platform.h"
#include "plugin/plugin_engine.h"
#include "script/cc_common.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/managed_object_pool.h"
#include "script/dynobj/script_user_object.h"
#include "script/script_runtime.h"
#include "util/common.h"
#include "util/stream.h"
#include "util/string_utils.h" //strlwr()

using namespace AGS::Common;
using namespace AGS::Engine;

//=============================================================================
// Constant-initialized, so that no order of initialization between files is involved: the engine's game makes it its
// own room when it is constructed (Game::Game, game.cpp). Nothing reads it during static initialization.
Room *Room::_current = nullptr;

Room::Room() : _tempState(std::make_unique<RoomState>()), TempState(*_tempState)
{
    SetState(nullptr);
}

Room::~Room()
{
    // the copies of the walkable areas that a room load makes (load_new_room): a room that is destroyed while loaded,
    // as the running game's is at the engine's exit, was not released (ReleaseRoomResources)
    delete WalkAreaBackup;
    delete WalkableAreasTemp;
}

void Room::SetState(RoomState *state)
{
    State = state;
    Objects = (state && !state->Objects.empty()) ? &state->Objects[0] : nullptr;
    RoomState &lists = state ? *state : TempState;
    Hotspots = lists.Hotspots;
    Regions = lists.Regions;
    WalkAreas = lists.WalkAreas;
    WalkBehinds = lists.WalkBehinds;
}

Room *Room::SetCurrent(Room *room)
{
    Room *was = _current;
    _current = room ? room : &Game::Current().GetRoom();
    return was;
}

void Room::ResetPlayState()
{
    LoadedWidth = 0;
    LoadedHeight = 0;
    ScriptFinished = 0;
    AnimBackgroundDelay = 0;
    BgFrame = 0;
    BgFrameLocked = 0;
    std::fill(std::begin(WalkableAreasOn), std::end(WalkableAreasOn), 0);
    EnteredAtX = 0;
    EnteredAtY = 0;
    EnteredEdge = 0;
    BgModified = std::vector<bool>(); // frees the storage, as the assignment of a new game state did
    std::fill(std::begin(MaskModified), std::end(MaskModified), false);
}

std::unique_ptr<MaskRouteFinder> room_pathfinder;
RGB_MAP rgb_table; // for 256-col antialiasing
int new_room_flags = 0;
ScriptDrawingSurface *Room_GetDrawingSurfaceForBackground(int bg_index)
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    if (game.DisplayedRoom < 0)
        quit("!Room.GetDrawingSurfaceForBackground: no room is currently loaded");

    if (bg_index == SCR_NO_VALUE)
    {
        bg_index = room.BgFrame;
    }

    if ((bg_index < 0) || (static_cast<uint32_t>(bg_index) >= room.BgFrameCount))
    {
        debug_script_warn("Room.GetDrawingSurfaceForBackground: invalid background number specified: %d, valid range "
                          "in this room is 0..%u",
                          bg_index, room.BgFrameCount - 1);
        return nullptr;
    }

    ScriptDrawingSurface *surface = get_room_bg_surface(bg_index);
    if (surface)
        return surface;

    surface = new ScriptDrawingSurface();
    surface->roomBackgroundNumber = bg_index;
    ccRegisterManagedObject(surface, surface);
    return surface;
}

ScriptDrawingSurface *Room_GetDrawingSurfaceForMask(RoomAreaMask mask)
{
    if (Game::Current().DisplayedRoom < 0)
        quit("!Room_GetDrawingSurfaceForMask: no room is currently loaded");

    if (mask <= kRoomAreaNone || mask >= kNumRoomAreaTypes)
    {
        debug_script_warn("Room.GetDrawingSurfaceForMask: invalid mask index specified: %d, valid range is %d..%d",
                          mask, kRoomAreaHotspot, kRoomAreaRegion);
        return nullptr;
    }

    ScriptDrawingSurface *surface = get_room_mask_surface(mask);
    if (surface)
        return surface;

    surface = new ScriptDrawingSurface();
    surface->roomMaskType = mask;
    ccRegisterManagedObject(surface, surface);
    return surface;
}

int Room_GetHotspotCount()
{
    return MAX_ROOM_HOTSPOTS;
}

int Room_GetObjectCount()
{
    return static_cast<int>(Room::Current().State->Objects.size());
}

int Room_GetRegionCount()
{
    return MAX_ROOM_REGIONS;
}

int Room_GetWalkableAreaCount()
{
    return MAX_WALK_AREAS;
}

int Room_GetWalkbehindCount()
{
    return MAX_WALK_BEHINDS;
}

int Room_GetWidth()
{
    return Room::Current().Width;
}

int Room_GetHeight()
{
    return Room::Current().Height;
}

int Room_GetColorDepth()
{
    return Room::Current().BgImages[0]->GetColorDepth();
}

int Room_GetBackgroundCount()
{
    return Room::Current().BgFrameCount;
}

ScriptShaderInstance *Room_GetBackgroundShader()
{
    return static_cast<ScriptShaderInstance *>(ccGetObjectAddressFromHandle(Room::Current().State->BgShaderHandle));
}

void Room_SetBackgroundShader(ScriptShaderInstance *shader_inst)
{
    Room &room = Room::Current();
    const int shader_handle = ccReplaceObjectHandle(room.State->BgShaderHandle, shader_inst);
    room.State->BgShaderID = shader_inst ? shader_inst->GetID() : ScriptShaderInstance::NullInstanceID;
    room.State->BgShaderHandle = shader_handle;
}

int Room_GetLeftEdge()
{
    return Room::Current().Edges.Left;
}

int Room_GetRightEdge()
{
    return Room::Current().Edges.Right;
}

int Room_GetTopEdge()
{
    return Room::Current().Edges.Top;
}

int Room_GetBottomEdge()
{
    return Room::Current().Edges.Bottom;
}

int Room_GetProperty(const char *property)
{
    Room &room = Room::Current();
    return get_int_property(room.Properties, room.State->PropertyOverrides, property);
}

const char *Room_GetTextProperty(const char *property)
{
    Room &room = Room::Current();
    return get_text_property_dynamic_string(room.Properties, room.State->PropertyOverrides, property);
}

bool Room_SetProperty(const char *property, int value)
{
    return set_int_property(Room::Current().State->PropertyOverrides, property, value);
}

bool Room_SetTextProperty(const char *property, const char *value)
{
    return set_text_property(Room::Current().State->PropertyOverrides, property, value);
}

float Room_GetFaceDirectionRatio()
{
    return Room::Current().State->FaceDirectionRatio;
}

void Room_SetFaceDirectionRatio(float ratio)
{
    Room::Current().State->FaceDirectionRatio = ratio;
}

const char *Room_GetName()
{
    return CreateNewScriptString(Room::Current().GetName());
}

int Room_GetNumber()
{
    return Game::Current().DisplayedRoom;
}

bool Room_Exists(int room)
{
    String room_filename;
    room_filename.Format("room%d.crm", room);
    return EngineServices::Current().Assets->DoesAssetExist(room_filename);
}

ScriptUserObject *Room_NearestWalkableArea(int x, int y)
{
    Room &room = Room::Current();
    if (Game::Current().DisplayedRoom < 0)
        quit("!Room.NearestWalkableArea: no room is currently loaded");
    Point found_pt;
    if (Pathfinding::FindNearestWalkablePoint(
            room.WalkAreaMask.get(), Point(room_to_mask_coord(room, x), room_to_mask_coord(room, y)), found_pt))
    {
        return ScriptStructHelpers::CreatePoint(mask_to_room_coord(room, found_pt.X),
                                                mask_to_room_coord(room, found_pt.Y));
    }
    return nullptr;
}

ScriptDrawingSurface *GetDrawingSurfaceForWalkableArea()
{
    return Room_GetDrawingSurfaceForMask(kRoomAreaWalkable);
}

ScriptDrawingSurface *GetDrawingSurfaceForWalkbehind()
{
    return Room_GetDrawingSurfaceForMask(kRoomAreaWalkBehind);
}

ScriptDrawingSurface *Hotspot_GetDrawingSurface()
{
    return Room_GetDrawingSurfaceForMask(kRoomAreaHotspot);
}

ScriptDrawingSurface *Region_GetDrawingSurface()
{
    return Room_GetDrawingSurfaceForMask(kRoomAreaRegion);
}

ScriptHotspot *Room_GetiHotspots(int idx)
{
    if ((idx < 0) || (idx >= MAX_ROOM_HOTSPOTS))
        return nullptr;
    return &Game::Current().ScHotspots[idx];
}

ScriptObject *Room_GetiObjects(int idx)
{
    if ((idx < 0) || (idx >= MAX_ROOM_OBJECTS))
        return nullptr;
    return &Game::Current().ScObjects[idx];
}

ScriptRegion *Room_GetiRegions(int idx)
{
    if ((idx < 0) || (idx >= MAX_ROOM_REGIONS))
        return nullptr;
    return &Game::Current().ScRegions[idx];
}

ScriptWalkableArea *Room_GetiWalkableAreas(int idx)
{
    if ((idx < 0) || (idx >= MAX_WALK_AREAS))
        return nullptr;
    return &Game::Current().ScWalkableAreas[idx];
}

ScriptWalkbehind *Room_GetiWalkbehinds(int idx)
{
    if ((idx < 0) || (idx >= MAX_WALK_BEHINDS))
        return nullptr;
    return &Game::Current().ScWalkBehinds[idx];
}

ScriptPathfinder *Room_GetPathFinder()
{
    return RoomPathfinder::Create();
}

//=============================================================================

void save_room_data_segment()
{
    Room &room = Room::Current();
    const auto &global_data = room.Script->GetGlobalData();
    room.State->ScriptData.resize(global_data.size());
    if (!global_data.empty())
    {
        std::copy(global_data.begin(), global_data.end(), room.State->ScriptData.begin());
    }
}

void LeaveRoomScreen()
{
    Game &game = Game::Current();
    // Set EngineServices::Screen.InRoomTransition right prior to the transition effect,
    // this will prevent a cursor and @overhotspot@ texts from displaying.
    // The flag will be unset right prior to "after fade-in" event, if it's a
    // normal room change, or immediately on room load if it's a save game
    // getting restored.
    EngineServices::Current().Screen.InRoomTransition = true;
    GUIE::MarkSpecialLabelsForUpdate(kLabelMacro_Overhotspot);

    current_fade_out_effect();

    // room unloaded callback
    run_room_event(kRoomEvent_AfterFadeout);
    // global room unloaded event
    run_on_event(kScriptEvent_RoomAfterFadeout, game.DisplayedRoom);

    AbortAllScripts();
}

void ExportRoomEntityNames(Game &game, const Room &room)
{
    const uint32_t object_count = static_cast<uint32_t>(room.State->Objects.size());
    for (uint32_t i = 0; i < object_count; ++i)
    {
        if (!room.Objects[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(room.Objects[i].ScriptName, &game.Handles.Objects[i]);
    }

    for (uint32_t i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        if (!room.Hotspots[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(room.Hotspots[i].ScriptName, &game.Handles.Hotspots[i]);
    }

    for (uint32_t i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        if (!room.Regions[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(room.Regions[i].ScriptName, &game.Handles.Regions[i]);
    }

    for (uint32_t i = 0; i < MAX_WALK_AREAS; ++i)
    {
        if (!room.WalkAreas[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(room.WalkAreas[i].ScriptName, &game.Handles.WalkableAreas[i]);
    }

    for (uint32_t i = 0; i < MAX_WALK_BEHINDS; ++i)
    {
        if (!room.WalkBehinds[i].ScriptName.IsEmpty())
            ccAddExternalScriptObjectHandle(room.WalkBehinds[i].ScriptName, &game.Handles.WalkBehinds[i]);
    }
}

void RemoveRoomEntityNames(const Room &room)
{
    const uint32_t object_count = static_cast<uint32_t>(room.State->Objects.size());
    for (uint32_t i = 0; i < object_count; ++i)
    {
        if (!room.Objects[i].ScriptName.IsEmpty())
            ccRemoveExternalSymbol(room.Objects[i].ScriptName);
    }

    for (uint32_t i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
    {
        if (!room.Hotspots[i].ScriptName.IsEmpty())
            ccRemoveExternalSymbol(room.Hotspots[i].ScriptName);
    }

    for (uint32_t i = 0; i < MAX_ROOM_REGIONS; ++i)
    {
        if (!room.Regions[i].ScriptName.IsEmpty())
            ccRemoveExternalSymbol(room.Regions[i].ScriptName);
    }

    for (uint32_t i = 0; i < MAX_WALK_AREAS; ++i)
    {
        if (!room.WalkAreas[i].ScriptName.IsEmpty())
            ccRemoveExternalSymbol(room.WalkAreas[i].ScriptName);
    }

    for (uint32_t i = 0; i < MAX_WALK_BEHINDS; ++i)
    {
        if (!room.WalkBehinds[i].ScriptName.IsEmpty())
            ccRemoveExternalSymbol(room.WalkBehinds[i].ScriptName);
    }
}

void SuspendRoom()
{
    Room &room = Room::Current();
    dispose_room_drawdata();
    dispose_room_background_ddb();
    if (room.Script)
        room.Script->UnRegisterExports(simp);
    RemoveRoomEntityNames(room);
}

void ResumeRoom()
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    // the room script's exports and the entities' names, as the room's load gives them (compile_room_script)
    if (room.Script)
        room.Script->RegisterExports(simp);
    ExportRoomEntityNames(game, room);
    // what the engine derives from the room and the game's palette, as the room's load does
    walkbehinds_recalc();
    if (game.Play.ShouldAASprites())
    {
        create_rgb_table(&rgb_table, game.Palette, nullptr);
        rgb_map = &rgb_table;
    }
    color_map = nullptr;
    generate_light_table();
    init_room_pathfinder();
    init_room_drawdata();
    // the screen is drawn again in full, the background from the room's current frame
    invalidate_screen();
    mark_current_background_dirty();
    if (game.Def().BytesPerPixel > 1)
        setpal();
    game.Cursor.GState.MarkChanged();
    GUIE::MarkAllGUIForUpdate(true, true);
}

void ReleaseRoomResources(Room &room)
{
    room.Script = nullptr;
    delete room.WalkAreaBackup;
    room.WalkAreaBackup = nullptr;
    delete room.WalkableAreasTemp;
    room.WalkableAreasTemp = nullptr;
}

void unload_old_room()
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Room &room = Room::Current();
    // if switching games on restore, don't do this
    if (game.DisplayedRoom < 0)
        return;

    LeaveRoomScreen();

    debug_script_log("Unloading room %d", game.DisplayedRoom);

    dispose_room_drawdata();

    const uint32_t object_count = static_cast<uint32_t>(room.State->Objects.size());
    for (uint32_t i = 0; i < object_count; i++)
        room.Objects[i].MoveListID = MoveState::kNoMoveList;

    // Invalidate and detach any active DrawingSurfaces connected to this room
    detach_room_bg_surfaces();

    game.Events.Queue.clear(); // cancel any pending room events

    dispose_room_background_ddb();

    // FIXME: room.State was already dereferenced above (room.State->Objects), so a null one would have crashed there
    if (room.State == nullptr)
        ;
    else if (room.Script)
    {
        save_room_data_segment();
        FreeRoomScript();
    }
    else
        room.State->ScriptData.clear();
    memset(&room.WalkableAreasOn[0], 1, MAX_WALK_AREAS);
    room.BgFrame = 0;
    room.BgFrameLocked = 0;
    remove_all_overlays();
    std::fill(room.BgModified.begin(), room.BgModified.end(), false);
    for (int i = 0; i < kNumRoomAreaTypes; ++i)
        room.MaskModified[i] = false;

    // ensure that any half-moves (eg. with scaled movement) are stopped
    for (int i = 0; i < game_def.CharacterCount; i++)
    {
        game.Characters[i].FullStepX = INVALID_X;
    }

    game.Play.SwapPortraitLastCharacter = -1;
    game.Play.SwapPortraitLastLastCharacter = -1;

    // Remove named room elements from script
    RemoveRoomEntityNames(room);

    croom_ptr_clear();

    // clear the draw caches to save memory, since many of the the involved
    // objects probably aren't on the new screen
    clear_drawobj_cache(true /* keep object callbacks */);

    // if Hide Player Character was ticked, restore it to visible
    if (game.Play.TemporarilyTurnedOffCharacter >= 0)
    {
        game.Characters[game.Play.TemporarilyTurnedOffCharacter].set_enabled(true);
        game.Play.TemporarilyTurnedOffCharacter = -1;
    }

    pool.PrintStats();

    game.DisplayedRoom = -10;
}

// Automatically reset primary room viewport and camera to match the new room size
static void adjust_viewport_to_room()
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    const Size real_room_sz = Size(room.Width, room.Height);
    const Rect main_view = game.Viewports.GetMainViewport();
    Rect new_room_view = RectWH(Size::Clamp(real_room_sz, Size(1, 1), main_view.GetSize()));

    auto view = game.Viewports.GetRoomViewport(0);
    view->SetRect(new_room_view);
    auto cam = view->GetCamera();
    if (cam)
    {
        cam->SetSize(new_room_view.GetSize());
        cam->SetAt(0, 0);
        cam->Release();
    }
}

// Run through all viewports and cameras to make sure they can work in new room's bounds
static void update_all_viewcams_with_newroom()
{
    Game &game = Game::Current();
    for (int i = 0; i < game.Viewports.GetRoomCameraCount(); ++i)
    {
        auto cam = game.Viewports.GetRoomCamera(i);
        const Rect old_pos = cam->GetRect();
        cam->SetSize(old_pos.GetSize());
        cam->SetAt(old_pos.Left, old_pos.Top);
    }
}

// Looks for the room script available as a separate asset (room<N>.o).
// This is optional, so no error is raised if one is not found.
// If found however, it will replace room script if one had been loaded
// from the room file itself.
HError LoadRoomScript(RoomStruct *room, int room_id)
{
    String filename = String::FromFormat("room%d.o", room_id);
    auto in = EngineServices::Current().Assets->OpenAsset(filename);
    if (in)
    {
        auto script = UScript(ccScript::CreateFromStream(in.get()));
        if (!script)
            return new Error("Failed to load a script module: %s\n%s", filename.GetCStr(),
                             cc_get_error().ErrorString.GetCStr());
        room->CompiledScript = std::move(script);
    }
    return HError::None();
}

static void reset_temp_room()
{
    Room::Current().TempState = RoomState();
}

// Starts the objects of the room's state (room.State->Objects) in the element range [start, end) from their
// definitions, as at the first visit: each is a copy of what the room file says, with a new play state. The
// sprite and the baseline are kept within what the legacy save format holds (16 bits); the room file holds the
// blocking rectangle's four values in 16 bits.
static void StartObjectsFromDefinitions(Room &room, size_t start, size_t end)
{
    const RoomDef &def = room.Def();
    for (uint32_t i = start; i < end; ++i)
    {
        const RoomObjectDef &obj_def = def.Objects[i];
        RoomObject &obj = room.State->Objects[i];
        obj = RoomObject(obj_def);
        obj.Sprite = Math::InRangeOrDef<uint16_t>(obj_def.Sprite, 0);
        obj.Baseline = static_cast<int16_t>(obj_def.Baseline); // 16 bits: the legacy save format
        obj.UpdateGraphicSpace();
        if (obj_def.Sprite > UINT16_MAX)
            debug_script_warn("Object's (id %d) sprite %d outside of internal range (%d), reset to 0", i,
                              obj_def.Sprite, UINT16_MAX);
    }
}

// Starts the hotspots, regions, walk-behinds and walkable areas of the room's state (room.State) from their
// definitions: each is a copy of what the room file says, the hotspots and regions disabled. A walk-behind's baseline
// is kept within what the legacy save format holds (16 bits).
static void StartEntitiesFromDefinitions(Room &room)
{
    const RoomDef &def = room.Def();
    RoomState &state = *room.State;
    for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
    {
        state.WalkBehinds[i] = RoomWalkBehind(def.WalkBehinds[i]);
        state.WalkBehinds[i].Baseline = static_cast<int16_t>(def.WalkBehinds[i].Baseline); // 16 bits, as before
    }
    for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
        state.Hotspots[i] = RoomHotspot(def.Hotspots[i]);
    for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
        state.Regions[i] = RoomRegion(def.Regions[i]);
    for (int i = 0; i < MAX_WALK_AREAS; ++i)
        state.WalkAreas[i] = RoomWalkableArea(def.WalkAreas[i]);
}

HError LoadRoom(const String &filename, RoomStruct *room, AssetManager *mgr,
                const std::vector<SpriteInfo> &sprite_infos)
{
    auto in = mgr->OpenAsset(filename);
    if (in == nullptr)
        return new RoomFileError(kRoomFileErr_FileOpenFailed, "Filename: %s.", filename.GetCStr());
    RoomDef room_data;
    HRoomFileError err = LoadRoom(&room_data, std::move(in), &sprite_infos);
    if (!err)
        return new Error(*err);
    *room = RoomStruct(room_data);
    return HError::None();
}

HError ReadRoomFileScriptNames(int room_id, RoomDef &def)
{
    const String filename = String::FromFormat("room%d.crm", room_id);
    const AssetManager *assets = EngineServices::Current().Assets.get();
    std::unique_ptr<Stream> in;
    if (assets)
        in = assets->OpenAsset(filename);
    if (!in)
        return new RoomFileError(kRoomFileErr_FileOpenFailed, "Filename: %s.", filename.GetCStr());
    RoomDataSource src(filename, std::move(in));
    HRoomFileError err = OpenRoomFile(src);
    if (err)
    {
        RoomReadOptions read_opts;
        read_opts.SkipImageData = true;
        err = ReadRoomData(&def, nullptr, std::move(src.InputStream), src.DataVersion,
                           {{kRoomFblk_Main, ""}, {kRoomFblk_ObjectScNames, ""}, {kRoomFblk_None, "v400_areanames"}},
                           read_opts);
    }
    if (!err)
        return new Error(*err);
    return HError::None();
}

bool BindRoomState(Room &room)
{
    const RoomDef &def = room.Def();
    // Decide what to do if we have been or not in this room before
    const bool first_visit = !room.State->IsVisited;
    if (first_visit)
    {
        // If we have not been in this room before, then copy necessary fields from the room's data
        room.State->ScriptData.clear();
        room.State->Objects.resize(def.Objects.size());
        room.State->FaceDirectionRatio = room.Options.FaceDirectionRatio;
        StartObjectsFromDefinitions(room, 0u, def.Objects.size());
        StartEntitiesFromDefinitions(room);
        // the hotspots and regions start enabled
        for (int i = 0; i < MAX_ROOM_HOTSPOTS; i++)
            room.State->Hotspots[i].IsEnabled = true;
        for (int i = 0; i < MAX_ROOM_REGIONS; i++)
            room.State->Regions[i].IsEnabled = 1;

        room.State->IsVisited = true;
    }
    else
    {
        // We HAD been in this room, so the room state keeps what the game changed... but
        // If the restored number of object states does not match real room,
        // then adjust the *room state* by either expanding or cutting objects array
        const size_t was_obj_states = room.State->Objects.size();
        if (was_obj_states != def.Objects.size())
        {
            Debug::Printf(kDbgMsg_Warn,
                          "WARNING: the restored room state has different number of object states than the current "
                          "room has objects (%u vs %u).",
                          static_cast<uint32_t>(was_obj_states), (uint32_t)def.Objects.size());
            room.State->Objects.resize(def.Objects.size());
            if (was_obj_states < def.Objects.size())
                StartObjectsFromDefinitions(room, was_obj_states, def.Objects.size());
        }
        // The objects kept from the earlier visit, or from a save, take again from the room file what a room state
        // does not keep (RoomObject::RebindDefinition)
        const size_t kept_objects = std::min(was_obj_states, def.Objects.size());
        for (size_t i = 0; i < kept_objects; ++i)
            room.State->Objects[i].RebindDefinition(def.Objects[i]);
        // So do the hotspots, regions, walk-behinds and walkable areas: among what they take again are a region's
        // light level and tint and a walkable area's scaling, which a script's change does not outlive the visit;
        // they keep a hotspot's name, a walk-behind's baseline and a walkable area's face direction ratio
        for (int i = 0; i < MAX_WALK_BEHINDS; ++i)
            room.State->WalkBehinds[i].RebindDefinition(def.WalkBehinds[i]);
        for (int i = 0; i < MAX_ROOM_HOTSPOTS; ++i)
            room.State->Hotspots[i].RebindDefinition(def.Hotspots[i]);
        for (int i = 0; i < MAX_ROOM_REGIONS; ++i)
            room.State->Regions[i].RebindDefinition(def.Regions[i]);
        for (int i = 0; i < MAX_WALK_AREAS; ++i)
            room.State->WalkAreas[i].RebindDefinition(def.WalkAreas[i]);
    }

    // the object list may have been resized
    room.SetState(room.State);
    return first_visit;
}

void load_new_room(int room_id, Character *ch)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Room &room = Room::Current();
    debug_script_log("Loading room %d", room_id);

    String room_filename;
    game.Events.DoneAsError = false;
    services.RoomChangeCount++;
    game.DisplayedRoom = room_id;

    room_filename.Format("room%d.crm", room_id);

    // load the room from disk
    set_our_eip(200);
    room.GameID = NO_GAME_ID_IN_ROOM_FILE;
    HError err = LoadRoom(room_filename, &room, services.Assets.get(), game.SpriteInfos);
    if (!err)
    {
        quitprintf("Unable to load the room file '%s'. Error: %s", room_filename.GetCStr(),
                   err->FullMessage().GetCStr());
    }

    if ((room.GameID != NO_GAME_ID_IN_ROOM_FILE) && (room.GameID != game_def.UniqueID))
    {
        quitprintf("!Unable to load '%s'. This room file is assigned to a different game.", room_filename.GetCStr());
    }

    err = LoadRoomScript(&room, room_id);
    if (!err)
    {
        quitprintf("!Unable to load script from '%s'. Error: %s", room_filename.GetCStr(),
                   err->FullMessage().GetCStr());
    }

    // Optionally dump joint RTTI into the log
    if (services.LogScriptRTTI && RuntimeScript::GetJointRTTI())
    {
        Debug::Printf(PrintRTTI(RuntimeScript::GetJointRTTI()->AsConstRTTI()));
    }
    // Optionally dump room script's TOC into the log
    if (services.LogScriptTOC && room.CompiledScript && room.CompiledScript->sctoc)
    {
        Debug::Printf(PrintScriptTOC(*room.CompiledScript->sctoc, room.CompiledScript->sectionNames[0].c_str()));
    }

    set_our_eip(201);

    room.LoadedWidth = room.Width;
    room.LoadedHeight = room.Height;
    room.AnimBackgroundDelay = room.BgAnimDelay;
    game.Play.BgAnimWait = room.AnimBackgroundDelay;
    room.BgModified.resize(room.BgFrameCount);

    // Fixup the frame index, in case the new room does not have enough background frames
    if (room.BgFrame < 0 || static_cast<size_t>(room.BgFrame) >= room.BgFrameCount)
        room.BgFrame = 0;

    // Set up the 8-bit palettes: a color the game marks as PAL_BACKGROUND takes the room's palette;
    // for every other color the game-wide one is copied into each background frame's palette
    for (size_t pal_index = 0; pal_index < 256; pal_index++)
    {
        if (game_def.PaletteUses[pal_index] == PAL_BACKGROUND)
            game.Palette[pal_index] = room.Palette[pal_index];
        else
        {
            // copy the game-wide colours into the room palette
            for (size_t i = 0; i < room.BgFrameCount; ++i)
                room.BgFrames[i].Palette[pal_index] = game.Palette[pal_index];
        }
    }

    for (size_t i = 0; i < room.BgFrameCount; ++i)
    {
        room.BgImages[i] = PrepareSpriteForUse(room.BgImages[i], false /* no alpha */, false /* no keep mask */,
                                               false /* dont care about alpha */, room.BgFrames[i].Palette);
    }

    // If the room script data did not have any name, then assign room filename, primarily for test/debug purposes
    if (room.CompiledScript && room.CompiledScript->GetScriptName().empty())
        room.CompiledScript->SetScriptName(room_filename.GetCStr());

    set_our_eip(202);
    Mouse_SetBounds(0, 0, 0, 0);

    set_our_eip(203);
    game.RoomChange.InNewRoom = kEnterRoom_Normal;


    // room.WalkableAreasTemp is used by the pathfinder to generate a
    // copy of the walkable areas - allocate it here to save time later
    delete room.WalkableAreasTemp;
    room.WalkableAreasTemp =
        BitmapHelper::CreateBitmap(room.WalkAreaMask->GetWidth(), room.WalkAreaMask->GetHeight(), 8);

    // Make a backup copy of the walkable areas prior to
    // any RemoveWalkableArea commands
    delete room.WalkAreaBackup;
    // copy of the walkable area mask
    room.WalkAreaBackup = BitmapHelper::CreateBitmapCopy(room.WalkAreaMask.get());

    set_our_eip(204);
    redo_walkable_areas();
    walkbehinds_recalc();

    set_our_eip(205);
    if (ch != nullptr)
    {
        // if not restoring a game, always reset temp room
        reset_temp_room();
    }

    // A room with a valid number has its own saveable RoomState, any other one (e.g. the intro) uses room.TempState
    if ((room_id >= 0) & (room_id < MAX_ROOMS))
        room.SetState(GetRoomState(room_id));
    else
        room.SetState(&room.TempState);

    const bool been_here = room.State->IsVisited;
    if (BindRoomState(room))
        game.RoomChange.InNewRoom = kEnterRoom_FirstTime;

    // Export named room elements to script
    ExportRoomEntityNames(game, room);

    set_our_eip(210);
    if (game.Play.ShouldAASprites())
    {
        create_rgb_table(&rgb_table, game.Palette, nullptr);
        rgb_map = &rgb_table;
    }
    set_our_eip(211);
    if (ch != nullptr)
    {
        // if it's not a Restore Game

        // if a following character is still waiting to come into the
        // previous room, force it out so that the timer resets
        for (int i = 0; i < game_def.CharacterCount; i++)
        {
            if ((game.Characters[i].Following >= 0) && (game.Characters[i].Room < 0))
            {
                if ((game.Characters[i].Following == game.PlayerCharacterID) && (ch->PreviousRoom == room_id))
                    // the player went back to the previous room, so make sure
                    // the following character is still there
                    game.Characters[i].Room = room_id;
                else
                    game.Characters[i].Room = game.Characters[game.Characters[i].Following].Room;
            }
        }

        ch->PreviousRoom = ch->Room;
        ch->Room = room_id;
        // only stop moving if it's a new room, not a restore game
        for (int i = 0; i < game_def.CharacterCount; i++)
            Character_StopMoving(&game.Characters[i]);
    }

    room.Script = nullptr;
    if (services.Debug.Flags & DBG_NOSCRIPT)
        ;
    else if (room.CompiledScript)
    {
        compile_room_script();
        if (been_here)
        {
            const auto &global_data = room.Script->GetGlobalData();
            if (room.State->ScriptData.size() > global_data.size())
            {
                quitprintf("Restored Room %d script data size exceeds current script data (%zu vs %zu bytes).", room_id,
                           room.State->ScriptData.size(), global_data.size());
            }
            else if (room.State->ScriptData.size() < global_data.size())
            {
                Debug::Printf(kDbgMsg_Warn,
                              "WARNING: Restored Room %d script data size is less than the current script data (%zu vs "
                              "%zu bytes)",
                              room_id, room.State->ScriptData.size(), global_data.size());
            }
            room.Script->CopyGlobalData(room.State->ScriptData);
        }
    }
    set_our_eip(207);
    room.EnteredEdge = -1;

    if ((game.RoomChange.X != SCR_NO_VALUE) && (ch != nullptr))
    {
        ch->X = game.RoomChange.X;
        ch->Y = game.RoomChange.Y;
        if (game.RoomChange.PlaceOnWalkable)
            Character_PlaceOnWalkableArea(ch);

        if (game.RoomChange.Loop != SCR_NO_VALUE)
            ch->Loop = game.RoomChange.Loop;
    }
    // reset new_room instructions
    game.RoomChange.X = game.RoomChange.Y = SCR_NO_VALUE;
    game.RoomChange.Loop = SCR_NO_VALUE;
    game.RoomChange.PlaceOnWalkable = false;

    if ((game.RoomChange.Pos > 0) & (ch != nullptr))
    {
        if (game.RoomChange.Pos >= 4000)
        {
            room.EnteredEdge = 3;
            ch->Y = room.Edges.Top + 1;
            ch->X = game.RoomChange.Pos % 1000;
            if (ch->X == 0)
                ch->X = room.Width / 2;
            if (ch->X <= room.Edges.Left)
                ch->X = room.Edges.Left + 3;
            if (ch->X >= room.Edges.Right)
                ch->X = room.Edges.Right - 3;
            ch->Loop = 0;
        }
        else if (game.RoomChange.Pos >= 3000)
        {
            room.EnteredEdge = 2;
            ch->Y = room.Edges.Bottom - 1;
            ch->X = game.RoomChange.Pos % 1000;
            if (ch->X == 0)
                ch->X = room.Width / 2;
            if (ch->X <= room.Edges.Left)
                ch->X = room.Edges.Left + 3;
            if (ch->X >= room.Edges.Right)
                ch->X = room.Edges.Right - 3;
            ch->Loop = 3;
        }
        else if (game.RoomChange.Pos >= 2000)
        {
            room.EnteredEdge = 1;
            ch->X = room.Edges.Right - 1;
            ch->Y = game.RoomChange.Pos % 1000;
            if (ch->Y == 0)
                ch->Y = room.Height / 2;
            if (ch->Y <= room.Edges.Top)
                ch->Y = room.Edges.Top + 3;
            if (ch->Y >= room.Edges.Bottom)
                ch->Y = room.Edges.Bottom - 3;
            ch->Loop = 1;
        }
        else if (game.RoomChange.Pos >= 1000)
        {
            room.EnteredEdge = 0;
            ch->X = room.Edges.Left + 1;
            ch->Y = game.RoomChange.Pos % 1000;
            if (ch->Y == 0)
                ch->Y = room.Height / 2;
            if (ch->Y <= room.Edges.Top)
                ch->Y = room.Edges.Top + 3;
            if (ch->Y >= room.Edges.Bottom)
                ch->Y = room.Edges.Bottom - 3;
            ch->Loop = 2;
        }
        // if starts on un-walkable area
        if (get_walkable_area_pixel(room, ch->X, ch->Y) == 0)
        {
            if (game.RoomChange.Pos >= 3000)
            { // bottom or top of screen
                int try_left = ch->X - 1, try_right = ch->X + 1;
                while (1)
                {
                    if (get_walkable_area_pixel(room, try_left, ch->Y) > 0)
                    {
                        ch->X = try_left;
                        break;
                    }
                    if (get_walkable_area_pixel(room, try_right, ch->Y) > 0)
                    {
                        ch->X = try_right;
                        break;
                    }
                    int nowhere = 0;
                    if (try_left > room.Edges.Left)
                    {
                        try_left--;
                        nowhere++;
                    }
                    if (try_right < room.Edges.Right)
                    {
                        try_right++;
                        nowhere++;
                    }
                    if (nowhere == 0)
                        break; // no place to go, so leave him
                }
            }
            else if (game.RoomChange.Pos >= 1000)
            { // left or right
                int try_left = ch->Y - 1, try_right = ch->Y + 1;
                while (1)
                {
                    if (get_walkable_area_pixel(room, ch->X, try_left) > 0)
                    {
                        ch->Y = try_left;
                        break;
                    }
                    if (get_walkable_area_pixel(room, ch->X, try_right) > 0)
                    {
                        ch->Y = try_right;
                        break;
                    }
                    int nowhere = 0;
                    if (try_left > room.Edges.Top)
                    {
                        try_left--;
                        nowhere++;
                    }
                    if (try_right < room.Edges.Bottom)
                    {
                        try_right++;
                        nowhere++;
                    }
                    if (nowhere == 0)
                        break; // no place to go, so leave him
                }
            }
        }
        game.RoomChange.Pos = 0;
    }
    if (ch != nullptr)
    {
        room.EnteredAtX = ch->X;
        room.EnteredAtY = ch->Y;
        if (ch->X >= room.Edges.Right)
            room.EnteredEdge = 1;
        else if (ch->X <= room.Edges.Left)
            room.EnteredEdge = 0;
        else if (ch->Y >= room.Edges.Bottom)
            room.EnteredEdge = 2;
        else if (ch->Y <= room.Edges.Top)
            room.EnteredEdge = 3;
    }

    set_our_eip(208);
    if (ch != nullptr)
    {
        if (room.Options.ShowPlayerCharacter)
        {
            ch->set_enabled(true);
            enable_cursor_mode(game_def.GetModeWalk());
        }
        else
        {
            ch->set_enabled(false);
            disable_cursor_mode(game_def.GetModeWalk());
            // remember which character we turned off, in case they
            // use SetPlayerCharacter within this room (so we re-enable
            // the correct character when leaving the room)
            game.Play.TemporarilyTurnedOffCharacter = game.PlayerCharacterID;
        }
        if (ch->Flags & CHF_FIXVIEW)
            ;
        else if (room.Options.PlayerView == 0)
            Character_SetViewDirect(ch, ch->NormalView, true);
        else
            Character_SetViewDirect(ch, room.Options.PlayerView - 1, true);
    }
    color_map = nullptr;

    set_our_eip(209);
    generate_light_table();

    // If we are not restoring a save, update cameras to accomodate for this
    // new room; otherwise this is done later when cameras are recreated.
    if (ch != nullptr)
    {
        if (game.Viewports.IsAutoRoomViewport())
            adjust_viewport_to_room();
        update_all_viewcams_with_newroom();
        game.Viewports.UpdateRoomCameras(); // update auto tracking
    }

    init_room_pathfinder();
    init_room_drawdata();
    room.BgSurfaceHandles.resize(room.BgFrameCount);

    set_our_eip(212);
    invalidate_screen();
    new_room_flags = 0;
    game.Play.GlobalScriptTimer = -1; // avoid screw-ups with changing screens
    game.Play.PlayerRegionID = 0;

    // drop any input which they might have done while it was loading
    ags_clear_input_queue();
    // no fade in, so set the palette immediately in case of 256-col sprites
    if (game_def.BytesPerPixel > 1)
        setpal();

    set_our_eip(220);
    update_polled_stuff();
    debug_script_log("Now in room %d", game.DisplayedRoom);
    game.Cursor.GState.MarkChanged();
    GUIE::MarkAllGUIForUpdate(true, true);
    pl_run_plugin_hooks(kPluginEvt_EnterRoom, game.DisplayedRoom);
}

void new_room(int room_id, Character *ch)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    Room &room = Room::Current();
    EndSkippingUntilCharStops();

    debug_script_log("Room change requested to room %d", room_id);

    // we are currently running Leaves Screen scripts
    game.Events.InLeavesScreen = room_id;

    // A restore or a restart asked for in a leave event (run when the event's script ends) is done before the event
    // returns. If it suspended this game for another (EngineServices::GameRestoredCount), the room change ends there.
    // The game replaced (ExchangeContents): the room change was the replaced game's, the game now running is not
    // leaving its room (its InLeavesScreen is the initializer), and the Room that room refers to went with the
    // replaced game, which is destroyed. The restored game refused: this game was resumed in its room, which it is not
    // leaving either, and NewRoom must not take a room number for the leave event, so its InLeavesScreen is reset. A
    // restore that failed before it touched the game (no such save) is not counted, and the room change goes on.
    const int restored_count_was = services.GameRestoredCount;
    auto game_was_replaced = [&]()
    {
        if (restored_count_was == services.GameRestoredCount)
            return false;
        game.Events.InLeavesScreen = -1;
        return true;
    };

    // player leaves screen event
    run_room_event(kRoomEvent_BeforeFadeout);
    if (game_was_replaced())
        return;
    // Run the global OnRoomLeave event
    run_on_event(kScriptEvent_RoomLeave, game.DisplayedRoom);
    if (game_was_replaced())
        return;

    pl_run_plugin_hooks(kPluginEvt_LeaveRoom, game.DisplayedRoom);
    if (game_was_replaced())
        return;

    // update the new room number if it has been altered by OnLeave scripts
    room_id = game.Events.InLeavesScreen;
    game.Events.InLeavesScreen = -1;

    if ((game.PlayerChar->Following >= 0) && (game.Characters[game.PlayerChar->Following].Room != room_id))
    {
        // the player character is following another character,
        // who is not in the new room. therefore, abort the follow
        game.PlayerChar->SetFollowing(-1);
    }

    // change rooms
    unload_old_room();

    if (services.Config.ClearCacheOnRoomChange)
    {
        // Delete all cached resources
        services.Sprites.DisposeAllFreeCached();
        soundcache_clear();
        texturecache_clear();
    }

    load_new_room(room_id, ch);

    // Update background frame state (it's not a part of the RoomState currently)
    room.BgFrame = 0;
    room.BgFrameLocked = (room.Options.Flags & kRoomFlag_BkgFrameLocked) != 0;
}

void set_room_placeholder()
{
    Room &room = Room::Current();
    room.InitDefaults();
    std::shared_ptr<Bitmap> dummy_bg(new Bitmap(1, 1, 8));
    room.BgImages.resize(1, dummy_bg);
    room.HotspotMask = dummy_bg;
    room.RegionMask = dummy_bg;
    room.WalkAreaMask = dummy_bg;
    room.WalkBehindMask = dummy_bg;

    reset_temp_room();
    room.SetState(&room.TempState);
    // While no room is loaded, the hotspots, regions, walkable areas and walk-behinds read are those of the
    // placeholder: copies of its definition. The state is not marked visited.
    StartEntitiesFromDefinitions(room);
}

void first_room_initialization()
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    EngineServices::Current().Screen.InRoomTransition = true;
    game.PlayerChar->PreviousRoom = -1;
    set_loop_counter(0);
    // Reset background frame state
    room.BgFrame = 0;
    room.BgFrameLocked = (room.Options.Flags & kRoomFlag_BkgFrameLocked) != 0;
}

void check_new_room()
{
    Game &game = Game::Current();
    // if they're in a new room, run Player Enters Screen and on_event(ENTER_ROOM)
    if ((game.RoomChange.InNewRoom != kEnterRoom_None) && (game.RoomChange.InNewRoom != kEnterRoom_RestoredSave))
    {
        AGSEvent event(AGSEvent_Object(kObjEventType_Room, 0, kRoomEvent_BeforeFadein, game.PlayerCharacterID));
        // make sure that any script calls don't re-call enters screen
        const EnterNewRoomState saved_in_new_room = game.RoomChange.InNewRoom;
        game.RoomChange.InNewRoom = kEnterRoom_None;
        DisableInterfaceEx(true /* update cursor */);
        // sync drawable object states before running event
        // in case they access these properties in a script callback
        SyncDrawablesState();
        process_event(&event);
        EnableInterfaceEx(true /* update cursor */);
        game.RoomChange.InNewRoom = saved_in_new_room;
    }
}

void compile_room_script()
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    cc_clear_error();

    room.Script = RuntimeScript::Create(room.CompiledScript.get());
    if ((cc_has_error()) || (room.Script == nullptr))
    {
        quitprintf("Unable to create local script:\n%s", cc_get_error().ErrorString.GetCStr());
    }

    room.Script->RegisterExports(simp);
    if (!room.Script->ResolveImports(simp))
        quitprintf("Unable to resolve imports in room script:\n%s", cc_get_error().ErrorString.GetCStr());

    game.Scripts.RepExecAlways.RoomHasFunction = true;
    game.Scripts.LateRepExecAlways.RoomHasFunction = true;
    game.Scripts.GetDialogOptionsDimensions.RoomHasFunction = true;
}

void on_background_frame_change()
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Room &room = Room::Current();
    invalidate_screen();
    mark_current_background_dirty();

    // get the new frame's palette
    memcpy(game.Palette, room.BgFrames[room.BgFrame].Palette, sizeof(RGB) * 256);

    // hi-colour, update the palette. It won't have an immediate effect
    // but will be drawn properly when the screen fades in
    if (game_def.BytesPerPixel > 1)
        setpal();

    if (game.Events.InEntersScreen)
        return;

    // Don't update the palette if it hasn't changed
    if (room.BgFrames[room.BgFrame].IsPaletteShared)
        return;

    // 256-colours, tell it to update the palette (will actually be done as
    // close as possible to the screen update to prevent flicker problem)
    if (game_def.BytesPerPixel == 1)
        room.BgJustChanged = 1;
}

void croom_ptr_clear()
{
    Room::Current().SetState(nullptr);
}

ScriptDrawingSurface *get_room_bg_surface(uint32_t bg_index)
{
    const std::vector<int> &handles = Room::Current().BgSurfaceHandles;
    assert(bg_index >= 0 && bg_index < handles.size());
    // FIXME: the bare "bg_index &&" makes this return null for background 0 even if it has a surface attached
    if (bg_index >= 0 && bg_index && handles[bg_index] > 0)
    {
        ScriptDrawingSurface *surface =
            static_cast<ScriptDrawingSurface *>(ccGetObjectAddressFromHandle(handles[bg_index]));
        if (surface)
            return surface;
    }
    return nullptr;
}

ScriptDrawingSurface *get_room_mask_surface(RoomAreaMask mask)
{
    assert(mask > kRoomAreaNone && mask < kNumRoomAreaTypes);
    const int *handles = Room::Current().MaskSurfaceHandles;
    if (mask > kRoomAreaNone && mask < kNumRoomAreaTypes && handles[mask] > 0)
    {
        ScriptDrawingSurface *surface =
            static_cast<ScriptDrawingSurface *>(ccGetObjectAddressFromHandle(handles[mask]));
        if (surface)
            return surface;
    }
    return nullptr;
}

void attach_room_bg_surface(uint32_t bg_index, int surface_handle)
{
    std::vector<int> &handles = Room::Current().BgSurfaceHandles;
    assert(bg_index >= 0 && bg_index < handles.size());
    if (bg_index >= 0 && bg_index < handles.size())
        handles[bg_index] = surface_handle;
}

void attach_room_mask_surface(RoomAreaMask mask, int surface_handle)
{
    assert(mask > kRoomAreaNone && mask < kNumRoomAreaTypes);
    if (mask > kRoomAreaNone && mask < kNumRoomAreaTypes)
        Room::Current().MaskSurfaceHandles[mask] = surface_handle;
}

void detach_room_bg_surfaces()
{
    Room &room = Room::Current();
    // Invalidate any linked DrawingSurfaces
    for (auto &ds_handle : room.BgSurfaceHandles)
    {
        if (ds_handle > 0)
        {
            ScriptDrawingSurface *surface =
                static_cast<ScriptDrawingSurface *>(ccGetObjectAddressFromHandle(ds_handle));
            if (surface)
                surface->Invalidate();
            ds_handle = 0;
        }
    }
    for (auto &ds_handle : room.MaskSurfaceHandles)
    {
        if (ds_handle > 0)
        {
            ScriptDrawingSurface *surface =
                static_cast<ScriptDrawingSurface *>(ccGetObjectAddressFromHandle(ds_handle));
            if (surface)
                surface->Invalidate();
            ds_handle = 0;
        }
    }
}

void on_room_bg_surface_release(uint32_t bg_index, bool modified)
{
    Room &room = Room::Current();
    // a game aside has no room on screen: its room is suspended, or not loaded yet (its lists are then empty or of the
    // running room's length: a surface that a save restored into it may name a frame past them)
    const bool on_screen = !Game::IsCurrentAside();
    if (modified)
    {
        if (on_screen && (bg_index == room.BgFrame))
        {
            invalidate_screen();
            mark_current_background_dirty();
        }
        if (bg_index < room.BgModified.size())
            room.BgModified[bg_index] = true;
    }
    if (bg_index < room.BgSurfaceHandles.size())
        room.BgSurfaceHandles[bg_index] = 0;
}

void on_room_mask_surface_release(RoomAreaMask mask, bool modified)
{
    Room &room = Room::Current();
    // as on_room_bg_surface_release: the walk-behinds and the mask's debug picture are the room's on screen
    const bool on_screen = !Game::IsCurrentAside();
    if (modified)
    {
        if (on_screen && (mask == kRoomAreaWalkBehind))
        {
            walkbehinds_recalc();
        }
        if (on_screen && (get_room_mask_debugmode() == mask))
        {
            debug_draw_room_mask(mask);
        }
        room.MaskModified[mask] = true;
    }
    room.MaskSurfaceHandles[mask] = 0;
}

void init_room_pathfinder()
{
    if (!room_pathfinder)
        room_pathfinder = Pathfinding::CreateDefaultMaskPathfinder();
}

void dispose_room_pathfinder()
{
    room_pathfinder.reset();
}

MaskRouteFinder *get_room_pathfinder()
{
    return room_pathfinder.get();
}

// coordinate conversion (room) ---> (room mask)
int room_to_mask_coord(Room &room, int coord)
{
    return coord / room.MaskResolution;
}
// coordinate conversion (room mask) ---> (room)
int mask_to_room_coord(Room &room, int coord)
{
    return coord * room.MaskResolution;
}

#include "debug/out.h"
#include "game/dynobj/script_string.h"
#include "script/script_runtime.h"

void SetAmbientTint(int red, int green, int blue, int opacity, int luminance)
{
    Game &game = Game::Current();
    if ((red < 0) || (green < 0) || (blue < 0) || (red > 255) || (green > 255) || (blue > 255) || (opacity < 0) ||
        (opacity > 255) || (luminance < 0) || (luminance > 255))
        quit("!SetTint: invalid parameter. R,G,B must be 0-255, opacity & luminance 0-255");

    debug_script_log("Set ambient tint RGB(%d,%d,%d) %d", red, green, blue, opacity);

    game.Play.IsAmbientTintEnabled = opacity > 0;
    game.Play.AmbientTintRed = red;
    game.Play.AmbientTintGreen = green;
    game.Play.AmbientTintBlue = blue;
    game.Play.AmbientTintLevel = opacity;
    game.Play.AmbientTintLight = luminance;
}

void SetAmbientLightLevel(int light_level)
{
    Game &game = Game::Current();
    light_level = Math::Clamp(light_level, -255, 255);

    game.Play.IsAmbientTintEnabled = light_level != 0;
    game.Play.AmbientTintLevel = 0;
    game.Play.AmbientTintLight = light_level;
}

void NewRoom(int nrnum)
{
    Game &game = Game::Current();
    if (nrnum < 0)
        quitprintf("!NewRoom: room change requested to invalid room number %d.", nrnum);

    if (game.DisplayedRoom < 0)
    {
        // called from game_start; change the room where the game will start
        game.PlayerChar->Room = nrnum;
        return;
    }


    debug_script_log("Room change requested to room %d", nrnum);
    EndSkippingUntilCharStops();

    can_run_delayed_command();

    if (handle_state_change_in_dialog_request("NewRoom", DIALOG_NEWROOM + nrnum))
        return; // handled

    if (game.Events.InLeavesScreen >= 0)
    {
        // NewRoom called from the Player Leaves Screen event -- just
        // change which room it will go to
        game.Events.InLeavesScreen = nrnum;
    }
    else if (game.Events.InEntersScreen)
    {
        setevent(AGSEvent_NewRoom(nrnum));
        return;
    }
    else if (!is_inside_script())
    {
        new_room(nrnum, game.PlayerChar);
        return;
    }
    else if (is_inside_script())
    {
        get_executingscript()->QueueAction(PostScriptAction(ePSANewRoom, nrnum, "NewRoom"));
        // we might be within a MoveCharacterBlocking -- the room
        // change should abort it
        if (is_char_walking_ndirect(game.PlayerChar))
        {
            // stop the character, but doesn't fix the character to a walkable area
            Character_StopMovingEx(game.PlayerChar, false);
        }
    }
}

void ResetRoom(int nrnum)
{
    if (nrnum == Game::Current().DisplayedRoom)
        quitprintf("!ResetRoom: cannot reset current room  %d", nrnum);
    if ((nrnum < 0) || (nrnum >= MAX_ROOMS))
        quitprintf("!ResetRoom: invalid room number %d", nrnum);

    ResetRoomState(nrnum);

    debug_script_log("Room %d reset to original state", nrnum);
}

int HasPlayerBeenInRoom(int roomnum)
{
    if ((roomnum < 0) || (roomnum >= MAX_ROOMS))
        return 0;
    RoomState *roomstat = GetRoomStateIfExists(roomnum);
    return (roomstat != nullptr) && roomstat->IsVisited;
}

void CallRoomScript(int value)
{
    Room &room = Room::Current();
    can_run_delayed_command();

    if (!is_inside_script())
        quit("!CallRoomScript: not inside a script???");

    room.ScriptFinished = 0;
    RuntimeScriptValue params[]{value, RuntimeScriptValue()};
    RunScriptFunctionAuto(kScTypeRoom, "on_call", 1, params);
    room.ScriptFinished = 1;
}

void SetBackgroundFrame(int frnum)
{
    Room &room = Room::Current();
    if ((frnum < -1) || (frnum != -1 && (size_t)frnum >= room.BgFrameCount))
    {
        debug_script_error(
            "SetBackgrondFrame: invalid background number specified: %d, valid range in this room is 0..%u", frnum,
            room.BgFrameCount - 1);
        return;
    }

    if (frnum < 0)
    {
        room.BgFrameLocked = 0;
        return;
    }

    room.BgFrameLocked = 1;

    if (frnum == room.BgFrame)
    {
        // already on this frame, do nothing
        return;
    }

    room.BgFrame = frnum;
    on_background_frame_change();
}

int GetBackgroundFrame()
{
    return Room::Current().BgFrame;
}

void RoomProcessClick(int x, int y, int mood)
{
    Game &game = Game::Current();
    Room &room = Room::Current();
    int loc_id = -1;
    int loc_type = GetLocationTypeImpl(&loc_id, x, y, kHit_Interactable, true /* click-through gui */,
                                       false /* not allow hotspot0 */);
    VpPoint vpt = game.Viewports.ScreenToRoom(x, y);
    if (vpt.second < 0)
        return;
    x = vpt.first.X;
    y = vpt.first.Y;

    if (game.Def().HasCursorRole(mood, kCursorRole_Walk) && (game.Options[OPT_NOWALKMODE] == 0))
    {
        int hotspot_id = GetHotspotIDAtRoom(x, y, kHit_Interactable);
        if (hotspot_id < 1)
            ;
        else if (room.Hotspots[hotspot_id].WalkTo.X < 1)
            ;
        else if (game.Play.AutoUseWalkToPoints == 0)
            ;
        else
        {
            x = room.Hotspots[hotspot_id].WalkTo.X;
            y = room.Hotspots[hotspot_id].WalkTo.Y;
            debug_script_log("Move to walk-to point hotspot %d", hotspot_id);
        }
        walk_character(game.PlayerChar, x, y, false /* walk areas */);
        return;
    }
    game.Play.UsedMode = mood;

    if (loc_type == 0)
    {
        // click on nothing -> hotspot 0
        loc_id = 0;
        loc_type = LOCTYPE_HOTSPOT;
    }

    if (loc_type == LOCTYPE_CHAR)
    {
        if (check_click_on_character(x, y, mood))
            return;
    }
    else if (loc_type == LOCTYPE_OBJ)
    {
        if (check_click_on_object(x, y, mood))
            return;
    }
    else if (loc_type == LOCTYPE_HOTSPOT)
        RunHotspotInteraction(loc_id, mood);
}

int IsInteractionAvailable(int x, int y, int mood)
{
    Game &game = Game::Current();
    int loc_id = -1;
    int loc_type = GetLocationTypeImpl(&loc_id, x, y, kHit_Interactable, true /* click-through gui */,
                                       false /* not allow hotspot0 */);
    VpPoint vpt = game.Viewports.ScreenToRoom(x, y);
    if (vpt.second < 0)
        return 0;
    x = vpt.first.X;
    y = vpt.first.Y;

    // You can always walk places
    if (game.Def().HasCursorRole(mood, kCursorRole_Walk) && (game.Options[OPT_NOWALKMODE] == 0))
        return 1;

    game.Play.CheckInteractionOnly = 1;

    if (loc_type == 0)
    {
        // click on nothing -> hotspot 0
        loc_id = 0;
        loc_type = LOCTYPE_HOTSPOT;
    }

    if (loc_type == LOCTYPE_CHAR)
    {
        check_click_on_character(x, y, mood);
    }
    else if (loc_type == LOCTYPE_OBJ)
    {
        check_click_on_object(x, y, mood);
    }
    else if (loc_type == LOCTYPE_HOTSPOT)
        RunHotspotInteraction(loc_id, mood);

    int check_result = game.Play.CheckInteractionOnly;
    game.Play.CheckInteractionOnly = 0;

    if (check_result == 2)
        return 1;

    return 0;
}
