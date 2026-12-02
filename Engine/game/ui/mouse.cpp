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
#include "game/ui/mouse.h"

#include "debug/debug_log.h"
#include "device/mousew32.h"
#include "device/sys_events.h"
#include "game/dynobj/script_mouse.h"
#include "game/dynobj/script_shader.h"
#include "game/dynobj/script_system.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/render/draw.h"
#include "game/script.h"
#include "game/system.h"
#include "game/ui/gui.h"
#include "game/world/character.h"
#include "game/world/inventory_item.h"
#include "game/world/view_frame.h"
#include "gfx/gfxfilter.h"
#include "gfx/graphicsdriver.h"
#include "gfx/sprite_cache.h"
#include "gui/guibutton.h"
#include "gui/guimain.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_config.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/script_user_object.h"
#include "util/common.h"

using namespace AGS;
using namespace AGS::Common;
using namespace AGS::Engine;

Bitmap *CursorGraphicState::GetImage() const
{
    return _genImage != nullptr ? _genImage.get() : EngineServices::Current().Sprites[_sprnum];
}

void CursorGraphicState::ResetImage()
{
    _genImage.reset();
    _sprnum = -1;
}

void CursorGraphicState::SetImage(std::unique_ptr<Common::Bitmap> pic)
{
    ResetImage();
    _genImage = std::move(pic);
    MarkChanged();
}

void CursorGraphicState::SetSpriteNum(int sprnum)
{
    ResetImage();
    _sprnum = sprnum;
    MarkChanged();
}


void Mouse_SetVisible(int on)
{
    Game::Current().Play.IsMouseCursorShown = on;
}

int Mouse_GetVisible()
{
    return Game::Current().Play.IsMouseCursorShown ? 1 : 0;
}

void Mouse_SetBounds(int x1, int y1, int x2, int y2)
{
    Game &game = Game::Current();
    int xmax = game.Viewports.GetMainViewport().GetWidth() - 1;
    int ymax = game.Viewports.GetMainViewport().GetHeight() - 1;
    if ((x1 == 0) && (y1 == 0) && (x2 == 0) && (y2 == 0))
    {
        x2 = xmax;
        y2 = ymax;
    }
    else
    {
        if (x1 < 0 || x1 > xmax || x2 < 0 || x2 > xmax || x1 > x2 || y1 < 0 || y1 > ymax || y2 < 0 || y2 > ymax ||
            y1 > y2)
            debug_script_warn("SetMouseBounds: arguments are out of range and will be corrected: (%d,%d)-(%d,%d), "
                              "range is (%d,%d)-(%d,%d)",
                              x1, y1, x2, y2, 0, 0, xmax, ymax);
        x1 = Math::Clamp(x1, 0, xmax);
        x2 = Math::Clamp(x2, x1, xmax);
        y1 = Math::Clamp(y1, 0, ymax);
        y2 = Math::Clamp(y2, y1, ymax);
    }

    debug_script_log("Mouse bounds constrained to (%d,%d)-(%d,%d)", x1, y1, x2, y2);

    game.Play.MouseBounds = Rect(x1, y1, x2, y2);
    Mouse::SetMoveLimit(game.Play.MouseBounds);
}

