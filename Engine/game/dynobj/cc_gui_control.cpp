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
#include "game/dynobj/cc_gui_control.h"

#include "game/game.h"
#include "game/game_context.h"
#include "game/game_init.h"
#include "game/ui/gui.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/stream.h"

using namespace AGS::Common;

// return the type name of the object
const char *CCGUIControl::GetType()
{
    return "GUIControl";
}

size_t CCGUIControl::CalcSerializeSize(const void * /*address*/)
{
    return sizeof(int32_t) * 2;
}

void CCGUIControl::Serialize(const void *address, Stream *out)
{
    const GUIControl *control = static_cast<const GUIControl *>(address);
    out->WriteInt32(control->GetParentID());
    out->WriteInt32(control->GetID());
}

void CCGUIControl::Unserialize(int index, Stream *in, size_t /*data_sz*/)
{
    const int guinum = in->ReadInt32();
    const int objnum = in->ReadInt32();
    RegisterRestored(index, guinum, objnum, this);
}

void CCGUIControl::UnserializeAnyClass(int index, Stream *in)
{
    const int guinum = in->ReadInt32();
    const int objnum = in->ReadInt32();
    RegisterRestored(index, guinum, objnum, nullptr);
}

void CCGUIControl::RegisterRestored(int index, int guinum, int objnum, IScriptObject *manager)
{
    Game &game = Game::Current();
    if (guinum < 0 || static_cast<size_t>(guinum) >= game.Guis.size() ||
        static_cast<size_t>(guinum) >= game.Handles.GuiControls.size())
        return;
    const GUIMain &gui = game.Guis[guinum];
    GUIControl *control = gui.GetControl(objnum);
    std::vector<int> &handles = game.Handles.GuiControls[guinum];
    if (!control || static_cast<size_t>(objnum) >= handles.size())
        return;
    if (!manager)
    {
        switch (gui.GetControlType(objnum))
        {
        case kGUIButton: manager = &ccDynamicGUIButton; break;
        case kGUILabel: manager = &ccDynamicGUILabel; break;
        case kGUIInvWindow: manager = &ccDynamicGUIInvWindow; break;
        case kGUISlider: manager = &ccDynamicGUISlider; break;
        case kGUITextBox: manager = &ccDynamicGUITextBox; break;
        case kGUIListBox: manager = &ccDynamicGUIListBox; break;
        default: return;
        }
    }
    handles[objnum] = ccRegisterUnserializedPersistentObject(index, control, manager);
}
