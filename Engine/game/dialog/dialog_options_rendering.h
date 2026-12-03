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

#include "game/dynobj/script_dialog_options_rendering.h"
#include "game/dynobj/script_objects.h"

int DialogOptionsRendering_GetX(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetX(ScriptDialogOptionsRendering *opt_render, int new_x);
int DialogOptionsRendering_GetY(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetY(ScriptDialogOptionsRendering *opt_render, int new_y);
int DialogOptionsRendering_GetWidth(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetWidth(ScriptDialogOptionsRendering *opt_render, int new_width);
int DialogOptionsRendering_GetHeight(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetHeight(ScriptDialogOptionsRendering *opt_render, int new_height);
int DialogOptionsRendering_GetParserTextboxX(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetParserTextboxX(ScriptDialogOptionsRendering *opt_render, int new_x);
int DialogOptionsRendering_GetParserTextboxY(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetParserTextboxY(ScriptDialogOptionsRendering *opt_render, int new_y);
int DialogOptionsRendering_GetParserTextboxWidth(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetParserTextboxWidth(ScriptDialogOptionsRendering *opt_render, int new_width);
ScriptDialog *DialogOptionsRendering_GetDialogToRender(ScriptDialogOptionsRendering *opt_render);
ScriptDrawingSurface *DialogOptionsRendering_GetSurface(ScriptDialogOptionsRendering *opt_render);
int DialogOptionsRendering_GetActiveOptionID(ScriptDialogOptionsRendering *opt_render);
void DialogOptionsRendering_SetActiveOptionID(ScriptDialogOptionsRendering *opt_render, int active_option_id);

// Script API: DialogOptionsRenderingInfo::Update^0
void DialogOptionsRendering_Update(ScriptDialogOptionsRendering *opt_render);

// Script API: DialogOptionsRenderingInfo::RunActiveOption^0
bool DialogOptionsRendering_RunActiveOption(ScriptDialogOptionsRendering *opt_render);
