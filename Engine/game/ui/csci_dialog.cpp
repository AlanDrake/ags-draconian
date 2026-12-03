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
#include "game/ui/csci_dialog.h"

#include <cctype>
#include <cstdint>
#include <memory>
#include <vector>

#include "device/sys_events.h"
#include "font/fonts.h"
#include "game/game_context.h"
#include "game/game_state.h"
#include "game/render/draw.h"
#include "game/runtime_defines.h"
#include "game/ui/gui.h"
#include "game/ui/gui_dialog.h"
#include "game/ui/mouse.h"
#include "game/ui/my_controls.h"
#include "gfx/bitmap.h"
#include "gfx/graphics_driver.h"
#include "gui/guimain.h"
#include "main/game_run.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "util/common.h"
#include "util/keycode.h"
#include "util/timer.h"

using namespace AGS::Common;
using namespace AGS::Engine;


//-----------------------------------------------------------------------------
// DIALOG SYSTEM STUFF below

std::vector<std::unique_ptr<NewControl>> vobjs;
std::vector<std::unique_ptr<OnScreenWindow>> oswi;

int win_width = 0, win_height = 0;
const Size kDefaultRes = Size(320, 200);
Size window_screen_res = Size(320, 200);
int controlid = 0;


inline void AdjustResolution(int &x1, int &y1, int &x2, int &y2)
{
    x1 = x1 * window_screen_res.Width / kDefaultRes.Width;
    y1 = y1 * window_screen_res.Height / kDefaultRes.Height;
    x2 = x2 * window_screen_res.Width / kDefaultRes.Width;
    y2 = y2 * window_screen_res.Height / kDefaultRes.Height;
}

// Returns the "pressed on" result of the first control (by id) under the mouse cursor and
// records its id in controlid; 0 if mouse input is disabled or no control is hit.
int checkcontrols();
// Returns the id of the first control of the top window that has any of the flags in flag_mask
// in its type and flags, or -1.
int finddefaultcontrol(int flag_mask);

//-----------------------------------------------------------------------------

void DrawWindowFrame(Bitmap *dst, int x1, int y1, int x2, int y2)
{
    color_t draw_color = GUI::GetStandardColorForBitmap(COL254);
    dst->FillRect(Rect(x1, y1, x2, y2), draw_color);
    draw_color = GUI::GetStandardColorForBitmap(0);
    dst->DrawRect(Rect(x1, y1, x2, y2), draw_color);
}

//-----------------------------------------------------------------------------

OnScreenWindow::OnScreenWindow()
{
    x = y = 0;
    handle = -1;
    oldtop = -1;
}

void CSCISetScreenRes(const Size &screen_res)
{
    window_screen_res = screen_res;
}

int CSCIDrawWindow(int x, int y, int width, int height)
{
    Game &game = Game::Current();
    if (oswi.size() >= INT32_MAX)
    {
        quit("Too many built-in windows created.");
        return -1;
    }

    EngineServices::Current().Input.IgnoreBounds++;
    AdjustResolution(x, y, width, height);
    const size_t win_id = oswi.size();
    oswi.push_back(std::make_unique<OnScreenWindow>());

    x -= 2;
    y -= 2;
    width += 4;
    height += 4;
    Bitmap *dst = prepare_gui_screen(x, y, width, height, true);
    oswi[win_id]->x = x;
    oswi[win_id]->y = y;
    DrawWindowFrame(dst, 0, 0, width - 1, height - 1); // fills the whole enlarged area and frames it
    oswi[win_id]->oldtop = game.BuiltinDialogs.TopWindowHandle;
    game.BuiltinDialogs.TopWindowHandle = static_cast<int>(win_id);
    oswi[win_id]->handle = game.BuiltinDialogs.TopWindowHandle;
    game.BuiltinDialogs.WinX = x;
    game.BuiltinDialogs.WinY = y;
    win_width = width;
    win_height = height;
    return static_cast<int>(win_id);
}

void CSCIEraseWindow(int win_id)
{
    EngineServices::Current().Input.IgnoreBounds--;
    Game::Current().BuiltinDialogs.TopWindowHandle = oswi[win_id]->oldtop;
    oswi.erase(oswi.begin() + win_id);
    clear_gui_screen();
}

