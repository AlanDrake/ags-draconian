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
#include "game/ui/gui_dialog.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>

#include "debug/debug_log.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/render/draw.h"
#include "game/ui/csci_dialog.h"
#include "gfx/bitmap.h"
#include "gfx/graphics_driver.h"
#include "main/game_run.h"
#include "platform/base/engine_services.h"
#include "util/common.h"
#include "util/path.h"
#include "util/string_compat.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// TODO: store drawing surface inside old gui classes instead
int windowPosX, windowPosY, windowPosWidth, windowPosHeight;
Bitmap *windowBuffer;
IDriverDependantBitmap *dialogDDB;

// FIXME: refactor, don't use global buffer variables!
char *lpTemp, *lpTemp2;
char bufTemp[GUI_GETTEXT_BUFFER_LEN], buffer2[GUI_GETTEXT_BUFFER_LEN];
int numsaves = 0, toomanygames;
std::vector<int> filenumbers;
std::vector<time_t> filedates;

CSCIMessage smes;

char buff[200];
int myscrnwid = 320, myscrnhit = 200;

} // namespace

char *get_gui_dialog_buffer()
{
    return buffer2;
}

//
// TODO: rewrite the whole thing to work inside the main game update and render loop!
//

const char *GUIDialog_Strings[NUM_GUIDIALOGMSG] = {
    "Restore",
    "Cancel",
    "Select a game to restore:",
    "Save",
    "Type a name to save as:",
    "Replace",
    "The save directory is full. You must replace an existing game:",
    "Replace:",
    "With:",
    "Quit",
    "Play",
    "Are you sure you want to quit?",
};

Bitmap *prepare_gui_screen(int x, int y, int width, int height, bool opaque)
{
    windowPosX = x;
    windowPosY = y;
    windowPosWidth = width;
    windowPosHeight = height;
    if (windowBuffer)
    {
        windowBuffer =
            recycle_bitmap(windowBuffer, windowBuffer->GetColorDepth(), windowPosWidth, windowPosHeight, !opaque);
    }
    else
    {
        windowBuffer = CreateCompatBitmap(windowPosWidth, windowPosHeight);
    }
    dialogDDB = recycle_ddb_bitmap(dialogDDB, windowBuffer, opaque);
    return windowBuffer;
}

Bitmap *get_gui_screen()
{
    return windowBuffer;
}

void clear_gui_screen()
{
    if (dialogDDB)
        EngineServices::Current().GfxDriver->DestroyDDB(dialogDDB);
    dialogDDB = nullptr;
    delete windowBuffer;
    windowBuffer = nullptr;
}

void refresh_gui_screen()
{
    if (dialogDDB)
        EngineServices::Current().GfxDriver->UpdateDDBFromBitmap(dialogDDB, windowBuffer);
    UpdateCursorAndDrawables();
    render_graphics(dialogDDB, windowPosX, windowPosY);
}

void preparesavegamelist(int list_id, int min_slot, int max_slot);

