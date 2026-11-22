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

#include "gui/guitextbasedcontrol.h"

namespace AGS
{
namespace Common
{

// ListBox event indexes;
// these are used after resolving events map read from game file
enum ListBoxEventID
{
    kListBoxEvent_OnSelChanged,
    kNumListBoxEvents
};

// What the game file holds for a list box
struct GUIListBoxDef
{
    static const color_t DefaultTextColor = 0;
    static const color_t DefaultSelectFgColor = 7;
    static const color_t DefaultSelectBgColor = 16;

    int ListBoxFlags = kListBox_DefFlags;
    // FIXME: adjust these colors using GetStandardColor where is safe to access GuiContext
    color_t SelectedBackColor = DefaultSelectBgColor;
    color_t SelectedTextColor = DefaultSelectFgColor;
    std::vector<String> Items;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIListBoxDef> Fields();
};

// What a list box has only during play
struct GUIListBoxState
{
    // CHECKME: why int16?
    std::vector<int16_t> SavedGameIndex;
    int SelectedItem = -1;
    int TopItem = 0;
    Point MousePos;
    int RowHeight = 0;
    int ItemTextPaddingX = 0;
    int ItemTextPaddingY = 0;
    uint32_t VisibleItemCount = 0u;
    // Precalculated control regions
    Rect ItemsRect;     // items region
    Rect ScrollbarRect; // arrows / scrollbar region

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static FieldTable<GUIListBoxState> Fields();
};

class GUIListBox : public GUITextBasedControl, protected GUIListBoxDef, protected GUIListBoxState
{
public:
    GUIListBox();

    // The record of type R that this list box holds (its definition's or its state's fields at one level)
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
    int GetListBoxFlags() const { return ListBoxFlags; }
    int GetSelectedBgColor() const { return SelectedBackColor; }
    void SetSelectedBgColor(int color);
    int GetSelectedTextColor() const { return SelectedTextColor; }
    void SetSelectedTextColor(int color);
    // Tells if this list box should display scrollbar (arrows) when
    // there's more items than can fit into the control
    bool ShouldShowScrollArrows() const;
    // Tells if the arrows are shown currently
    bool AreArrowsShown() const;
    // Tells if the given x coordinate is located over a scrollbar
    bool IsPosOnScrollbar(int x) const;
    uint32_t GetItemCount() const { return Items.size(); }
    String GetItem(int index) const;
    int GetSavedGameIndex(int index) const;
    int GetItemAt(int x, int y) const;
    int GetRowHeight() const { return RowHeight; }
    // NOTE: GetSelectedItem accounts for backwards-compatible behavior,
    // when the "selection" is kept at index 0 even when there's no items
    int GetSelectedItem() const { return Items.size() > 0 ? SelectedItem : -1; }
    void SetSelectedItem(int index);
    int GetTopItem() const { return TopItem; }
    void SetTopItem(int index);
    uint32_t GetVisibleItemCount() const { return VisibleItemCount; }
    void SetShowArrows(bool on);
    void SetSvgIndex(bool on); // TODO: work around this
    void SetItemText(int index, const String &text);

    // Script Events
    // Gets a events schema corresponding to this object's type
    static const ScriptEventSchema &GetEventSchema() { return GUIListBox::_eventSchema; }
    const ScriptEventSchema *GetTypeEventSchema() const override { return &GUIListBox::_eventSchema; }

    // Operations
    int AddItem(const String &text);
    int AddItem(const String &text, int save_slot);
    void Clear();
    Rect CalcGraphicRect(bool clipped) override;
    void Draw(Bitmap *ds, int x = 0, int y = 0) override;
    int InsertItem(int index, const String &text);
    void RemoveItem(int index);
    void SortItems(bool nocase, bool locale_aware, bool ascending);
    void UpdateVisualState() override;

    // Events
    bool OnMouseDown() override;
    void OnMouseMove(int mx, int my) override;
    void OnResized() override;

    // Serialization
    void ReadFromFile(Stream *in, GuiVersion gui_version) override;
    void ReadFromFile_Ext363(Stream *in, GuiVersion gui_version) override;
    void ReadFromSavegame(Common::Stream *in, GuiSvgVersion svg_ver) override;
    void WriteToSavegame(Common::Stream *out) const override;

    // Upgrades the GUI control to default looks for 3.6.3
    void SetDefaultLooksFor363() override;

private:
    // Internal control's region (content region) was resized
    void OnContentRectChanged() override;
    // Reports that the text font has changed
    void OnTextFontChanged() override;

    // Updates dynamic metrics such as row height and others
    void UpdateMetrics();
    // Applies translation
    void PrepareTextToDraw(const String &text);

    // Script events schema
    static ScriptEventSchema _eventSchema;
};

} // namespace Common
} // namespace AGS
