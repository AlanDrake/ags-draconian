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

#include "gui/guilabel.h"

using AGS::Common::GUILabel;

const char *Label_GetText_New(GUILabel *label);
void Label_GetText(GUILabel *label, char *buffer);
void Label_SetText(GUILabel *label, const char *new_text);
int Label_GetTextColor(GUILabel *label);
void Label_SetTextColor(GUILabel *label, int color);
int Label_GetFont(GUILabel *label);
void Label_SetFont(GUILabel *label, int font_id);

// Script API: Label::get_TextAlignment
int Label_GetTextAlignment(GUILabel *label);

// Script API: Label::set_TextAlignment
void Label_SetTextAlignment(GUILabel *label, int align);

// Script API: Label::get_TextOutlineColor
int Label_GetTextOutlineColor(GUILabel *label);

// Script API: Label::set_TextOutlineColor
void Label_SetTextOutlineColor(GUILabel *label, int color);
