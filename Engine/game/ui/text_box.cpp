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
#include "game/ui/text_box.h"

#include <cstdio>

#include "game/game.h"
#include "game/game_def.h"
#include "game/lib/string.h"
#include "game/runtime_defines.h"
#include "util/common.h" // quit


// ** TEXT BOX FUNCTIONS

const char *TextBox_GetText_New(GUITextBox *textbox)
{
    return CreateNewScriptString(textbox->GetText());
}

void TextBox_GetText(GUITextBox *textbox, char *buffer)
{
    snprintf(buffer, MAX_MAXSTRLEN, "%s", textbox->GetText().GetCStr());
}

void TextBox_SetText(GUITextBox *textbox, const char *new_text)
{
    textbox->SetText(new_text);
}

int TextBox_GetTextAlignment(GUITextBox *textbox)
{
    return textbox->GetTextAlignment();
}

void TextBox_SetTextAlignment(GUITextBox *textbox, int align)
{
    textbox->SetTextAlignment(static_cast<FrameAlignment>(align));
}

int TextBox_GetTextColor(GUITextBox *textbox)
{
    return textbox->GetTextColor();
}

void TextBox_SetTextColor(GUITextBox *textbox, int color)
{
    textbox->SetTextColor(color);
}

int TextBox_GetTextOutlineColor(GUITextBox *textbox)
{
    return textbox->GetTextOutlineColor();
}

void TextBox_SetTextOutlineColor(GUITextBox *textbox, int color)
{
    textbox->SetTextOutlineColor(color);
}

int TextBox_GetFont(GUITextBox *textbox)
{
    return textbox->GetFont();
}

void TextBox_SetFont(GUITextBox *textbox, int font_id)
{
    font_id = ValidateFontNumber("TextBox.Font", font_id);
    textbox->SetFont(font_id);
}

bool TextBox_GetShowBorder(GUITextBox *textbox)
{
    return textbox->IsShowBorder();
}

void TextBox_SetShowBorder(GUITextBox *textbox, bool on)
{
    if (textbox->IsShowBorder() != on)
    {
        textbox->SetShowBorder(on);
        textbox->MarkChanged();
    }
}
