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

#include "game/dynobj/script_drawing_surface.h"
#include "game/navigation/route_finder.h"
#include "game/room_limits.h"
#include "script/runtimescriptvalue.h"
#include "util/error.h"

class Character;
class Game;
class Room;

namespace AGS
{
namespace Common
{
class RoomDef;
} // namespace Common
} // namespace AGS

// Script function: returns a DrawingSurface for the given room background (SCR_NO_VALUE: the current one);
// reuses the surface already attached to it, if any. Returns null for an invalid index.
ScriptDrawingSurface *Room_GetDrawingSurfaceForBackground(int bg_index);
// Script function: returns a DrawingSurface for the given room mask; null for an invalid mask
ScriptDrawingSurface *Room_GetDrawingSurfaceForMask(RoomAreaMask mask);
// Script function: the number of objects in the current room
int Room_GetObjectCount();
// Script function: the room's width, in room coordinates
int Room_GetWidth();
// Script function: the room's height, in room coordinates
int Room_GetHeight();
// Script function: the color depth of the room's first background
int Room_GetColorDepth();
// Script function: the room's left edge, as set in the room's edge settings
int Room_GetLeftEdge();
// Script function: the room's right edge
int Room_GetRightEdge();
// Script function: the room's top edge
int Room_GetTopEdge();
// Script function: the room's bottom edge
int Room_GetBottomEdge();
// Script function: the text value of a custom room property, as a new script string
const char *Room_GetTextProperty(const char *property);
// Script function: the integer value of a custom room property
int Room_GetProperty(const char *property);
// Script function: a DrawingSurface for the room's walkable area mask
ScriptDrawingSurface *GetDrawingSurfaceForWalkableArea();
// Script function: a DrawingSurface for the room's walk-behind mask
ScriptDrawingSurface *GetDrawingSurfaceForWalkbehind();
// Script function: a DrawingSurface for the room's hotspot mask
ScriptDrawingSurface *Hotspot_GetDrawingSurface();
// Script function: a DrawingSurface for the room's region mask
ScriptDrawingSurface *Region_GetDrawingSurface();

//=============================================================================

// Copies the room script's global data into the current room status, so that it is kept with the room
void save_room_data_segment();
// Runs the room-leaving events and disposes the current room's state; does nothing when no room is
// displayed (e.g. when switching games on restore)
void unload_old_room();
// The part of leaving the loaded room that scripts see: the room transition starts (Screen.InRoomTransition, the
// "@overhotspot@" labels hidden), the screen fades out (current_fade_out_effect), the room's and the game's "after
// fade-out" events run, and the scripts running are aborted. The first step of unload_old_room; a restore runs it
// before the restored game takes the running game's place (SuspendRoom follows), and nothing more of the leaving.
void LeaveRoomScreen();
// Exports the names of the loaded room's entities (objects, hotspots, regions, walkable areas, walk-behinds) to the
// script system, each by the address of its handle in the game (Game::Handles); RemoveRoomEntityNames removes them.
// The room's state must be bound (Room::State).
void ExportRoomEntityNames(Game &game, const Room &room);
void RemoveRoomEntityNames(const Room &room);
// Releases what the engine derived from the loaded room, and nothing of the game's: the room's draw data, the
// background's texture, the room script's exports and the entities' names in the script system. The room stays loaded
// in its Room object, with its state, its script instance and its data, so that ResumeRoom can make it the room on
// screen again: for a game that another game takes the place of (a restore).
void SuspendRoom();
// Builds again what the engine derives from the loaded room of the current game, as the room's load builds it, without
// changing the game: the room script's exports and the entities' names (ExportRoomEntityNames), the walk-behinds'
// columns, the anti-aliasing colour table and the light table of an 8-bit game (color_map, rgb_map), the pathfinder,
// the room's draw data; the screen, the background, the cursor and the GUIs are marked to be drawn again, and the
// palette of a game of more than 8 bits is given to the driver (an 8-bit game's comes with the fade-in). The reverse of
// SuspendRoom.
void ResumeRoom();
// Frees what the room's load made for a loaded room besides the room file's data: the room script's instance, whose
// exports are not in the script system (SuspendRoom), and the walkable areas' working copies (Room::WalkAreaBackup,
// Room::WalkableAreasTemp), which a Room does not free itself. For a game that is ended (EndGame).
void ReleaseRoomResources(Room &room);
// Loads room room_id from its file and makes it the current room. ch is the character entering the room
// (the player on NewRoom), who gets placed at the entry position; nullptr when restoring a saved game
void load_new_room(int room_id, Character *ch);
// Reads into def the script names of the entities of room room_id as its room file (room<N>.crm, through the engine's
// asset manager) gives them: the main block (the objects' list, the hotspots' names), the block of the objects' script
// names (a room before 4.0.0.33 holds them there) and the extension "v400_areanames" (the objects', regions', walkable
// areas' and walk-behinds' names), without the images; no script and no sprite is loaded, and no game's room is
// touched. An error if the file cannot be opened or read.
AGS::Common::HError ReadRoomFileScriptNames(int room_id, AGS::Common::RoomDef &def);
// Brings the state of the loaded room (room.State) in line with the room's definition (room.Def()): at a first
// visit the state is filled from the definition, each object constructed from its own; at a later one the state is
// kept, with its object list cut or grown to the definition's, and each kept entity takes again from its
// definition what a state does not keep (the RebindDefinition functions): a walkable area keeps its face direction
// ratio, a hotspot its name, a walk-behind its baseline. Sets room.Objects. Returns whether this was the first visit.
bool BindRoomState(Room &room);
// Changes the current room: runs the room-leaving events (their scripts may change the destination),
// unloads the old room and loads the new one with load_new_room(). Stops after the event in which a restore or a
// restart replaced the game (EngineServices::GameRestoredCount changed): the game running then changes no room.
void new_room(int room_id, Character *ch);
// Sets up a placeholder room object; this is used to avoid occasional crashes
// in case an API function was called that needs to access a room, while no real room is loaded
void set_room_placeholder();
// Prepares the state for the first room of a game: starts the room transition, forgets the player's
// previous room and resets the background frame state
void first_room_initialization();
// If a new room was just entered (and not restored from a save), runs its "before fade-in" event
void check_new_room();
// Creates the runtime room script (Room::Script) from the room's compiled script, registers its exports and resolves
// its imports; quits on error
void compile_room_script();
// Updates the screen and the palette after the current background frame was changed
void on_background_frame_change();
// Clear the current room pointer if room status is no longer valid
void croom_ptr_clear();

