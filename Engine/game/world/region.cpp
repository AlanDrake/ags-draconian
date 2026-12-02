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
#include "game/world/region.h"

#include "debug/debug_log.h"
#include "game/common_defines.h"
#include "game/dynobj/cc_region.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/lib/string.h"
#include "game/render/draw.h"
#include "game/script.h"
#include "game/world/properties.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "script/runtimescriptvalue.h"
#include "script/script_runtime.h"
#include "util/common.h"

using namespace AGS::Common;


int GetRegionIDAtRoom(Room &room, int x, int y, int hit_options)
{
    // if the co-ordinates are off the edge of the screen,
    // correct them to be just within
    // this fixes walk-off-screen problems
    x = room_to_mask_coord(room, x);
    y = room_to_mask_coord(room, y);

    if (x >= room.RegionMask->GetWidth())
        x = room.RegionMask->GetWidth() - 1;
    if (y >= room.RegionMask->GetHeight())
        y = room.RegionMask->GetHeight() - 1;
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;

    int region_id = room.RegionMask->GetPixel(x, y);
    if (region_id <= 0 || region_id >= MAX_ROOM_REGIONS)
        return 0;
    if (((hit_options & kHit_Interactable) != 0) && (room.Regions[region_id].IsEnabled == 0))
        return 0;
    return region_id;
}

ScriptRegion *Region_GetAtRoomXY(int x, int y, int hit_options)
{
    return &Game::Current().ScRegions[GetRegionIDAtRoom(Room::Current(), x, y, hit_options)];
}

ScriptRegion *Region_GetAtRoomXY2(int x, int y)
{
    return Region_GetAtRoomXY(x, y, kHit_Interactable);
}

ScriptRegion *Region_GetAtScreenXY(int x, int y, int hit_options)
{
    Game &game = Game::Current();
    VpPoint vpt = game.Viewports.ScreenToRoom(x, y);
    if (vpt.second < 0)
        return &game.ScRegions[0]; // return region[0] for consistency and backwards compatibility
    return Region_GetAtRoomXY(vpt.first.X, vpt.first.Y, hit_options);
}

ScriptRegion *Region_GetAtScreenXY2(int x, int y)
{
    return Region_GetAtScreenXY(x, y, kHit_Interactable);
}

ScriptRegion *Region_GetByName(const char *name)
{
    return static_cast<ScriptRegion *>(ccGetScriptObjectAddress(name, ccDynamicRegion.GetType()));
}

void SetAreaLightLevel(int area, int brightness)
{
    Room &room = Room::Current();
    if ((area < 0) || (area >= MAX_ROOM_REGIONS))
        quit("!SetAreaLightLevel: invalid region");
    if (brightness < -255)
        brightness = -255;
    if (brightness > 255)
        brightness = 255;
    // Set light level and disable RGB tint for this area
    if (room.Regions[area].Light != brightness || room.Regions[area].Tint != 0)
    {
        room.Regions[area].Light = brightness;
        room.Regions[area].Tint = 0;
        debug_script_log("Region %d light level set to %d", area, brightness);
    }
}

void Region_SetLightLevel(ScriptRegion *region, int brightness)
{
    SetAreaLightLevel(region->id, brightness);
}

int Region_GetLightLevel(ScriptRegion *region)
{
    return Room::Current().Regions[region->id].GetLightLevel();
}

const char *Region_GetScriptName(ScriptRegion *region)
{
    return CreateNewScriptString(Room::Current().Regions[region->id].ScriptName);
}

int Region_GetTintEnabled(ScriptRegion *region)
{
    if (Room::Current().Regions[region->id].Tint & 0xFF000000)
        return 1;
    return 0;
}

int Region_GetTintRed(ScriptRegion *region)
{
    return Room::Current().Regions[region->id].Tint & 0x000000ff;
}

int Region_GetTintGreen(ScriptRegion *region)
{
    return (Room::Current().Regions[region->id].Tint >> 8) & 0x000000ff;
}

int Region_GetTintBlue(ScriptRegion *region)
{
    return (Room::Current().Regions[region->id].Tint >> 16) & 0x000000ff;
}

int Region_GetTintSaturation(ScriptRegion *region)
{
    return (Room::Current().Regions[region->id].Tint >> 24) & 0xFF;
}

int Region_GetTintLuminance(ScriptRegion *region)
{
    return Room::Current().Regions[region->id].GetTintLuminance();
}