void set_cursor_look(int cursor_id, bool force_update)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (cursor_id < 0 || cursor_id >= game_def.MouseCursorCount)
        return;

    const int hotspot_x = game.MouseCursors[cursor_id].HotspotX, hotspot_y = game.MouseCursors[cursor_id].HotspotY;

    // if it's same cursor and there's animation in progress, then don't assign a new pic just yet
    if (!force_update && cursor_id == game.Cursor.Look && game.MouseCursors[cursor_id].View >= 0 &&
        (game.Cursor.Frame > 0 || game.Cursor.Delay > 0))
    {
        return;
    }

    // reset animation timing only if it's another cursor
    if (cursor_id != game.Cursor.Look)
    {
        game.Cursor.Look = cursor_id;
        game.Cursor.Frame = 0;
        game.Cursor.Delay = 0;
    }

    // Assign new pic
    const int cur_pic = game.MouseCursors[cursor_id].Sprite;
    set_new_cursor_graphic(cur_pic);
    game.Cursor.HotX = hotspot_x, game.Cursor.HotY = hotspot_y;

    // If it's inventory cursor, draw hotspot crosshair sprite upon it
    if (game_def.HasCursorRole(cursor_id, kCursorRole_UseInv) && (cur_pic > 0) &&
        ((game.InventoryCursorHotspotColor != 0) || (game.InventoryCursorHotspotSprite > 0)))
    {
        const int hotspot_sprite = game.InventoryCursorHotspotSprite;
        Rect hotspot_rc;
        if (hotspot_sprite > 0)
        {
            hotspot_rc = RectWH(hotspot_x - game.SpriteInfos[hotspot_sprite].Width / 2,
                                hotspot_y - game.SpriteInfos[hotspot_sprite].Height / 2,
                                game.SpriteInfos[hotspot_sprite].Width, game.SpriteInfos[hotspot_sprite].Height);
        }
        else
        {
            hotspot_rc = RectWH(hotspot_x - 1, hotspot_y - 1, 3, 3);
        }

        // Create a copy of the cursor and put the hotspot dot onto it
        Rect cursor_rc = RectWH(Size(game.SpriteInfos[cur_pic].Width, game.SpriteInfos[cur_pic].Height));
        int offset_x = -std::min(0, hotspot_rc.Left);
        int offset_y = -std::min(0, hotspot_rc.Top);
        Rect full_rc = SumRects(cursor_rc, hotspot_rc);
        std::unique_ptr<Bitmap> gen_cursor(
            BitmapHelper::CreateTransparentBitmap(full_rc.GetWidth(), full_rc.GetHeight()));
        gen_cursor->Blit(EngineServices::Current().Sprites[cur_pic], offset_x, offset_y);

        if (hotspot_sprite > 0)
        {
            draw_sprite_slot_support_alpha(
                gen_cursor.get(), hotspot_x + offset_x - game.SpriteInfos[hotspot_sprite].Width / 2,
                hotspot_y + offset_y - game.SpriteInfos[hotspot_sprite].Height / 2, hotspot_sprite);
        }
        else
        {
            gen_cursor->PutPixel(hotspot_x, hotspot_y, MakeColor(game.InventoryCursorHotspotColor));
            if (game.InventoryCursorHotspotCrossColor != 0)
            {
                const int outer_color = MakeColor(game.InventoryCursorHotspotCrossColor);
                gen_cursor->PutPixel(hotspot_x + offset_x + 1, hotspot_y + offset_y, outer_color);
                gen_cursor->PutPixel(hotspot_x + offset_x, hotspot_y + offset_y + 1, outer_color);
                gen_cursor->PutPixel(hotspot_x + offset_x - 1, hotspot_y + offset_y, outer_color);
                gen_cursor->PutPixel(hotspot_x + offset_x, hotspot_y + offset_y - 1, outer_color);
            }
        }

        game.Cursor.GState.SetImage(std::move(gen_cursor));
        game.Cursor.HotX = hotspot_x + offset_x, game.Cursor.HotY = hotspot_y + offset_y;
    }
}

void set_default_cursor_look()
{
    set_cursor_look(Game::Current().Cursor.Mode);
}

int Mouse_GetCursor()
{
    return Game::Current().Cursor.Look;
}

void Mouse_SetCursor(int cursor_id)
{
    set_cursor_look(cursor_id);
}

void Mouse_SetDefaultCursor()
{
    set_default_cursor_look();
}

// permanently change cursor graphic
void Mouse_ChangeCursorGraphic(int cursor_id, int new_slot)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if ((cursor_id < 0) || (cursor_id >= game_def.MouseCursorCount))
        quit("!ChangeCursorGraphic: invalid mouse cursor");

    if (game_def.HasCursorRole(cursor_id, kCursorRole_UseInv) && (game.Options[OPT_FIXEDINVCURSOR] == 0))
        debug_script_warn("Mouse.ChangeModeGraphic should not be used on the Inventory cursor when the cursor is "
                          "linked to the active inventory item");

    if (game.MouseCursors[cursor_id].Sprite != new_slot)
    {
        game.MouseCursors[cursor_id].Sprite = new_slot;
        EngineServices::Current().Sprites.PrecacheSprite(new_slot);
    }

    if (cursor_id == game.Cursor.Mode)
        set_cursor_look(cursor_id);
}

int Mouse_GetModeGraphic(int cursor_id)
{
    Game &game = Game::Current();
    if ((cursor_id < 0) || (cursor_id >= game.Def().MouseCursorCount))
        quit("!Mouse.GetModeGraphic: invalid mouse cursor");

    return game.MouseCursors[cursor_id].Sprite;
}

