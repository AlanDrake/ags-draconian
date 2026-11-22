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
#include "gui/guilistbox.h"

#include <algorithm>

#include "font/fonts.h"
#include "gui/guimain.h"
#include "util/field_table.h"
#include "util/stream.h"
#include "util/string_utils.h"

namespace AGS
{
namespace Common
{

namespace
{

constexpr FieldRow<GUIListBoxDef> kGUIListBoxDefFields[] = {
    Field<&GUIListBoxDef::ListBoxFlags>("ListBoxFlags"),
    Field<&GUIListBoxDef::SelectedBackColor>("SelectedBackColor"),
    Field<&GUIListBoxDef::SelectedTextColor>("SelectedTextColor"),
    Field<&GUIListBoxDef::Items>("Items"),
};
static_assert(FieldsCoverStruct(kGUIListBoxDefFields), "GUIListBoxDef: a field has no row in kGUIListBoxDefFields");

// The metrics and the regions are computed from the font, the size and the items (UpdateMetrics)
constexpr FieldRow<GUIListBoxState> kGUIListBoxStateFields[] = {
    Field<&GUIListBoxState::SavedGameIndex>("SavedGameIndex"),
    Field<&GUIListBoxState::SelectedItem>("SelectedItem"),
    Field<&GUIListBoxState::TopItem>("TopItem"),
    Field<&GUIListBoxState::MousePos>("MousePos", FieldRole::Transient),
    Field<&GUIListBoxState::RowHeight>("RowHeight", FieldRole::Derived),
    Field<&GUIListBoxState::ItemTextPaddingX>("ItemTextPaddingX", FieldRole::Derived),
    Field<&GUIListBoxState::ItemTextPaddingY>("ItemTextPaddingY", FieldRole::Derived),
    Field<&GUIListBoxState::VisibleItemCount>("VisibleItemCount", FieldRole::Derived),
    Field<&GUIListBoxState::ItemsRect>("ItemsRect", FieldRole::Derived),
    Field<&GUIListBoxState::ScrollbarRect>("ScrollbarRect", FieldRole::Derived),
};
static_assert(FieldsCoverStruct(kGUIListBoxStateFields),
              "GUIListBoxState: a field has no row in kGUIListBoxStateFields");

} // namespace

FieldTable<GUIListBoxDef> GUIListBoxDef::Fields()
{
    return {"GUIListBoxDef", kGUIListBoxDefFields};
}

FieldTable<GUIListBoxState> GUIListBoxState::Fields()
{
    return {"GUIListBoxState", kGUIListBoxStateFields};
}

/* static */ ScriptEventSchema GUIListBox::_eventSchema = {{{"OnSelectionChanged", kListBoxEvent_OnSelChanged}}};

GUIListBox::GUIListBox() : GUITextBasedControl(&GUIListBox::_eventSchema)
{
    Flags |= kGUICtrl_ShowBorder;
    UpdateControlRect();
}

void GUIListBox::SetSelectedBgColor(int color)
{
    if (SelectedBackColor != color)
    {
        SelectedBackColor = color;
        MarkChanged();
    }
}

void GUIListBox::SetSelectedTextColor(int color)
{
    if (SelectedTextColor != color)
    {
        SelectedTextColor = color;
        MarkChanged();
    }
}

void GUIListBox::SetSelectedItem(int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= Items.size())
        index = -1;

