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
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/render/draw.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "gfx/bitmap.h"
#include "gfx/sprite_cache.h"
#include "gui/guiinv.h"
#include "gui/guimain.h"


namespace AGS
{
namespace Common
{

void GUIInvWindow::SetTopItem(int item)
{
    // NOTE: unfortunately, we do not have an access to real inventory here,
    // so cannot clamp to the upper item limit
    item = std::max(0, item);
    if (TopItem != item)
    {
        TopItem = item;
        MarkChanged();
    }
}

int GUIInvWindow::GetCharacterID() const
{
    if (CharacterID < 0)
        return Game::Current().PlayerCharacterID;

    return CharacterID;
}

void GUIInvWindow::Draw(Bitmap *ds, int x, int y)
{
    Game &game = Game::Current();
    DrawControlFrame(ds, x, y);

    const bool draw_disabled = GUI::ShouldDrawDisabled(this);

    // draw the items
    const int leftmost_x = x + InnerRect.Left;
    int at_x = leftmost_x;
    int at_y = y + InnerRect.Top;
    int last_item = TopItem + (ColumnCount * RowCount);
    auto &ch = game.Characters[GetCharacterID()];
    if (last_item > ch.Inventory.size())
        last_item = ch.Inventory.size();

    for (int item = TopItem; item < last_item; ++item)
    {
        // draw inv graphic
        draw_gui_sprite(ds, game.InventoryItems[ch.Inventory[item]].Sprite, at_x, at_y);
        at_x += ItemWidth;

        // go to next row when appropriate
        if ((item - TopItem) % ColumnCount == (ColumnCount - 1))
        {
            at_x = leftmost_x;
            at_y += ItemHeight;
        }
    }

    if (draw_disabled)
    {
        // darken the inventory when disabled
        GUI::DrawDisabledEffect(ds, RectWH(x, y, Width, Height));
    }
}

} // namespace Common
} // namespace AGS