// Retrieves a DrawingSurface object, connected to the given room background.
ScriptDrawingSurface *get_room_bg_surface(uint32_t bg_index);
// Retrieves a DrawingSurface object, connected to the given room mask.
ScriptDrawingSurface *get_room_mask_surface(RoomAreaMask mask);
// Attaches drawing surface handle to the room background.
// This method is used when unserializing drawing surfaces from the game save.
void attach_room_bg_surface(uint32_t bg_index, int surface_handle);
// Attaches drawing surface handle to the room mask.
// This method is used when unserializing drawing surfaces from the game save.
void attach_room_mask_surface(RoomAreaMask mask, int surface_handle);
// Detaches all drawing surfaces related to the room background and masks.
// This invalidates DrawingSurface script object(s), and erases a bg-surface reference.
void detach_room_bg_surfaces();
// Notifies room that its background's drawing surface was released
void on_room_bg_surface_release(uint32_t bg_index, bool modified);
// Notifies room that its mask's drawing surface was released
void on_room_mask_surface_release(RoomAreaMask mask, bool modified);
// Creates the room pathfinder object, if it does not exist yet
void init_room_pathfinder();
// Destroys the room pathfinder object
void dispose_room_pathfinder();
// Gets current room's pathfinder object
AGS::Engine::MaskRouteFinder *get_room_pathfinder();

// Following functions convert coordinates between room resolution and region mask.
// Region masks can be 1:N of the room size: 1:1, 1:2 etc.
// In contemporary games this is simply multiplying or dividing on mask resolution.
// In legacy upscale mode (and generally pre-3.* high-res games) things are more
// complicated, as first we need to make an additional conversion between data coords
// and upscale game coordinates.
//
// coordinate conversion (room) ---> (room mask)
int room_to_mask_coord(Room &room, int coord);
// coordinate conversion (room mask) ---> (room)
int mask_to_room_coord(Room &room, int coord);

class ScriptPathfinder;
class ScriptShaderInstance;
struct ScriptHotspot;
struct ScriptObject;
struct ScriptRegion;
struct ScriptUserObject;
struct ScriptWalkableArea;
struct ScriptWalkbehind;

// Script API: Room::get_HotspotCount
int Room_GetHotspotCount();

// Script API: Room::get_RegionCount
int Room_GetRegionCount();

// Script API: Room::get_WalkableAreaCount
int Room_GetWalkableAreaCount();

// Script API: Room::get_WalkbehindCount
int Room_GetWalkbehindCount();

// Script API: Room::get_BackgroundCount
int Room_GetBackgroundCount();

// Script API: Room::get_BackgroundShader
ScriptShaderInstance *Room_GetBackgroundShader();

// Script API: Room::set_BackgroundShader
void Room_SetBackgroundShader(ScriptShaderInstance *shader_inst);

// Script API: Room::SetProperty^2
bool Room_SetProperty(const char *property, int value);

// Script API: Room::SetTextProperty^2
bool Room_SetTextProperty(const char *property, const char *value);

// Script API: Room::get_FaceDirectionRatio
float Room_GetFaceDirectionRatio();

// Script API: Room::set_FaceDirectionRatio
void Room_SetFaceDirectionRatio(float ratio);

// Script API: Room::get_Name
const char *Room_GetName();

// Script API: Room::get_Number
int Room_GetNumber();

// Script API: Room::Exists
bool Room_Exists(int room);

// Script API: Room::NearestWalkableArea^2
ScriptUserObject *Room_NearestWalkableArea(int x, int y);

// Script API: Room::geti_Hotspots
ScriptHotspot *Room_GetiHotspots(int idx);

// Script API: Room::geti_Objects
ScriptObject *Room_GetiObjects(int idx);

// Script API: Room::geti_Regions
ScriptRegion *Room_GetiRegions(int idx);

// Script API: Room::geti_WalkableAreas
ScriptWalkableArea *Room_GetiWalkableAreas(int idx);

// Script API: Room::geti_Walkbehinds
ScriptWalkbehind *Room_GetiWalkbehinds(int idx);

// Script API: Room::get_PathFinder
ScriptPathfinder *Room_GetPathFinder();

void SetAmbientTint(int red, int green, int blue, int opacity, int luminance);
void SetAmbientLightLevel(int light_level);
void NewRoom(int nrnum); // still widely used
void ResetRoom(int nrnum);
int HasPlayerBeenInRoom(int roomnum);
void CallRoomScript(int value);

void SetBackgroundFrame(int frnum);
int GetBackgroundFrame();

// Processes a click at the given screen coordinates with the given cursor mode, as if the player clicked in the room.
void RoomProcessClick(int x, int y, int mood);
// Returns 1 if a click at the given screen coordinates with the given cursor mode would do something (a walk
// mode always does), else 0.
int IsInteractionAvailable(int x, int y, int mood);
