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
#include "game/dialog/dialog_options_rendering.h"

#include "debug/debug_log.h"
#include "game/dialog/dialog.h"
#include "game/dialog_def.h"
#include "game/game_context.h"
#include "game/game_struct_defines.h"
#include "script/runtimescriptvalue.h"
#include "util/common.h" // quitprintf

// ** SCRIPT DIALOGOPTIONSRENDERING OBJECT

void DialogOptionsRendering_Update(ScriptDialogOptionsRendering *opt_render)
{
    opt_render->needRepaint = true;
}

bool DialogOptionsRendering_RunActiveOption(ScriptDialogOptionsRendering *opt_render)
{
    opt_render->chosenOptionID = opt_render->activeOptionID;
    return opt_render->chosenOptionID >= 0;
}

int DialogOptionsRendering_GetX(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->x;
}

void DialogOptionsRendering_SetX(ScriptDialogOptionsRendering *opt_render, int new_x)
{
    opt_render->x = new_x;
}

int DialogOptionsRendering_GetY(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->y;
}

void DialogOptionsRendering_SetY(ScriptDialogOptionsRendering *opt_render, int new_y)
{
    opt_render->y = new_y;
}

int DialogOptionsRendering_GetWidth(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->width;
}

void DialogOptionsRendering_SetWidth(ScriptDialogOptionsRendering *opt_render, int new_width)
{
    opt_render->width = new_width;
}

int DialogOptionsRendering_GetHeight(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->height;
}

void DialogOptionsRendering_SetHeight(ScriptDialogOptionsRendering *opt_render, int new_height)
{
    opt_render->height = new_height;
}

int DialogOptionsRendering_GetParserTextboxX(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->parserTextboxX;
}

void DialogOptionsRendering_SetParserTextboxX(ScriptDialogOptionsRendering *opt_render, int new_x)
{
    opt_render->parserTextboxX = new_x;
}

int DialogOptionsRendering_GetParserTextboxY(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->parserTextboxY;
}

void DialogOptionsRendering_SetParserTextboxY(ScriptDialogOptionsRendering *opt_render, int new_y)
{
    opt_render->parserTextboxY = new_y;
}

int DialogOptionsRendering_GetParserTextboxWidth(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->parserTextboxWidth;
}

void DialogOptionsRendering_SetParserTextboxWidth(ScriptDialogOptionsRendering *opt_render, int new_width)
{
    opt_render->parserTextboxWidth = new_width;
}

ScriptDialog *DialogOptionsRendering_GetDialogToRender(ScriptDialogOptionsRendering *opt_render)
{
    return &Game::Current().ScDialogs[opt_render->dialogID];
}

ScriptDrawingSurface *DialogOptionsRendering_GetSurface(ScriptDialogOptionsRendering *opt_render)
{
    // Enforce that we only return a drawing surface inside "draw" callback
    if (opt_render->isInDraw)
    {
        if (opt_render->surfaceToRenderTo)
            opt_render->surfaceAccessed = true;
        return opt_render->surfaceToRenderTo;
    }
    return nullptr;
}

int DialogOptionsRendering_GetActiveOptionID(ScriptDialogOptionsRendering *opt_render)
{
    return opt_render->activeOptionID + 1;
}

void DialogOptionsRendering_SetActiveOptionID(ScriptDialogOptionsRendering *opt_render, int active_option_id)
{
    Game &game = Game::Current();
    int option_count = game.Dialogs[game.ScDialogs[opt_render->dialogID].id].GetOptionCount();
    if ((active_option_id < 0) || (active_option_id > option_count))
        quitprintf("DialogOptionsRenderingInfo.ActiveOptionID: invalid ID specified for this dialog (specified %d, "
                   "valid range: 1..%d)",
                   active_option_id, option_count);

    if (opt_render->activeOptionID != active_option_id - 1)
    {
        opt_render->activeOptionID = active_option_id - 1;
        opt_render->needRepaint = true;
    }
}