int loadgamedialog(int min_slot, int max_slot)
{
    const int wnd_width = 200;
    const int wnd_height = 120;
    const int box_left = myscrnwid / 2 - wnd_width / 2;
    const int box_top = myscrnhit / 2 - wnd_height / 2;
    const int button_height = 10 + 5;

    CSCISetScreenRes(Game::Current().Def().GetGameRes());

    int window_handle = CSCIDrawWindow(box_left, box_top, wnd_width, wnd_height);
    int ok_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_DEFAULT, 135, 5, 60, 10, GUIDialog_Strings[MSG_RESTORE]);
    int cancel_id =
        CSCICreateControl(CNT_PUSHBUTTON | CNF_CANCEL, 135, 5 + button_height, 60, 10, GUIDialog_Strings[MSG_CANCEL]);
    int list_id = CSCICreateControl(CNT_LISTBOX, 10, 30, 120, 80, nullptr);
    int label_id = CSCICreateControl(CNT_LABEL, 10, 5, 120, 0, GUIDialog_Strings[MSG_SELECTLOAD]);
    CSCISendControlMessage(list_id, CLB_CLEAR, 0, 0);

    preparesavegamelist(list_id, min_slot, max_slot);
    CSCIMessage msg;
    lpTemp = nullptr;
    int result = -1;
    while (1)
    {
        CSCIWaitMessage(&msg);
        if (msg.code == CM_COMMAND)
        {
            if (msg.id == ok_id)
            {
                int selected = CSCISendControlMessage(list_id, CLB_GETCURSEL, 0, 0);
                if ((selected >= numsaves) || (selected < 0))
                    lpTemp = nullptr;
                else
                {
                    result = filenumbers[selected];
                    String path = get_save_game_path(result);
                    ags_strncpy_s(bufTemp, sizeof(bufTemp), path.GetCStr(), path.GetLength());
                    lpTemp = &bufTemp[0];
                }
            }
            else if (msg.id == cancel_id)
            {
                lpTemp = nullptr;
            }

            break;
        }
    }

    CSCIDeleteControl(label_id);
    CSCIDeleteControl(list_id);
    CSCIDeleteControl(ok_id);
    CSCIDeleteControl(cancel_id);
    CSCIEraseWindow(window_handle);
    return result;
}

