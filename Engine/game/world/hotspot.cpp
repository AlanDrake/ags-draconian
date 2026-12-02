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
#include "game/world/hotspot.h"

#include "debug/debug_log.h"
#include "game/dynobj/cc_hotspot.h"
#include "game/event.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/lib/string.h"
#include "game/script.h"
#include "game/ui/gui.h"
#include "game/world/character.h"
#include "game/world/properties.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "gfx/bitmap.h"
#include "script/runtimescriptvalue.h"
#include "script/script_runtime.h"
#include "util/common.h"

using namespace AGS::Common;
using namespace AGS::Engine;

void DisableHotspot(int hotspot_id)
{
    if ((hotspot_id < 1) || (hotspot_id >= MAX_ROOM_HOTSPOTS))
        quit("!DisableHotspot: invalid hotspot specified");
    Room::Current().Hotspots[hotspot_id].IsEnabled = false;
    debug_script_log("Hotspot %d disabled", hotspot_id);
}

void EnableHotspot(int hotspot_id)
{
    if ((hotspot_id < 1) || (hotspot_id >= MAX_ROOM_HOTSPOTS))
        quit("!EnableHotspot: invalid hotspot specified");
    Room::Current().Hotspots[hotspot_id].IsEnabled = true;
    debug_script_log("Hotspot %d re-enabled", hotspot_id);
}

void Hotspot_SetEnabled(ScriptHotspot *hotspot, int new_value)
{
    if (new_value)
        EnableHotspot(hotspot->id);
    else
        DisableHotspot(hotspot->id);
}

int Hotspot_GetEnabled(ScriptHotspot *hotspot)
{
    return Room::Current().Hotspots[hotspot->id].IsEnabled ? 1 : 0;
}

int Hotspot_GetID(ScriptHotspot *hotspot)
{
    return hotspot->id;
}

const char *Hotspot_GetScriptName(ScriptHotspot *hotspot)
{
    return CreateNewScriptString(Room::Current().Hotspots[hotspot->id].ScriptName);
}

int GetHotspotPointX(int hotspot)
{
    Room &room = Room::Current();
    if ((hotspot < 0) || (hotspot >= MAX_ROOM_HOTSPOTS))
        quit("!GetHotspotPointX: invalid hotspot");

    if (room.Hotspots[hotspot].WalkTo.X < 1)
        return -1;

    return room.Hotspots[hotspot].WalkTo.X;
}

int GetHotspotPointY(int hotspot)
{
    Room &room = Room::Current();
    if ((hotspot < 0) || (hotspot >= MAX_ROOM_HOTSPOTS))
        quit("!GetHotspotPointY: invalid hotspot");

    // TODO: tests X for the Y value too: a walk-to point at (0, y) reads as unset
    if (room.Hotspots[hotspot].WalkTo.X < 1)
        return -1;

    return room.Hotspots[hotspot].WalkTo.Y;
}

int Hotspot_GetWalkToX(ScriptHotspot *hotspot)
{
    return GetHotspotPointX(hotspot->id);
}

int Hotspot_GetWalkToY(ScriptHotspot *hotspot)
{
    return GetHotspotPointY(hotspot->id);
}

ScriptHotspot *Hotspot_GetAtRoomXY(int x, int y, int hit_options)
{
    return &Game::Current().ScHotspots[GetHotspotIDAtRoom(x, y, hit_options)];
}

ScriptHotspot *Hotspot_GetAtRoomXY2(int x, int y)
{
    return Hotspot_GetAtRoomXY(x, y, kHit_Interactable);
}

ScriptHotspot *Hotspot_GetAtScreenXY(int x, int y, int hit_options)
{
    Game &game = Game::Current();
    VpPoint vpt = game.Viewports.ScreenToRoom(x, y);
    if (vpt.second < 0)
        return nullptr;
    return &game.ScHotspots[GetHotspotIDAtRoom(vpt.first.X, vpt.first.Y, hit_options)];
}

ScriptHotspot *Hotspot_GetAtScreenXY2(int x, int y)
{
    return Hotspot_GetAtScreenXY(x, y, kHit_Interactable);
}

ScriptHotspot *Hotspot_GetByName(const char *name)
{
    return static_cast<ScriptHotspot *>(ccGetScriptObjectAddress(name, ccDynamicHotspot.GetType()));
}

