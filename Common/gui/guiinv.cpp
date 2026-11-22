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
#include "gui/guiinv.h"

#include <math.h>

#include "game/game_version.h"
#include "gui/guimain.h"
#include "util/field_table.h"
#include "util/stream.h"

namespace AGS
{
namespace Common
{

namespace
{

constexpr FieldRow<GUIInvWindowDef> kGUIInvWindowDefFields[] = {
    Field<&GUIInvWindowDef::CharacterID>("CharacterID"),
    Field<&GUIInvWindowDef::ItemWidth>("ItemWidth"),
    Field<&GUIInvWindowDef::ItemHeight>("ItemHeight"),
};
static_assert(FieldsCoverStruct(kGUIInvWindowDefFields),
              "GUIInvWindowDef: a field has no row in kGUIInvWindowDefFields");

// The cells are computed from the inner rectangle and the item size (CalculateNumCells)
constexpr FieldRow<GUIInvWindowState> kGUIInvWindowStateFields[] = {
    Field<&GUIInvWindowState::TopItem>("TopItem"),
    Field<&GUIInvWindowState::ColumnCount>("ColumnCount", FieldRole::Derived),
    Field<&GUIInvWindowState::RowCount>("RowCount", FieldRole::Derived),
    Field<&GUIInvWindowState::MouseOver>("MouseOver", FieldRole::Transient),
};
static_assert(FieldsCoverStruct(kGUIInvWindowStateFields),
              "GUIInvWindowState: a field has no row in kGUIInvWindowStateFields");

} // namespace

FieldTable<GUIInvWindowDef> GUIInvWindowDef::Fields()
{
    return {"GUIInvWindowDef", kGUIInvWindowDefFields};
}

FieldTable<GUIInvWindowState> GUIInvWindowState::Fields()
{
    return {"GUIInvWindowState", kGUIInvWindowStateFields};
}

GUIInvWindow::GUIInvWindow() : GUIControl(&ScriptEventTable::DefaultSchema())
{
    CalculateNumCells();
}

void GUIInvWindow::SetItemDimensions(int itemw, int itemh)
{
    if (ItemWidth != itemw || ItemHeight != itemh)
    {
        ItemWidth = itemw;
        ItemHeight = itemh;
        CalculateNumCells();
        MarkChanged();
    }
}

void GUIInvWindow::SetCharacterID(int char_id)
{
    if (CharacterID != char_id)
    {
        CharacterID = char_id;
        MarkChanged();
    }
}

int GUIInvWindow::GetItemIndexAt(int at_x, int at_y)
{
    if (ItemWidth <= 0 || ItemHeight <= 0)
        return -1;

    if (!InnerRect.IsInside(at_x, at_y))
        return -1;

    return TopItem + ((at_x - InnerRect.Left) / ItemWidth + ((at_y - InnerRect.Top) / ItemHeight) * ColumnCount);
}

void GUIInvWindow::OnMouseEnter()
{
    MouseOver = true;
}

void GUIInvWindow::OnMouseLeave()
{
    MouseOver = false;
}

void GUIInvWindow::OnMouseUp()
{
    if (MouseOver)
        Activated = true;
}

void GUIInvWindow::OnResized()
{
    GUIControl::OnResized();
    CalculateNumCells();
    UpdateGraphicSpace();
}

void GUIInvWindow::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile(in, gui_version);
    CharacterID = in->ReadInt32();
    ItemWidth = in->ReadInt32();
    ItemHeight = in->ReadInt32();

    // ensure that some items are visible
    if (ItemWidth > Width)
        ItemWidth = Width;
    if (ItemHeight > Height)
        ItemHeight = Height;

    CalculateNumCells();
}

void GUIInvWindow::ReadFromFile_Ext363(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile_Ext363(in, gui_version);

    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();
    in->ReadInt32();
}

void GUIInvWindow::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    GUIControl::ReadFromSavegame(in, svg_ver);
    ItemWidth = in->ReadInt32();
    ItemHeight = in->ReadInt32();
    CharacterID = in->ReadInt32();
    TopItem = in->ReadInt32();
    CalculateNumCells();
}

void GUIInvWindow::WriteToSavegame(Stream *out) const
{
    GUIControl::WriteToSavegame(out);
    out->WriteInt32(ItemWidth);
    out->WriteInt32(ItemHeight);
    out->WriteInt32(CharacterID);
    out->WriteInt32(TopItem);
}

void GUIInvWindow::OnContentRectChanged()
{
    CalculateNumCells();
    MarkChanged();
}

void GUIInvWindow::CalculateNumCells()
{
    if (ItemWidth <= 0 || ItemHeight <= 0)
    {
        ColumnCount = 0;
        RowCount = 0;
    }
    else
    {
        ColumnCount = InnerRect.GetWidth() / ItemWidth;
        RowCount = InnerRect.GetHeight() / ItemHeight;
    }
}

} // namespace Common
} // namespace AGS