int savegamedialog(int min_slot, int max_slot)
{
    const char *ok_button_text = GUIDialog_Strings[MSG_SAVEBUTTON];
    const char *label_text = GUIDialog_Strings[MSG_SAVEDIALOG];
    const int wnd_width = 200;
    const int wnd_height = 120;
    const int box_left = myscrnwid / 2 - wnd_width / 2;
    const int box_top = myscrnhit / 2 - wnd_height / 2;
    const int button_height = 10 + 5;
    int label_top = 5;

    CSCISetScreenRes(Game::Current().Def().GetGameRes());

    int window_handle = CSCIDrawWindow(box_left, box_top, wnd_width, wnd_height);
    int cancel_id =
        CSCICreateControl(CNT_PUSHBUTTON | CNF_CANCEL, 135, 5 + button_height, 60, 10, GUIDialog_Strings[MSG_CANCEL]);
    int list_id = CSCICreateControl(CNT_LISTBOX, 10, 40, 120, 80, nullptr);
    int textbox_id = 0;

    CSCISendControlMessage(list_id, CLB_CLEAR, 0, 0);
    preparesavegamelist(list_id, min_slot, max_slot);
    if (toomanygames)
    {
        ok_button_text = GUIDialog_Strings[MSG_REPLACE];
        label_text = GUIDialog_Strings[MSG_MUSTREPLACE];
        label_top = 2;
    }
    else
        textbox_id = CSCICreateControl(CNT_TEXTBOX, 10, 29, 120, 0, nullptr);

    // created once its caption is known: "Replace" when the save folder is full
    int ok_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_DEFAULT, 135, 5, 60, 10, ok_button_text);
    int label_id = CSCICreateControl(CNT_LABEL, 10, label_top, 120, 0, label_text);
    CSCIMessage msg;

    lpTemp = nullptr;
    if (numsaves > 0)
        CSCISendControlMessage(list_id, CLB_GETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));
    else
        buffer2[0] = 0;

    CSCISendControlMessage(textbox_id, CTB_SETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));

    int result = -1;
    while (1)
    {
        CSCIWaitMessage(&msg);
        if (msg.code == CM_COMMAND)
        {
            if (msg.id == ok_id)
            {
                int selected = CSCISendControlMessage(list_id, CLB_GETCURSEL, 0, 0);
                CSCISendControlMessage(textbox_id, CTB_GETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));

                if (numsaves > 0)
                    CSCISendControlMessage(list_id, CLB_GETTEXT, selected, reinterpret_cast<intptr_t>(&bufTemp[0]));
                else
                    ags_strncpy_s(bufTemp, sizeof(bufTemp), "_NOSAVEGAMENAME", SIZE_MAX);

                if (toomanygames)
                {
                    int confirm_window_handle = CSCIDrawWindow(box_left + 5, box_top + 20, 190, 65);
                    int label1_id = CSCICreateControl(CNT_LABEL, 15, 5, 160, 0, GUIDialog_Strings[MSG_REPLACEWITH1]);
                    int label2_id = CSCICreateControl(CNT_LABEL, 25, 14, 160, 0, bufTemp);
                    int label3_id = CSCICreateControl(CNT_LABEL, 15, 25, 160, 0, GUIDialog_Strings[MSG_REPLACEWITH2]);
                    int text1_id = CSCICreateControl(CNT_TEXTBOX, 15, 35, 160, 0, bufTemp);
                    int confirm_ok_id =
                        CSCICreateControl(CNT_PUSHBUTTON | CNF_DEFAULT, 25, 50, 60, 10, GUIDialog_Strings[MSG_REPLACE]);
                    int confirm_cancel_id =
                        CSCICreateControl(CNT_PUSHBUTTON | CNF_CANCEL, 95, 50, 60, 10, GUIDialog_Strings[MSG_CANCEL]);

                    CSCIMessage confirm_msg;
                    do
                    {
                        CSCIWaitMessage(&confirm_msg);
                    } while (confirm_msg.code != CM_COMMAND);

                    CSCISendControlMessage(text1_id, CTB_GETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));
                    CSCIDeleteControl(confirm_cancel_id);
                    CSCIDeleteControl(confirm_ok_id);
                    CSCIDeleteControl(text1_id);
                    CSCIDeleteControl(label3_id);
                    CSCIDeleteControl(label2_id);
                    CSCIDeleteControl(label1_id);
                    CSCIEraseWindow(confirm_window_handle);
                    bufTemp[0] = 0;

                    if (confirm_msg.id == confirm_cancel_id)
                    {
                        lpTemp = nullptr;
                        break;
                    }
                    else
                        result = filenumbers[selected];
                }
                else if (strcmp(buffer2, bufTemp) != 0)
                { // create a new game (description different)
                    int highest_num = 0;
                    for (int pp = 0; pp < numsaves; pp++)
                    {
                        if (filenumbers[pp] > highest_num)
                            highest_num = filenumbers[pp];
                    }

                    if (highest_num > 90)
                        quit("Save game directory overflow");

                    result = highest_num + 1;
                    String path = get_save_game_path(result);
                    ags_strncpy_s(bufTemp, sizeof(bufTemp), path.GetCStr(), path.GetLength());
                }
                else
                {
                    result = filenumbers[selected];
                    bufTemp[0] = 0;
                }

                if (bufTemp[0] == 0)
                {
                    String path = get_save_game_path(result);
                    ags_strncpy_s(bufTemp, sizeof(bufTemp), path.GetCStr(), path.GetLength());
                }

                lpTemp = &bufTemp[0];
                lpTemp2 = &buffer2[0];
            }
            else if (msg.id == cancel_id)
            {
                lpTemp = nullptr;
            }
            break;
        }
        else if (msg.code == CM_SELCHANGE)
        {
            int selected = CSCISendControlMessage(list_id, CLB_GETCURSEL, 0, 0);
            if (selected >= 0)
            {
                CSCISendControlMessage(list_id, CLB_GETTEXT, selected, reinterpret_cast<intptr_t>(&buffer2[0]));
                CSCISendControlMessage(textbox_id, CTB_SETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));
            }
        }
    }

    CSCIDeleteControl(textbox_id);
    CSCIDeleteControl(label_id);
    CSCIDeleteControl(list_id);
    CSCIDeleteControl(ok_id);
    CSCIDeleteControl(cancel_id);
    CSCIEraseWindow(window_handle);
    return result;
}