const char *Hotspot_GetName_New(ScriptHotspot *hotspot)
{
    if ((hotspot->id < 0) || (hotspot->id >= MAX_ROOM_HOTSPOTS))
        quit("!Hotspot.Name: invalid hotspot number");
    return CreateNewScriptString(Room::Current().Hotspots[hotspot->id].Name);
}

void Hotspot_SetName(ScriptHotspot *hotspot, const char *new_name)
{
    if ((hotspot->id < 0) || (hotspot->id >= MAX_ROOM_HOTSPOTS))
        quit("!Hotspot.Name: invalid hotspot number");
    Room::Current().Hotspots[hotspot->id].Name = new_name;
    GUIE::MarkSpecialLabelsForUpdate(kLabelMacro_Overhotspot);
}

void RunHotspotInteraction(int hotspot_id, int mood)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    Room &room = Room::Current();
    if (!AssertCursorValidForEvent("Hotspot.RunInteraction", mood))
        return;

    RememberUsedInventory(game, mood);

    // the walk to the hotspot comes between the used item and the handlers: it runs game loops
    if ((game.Options[OPT_WALKONLOOK] == 0) && (game_def.HasCursorRole(mood, kCursorRole_Look)))
        ;
    else if (game.Play.AutoUseWalkToPoints == 0)
        ;
    else if ((!game_def.HasCursorRole(mood, kCursorRole_Walk)) && (game.Play.CheckInteractionOnly == 0))
        MoveCharacterToHotspot(game.PlayerCharacterID, hotspot_id);

    const auto obj_evt =
        ObjectEvent(kScTypeRoom, LOCTYPE_HOTSPOT, hotspot_id,
                    RuntimeScriptValue().SetScriptObject(&game.ScHotspots[hotspot_id], &ccDynamicHotspot), mood);
    RunModeInteraction(game, obj_evt, room.Hotspots[hotspot_id].Interactions, room.Hotspots[hotspot_id].GetEvents(),
                       kHotspotEvent_AnyClick, mood);
}

bool Hotspot_IsInteractionAvailable(ScriptHotspot *hotspot, int mood)
{
    return IsInteractionAvailableFor(Game::Current(), [hotspot, mood]() { RunHotspotInteraction(hotspot->id, mood); });
}

void Hotspot_RunInteraction(ScriptHotspot *hotspot, int mood)
{
    RunHotspotInteraction(hotspot->id, mood);
}

int Hotspot_GetProperty(ScriptHotspot *hotspot, const char *property)
{
    Room &room = Room::Current();
    return get_int_property(room.Hotspots[hotspot->id].Properties, room.Hotspots[hotspot->id].PropertyOverrides,
                            property);
}

void Hotspot_GetPropertyText(ScriptHotspot *hotspot, const char *property, char *bufer)
{
    Room &room = Room::Current();
    get_text_property(room.Hotspots[hotspot->id].Properties, room.Hotspots[hotspot->id].PropertyOverrides, property,
                      bufer);
}

const char *Hotspot_GetTextProperty(ScriptHotspot *hotspot, const char *property)
{
    Room &room = Room::Current();
    return get_text_property_dynamic_string(room.Hotspots[hotspot->id].Properties,
                                            room.Hotspots[hotspot->id].PropertyOverrides, property);
}

bool Hotspot_SetProperty(ScriptHotspot *hotspot, const char *property, int value)
{
    return set_int_property(Room::Current().Hotspots[hotspot->id].PropertyOverrides, property, value);
}

bool Hotspot_SetTextProperty(ScriptHotspot *hotspot, const char *property, const char *value)
{
    return set_text_property(Room::Current().Hotspots[hotspot->id].PropertyOverrides, property, value);
}

int GetHotspotIDAtRoom(int x, int y, int hit_options)
{
    Room &room = Room::Current();
    const bool only_clickable = (hit_options & kHit_Interactable) != 0;
    int hotspot_id = room.HotspotMask->GetPixel(room_to_mask_coord(room, x), room_to_mask_coord(room, y));
    if (hotspot_id <= 0 || hotspot_id >= MAX_ROOM_HOTSPOTS)
        return 0;
    if (only_clickable && !room.Hotspots[hotspot_id].IsEnabled)
        return 0;
    return hotspot_id;
}