void Mouse_ChangeCursorHotspot(int cursor_id, int x, int y)
{
    Game &game = Game::Current();
    if ((cursor_id < 0) || (cursor_id >= game.Def().MouseCursorCount))
        quit("!ChangeCursorHotspot: invalid mouse cursor");
    game.MouseCursors[cursor_id].HotspotX = x;
    game.MouseCursors[cursor_id].HotspotY = y;
    if (cursor_id == game.Cursor.Look)
        set_cursor_look(game.Cursor.Look);
}

ScriptUserObject *Mouse_GetModeHotspot(int cursor_id)
{
    Game &game = Game::Current();
    if ((cursor_id < 0) || (cursor_id >= game.Def().MouseCursorCount))
        quit("!GetModeHotspot: invalid mouse cursor");
    int x = game.MouseCursors[cursor_id].HotspotX;
    int y = game.MouseCursors[cursor_id].HotspotY;
    return ScriptStructHelpers::CreatePoint(x, y);
}

void Mouse_ChangeModeView(int cursor_id, int new_view, int delay)
{
    Game &game = Game::Current();
    if ((cursor_id < 0) || (cursor_id >= game.Def().MouseCursorCount))
        quit("!Mouse.ChangeModeView: invalid mouse cursor");

    new_view--; // convert to 0-based view index

    if (new_view != game.MouseCursors[cursor_id].View)
    {
        game.MouseCursors[cursor_id].View = new_view;
        if (new_view >= 0)
        {
            precache_view(new_view);
        }
    }

    if (delay != SCR_NO_VALUE)
        game.MouseCursors[cursor_id].AnimationDelay = delay;

    // If it's a current cursor, then force view update
    if (cursor_id == game.Cursor.Look)
        game.Cursor.Delay = 0;
}

void Mouse_ChangeModeView2(int cursor_id, int new_view)
{
    Mouse_ChangeModeView(cursor_id, new_view, SCR_NO_VALUE);
}

void Mouse_SetNextCursor()
{
    set_cursor_mode(find_next_enabled_cursor(Game::Current().Cursor.Mode + 1));
}

void Mouse_SetPreviousCursor()
{
    set_cursor_mode(find_previous_enabled_cursor(Game::Current().Cursor.Mode - 1));
}

void set_cursor_mode(int new_mode)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if ((new_mode < 0) || (new_mode >= game_def.MouseCursorCount))
        return;

    if (game.MouseCursors[new_mode].Flags & MCF_DISABLED)
    {
        find_next_enabled_cursor(new_mode);
        return;
    }

    if (game_def.HasCursorRole(new_mode, kCursorRole_UseInv))
    {
        if (game.PlayerChar->ActiveInventory == -1)
        {
            find_next_enabled_cursor(0);
            return;
        }
        update_inv_cursor(game.PlayerChar->ActiveInventory);
    }

    if (game.Cursor.Mode !=
        new_mode) // TODO: actually prevent from running any action here if cursor + ActiveInventory did not change?
        debug_script_log("Cursor mode set to %d", new_mode);
    game.Cursor.Mode = new_mode;
    set_default_cursor_look();
}

void set_cursor_mode_with_role(CursorRole role, int fallback_mode)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    for (int i = 0; i < game_def.MouseCursorCount; ++i)
    {
        if (game.MouseCursors[i].Role == role)
        {
            set_cursor_mode(i);
            return;
        }
    }

    set_cursor_mode(fallback_mode);
}

bool is_current_cursor_mode(CursorRole role)
{
    Game &game = Game::Current();
    return game.MouseCursors[game.Cursor.Mode].Role == role;
}

bool is_current_cursor_look(CursorRole role)
{
    Game &game = Game::Current();
    return game.MouseCursors[game.Cursor.Look].Role == role;
}

void Mouse_SetCursorMode(int new_mode)
{
    set_cursor_mode(new_mode);
}

void enable_cursor_mode(int mode)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (mode < 0 || mode >= game_def.MouseCursorCount)
        return;

    game.MouseCursors[mode].Flags &= ~MCF_DISABLED;
    // now search the interfaces for related buttons to re-enable
    int gui_id, control_id;

    for (gui_id = 0; gui_id < game_def.GuiCount; gui_id++)
    {
        for (control_id = 0; control_id < game.Guis[gui_id].GetControlCount(); control_id++)
        {
            if (game.Guis[gui_id].GetControlType(control_id) != kGUIButton)
                continue;
            GUIButton *btn = static_cast<GUIButton *>(game.Guis[gui_id].GetControl(control_id));
            if (btn->GetClickAction(kGUIClickLeft) != kGUIAction_SetMode)
                continue;
            if (btn->GetClickData(kGUIClickLeft) != mode)
                continue;
            btn->SetEnabled(true);
        }
    }
}

