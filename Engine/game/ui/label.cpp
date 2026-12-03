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
#include "game/ui/label.h"

#include <cstdio>

#include "game/game.h"
#include "game/game_def.h"
#include "game/lib/string.h"
#include "game/runtime_defines.h"
#include "util/common.h" // quit

using namespace AGS::Common;

// ** LABEL FUNCTIONS

const char *Label_GetText_New(GUILabel *label)
{
    return CreateNewScriptString(label->GetText());
}

void Label_GetText(GUILabel *label, char *buffer)
{
    snprintf(buffer, MAX_MAXSTRLEN, "%s", label->GetText().GetCStr());
}

void Label_SetText(GUILabel *label, const char *new_text)
{
    if (label->GetText() != new_text)
    {
        label->SetText(new_text);
    }
}

int Label_GetTextAlignment(GUILabel *label)
{
    return label->GetTextAlignment();
}

void Label_SetTextAlignment(GUILabel *label, int align)
{
    FrameAlignment use_align = (FrameAlignment)align;
    label->SetTextAlignment(use_align);
}

int Label_GetTextColor(GUILabel *label)
{
    return label->GetTextColor();
}

void Label_SetTextColor(GUILabel *label, int color)
{
    label->SetTextColor(color);
}

int Label_GetTextOutlineColor(GUILabel *label)
{
    return label->GetTextOutlineColor();
}

void Label_SetTextOutlineColor(GUILabel *label, int color)
{
    label->SetTextOutlineColor(color);
}

int Label_GetFont(GUILabel *label)
{
    return label->GetFont();
}

void Label_SetFont(GUILabel *label, int font_id)
{
    font_id = ValidateFontNumber("Label.Font", font_id);
    label->SetFont(font_id);
}