void preparesavegamelist(int list_id, int min_slot, int max_slot)
{
    max_slot = std::min(max_slot, TOP_SAVESLOT);
    min_slot = std::min(max_slot, std::max(0, min_slot));

    std::vector<SaveListItem> saves;
    FillSaveList(saves, min_slot, max_slot, true);
    std::sort(saves.rbegin(), saves.rend(), SaveItemCmpByTime());

    filenumbers.resize(saves.size());
    filedates.resize(saves.size());
    for (numsaves = 0; (size_t)numsaves < saves.size(); ++numsaves)
    {
        CSCISendControlMessage(list_id, CLB_ADDITEM, 0,
                               reinterpret_cast<intptr_t>(saves[numsaves].Description.GetCStr()));
        filenumbers[numsaves] = saves[numsaves].Slot;
        filedates[numsaves] = saves[numsaves].FileTime;
    }
    // toomanygames: the whole range of slots is occupied
    toomanygames = saves.size() >= static_cast<uint32_t>(max_slot - min_slot);
    CSCISendControlMessage(list_id, CLB_SETCURSEL, 0, 0);
}

String enterstringwindow(const char *prompt_text)
{
    const int wnd_width = 200;
    const int wnd_height = 40;
    const int box_left = myscrnwid / 2 - wnd_width / 2;
    const int box_top = myscrnhit / 2 - wnd_height / 2;
    int want_cancel = 0;
    if (prompt_text[0] == '!')
    {
        want_cancel = 1;
        prompt_text++;
    }

    CSCISetScreenRes(Game::Current().Def().GetGameRes());

    int window_handle = CSCIDrawWindow(box_left, box_top, wnd_width, wnd_height);
    int ok_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_DEFAULT, 135, 5, 60, 10, "OK");
    int cancel_id = -1;
    if (want_cancel)
        cancel_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_CANCEL, 135, 20, 60, 10, GUIDialog_Strings[MSG_CANCEL]);
    int textbox_id = CSCICreateControl(CNT_TEXTBOX, 10, 29, 120, 0, nullptr);
    int label_id = CSCICreateControl(CNT_LABEL, 10, 5, 120, 0, prompt_text);
    CSCIMessage msg;

    while (1)
    {
        CSCIWaitMessage(&msg);
        if (msg.code == CM_COMMAND)
        {
            if (msg.id == cancel_id)
                buffer2[0] = 0;
            else
                CSCISendControlMessage(textbox_id, CTB_GETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));
            break;
        }
    }

    CSCIDeleteControl(label_id);
    CSCIDeleteControl(textbox_id);
    CSCIDeleteControl(ok_id);
    if (want_cancel)
        CSCIDeleteControl(cancel_id);
    CSCIEraseWindow(window_handle);
    return buffer2;
}

int enternumberwindow(const char *prompt_text)
{
    String input = enterstringwindow(prompt_text);
    if (input.IsEmpty())
        return -9999;
    return input.ToInt();
}