int CSCIWaitMessage(CSCIMessage *msg)
{
    Game &game = Game::Current();
    for (auto &vobj : vobjs)
    {
        if (vobj)
        {
            vobj->drawifneeded();
        }
    }

    prepare_gui_screen(game.BuiltinDialogs.WinX, game.BuiltinDialogs.WinY, win_width, win_height, true);

    while (1)
    {
        sys_evt_process_pending();

        update_audio_system_on_game_loop();
        refresh_gui_screen();

        msg->id = -1;
        msg->code = 0;
        game.BuiltinDialogs.PostedMessage = 0;
        // NOTE: CSCIWaitMessage is supposed to report only single message,
        // therefore we cannot process all buffered key presses here
        // (unless the whole dialog system is rewritten).
        KeyInput key_input;
        if (run_service_key_controls(key_input) && !game.Play.IsIgnoringInput())
        {
            int key = key_input.Key;
            int unichar = key_input.UChar;
            if (key == eAGSKeyCodeReturn)
            {
                msg->id = finddefaultcontrol(CNF_DEFAULT);
                msg->code = CM_COMMAND;
            }
            else if (key == eAGSKeyCodeEscape)
            {
                msg->id = finddefaultcontrol(CNF_CANCEL);
                msg->code = CM_COMMAND;
            }
            else if ((unichar == 0) && (key < eAGSKeyCodeSpace) && (key != eAGSKeyCodeBackspace))
                ;
            else if ((key >= eAGSKeyCodeUpArrow) && (key <= eAGSKeyCodePageDown) &&
                     (finddefaultcontrol(CNT_LISTBOX) >= 0))
                vobjs[finddefaultcontrol(CNT_LISTBOX)]->processmessage(CTB_KEYPRESS, key, 0);
            else if (finddefaultcontrol(CNT_TEXTBOX) >= 0)
                vobjs[finddefaultcontrol(CNT_TEXTBOX)]->processmessage(CTB_KEYPRESS, key, unichar);

            if (msg->id < 0)
            {
                msg->code = CM_KEYPRESS;
                msg->wParam = key;
            }
        }

        eAGSMouseButton mouse_btn;
        if (run_service_mb_controls(mouse_btn) && (mouse_btn > kMouseNone) && !game.Play.IsIgnoringInput())
        {
            if (checkcontrols())
            {
                msg->id = controlid;
                msg->code = CM_COMMAND;
            }
        }

        if (game.BuiltinDialogs.PostedMessage)
        {
            msg->code = game.BuiltinDialogs.PostedMessage;
            msg->id = controlid;
        }

        if (msg->code > 0)
            break;

        WaitForNextFrame();
    }

    return 0;
}

int CSCICreateControl(int typeandflags, int x, int y, int width, int height, const char *title)
{
    Game &game = Game::Current();
    if (vobjs.size() >= INT32_MAX)
    {
        quit("Too many controls for built-in windows created.");
        return -1;
    }

    AdjustResolution(x, y, width, height);
    size_t ctrl_id = vobjs.size();
    vobjs.push_back({});

    int type = typeandflags & 0x00ff; // 256 control types
    if (type == CNT_PUSHBUTTON)
    {
        if (width == -1)
            width = get_text_width(title, game.BuiltinDialogs.ButtonFont) + 20;

        vobjs[ctrl_id] = std::make_unique<MyPushButton>(x, y, width, height, title);
    }
    else if (type == CNT_LISTBOX)
    {
        vobjs[ctrl_id] = std::make_unique<MyListBox>(x, y, width, height, game.Play.StandardGuiTextHeight);
    }
    else if (type == CNT_LABEL)
    {
        vobjs[ctrl_id] = std::make_unique<MyLabel>(x, y, width, title, game.Play.StandardGuiTextHeight);
    }
    else if (type == CNT_TEXTBOX)
    {
        vobjs[ctrl_id] = std::make_unique<MyTextBox>(x, y, width, title, game.Play.StandardGuiTextHeight);
    }
    else
    {
        quit("Unknown control type requested");
    }

    vobjs[ctrl_id]->typeandflags = typeandflags;
    vobjs[ctrl_id]->wlevel = game.BuiltinDialogs.TopWindowHandle;
    vobjs[ctrl_id]->draw(get_gui_screen());
    return static_cast<int>(ctrl_id);
}

void CSCIDeleteControl(int ctrl_id)
{
    vobjs[ctrl_id] = nullptr;
}

int CSCISendControlMessage(int ctrl_id, int msg, int w_param, intptr_t ip_param)
{
    if (vobjs[ctrl_id] == nullptr)
        return -1;
    return vobjs[ctrl_id]->processmessage(msg, w_param, ip_param);
}

int checkcontrols()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    if (!game.Play.IsMouseInputEnabled)
        return 0;

    // NOTE: this is because old code was working with full game screen
    const int mx = services.Input.MouseX - game.BuiltinDialogs.WinX;
    const int my = services.Input.MouseY - game.BuiltinDialogs.WinY;

    game.BuiltinDialogs.PostedMessage = 0;
    for (int i = 0; static_cast<uint32_t>(i) < vobjs.size(); ++i)
    {
        if (vobjs[i] != nullptr)
        {
            if (vobjs[i]->mouseisinarea(mx, my))
            {
                controlid = i;
                return vobjs[i]->pressedon(mx, my);
            }
        }
    }
    return 0;
}

int finddefaultcontrol(int flag_mask)
{
    Game &game = Game::Current();
    for (int i = 0; static_cast<uint32_t>(i) < vobjs.size(); ++i)
    {
        if (vobjs[i] == nullptr)
            continue;

        if (vobjs[i]->wlevel != game.BuiltinDialogs.TopWindowHandle)
            continue;

        if (vobjs[i]->typeandflags & flag_mask)
            return i;
    }

    return -1;
}
