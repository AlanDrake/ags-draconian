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
// Default built-in game dialogs.
//
//=============================================================================
#pragma once

#include <map>
#include <vector>

#include "util/string.h"

namespace AGS
{
namespace Common
{
class Bitmap;
}
} // namespace AGS

// Functions for handling hard-coded GUIs
// Prepares GUI bitmaps which will be passed to the renderer's draw chain
AGS::Common::Bitmap *prepare_gui_screen(int x, int y, int width, int height, bool opaque);
AGS::Common::Bitmap *get_gui_screen();
void clear_gui_screen();
// Draws virtual screen contents on the GUI bitmaps and assigns them to
// the renderer's draw chain
void refresh_gui_screen();
int loadgamedialog(int min_slot, int max_slot);
int savegamedialog(int min_slot, int max_slot);
AGS::Common::String enterstringwindow(const char *prompt_text);
int enternumberwindow(const char *prompt_text);
int roomSelectorWindow(int current_room, const std::map<int, AGS::Common::String> &room_names);
int myscimessagebox(const char *prompt_text, const char *first_text, const char *second_text);
int quitdialog();

// The text the last dialog read (savegamedialog leaves the save's description here)
char *get_gui_dialog_buffer();
