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
// Legacy built-in GUI dialogs and controls.
//
//=============================================================================
#pragma once

#include "game/ui/gui_dialog_defines.h"
#include "platform/types.h"
#include "util/geometry.h"

// Colors of the built-in dialogs' windows and push buttons (color indexes).
constexpr int kWindowBackgroundColor = COL254;
constexpr int kPushButtonDarkColor = COL255;
constexpr int kPushButtonLightColor = COL253;

// Sets the screen size that the windows and controls created after it are scaled to: their positions and sizes are
// given in 320x200 coordinates.
void CSCISetScreenRes(const Size &screen_res);
// Opens a window on the GUI screen and returns its id; the area drawn is 2 pixels larger than
// the given one on each side. Pair with CSCIEraseWindow, the last window opened first.
int CSCIDrawWindow(int x, int y, int width, int height);
// Closes the window of the given id, returns to the window below it, and clears the GUI screen.
void CSCIEraseWindow(int win_id);
// Runs the game loop until a control or key message arrives, and puts it into msg;
// returns 0 always. Return and Escape give CM_COMMAND with the id of the default or cancel
// control (-1 if there is none), other keys go to the listbox or textbox of the top window.
int CSCIWaitMessage(CSCIMessage *msg);
// Creates a control in the top window, draws it and returns its id (0 or more; an id is not given again after its
// control is deleted). The position is relative to the window; for a push button, width -1 means the title's width
// plus 20. Quits if the type (low byte of typeandflags) is unknown.
int CSCICreateControl(int typeandflags, int x, int y, int width, int height, const char *title);
// Deletes the control of the given id; an id whose control was deleted is ignored.
void CSCIDeleteControl(int ctrl_id);
// Sends a message to a control and returns its answer, or -1 if the control of this id was deleted.
int CSCISendControlMessage(int ctrl_id, int msg, int w_param, intptr_t ip_param);