int roomSelectorWindow(int current_room, const std::map<int, String> &room_names)
{
    const int wnd_width = 240;
    const int wnd_height = 160;
    const int box_left = myscrnwid / 2 - wnd_width / 2;
    const int box_top = myscrnhit / 2 - wnd_height / 2;
    const int label_top = 5;

    CSCISetScreenRes(Game::Current().Def().GetGameRes());

    int window_handle = CSCIDrawWindow(box_left, box_top, wnd_width, wnd_height);
    int list_id = CSCICreateControl(CNT_LISTBOX, 10, 40, 220, 100, nullptr);
    int cancel_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_CANCEL, 80, 145, 60, 10, "Cancel");

    CSCISendControlMessage(list_id, CLB_CLEAR, 0, 0);
    int cur_sel = 0;
    std::map<int, int> room_item_index;
    for (const auto &name : room_names)
    {
        snprintf(buff, sizeof(buff), "%3d %s", name.first, name.second.GetCStr());
        CSCISendControlMessage(list_id, CLB_ADDITEM, 0, reinterpret_cast<intptr_t>(&buff[0]));
        if (name.first == current_room)
        {
            CSCISendControlMessage(list_id, CLB_SETCURSEL, cur_sel, 0);
        }
        room_item_index[cur_sel++] = name.first;
    }

    int ok_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_DEFAULT, 10, 145, 60, 10, "OK");
    int label_id = CSCICreateControl(CNT_LABEL, 10, label_top, 180, 0, "Choose which room to go to:");
    CSCIMessage msg;

    lpTemp = nullptr;
    buffer2[0] = 0;

    int textbox_id = CSCICreateControl(CNT_TEXTBOX, 10, 29, 120, 0, nullptr);
    CSCISendControlMessage(textbox_id, CTB_SETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));

    int result = -1;
    while (1)
    {
        CSCIWaitMessage(&msg);
        if (msg.code == CM_COMMAND)
        {
            if (msg.id == ok_id)
            {
                CSCISendControlMessage(textbox_id, CTB_GETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));
                if (isdigit(buffer2[0]))
                {
                    result = atoi(buffer2);
                }
            }
            else if (msg.id == cancel_id)
            {
            }
            break;
        }
        else if (msg.code == CM_SELCHANGE)
        {
            int selected = CSCISendControlMessage(list_id, CLB_GETCURSEL, 0, 0);
            if (selected >= 0)
            {
                int room_index = room_item_index[selected];
                snprintf(buffer2, sizeof(buffer2), "%d", room_index);
                CSCISendControlMessage(textbox_id, CTB_SETTEXT, 0, reinterpret_cast<intptr_t>(&buffer2[0]));
            }
        }
    }

    CSCIDeleteControl(textbox_id);
    CSCIDeleteControl(label_id);
    CSCIDeleteControl(list_id);
    CSCIDeleteControl(ok_id);
    CSCIDeleteControl(cancel_id);
    CSCIEraseWindow(window_handle);
    return result;
}

int myscimessagebox(const char *prompt_text, const char *first_text, const char *second_text)
{
    const int wnd_width = 240 - 80;
    const int wnd_height = 120 - 80;
    const int box_left = myscrnwid / 2 - wnd_width / 2;
    const int box_top = myscrnhit / 2 - wnd_height / 2;

    CSCISetScreenRes(Game::Current().Def().GetGameRes());

    int window_handle = CSCIDrawWindow(box_left, box_top, wnd_width, wnd_height);
    int label1_id = CSCICreateControl(CNT_LABEL, 10, 5, 150, 0, prompt_text);
    int button_flags = CNT_PUSHBUTTON;

    if (second_text == nullptr)
        button_flags |= CNF_DEFAULT | CNF_CANCEL;
    else
        button_flags |= CNF_DEFAULT;

    int quit_id = CSCICreateControl(button_flags, 10, 25, 60, 10, first_text);
    int play_id = 0;

    if (second_text != nullptr)
        play_id = CSCICreateControl(CNT_PUSHBUTTON | CNF_CANCEL, 85, 25, 60, 10, second_text);

    smes.code = 0;

    do
    {
        CSCIWaitMessage(&smes);
    } while (smes.code != CM_COMMAND);

    if (play_id)
        CSCIDeleteControl(play_id);

    CSCIDeleteControl(quit_id);
    CSCIDeleteControl(label1_id);
    CSCIEraseWindow(window_handle);

    if (smes.id == quit_id)
        return 1;

    return 0;
}

int quitdialog()
{
    return myscimessagebox(GUIDialog_Strings[MSG_QUITDIALOG], GUIDialog_Strings[MSG_QUITBUTTON],
                           GUIDialog_Strings[MSG_PLAYBUTTON]);
}