void SetRegionTint(int area, int red, int green, int blue, int amount, int luminance = 255)
{
    Room &room = Room::Current();
    if ((area < 0) || (area >= MAX_ROOM_REGIONS))
        quit("!SetRegionTint: invalid region");

    if ((red < 0) || (red > 255) || (green < 0) || (green > 255) || (blue < 0) || (blue > 255))
    {
        quit("!SetRegionTint: RGB values must be 0-255");
    }

    if ((amount < 0) || (amount > 255))
        quit("!SetRegionTint: amount must be 0-255");
    if ((luminance < 0) || (luminance > 255))
        quit("!SetRegionTint: luminance must be 0-255");

    const int tint =
        (amount > 0) ? (red & 0xFF) | ((green & 0xFF) << 8) | ((blue & 0XFF) << 16) | ((amount & 0xFF) << 24) : 0;
    const int light = (amount > 0) ? luminance : 0;

    if ((room.Regions[area].Tint != tint) || (room.Regions[area].Light != light))
    {
        room.Regions[area].Tint = tint;
        room.Regions[area].Light = light;
        debug_script_log("Region %d tint set to RGB %d,%d,%d, A %d, L %d", area, red, green, blue, amount, luminance);
    }
}

void Region_Tint(ScriptRegion *region, int red, int green, int blue, int amount, int luminance)
{
    SetRegionTint(region->id, red, green, blue, amount, luminance);
}

void Region_TintNoLum(ScriptRegion *region, int red, int green, int blue, int amount)
{
    SetRegionTint(region->id, red, green, blue, amount);
}

void DisableRegion(int region_id)
{
    if ((region_id < 0) || (region_id >= MAX_ROOM_REGIONS))
        quit("!DisableRegion: invalid region specified");

    Room::Current().Regions[region_id].IsEnabled = 0;
    debug_script_log("Region %d disabled", region_id);
}

void EnableRegion(int region_id)
{
    if ((region_id < 0) || (region_id >= MAX_ROOM_REGIONS))
        quit("!EnableRegion: invalid region specified");

    Room::Current().Regions[region_id].IsEnabled = 1;
    debug_script_log("Region %d enabled", region_id);
}

void Region_SetEnabled(ScriptRegion *region, int enable)
{
    if (enable)
        EnableRegion(region->id);
    else
        DisableRegion(region->id);
}

int Region_GetEnabled(ScriptRegion *region)
{
    return Room::Current().Regions[region->id].IsEnabled;
}

int Region_GetID(ScriptRegion *region)
{
    return region->id;
}

void RunRegionInteraction(int region_id, int mood)
{
    if ((region_id < 0) || (region_id >= MAX_ROOM_REGIONS))
        quit("!RunRegionInteraction: invalid region specified");
    if ((mood < kRegionEvent_Standing) || (mood > kRegionEvent_WalkOff))
        quit("!RunRegionInteraction: invalid event specified");

    // Regions do not react to cursor modes, but this function
    // was historically executing special region events (see RegionEventID)
    const auto obj_evt = ObjectEvent(
        kScTypeRoom, RuntimeScriptValue().SetScriptObject(&Game::Current().ScRegions[region_id], &ccDynamicRegion));
    run_event_script(obj_evt, &Room::Current().Regions[region_id].GetEvents(), mood);
}

void Region_RunInteraction(ScriptRegion *region, int mood)
{
    RunRegionInteraction(region->id, mood);
}

int Region_GetProperty(ScriptRegion *region, const char *property)
{
    Room &room = Room::Current();
    return get_int_property(room.Regions[region->id].Properties, room.Regions[region->id].PropertyOverrides, property);
}

const char *Region_GetTextProperty(ScriptRegion *region, const char *property)
{
    Room &room = Room::Current();
    return get_text_property_dynamic_string(room.Regions[region->id].Properties,
                                            room.Regions[region->id].PropertyOverrides, property);
}

bool Region_SetProperty(ScriptRegion *region, const char *property, int value)
{
    return set_int_property(Room::Current().Regions[region->id].PropertyOverrides, property, value);
}

bool Region_SetTextProperty(ScriptRegion *region, const char *property, const char *value)
{
    return set_text_property(Room::Current().Regions[region->id].PropertyOverrides, property, value);
}

void DisableGroundLevelAreas(int also_effects)
{
    Game &game = Game::Current();
    if ((also_effects < 0) || (also_effects > 1))
        quit("!DisableGroundLevelAreas: invalid parameter: must be 0 or 1");

    game.Play.GroundLevelAreasDisabled = GLED_INTERACTION;

    if (also_effects)
        game.Play.GroundLevelAreasDisabled |= GLED_EFFECTS;

    debug_script_log("Ground-level areas disabled");
}

void EnableGroundLevelAreas()
{
    Game::Current().Play.GroundLevelAreasDisabled = 0;

    debug_script_log("Ground-level areas re-enabled");
}

//=============================================================================

void generate_light_table()
{
    Game &game = Game::Current();
    if (game.Def().BytesPerPixel == 1 && color_map == nullptr)
    {
        create_light_table(&game.MainColTable, game.Palette, 0, 0, 0, nullptr);
        color_map = &game.MainColTable;
    }
}

#include "script/script_runtime.h"
