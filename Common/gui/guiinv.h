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
#pragma once

#include <vector>

#include "gui/guicontrol.h"

namespace AGS
{
namespace Common
{

// What the game file holds for an inventory window
struct GUIInvWindowDef
{
    static const int DefaultItemWidth = 40;
    static const int DefaultItemHeight = 22;

    int CharacterID = -1; // whose inventory (-1 = current player)
    int ItemWidth = DefaultItemWidth;
    int ItemHeight = DefaultItemHeight;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIInvWindowDef> Fields();
};

// What an inventory window has only during play
struct GUIInvWindowState
{
    int TopItem = 0;
    int ColumnCount = 0;
    int RowCount = 0;
    bool MouseOver = false;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIInvWindowState> Fields();
};

class GUIInvWindow : public GUIControl, protected GUIInvWindowDef, protected GUIInvWindowState
{
public:
    GUIInvWindow();

    // The record of type R that this inventory window holds (its definition's or its state's fields at one level)
    template <typename R>
    const R &Record() const
    {
        return *this;
    }
    // The same, to change: for the save reader and the tests only
    template <typename R>
    R &MutableRecord()
    {
        return *this;
    }

    // Properties
    int GetItemWidth() const { return ItemWidth; }
    int GetItemHeight() const { return ItemHeight; }
    void SetItemWidth(int itemw) { SetItemDimensions(itemw, ItemHeight); }
    void SetItemHeight(int itemh) { SetItemDimensions(ItemWidth, itemh); }
    void SetItemDimensions(int itemw, int itemh);
    int GetRowCount() const { return RowCount; }
    int GetColCount() const { return ColumnCount; }
    int GetTopItem() const { return TopItem; }
    void SetTopItem(int item);
    // This function has distinct implementations in Engine and Editor
    int GetCharacterID() const;
    void SetCharacterID(int char_id);
    // Returns item *slot* index under the given relative coordinates
    int GetItemIndexAt(int at_x, int at_y);

    // Script Events
    // Gets a events schema corresponding to this object's type
    static const ScriptEventSchema &GetEventSchema() { return ScriptEventTable::DefaultSchema(); }
    const ScriptEventSchema *GetTypeEventSchema() const override { return &ScriptEventTable::DefaultSchema(); }

    // Operations
    // This function has distinct implementations in Engine and Editor
    void Draw(Bitmap *ds, int x = 0, int y = 0) override;

    // Events
    void OnMouseEnter() override;
    void OnMouseLeave() override;
    void OnMouseUp() override;
    void OnResized() override;

    // Serialization
    void ReadFromFile(Stream *in, GuiVersion gui_version) override;
    void ReadFromFile_Ext363(Stream *in, GuiVersion gui_version) override;
    void ReadFromSavegame(Common::Stream *in, GuiSvgVersion svg_ver) override;
    void WriteToSavegame(Common::Stream *out) const override;

private:
    // Internal control's region (content region) was resized
    void OnContentRectChanged() override;

    void CalculateNumCells();
};

} // namespace Common
} // namespace AGS
