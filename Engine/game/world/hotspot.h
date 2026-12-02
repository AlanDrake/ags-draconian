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
//
//
//=============================================================================
#pragma once

#include "game/dynobj/script_objects.h"

void Hotspot_SetEnabled(ScriptHotspot *hotspot, int new_value);
int Hotspot_GetEnabled(ScriptHotspot *hotspot);
int Hotspot_GetID(ScriptHotspot *hotspot);
int Hotspot_GetWalkToX(ScriptHotspot *hotspot);
;
int Hotspot_GetWalkToY(ScriptHotspot *hotspot);
const char *Hotspot_GetName_New(ScriptHotspot *hotspot);
bool Hotspot_IsInteractionAvailable(ScriptHotspot *hotspot, int mood);
void Hotspot_RunInteraction(ScriptHotspot *hotspot, int mood);
void RunHotspotInteraction(int hotspot_id, int mood);

int Hotspot_GetProperty(ScriptHotspot *hotspot, const char *property);
void Hotspot_GetPropertyText(ScriptHotspot *hotspot, const char *property, char *buffer);
const char *Hotspot_GetTextProperty(ScriptHotspot *hotspot, const char *property);

// Gets hotspot ID at the given room coordinates;
// if hotspot is disabled or non-existing, returns 0 (no area)
int GetHotspotIDAtRoom(int x, int y, int hit_options);

// Script API: Hotspot::get_ScriptName
const char *Hotspot_GetScriptName(ScriptHotspot *hotspot);

// Script API: Hotspot::GetAtRoomXY^3
ScriptHotspot *Hotspot_GetAtRoomXY(int x, int y, int hit_options);

// Script API: Hotspot::GetAtRoomXY^2
ScriptHotspot *Hotspot_GetAtRoomXY2(int x, int y);

// Script API: Hotspot::GetAtScreenXY^3
ScriptHotspot *Hotspot_GetAtScreenXY(int x, int y, int hit_options);

// Script API: Hotspot::GetAtScreenXY^2
ScriptHotspot *Hotspot_GetAtScreenXY2(int x, int y);

// Script API: Hotspot::GetByName, Hotspot::GetByScriptName
ScriptHotspot *Hotspot_GetByName(const char *name);

// Script API: Hotspot::set_DisplayName, Hotspot::set_Name
void Hotspot_SetName(ScriptHotspot *hotspot, const char *new_name);

// Script API: Hotspot::SetProperty^2
bool Hotspot_SetProperty(ScriptHotspot *hotspot, const char *property, int value);

// Script API: Hotspot::SetTextProperty^2
bool Hotspot_SetTextProperty(ScriptHotspot *hotspot, const char *property, const char *value);