void disable_cursor_mode(int mode)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (mode < 0 || mode >= game_def.MouseCursorCount)
        return;

    game.MouseCursors[mode].Flags |= MCF_DISABLED;
    // now search the interfaces for related buttons to kill
    int gui_id, control_id;

    for (gui_id = 0; gui_id < game_def.GuiCount; gui_id++)
    {
        for (control_id = 0; control_id < game.Guis[gui_id].GetControlCount(); control_id++)
        {
            if (game.Guis[gui_id].GetControlType(control_id) != kGUIButton)
                continue;
            GUIButton *btn = static_cast<GUIButton *>(game.Guis[gui_id].GetControl(control_id));
            if (btn->GetClickAction(kGUIClickLeft) != kGUIAction_SetMode)
                continue;
            if (btn->GetClickData(kGUIClickLeft) != mode)
                continue;
            btn->SetEnabled(false);
        }
    }
    if (game.Cursor.Mode == mode)
        find_next_enabled_cursor(mode);
}

void Mouse_EnableCursorMode(int mode)
{
    enable_cursor_mode(mode);
}

void Mouse_DisableCursorMode(int mode)
{
    disable_cursor_mode(mode);
}

void Mouse_Refresh()
{
    ags_domouse();
    update_script_mouse_coords();
}

void Mouse_SetPosition(int new_x, int new_y)
{
    const Rect &viewport = Game::Current().Viewports.GetMainViewport();

    if (new_x < 0)
        new_x = 0;
    if (new_y < 0)
        new_y = 0;
    if (new_x >= viewport.GetWidth())
        new_x = viewport.GetWidth() - 1;
    if (new_y >= viewport.GetHeight())
        new_y = viewport.GetHeight() - 1;

    Mouse::SetPosition(Point(new_x, new_y));
    Mouse_Refresh();
}

int Mouse_GetCursorMode()
{
    return Game::Current().Cursor.Mode;
}

int Mouse_IsButtonDown(int which)
{
    if ((which < kMouseLeft) || (which > kMouseMiddle))
        quit("!IsButtonDown: only works with eMouseLeft, eMouseRight, eMouseMiddle");

    if (!Game::Current().Play.IsMouseInputEnabled)
        return 0;
    return ags_misbuttondown(static_cast<eAGSMouseButton>(which)) ? 1 : 0;
}

bool IsAnyButtonDown()
{
    if (!Game::Current().Play.IsMouseInputEnabled)
        return false;
    return ags_misanybuttondown();
}

int Mouse_IsModeEnabled(int which)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    return (which < 0) || (which >= game_def.MouseCursorCount) ? 0
           : game_def.HasCursorRole(which, kCursorRole_UseInv) ? game.PlayerChar->ActiveInventory > 0
                                                               : (game.MouseCursors[which].Flags & MCF_DISABLED) == 0;
}

void Mouse_SaveCursorForLocationChange()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    if (!game.Play.IsMouseInputEnabled)
        return;

    // update the current location name (ignore return value)
    GetLocationName(services.Input.MouseX, services.Input.MouseY, kHit_Interactable);

    if (game.Play.LocationNameSaveCursor != game.Play.LastNamedLocation)
    {
        game.Play.LocationNameSaveCursor = game.Play.LastNamedLocation;
        game.Play.RestoreCursorModeTo = Mouse_GetCursorMode();
        game.Play.RestoreCursorImageTo = Mouse_GetCursor();
        debug_script_log("Saving mouse: mode %d cursor %d", game.Play.RestoreCursorModeTo,
                         game.Play.RestoreCursorImageTo);
    }
}

void Mouse_SimulateClick(int button_id)
{
    ags_simulate_mouseclick(static_cast<eAGSMouseButton>(button_id));
}

void Mouse_EnableControl(bool on)
{
    EngineServices &services = EngineServices::Current();
    bool should_control_mouse =
        services.Config.MouseCtrlWhen == kMouseCtrl_Always ||
        (services.Config.MouseCtrlWhen == kMouseCtrl_Fullscreen && (Game::Current().ScSystem.windowed == 0));
    Mouse::SetMovementControl(should_control_mouse & on);
    services.Config.MouseCtrlEnabled = on; // remember setting in config
}

bool Mouse_GetAutoLock()
{
    return EngineServices::Current().Config.MouseAutoLock;
}