    if (SelectedItem != index)
    {
        SelectedItem = index;
        // Automatically update top item to keep selection visible
        if (index >= 0)
        {
            if ((index < TopItem) || (VisibleItemCount == 0))
                TopItem = index;
            else if ((static_cast<uint32_t>(index) >= TopItem + VisibleItemCount))
                TopItem = (index - VisibleItemCount) + 1;
        }
        MarkChanged();
    }
}

void GUIListBox::SetTopItem(int index)
{
    if (TopItem != index)
    {
        TopItem = index;
        MarkChanged();
    }
}

String GUIListBox::GetItem(int index) const
{
    if (index < 0 || static_cast<uint32_t>(index) >= Items.size())
        return String();
    return Items[index];
}

int GUIListBox::GetSavedGameIndex(int index) const
{
    if (index < 0 || static_cast<uint32_t>(index) >= Items.size())
        return -1;
    return SavedGameIndex[index];
}

int GUIListBox::GetItemAt(int x, int y) const
{
    if (RowHeight <= 0 || IsPosOnScrollbar(x))
        return -1;

    uint32_t index = y / RowHeight + TopItem;
    if (index >= Items.size()) // a negative y wraps around to a large index
    {
        return -1;
    }
    return index;
}

bool GUIListBox::ShouldShowScrollArrows() const
{
    return (ListBoxFlags & kListBox_ShowArrows) != 0;
}

bool GUIListBox::AreArrowsShown() const
{
    return IsShowBorder() && ShouldShowScrollArrows() && VisibleItemCount < Items.size();
}

bool GUIListBox::IsPosOnScrollbar(int x) const
{
    if (AreArrowsShown() && (x >= (Width - 6)))
        return 1;
    return 0;
}

Rect GUIListBox::CalcGraphicRect(bool clipped)
{
    if (clipped)
        return RectWH(0, 0, Width, Height);

    // TODO: need to find a way to text position, or there'll be some repetition
    // have to precache text and size on some events:
    // - translation change
    // - macro value change (overhotspot etc)
    Rect rc = RectWH(0, 0, Width, Height);
    UpdateMetrics();
    Line max_line;
    for (uint32_t item = 0; (item < VisibleItemCount) && (item + TopItem < Items.size()); ++item)
    {
        int at_y = ItemsRect.Top + item * RowHeight;
        uint32_t item_index = item + TopItem;
        PrepareTextToDraw(Items[item_index]);
        Line lpos = GUI::CalcTextPositionHor(TextToDraw, Font, ItemsRect.Left, ItemsRect.Right, at_y + ItemTextPaddingY,
                                             TextAlignment);
        max_line.X2 = std::max(max_line.X2, lpos.X2);
    }
    int last_line_y = ItemsRect.Top + ItemTextPaddingY + (VisibleItemCount - 1) * RowHeight;
    // Include font fixes for the first and last text line,
    // in case graphical height is different, and there's a VerticalOffset
    int h_ext = GUI::CalcFontGraphicalHExtent(Font);
    Line vextent = GUI::CalcFontGraphicalVExtent(Font);
    Rect text_rc = RectWH(h_ext, vextent.Y1, max_line.X2 - max_line.X1 + 1 + (-h_ext * 2),
                          last_line_y + (vextent.Y2 - vextent.Y1 + 1));
    return SumRects(rc, text_rc);
}

int GUIListBox::AddItem(const String &text)
{
    return AddItem(text, -1);
}

int GUIListBox::AddItem(const String &text, int save)
{
    Items.push_back(text);
    SavedGameIndex.push_back(save);
    MarkChanged();
    return Items.size() - 1;
}

void GUIListBox::Clear()
{
    if (Items.empty())
        return;
    Items.clear();
    SavedGameIndex.clear();
    TopItem = 0;
    SelectedItem = -1;
    MarkChanged();
}

void GUIListBox::Draw(Bitmap *ds, int x, int y)
{
    DrawControlFrame(ds, x, y);

    // update the RowHeight and VisibleItemCount
    // FIXME: find a way to update this whenever relevant things change in the engine
    UpdateMetrics();

    // draw the scroll bar in if necessary
    const bool scrollbar = AreArrowsShown();
    if (scrollbar)
    {
        const color_t draw_color = ds->GetCompatibleColor(BorderColor);
        ds->DrawRect(Rect(x + ScrollbarRect.Left, y + ScrollbarRect.Top, x + ScrollbarRect.Right,
                          y + ScrollbarRect.Top + ScrollbarRect.GetHeight() / 2 - 1),
                     draw_color);
        ds->DrawRect(Rect(x + ScrollbarRect.Left, y + ScrollbarRect.Top + ScrollbarRect.GetHeight() / 2 - 1,
                          x + ScrollbarRect.Right, y + ScrollbarRect.Bottom),
                     draw_color);

        const int xstrt = x + ScrollbarRect.Left + 1;
        // Up arrow
        int ystrt = y + ScrollbarRect.Top + 3;
        ds->FillTriangle(Triangle(xstrt, ystrt + 5, xstrt + 4, ystrt + 5, xstrt + 2, ystrt), draw_color);
        // Down arrow
        ystrt = (y + ScrollbarRect.Bottom - 3) - 5;
        ds->FillTriangle(Triangle(xstrt, ystrt, xstrt + 4, ystrt, xstrt + 2, ystrt + 5), draw_color);
    }

    const Rect items_rc = Rect::MoveBy(ItemsRect, x, y);
    const Rect old_clip = ds->GetClip();
    if (GUI::Options.ClipControls)
        ds->SetClip(items_rc);
    for (uint32_t item = 0; (item < VisibleItemCount) && (item + TopItem < Items.size()); ++item)
    {
        color_t text_color;
        const int at_x = items_rc.Left;
        const int right_x = items_rc.Right;
        int at_y = items_rc.Top + item * RowHeight;
        if (item + TopItem == SelectedItem)
        {
            text_color = ds->GetCompatibleColor(SelectedTextColor);
            if (SelectedBackColor != 0)
            {
                // draw the SelectedItem item bar (if colour not transparent)
                const color_t draw_color = ds->GetCompatibleColor(SelectedBackColor);
                ds->FillRect(Rect(at_x, at_y, right_x, at_y + RowHeight - 1), draw_color);
            }
        }
        else
        {
            text_color = ds->GetCompatibleColor(TextColor);
        }
        const color_t outline_color = ds->GetCompatibleColor(TextOutlineColor);

        int item_index = item + TopItem;
        PrepareTextToDraw(Items[item_index]);

        GUI::DrawTextAlignedHor(ds, TextToDraw, Font, text_color, outline_color, at_x + ItemTextPaddingX,
                                right_x - ItemTextPaddingX, at_y + ItemTextPaddingY, TextAlignment);
    }
    ds->SetClip(old_clip);
}

int GUIListBox::InsertItem(int index, const String &text)
{
    if (index < 0 || static_cast<uint32_t>(index) > Items.size())
        return -1;

    Items.insert(Items.begin() + index, text);
    SavedGameIndex.insert(SavedGameIndex.begin() + index, -1);
    if (SelectedItem >= index)
        SelectedItem++;

    MarkChanged();
    return Items.size() - 1;
}

void GUIListBox::RemoveItem(int index)
{
    if (index < 0 || static_cast<uint32_t>(index) >= Items.size())
        return;

    Items.erase(Items.begin() + index);
    SavedGameIndex.erase(SavedGameIndex.begin() + index);

    if (SelectedItem > index)
        SelectedItem--;
    if (SelectedItem >= Items.size())
        SelectedItem = -1;
    MarkChanged();
}

void GUIListBox::SortItems(bool nocase, bool locale_aware, bool ascending)
{
    auto str_less =
        StrUtil::GetStrLessAutoFor(true, nocase, locale_aware ? GUI::Context.TextLocaleName.GetCStr() : nullptr);
    if (ascending)
        std::sort(Items.begin(), Items.end(), str_less);
    else
        std::sort(Items.rbegin(), Items.rend(), str_less);
}

void GUIListBox::UpdateVisualState()
{
    UpdateControlRect();
    MarkPositionChanged(true, true);
}

void GUIListBox::SetShowArrows(bool on)
{
    if (on != ((ListBoxFlags & kListBox_ShowArrows) != 0))
        MarkChanged();
    if (on)
        ListBoxFlags |= kListBox_ShowArrows;
    else
        ListBoxFlags &= ~kListBox_ShowArrows;
}

void GUIListBox::SetSvgIndex(bool on)
{
    if (on)
        ListBoxFlags |= kListBox_SvgIndex;
    else
        ListBoxFlags &= ~kListBox_SvgIndex;
}

void GUIListBox::SetItemText(int index, const String &text)
{
    if ((index >= 0) && (static_cast<uint32_t>(index) < Items.size()) && (text != Items[index]))
    {
        Items[index] = text;
        MarkChanged();
    }
}

bool GUIListBox::OnMouseDown()
{
    if (IsPosOnScrollbar(MousePos.X))
    {
        int top_item = TopItem;
        if (MousePos.Y < Height / 2 && TopItem > 0)
            top_item = TopItem - 1;
        if (MousePos.Y >= Height / 2 && Items.size() > TopItem + VisibleItemCount)
            top_item = TopItem + 1;
        if (TopItem != top_item)
        {
            TopItem = top_item;
            MarkChanged();
        }
        return false;
    }

    int sel = GetItemAt(MousePos.X, MousePos.Y);
    // We do not cancel current selection if clicked on empty spot, leave it as is
    if (sel < 0)
        return false;
    if (sel != SelectedItem)
    {
        SelectedItem = sel;
        MarkChanged();
    }
    Activated = true;
    return false;
}

void GUIListBox::OnMouseMove(int mx, int my)
{
    MousePos = Space.WorldToLocal(mx, my);
}

void GUIListBox::OnResized()
{
    GUIControl::OnResized();
    UpdateMetrics();
}

void GUIListBox::OnContentRectChanged()
{
    UpdateMetrics();
    UpdateGraphicSpace();
    MarkChanged();
}

void GUIListBox::OnTextFontChanged()
{
    UpdateMetrics();
    UpdateGraphicSpace();
}

void GUIListBox::UpdateMetrics()
{
    int font_height = get_font_height_outlined(Font);
    RowHeight = font_height + 2; // +1 top/bottom margin
    ItemTextPaddingX = 1;
    ItemTextPaddingY = 1;
    // There was a mistake in version range of 3.5.0 to 3.6.2 (inclusive), where
    // listbox would not account for its border width when calculating visible items
    if ((GUI::GameGuiVersion >= kGuiVersion_350) && (GUI::GameGuiVersion < kGuiVersion_363_04))
        VisibleItemCount = (InnerRect.GetHeight() + BorderWidth * 2) / RowHeight;
    else
        VisibleItemCount = InnerRect.GetHeight() / RowHeight;

    if (Items.size() <= VisibleItemCount)
        TopItem = 0; // reset scroll if all items are visible

    int items_right = InnerRect.Right;
    if (AreArrowsShown())
    {
        // Scrollbar rect includes 1-thin border around it (for convenience of calc & draw),
        // so we subtract that from the outer border
        const int scroll_width = 7;
        const int scroll_border = BorderWidth > 0 ? 1 : 0;
        const int ext_border = BorderWidth - scroll_border;
        ScrollbarRect = RectWH(Width - ext_border - scroll_width, ext_border, scroll_width, Height - ext_border * 2);
        items_right = ScrollbarRect.Left - 1;
    }

    ItemsRect = Rect(InnerRect.Left, InnerRect.Top, items_right, InnerRect.Bottom);
}

void GUIListBox::ReadFromFile(Stream *in, GuiVersion gui_version)
{
    Clear();

    GUIControl::ReadFromFile(in, gui_version);
    const uint32_t item_count = in->ReadInt32();
    Font = in->ReadInt32();
    TextColor = in->ReadInt32();
    SelectedTextColor = in->ReadInt32();
    ListBoxFlags = in->ReadInt32();
    TextAlignment = static_cast<FrameAlignment>(in->ReadInt32());
    SelectedBackColor = in->ReadInt32();

    // NOTE: we leave items in game data format as a potential support for defining
    // ListBox contents at design-time, although Editor does not support it as of 3.5.0.
    Items.resize(item_count);
    SavedGameIndex.resize(item_count, -1);
    for (uint32_t i = 0; i < item_count; ++i)
    {
        Items[i].Read(in);
    }

    if (TextColor == 0)
        TextColor = 16; // FIXME: adjust this using GetStandardColor where is safe to access GuiContext

    // Reset dynamic values
    RowHeight = 0;
    ItemTextPaddingX = 0;
    ItemTextPaddingY = 0;
    VisibleItemCount = 0;
    TopItem = 0;
    SelectedItem = -1;
}

void GUIListBox::ReadFromFile_Ext363(Stream *in, GuiVersion gui_version)
{
    GUIControl::ReadFromFile_Ext363(in, gui_version);

    TextOutlineColor = in->ReadInt32();
    in->ReadInt32(); // reserved
    in->ReadInt32();
    in->ReadInt32();
}

void GUIListBox::ReadFromSavegame(Stream *in, GuiSvgVersion svg_ver)
{
    GUIControl::ReadFromSavegame(in, svg_ver);
    // Properties
    ListBoxFlags = in->ReadInt32();
    Font = in->ReadInt32();
    SelectedBackColor = in->ReadInt32();
    SelectedTextColor = in->ReadInt32();
    TextAlignment = static_cast<FrameAlignment>(in->ReadInt32());
    TextColor = in->ReadInt32();

    // Items
    const uint32_t item_count = in->ReadInt32();
    Items.resize(item_count);
    SavedGameIndex.resize(item_count);
    for (uint32_t i = 0; i < item_count; ++i)
        Items[i] = StrUtil::ReadString(in);
    // TODO: investigate this, it might be unreasonable to save and read
    // savegame index like that because list of savegames may easily change
    // in between writing and restoring the game. Perhaps clearing and forcing
    // this list to update on load somehow may make more sense.
    if (ListBoxFlags & kListBox_SvgIndex)
        for (uint32_t i = 0; i < item_count; ++i)
            SavedGameIndex[i] = in->ReadInt16();
    TopItem = in->ReadInt32();
    SelectedItem = in->ReadInt32();

    if (svg_ver >= kGuiSvgVersion_40027)
    {
        TextOutlineColor = in->ReadInt32();
        in->ReadInt32(); // reserved
        in->ReadInt32();
        in->ReadInt32();
    }

    if (svg_ver < kGuiSvgVersion_40026)
    {
        SetDefaultLooksFor363();
    }

    // Reset dynamic values
    RowHeight = 0;
    ItemTextPaddingX = 0;
    ItemTextPaddingY = 0;
    VisibleItemCount = 0;
    TopItem = 0;
}

void GUIListBox::WriteToSavegame(Stream *out) const
{
    GUIControl::WriteToSavegame(out);
    // Properties
    out->WriteInt32(ListBoxFlags);
    out->WriteInt32(Font);
    out->WriteInt32(SelectedBackColor);
    out->WriteInt32(SelectedTextColor);
    out->WriteInt32(TextAlignment);
    out->WriteInt32(TextColor);

    // Items
    const uint32_t item_count = Items.size();
    out->WriteInt32(item_count);
    for (uint32_t i = 0; i < item_count; ++i)
        StrUtil::WriteString(Items[i], out);
    if (ListBoxFlags & kListBox_SvgIndex)
        for (uint32_t i = 0; i < item_count; ++i)
            out->WriteInt16(SavedGameIndex[i]);
    out->WriteInt32(TopItem);
    out->WriteInt32(SelectedItem);

    // kGuiSvgVersion_40027
    out->WriteInt32(TextOutlineColor);
    out->WriteInt32(0); // reserved
    out->WriteInt32(0);
    out->WriteInt32(0);
}

void GUIListBox::SetDefaultLooksFor363()
{
    if ((ListBoxFlags & kListBox_ShowBorder) != 0)
        Flags |= kGUICtrl_ShowBorder;
    BorderColor = TextColor;
    BorderWidth = 1;
    TextOutlineColor = 16;
    UpdateControlRect();
}

} // namespace Common
} // namespace AGS