void Mouse_SetAutoLock(bool on)
{
    EngineServices &services = EngineServices::Current();
    services.Config.MouseAutoLock = on;
    // Only update when in windowed mode, as always locked in fullscreen
    if (Game::Current().ScSystem.windowed)
    {
        if (services.Config.MouseAutoLock)
            Mouse::TryLockToWindow();
        else
            Mouse::UnlockFromWindow();
    }
}


bool Mouse_GetEnabled()
{
    return Game::Current().Play.IsMouseInputEnabled;
}

void Mouse_SetEnabled(bool on)
{
    Game::Current().Play.IsMouseInputEnabled = on;
}

ScriptShaderInstance *Mouse_GetCursorShader()
{
    return static_cast<ScriptShaderInstance *>(
        ccGetObjectAddressFromHandle(Game::Current().Play.GetCursorShaderHandle()));
}

void Mouse_SetCursorShader(ScriptShaderInstance *shader_inst)
{
    Game &game = Game::Current();
    game.Play.SetCursorShader(shader_inst ? shader_inst->GetID() : ScriptShaderInstance::NullInstanceID,
                              ccReplaceObjectHandle(game.Play.GetCursorShaderHandle(), shader_inst));
}

//=============================================================================

void update_script_mouse_coords()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    if (game.Play.IsMouseInputEnabled)
    {
        game.ScMouse.x = services.Input.MouseX;
        game.ScMouse.y = services.Input.MouseY;
    }
    else
    {
        game.ScMouse.x = -1;
        game.ScMouse.y = -1;
    }
}

void update_inv_cursor(int item_id)
{
    Game &game = Game::Current();
    if ((game.Options[OPT_FIXEDINVCURSOR] == 0) && (item_id > 0))
    {
        int cursor_sprite = game.InventoryItems[item_id].CursorSprite;

        // Fall back to the inventory pic if no cursor pic is defined.
        if (cursor_sprite == 0)
            cursor_sprite = game.InventoryItems[item_id].Sprite;

        const int useinv_cursor = game.Def().GetModeUseInv();
        if (useinv_cursor < 0)
            return; // game has no "use inv" cursor

        auto &mcur = game.MouseCursors[useinv_cursor];
        mcur.Sprite = cursor_sprite;
        // all cursor images must be pre-cached
        EngineServices::Current().Sprites.PrecacheSprite(cursor_sprite);

        Rect spr_rc = RectWH(Size(game.SpriteInfos[cursor_sprite].Width, game.SpriteInfos[cursor_sprite].Height));
        Point pt = AlignInRect(
            spr_rc, Point(game.InventoryItems[item_id].CursorHotspotX, game.InventoryItems[item_id].CursorHotspotY),
            game.InventoryItems[item_id].CursorHotspotAlignment);
        mcur.HotspotX = pt.X;
        mcur.HotspotY = pt.Y;
    }
}

void set_new_cursor_graphic(int sprite_slot)
{
    Game &game = Game::Current();
    if (sprite_slot < 1)
    {
        game.Cursor.GState.SetImage(
            std::unique_ptr<Bitmap>(BitmapHelper::CreateTransparentBitmap(1, 1, game.Def().GetColorDepth())));
    }
    else
    {
        game.Cursor.GState.SetSpriteNum(sprite_slot);
    }
}

bool is_standard_cursor_enabled(int cursor_id)
{
    Game &game = Game::Current();
    if ((game.MouseCursors[cursor_id].Flags & MCF_DISABLED) == 0)
    {
        // inventory cursor, and they have an active item
        if (game.Def().HasCursorRole(cursor_id, kCursorRole_UseInv))
        {
            if (game.PlayerChar->ActiveInventory > 0)
                return true;
        }
        // standard cursor that's not disabled, go with it
        else if (game.MouseCursors[cursor_id].Flags & MCF_STANDARD)
            return true;
    }
    return false;
}

int find_next_enabled_cursor(int start_at)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (start_at >= game_def.MouseCursorCount)
        start_at = 0;
    int testing = start_at;
    do
    {
        if (is_standard_cursor_enabled(testing))
            break;
        testing++;
        if (testing >= game_def.MouseCursorCount)
            testing = 0;
    } while (testing != start_at);

    if (testing != start_at)
        set_cursor_mode(testing);

    return testing;
}

int find_previous_enabled_cursor(int start_at)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    if (start_at < 0)
        start_at = game_def.MouseCursorCount - 1;
    int testing = start_at;
    do
    {
        if (is_standard_cursor_enabled(testing))
            break;
        testing--;
        if (testing < 0)
            testing = game_def.MouseCursorCount - 1;
    } while (testing != start_at);

    if (testing != start_at)
        set_cursor_mode(testing);

    return testing;
}
