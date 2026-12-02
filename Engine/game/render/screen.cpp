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
#include "game/render/screen.h"

#include <algorithm>

#include "debug/debug_log.h"
#include "device/sys_events.h"
#include "game/audio/audio.h"
#include "game/dynobj/script_shader.h"
#include "game/dynobj/script_viewport.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_loop_state.h"
#include "game/game_state.h"
#include "game/render/draw.h"
#include "gfx/bitmap.h"
#include "gfx/bitmapdata.h"
#include "gfx/blender.h"
#include "gfx/graphicsdriver.h"
#include "main/game_run.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_services.h"
#include "plugin/plugin_engine.h"
#include "script/dynobj/dynobj_manager.h"
#include "script/dynobj/script_user_object.h"
#include "util/common.h"

using namespace AGS::Common;
using namespace AGS::Engine;

RGB old_palette[256];


//-----------------------------------------------------------------------------
// Game screenshot-making functions.
//-----------------------------------------------------------------------------
// Render game screen and copy to bitmap.
// NOTE: for fading-out:
// please keep in mind: redrawing last saved frame here instead of constructing new one
// is done because of backwards-compatibility issue: originally AGS faded out using frame
// drawn before the script that triggers blocking fade (e.g. instigated by ChangeRoom).
// Unfortunately some existing games were changing looks of the screen during same function,
// but these were not supposed to get on screen until before fade-in.
//
// This special fade-out behavior may be deprecated later if wanted.
static std::unique_ptr<Bitmap> game_frame_to_bmp(bool for_fadein)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    // The palette the frame is in: the one on screen for a renderer with an 8-bit back buffer;
    // the others draw an 8-bit game in the game palette and never send it to Allegro
    if (services.GfxDriver->UsesMemoryBackBuffer())
        get_palette(old_palette);
    else
        std::copy(game.Palette, game.Palette + PAL_SIZE, old_palette);
    const auto &view = game.Viewports.GetMainViewport();
    if (for_fadein)
    {
        services.GfxDriver->ClearDrawLists();
        construct_game_scene(true);
        construct_game_screen_overlay(false /* no cursor */);
        services.GfxDriver->RenderToBackBuffer();
    }
    return std::unique_ptr<Bitmap>(CopyScreenIntoBitmap(view.GetWidth(), view.GetHeight(), &view,
                                                        true /* always in native res */, RENDER_SHOT_SKIP_ON_FADE));
}

static IDriverDependantBitmap *get_frame_for_transition_in(bool opaque)
{
    EngineServices &services = EngineServices::Current();
    std::unique_ptr<Bitmap> &saved_frame = services.Screen.SavedViewportBitmap;
    assert(saved_frame);
    if (!saved_frame)
        quit("Crossfade: buffer is null attempting transition");

    // Resize the frame in case main viewport changed;
    // this is mostly for compatibility with old-style letterboxed games
    // which could have viewport changed depending on new room size.
    // TODO: investigate if this is still a case.
    const Rect &viewport = Game::Current().Viewports.GetMainViewport();
    if (saved_frame->GetHeight() != viewport.GetHeight())
    {
        Bitmap *fix_frame =
            BitmapHelper::CreateBitmap(saved_frame->GetWidth(), viewport.GetHeight(), saved_frame->GetColorDepth());
        fix_frame->Blit(saved_frame.get(), 0, 0, 0, (viewport.GetHeight() - saved_frame->GetHeight()) / 2,
                        saved_frame->GetWidth(), saved_frame->GetHeight());
        saved_frame.reset(fix_frame);
    }
    return services.GfxDriver->CreateDDBFromBitmap(saved_frame.get(), opaque ? kTxFlags_Opaque : kTxFlags_None);
}


//-----------------------------------------------------------------------------
// Transition game states
//-----------------------------------------------------------------------------

class ScreenTransition : public GameLoopState
{
public:
    ScreenTransition(ScreenTransitionStyle style, bool fade_in, int speed)
        : _style(style),
          _fadein(fade_in),
          _speed(speed)
    {
    }

    ~ScreenTransition() override { _services.Screen.SavedViewportBitmap.reset(); }

    // Update the state during a game tick
    bool Run() override
    {
        if (!RunImpl())
            return false;

        Draw();

        sys_evt_process_pending();
        update_polled_stuff();
        WaitForNextFrame();
        return true;
    }

protected:
    virtual bool RunImpl() = 0;

    // Held for the life of the state: Run() is the body of a loop
    EngineServices &_services = EngineServices::Current();
    Game &_game = Game::Current();
    ScreenTransitionStyle _style = kScrTran_Instant;
    bool _fadein = false;
    int _speed = 0;
};

class ScreenFade : public ScreenTransition
{
public:
    ScreenFade(bool fade_in, int speed, int fade_red, int fade_green, int fade_blue)
        : ScreenTransition(kScrTran_Fade, fade_in, speed)
    {
        _fadeColor = makecol(fade_red, fade_green, fade_blue);
    }

    // Begin the state, initialize and prepare any resources
    void Begin() override
    {
        Game &game = Game::Current();
        // Safety fix: set up some default speed
        if (_speed <= 0)
            _speed = 16;

        // Alpha goes 0-255 in steps of speed * 4, as the software fade (64 / speed steps)
        _speed *= 4;
        // Create a "screenshot" on a texture
        _services.Screen.IsFadedOut = false; // force all game elements to draw

        _view = game.Viewports.GetMainViewport();
        _sprTrans = game.Viewports.GetGlobalTransform(true);

        std::unique_ptr<Bitmap> black_bmp(BitmapHelper::CreateBitmap(16, 16, game.Def().GetColorDepth()));
        black_bmp->Clear(_fadeColor);
        _fade = EngineServices::Current().GfxDriver->CreateDDBFromBitmap(black_bmp.get(), kTxFlags_Opaque);
        _fade->SetStretch(_view.GetWidth(), _view.GetHeight(), false);

        _alpha = 1;
    }
    // End the state, release all resources
    void End() override { EngineServices::Current().GfxDriver->DestroyDDB(_fade); }
    // Draw the state
    void Draw() override
    {
        // Construct scene in order: game screen, fade fx, post game overlay.
        // NOTE: for backwards compatibility we have to redraw last frame
        // when fading out. Please see the note to game_frame_to_bmp() for details.
        if (_fadein)
            construct_game_scene();
        else
            _services.GfxDriver->RedrawLastFrame(RENDER_SHOT_SKIP_ON_FADE);

        _services.GfxDriver->BeginSpriteBatch(_view, _sprTrans, kFlip_None, nullptr, RENDER_SHOT_SKIP_ON_FADE);
        _fade->SetAlpha(_fadein ? (255 - _alpha) : _alpha);
        _services.GfxDriver->DrawSprite(0, 0, _fade);
        _services.GfxDriver->EndSpriteBatch();
        render_to_screen();
    }
    // Update the state during a game tick
    bool RunImpl() override
    {
        if (_alpha >= 255)
            return false;
        _alpha = std::min(_alpha + _speed, 255);
        return true;
    }

private:
    bool _fadeIn = false;
    IDriverDependantBitmap *_fade = nullptr;
    int _fadeColor = 0;
    int _alpha = 0;
    Rect _view;
    SpriteTransform _sprTrans;
};

// TODO: split further onto 256- and highcolor- software fade
class ScreenFadeSoftware : public ScreenTransition
{
public:
    ScreenFadeSoftware(PALETTE *fadein_pal, bool fade_in, int speed, int fade_red, int fade_green, int fade_blue)
        : ScreenTransition(kScrTran_Fade, fade_in, speed),
          _fadeInPal(fadein_pal)
    {
        _fadeCol.r = fade_red;
        _fadeCol.g = fade_green;
        _fadeCol.b = fade_blue;
    }

    // Begin the state, initialize and prepare any resources
    void Begin() override
    {
        EngineServices &services = EngineServices::Current();
        Game &game = Game::Current();
        const GameDef &game_def = game.Def();
        // Safety fix: set up some default speed
        if (_speed <= 0)
            _speed = 16;

        // TODO: scan these functions and double check the palette manipulations
        if (game_def.BytesPerPixel > 1)
        {
            set_palette(*_fadeInPal);
        }

        services.Screen.IsFadedOut = false; // force all game elements to draw
        _alpha = 0;

        if (game_def.BytesPerPixel > 1)
        {
            _speed *= 4; // speed things up for high-color games
            _view = game.Viewports.GetMainViewport();

            // First of all we render the game once again and get the drawn frame as a bitmap.
            // Then we keep drawing saved image of the game with different alpha,
            // simulating fade-in or out.
            _bmpFrame = game_frame_to_bmp(_fadein);

            _bmpBuff = services.GfxDriver->GetMemoryBackBuffer();
            const int col_depth = _bmpBuff->GetColorDepth();
            _clearCol = makecol_depth(col_depth, _fadeCol.r, _fadeCol.g, _fadeCol.b);
        }
        else
        {
            // Prepare game frame to the backbuffer once, but don't present yet
            services.GfxDriver->ClearDrawLists();
            construct_game_scene(true);
            construct_game_screen_overlay(false /* no cursor */);
            services.GfxDriver->RenderToBackBuffer();

            Fade256Init(_fadeCol.r, _fadeCol.g, _fadeCol.b);
            if (_fadein)
            {
                _srcPal = &_fadePal;
                _destPal = _fadeInPal;
            }
            else
            {
                get_palette(_lastPal);
                _srcPal = &_lastPal;
                _destPal = &_fadePal;
            }

            for (int c = 0; c < PAL_SIZE; c++)
                _dynamicPal[c] = (*_srcPal)[c];
        }
    }
    // End the state, release all resources
    void End() override
    {
        if (Game::Current().Def().BytesPerPixel > 1)
        {
            invalidate_screen();
        }
        else
        {
            set_palette_range(*_destPal, _rangeFrom, _rangeTo, TRUE);
        }
    }
    // Draw the state
    void Draw() override
    {
        if (_game.Def().BytesPerPixel > 1)
        {
            _bmpBuff->Fill(_clearCol);
            SetOpacityBlender(_fadein ? _alpha : 255 - _alpha);
            _bmpBuff->TransBlendBlt(_bmpFrame.get(), _view.Left, _view.Top);
            render_to_screen();
        }
        else
        {
            render_to_screen();
        }
    }
    // Update the state during a game tick
    bool RunImpl() override
    {
        if (_game.Def().BytesPerPixel > 1)
        {
            if (_alpha >= 255)
                return false;
            _alpha = std::min(_alpha + _speed, 255);
            return true;
        }
        else
        {
            if (_alpha >= 64)
                return false;
            _alpha = std::min(_alpha + _speed, 64);
            fade_interpolate(*_srcPal, *_destPal, _dynamicPal, _alpha, _rangeFrom, _rangeTo);
            set_palette_range(_dynamicPal, _rangeFrom, _rangeTo, TRUE);
            return true;
        }
    }

private:
    void Fade256Init(int r, int g, int b)
    {
        for (int a = 0; a < 256; a++)
        {
            _fadePal[a].r = r;
            _fadePal[a].g = g;
            _fadePal[a].b = b;
        }
    }

    PALETTE *_fadeInPal = nullptr;
    RGB _fadeCol{};
    int _alpha = 0;
    int _rangeFrom = 0;
    int _rangeTo = 255;
    Rect _view;

    // High-color state
    Bitmap *_bmpBuff = nullptr;
    std::unique_ptr<Bitmap> _bmpFrame;
    int _clearCol = 0;

    // 256-color state
    PALETTE _fadePal{};
    PALETTE _lastPal{};
    PALETTE *_srcPal = nullptr;
    PALETTE *_destPal = nullptr;
    PALETTE _dynamicPal{};
};

class ScreenBoxOut : public ScreenTransition
{
public:
    ScreenBoxOut(bool fade_in, int speed, int fade_red = 0, int fade_green = 0, int fade_blue = 0)
        : ScreenTransition(kScrTran_Boxout, fade_in, speed)
    {
        _fadeColor = makecol(fade_red, fade_green, fade_blue);
    }

    // Begin the state, initialize and prepare any resources
    void Begin() override
    {
        EngineServices &services = EngineServices::Current();
        Game &game = Game::Current();
        // Safety fix: set up some default speed
        if (_speed <= 0)
            _speed = 16;

        // Create a "screenshot" on a texture
        services.Screen.IsFadedOut = false; // force all game elements to draw

        _view = game.Viewports.GetMainViewport();
        _sprTrans = game.Viewports.GetGlobalTransform(true);

        std::unique_ptr<Bitmap> black_bmp(BitmapHelper::CreateBitmap(16, 16, game.Def().GetColorDepth()));
        black_bmp->Clear(_fadeColor);
        for (int i = 0; i < (_fadein ? 4 : 1); i++)
        {
            _fade[i] = services.GfxDriver->CreateDDBFromBitmap(black_bmp.get(), kTxFlags_Opaque);
            _fade[i]->SetStretch(_view.GetWidth(), _view.GetHeight(), false);
        }

        _yspeed = _view.GetHeight() / (_view.GetWidth() / _speed);
        _boxWidth = _speed;
        _boxHeight = _yspeed;
    }
    // End the state, release all resources
    void End() override
    {
        EngineServices &services = EngineServices::Current();
        for (int i = 0; i < 4; i++)
        {
            if (_fade[i])
                services.GfxDriver->DestroyDDB(_fade[i]);
        }
    }
    // Draw the state
    void Draw() override
    {
        // NOTE: for backwards compatibility we have to redraw last frame
        // when fading out. Please see the note to game_frame_to_bmp() for details.
        if (_fadein)
            construct_game_scene();
        else
            _services.GfxDriver->RedrawLastFrame(RENDER_SHOT_SKIP_ON_FADE);

        _services.GfxDriver->BeginSpriteBatch(_view, _sprTrans, kFlip_None, nullptr, RENDER_SHOT_SKIP_ON_FADE);
        if (_fadein)
        {
            _services.GfxDriver->DrawSprite(_view.GetWidth() / 2 - _boxWidth / 2 - _view.GetWidth(), 0, _fade[0]);
            _services.GfxDriver->DrawSprite(0, _view.GetHeight() / 2 - _boxHeight / 2 - _view.GetHeight(), _fade[1]);
            _services.GfxDriver->DrawSprite(_view.GetWidth() / 2 + _boxWidth / 2, 0, _fade[2]);
            _services.GfxDriver->DrawSprite(0, _view.GetHeight() / 2 + _boxHeight / 2, _fade[3]);
        }
        else
        {
            _fade[0]->SetStretch(_boxWidth, _boxHeight, false);
            _services.GfxDriver->DrawSprite(_view.GetWidth() / 2 - _boxWidth / 2,
                                            _view.GetHeight() / 2 - _boxHeight / 2, _fade[0]);
        }
        _services.GfxDriver->EndSpriteBatch();
        render_to_screen();
    }
    // Update the state during a game tick
    bool RunImpl() override
    {
        if (_boxWidth >= _view.GetWidth())
            return false;
        _boxWidth = std::min(_boxWidth + _speed, _view.GetWidth());
        _boxHeight = std::min(_boxHeight + _yspeed, _view.GetHeight());
        return true;
    }

private:
    // For fade-in we create 4 boxes, one across each side of the screen;
    // for fade-out we need 1 box that will stretch from center until covers whole screen
    IDriverDependantBitmap *_fade[4]{};
    int _fadeColor = 0;
    int _yspeed = 0;
    int _boxWidth = 0;
    int _boxHeight = 0;
    Rect _view;
    SpriteTransform _sprTrans;
};

class ScreenBoxOutSoftware : public ScreenTransition
{
public:
    ScreenBoxOutSoftware(bool fade_in, int speed, int fade_red = 0, int fade_green = 0, int fade_blue = 0)
        : ScreenTransition(kScrTran_Boxout, fade_in, speed)
    {
        _fadeColor = makecol(fade_red, fade_green, fade_blue);
    }

    // Begin the state, initialize and prepare any resources
    void Begin() override
    {
        Game &game = Game::Current();
        // Safety fix: set up some default speed
        if (_speed <= 0)
            _speed = 16;

        // First of all we render the game once again and get the drawn frame as a bitmap.
        // Then we keep drawing saved image of the game, simulating "box-out".
        // TODO: maybe use screenshot_to_ddb instead?
        _services.Screen.IsFadedOut = false;        // force all game elements to draw
        set_palette_range(game.Palette, 0, 255, 0); // TODO: investigate and comment the meaning of this
        _bmpFrame = game_frame_to_bmp(_fadein);

        _view = game.Viewports.GetMainViewport();
        _yspeed = _view.GetHeight() / (_view.GetWidth() / _speed);
        _boxWidth = _speed;
        _boxHeight = _yspeed;
        _bmpBuff = EngineServices::Current().GfxDriver->GetMemoryBackBuffer();

        if (_fadein)
        {
            _bmpBuff->Clear(_fadeColor);
        }
    }
    // End the state, release all resources
    void End() override { invalidate_screen(); }
    // Draw the state
    void Draw() override
    {
        if (_fadein)
        {
            _boxWidth = Math::Clamp(_boxWidth, 0, _view.GetWidth());
            _boxHeight = Math::Clamp(_boxHeight, 0, _view.GetHeight());
            int src_x = _view.GetWidth() / 2 - _boxWidth / 2;
            int src_y = _view.GetHeight() / 2 - _boxHeight / 2;
            _bmpBuff->Blit(_bmpFrame.get(), src_x, src_y, _view.Left + src_x, _view.Top + src_y, _boxWidth, _boxHeight);
            render_to_screen();
        }
        else
        {
            int center_x = _view.GetWidth() / 2;
            int center_y = _view.GetHeight() / 2;
            _bmpFrame->FillRect(Rect(center_x - _boxWidth / 2, center_y - _boxHeight / 2, center_x + _boxWidth / 2,
                                     center_y + _boxHeight / 2),
                                _fadeColor);
            _bmpBuff->Fill(_fadeColor);
            _bmpBuff->Blit(_bmpFrame.get(), _view.Left, _view.Top);
            render_to_screen();
        }
    }
    // Update the state during a game tick
    bool RunImpl() override
    {
        const int target_width = _fadein ? _bmpBuff->GetWidth() : _view.GetWidth();
        const int target_height = _fadein ? _bmpBuff->GetHeight() : _view.GetHeight();
        if (_boxWidth >= target_width)
            return false;
        _boxWidth = std::min(_boxWidth + _speed, target_width);
        _boxHeight = std::min(_boxHeight + _yspeed, target_height);
        return true;
    }

private:
    Bitmap *_bmpBuff = nullptr;
    std::unique_ptr<Bitmap> _bmpFrame;
    int _fadeColor = 0;
    int _yspeed = 0;
    int _boxWidth = 0;
    int _boxHeight = 0;
    Rect _view;
};

class ScreenCrossfade : public ScreenTransition
{
public:
    ScreenCrossfade(bool fade_in, int speed) : ScreenTransition(kScrTran_Crossfade, fade_in, speed) {}

    // Begin the state, initialize and prepare any resources
    void Begin() override
    {
        Game &game = Game::Current();
        if (game.Def().BytesPerPixel == 1)
            quit("!Cannot use crossfade screen transition in 256-color games");

        _services.Screen.IsFadedOut = false; // force all game elements to draw
        _view = game.Viewports.GetMainViewport();
        _sprTrans =
            game.Viewports.GetGlobalTransform(EngineServices::Current().GfxDriver->RequiresFullRedrawEachFrame());
        // TODO: crossfade does not need a screen with transparency, it should be opaque;
        // but Software renderer cannot alpha-blend non-masked sprite at the moment,
        // see comment to drawing opaque sprite in SDLRendererGraphicsDriver!
        _shot_ddb = get_frame_for_transition_in(false /* transparent */);

        _alpha = 254;
    }
    // End the state, release all resources
    void End() override
    {
        _services.Screen.SavedViewportBitmap.reset();
        invalidate_screen();
        set_palette_range(Game::Current().Palette, 0, 255, 0);
        _services.GfxDriver->DestroyDDB(_shot_ddb);
    }
    // Draw the state
    void Draw() override
    {
        // do the crossfade
        _shot_ddb->SetAlpha(_alpha);
        construct_game_scene(true);
        construct_game_screen_overlay(false /* no cursor */);
        // draw old screen on top while alpha > 16
        if (_alpha > 16)
        {
            _services.GfxDriver->BeginSpriteBatch(_view, _sprTrans);
            _services.GfxDriver->DrawSprite(0, 0, _shot_ddb);
            _services.GfxDriver->EndSpriteBatch();
        }
        render_to_screen();
    }
    // Update the state during a game tick
    bool RunImpl() override
    {
        // TODO: implement speed parameter, currently unused
        if (_alpha <= 0)
            return false;
        _alpha = std::max(_alpha - 16, 0);
        return true;
    }

private:
    IDriverDependantBitmap *_shot_ddb = nullptr;
    int _alpha = 0;
    Rect _view;
    SpriteTransform _sprTrans;
};

class ScreenDissolve : public ScreenTransition
{
public:
    ScreenDissolve(bool fade_in, int speed) : ScreenTransition(kScrTran_Dissolve, fade_in, speed) {}

    // Begin the state, initialize and prepare any resources
    void Begin() override
    {
        Game &game = Game::Current();
        _services.Screen.IsFadedOut = false; // force all game elements to draw
        _view = game.Viewports.GetMainViewport();
        _sprTrans = game.Viewports.GetGlobalTransform(_services.GfxDriver->RequiresFullRedrawEachFrame());
        // An 8-bit frame of the room that ends is drawn in the palette of the room that comes:
        // its pixels are remapped to the nearest colors there, so that both rooms show in
        // colors of their own during the dissolve (index 0 stays the transparent one)
        Bitmap *saved_frame = _services.Screen.SavedViewportBitmap.get();
        if (saved_frame && (saved_frame->GetColorDepth() == 8))
        {
            BitmapData bm_data = saved_frame->GetBitmapData();
            PaletteOp::Remap(bm_data, old_palette, game.Palette);
        }
        if (game.Def().BytesPerPixel == 1)
            set_palette_range(game.Palette, 0, 255, 0);
        _shot_ddb = get_frame_for_transition_in(false /* transparent */);
        _step = 0;
    }
    // End the state, release all resources
    void End() override
    {
        _services.Screen.SavedViewportBitmap.reset();
        invalidate_screen();
        set_palette_range(Game::Current().Palette, 0, 255, 0);
        _services.GfxDriver->DestroyDDB(_shot_ddb);
    }
    // Draw the state
    void Draw() override
    {
        construct_game_scene(true);
        construct_game_screen_overlay(false /* no cursor */);
        _services.GfxDriver->BeginSpriteBatch(_view, _sprTrans);
        _services.GfxDriver->DrawSprite(0, 0, _shot_ddb);
        _services.GfxDriver->EndSpriteBatch();
        render_to_screen();
    }
    // Update the state during a game tick
    bool RunImpl() override
    {
        if (_step >= 16)
            return false;

        // do the dissolving; a local pointer: the loop below would load the member again after every PutPixel call
        Bitmap *saved_frame = _services.Screen.SavedViewportBitmap.get();
        int mask_col = saved_frame->GetMaskColor();
        for (int x = 0; x < _view.GetWidth(); x += 4)
        {
            for (int y = 0; y < _view.GetHeight(); y += 4)
            {
                saved_frame->PutPixel(x + _pattern[_step] / 4, y + _pattern[_step] % 4, mask_col);
            }
        }
        _services.GfxDriver->UpdateDDBFromBitmap(_shot_ddb, saved_frame);

        // TODO: implement speed parameter, currently unused
        _step = std::min(_step + 1, 16);
        return true;
    }

private:
    IDriverDependantBitmap *_shot_ddb = nullptr;
    int _step = 0;
    const int _pattern[16] = {0, 4, 14, 9, 5, 11, 2, 8, 10, 3, 12, 7, 15, 6, 13, 1};
    Rect _view;
    SpriteTransform _sprTrans;
};

// Tells if we should use instant transition effect, based certain conditions
inline bool should_instant_transition(ScreenTransitionStyle style)
{
    return (style == kScrTran_Instant) ||
           Game::Current().Play.ScreenTint > 0; // for some reason we do not play fade if screen is tinted
}

// Tells if the screen blackouts on the given transition (may skip scene render)
inline bool should_blackout_on_transition(ScreenTransitionStyle style)
{
    // Do not blackout if it's an instant transition,
    // but also if it's crossfade or dissolve, since these don't have
    // any "blackout" frame and previous room instantly changes into new one
    return !(should_instant_transition(style) || (style == kScrTran_Crossfade) || (style == kScrTran_Dissolve));
}

void run_screen_transition(ScreenTransitionStyle style, bool fade_in, int speed)
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    if (should_blackout_on_transition(style) && (services.Screen.IsFadedOut == !fade_in))
        return; // already in the wanted state

    const bool software_mode = services.GfxDriver->UsesMemoryBackBuffer();
    std::unique_ptr<ScreenTransition> transition;
    switch (style)
    {
    case kScrTran_Fade:
        transition.reset(
            software_mode
                ? (ScreenTransition *)new ScreenFadeSoftware(&game.Palette, fade_in, speed, game.Play.FadeColorRed,
                                                             game.Play.FadeColorGreen, game.Play.FadeColorBlue)
                : (ScreenTransition *)new ScreenFade(fade_in, speed, game.Play.FadeColorRed, game.Play.FadeColorGreen,
                                                     game.Play.FadeColorBlue));
        break;
    case kScrTran_Boxout:
        transition.reset(software_mode
                             ? (ScreenTransition *)new ScreenBoxOutSoftware(fade_in, speed, game.Play.FadeColorRed,
                                                                            game.Play.FadeColorGreen,
                                                                            game.Play.FadeColorBlue)
                             : (ScreenTransition *)new ScreenBoxOut(fade_in, speed, game.Play.FadeColorRed,
                                                                    game.Play.FadeColorGreen, game.Play.FadeColorBlue));
        break;
    case kScrTran_Crossfade: transition.reset(new ScreenCrossfade(fade_in, speed)); break;
    case kScrTran_Dissolve: transition.reset(new ScreenDissolve(fade_in, speed)); break;
    default: return;
    }

    transition->Begin();
    while (transition->Run())
        ;
    transition->End();

    if (should_blackout_on_transition(style))
        services.Screen.IsFadedOut = !fade_in;
}

void run_fade_in_effect(ScreenTransitionStyle style, int speed)
{
    Game &game = Game::Current();
    const bool ignore_transition = (game.Play.ScreenTint > 0);
    if ((style == kScrTran_Instant) || ignore_transition)
    {
        set_palette_range(game.Palette, 0, 255, 0);
    }
    else
    {
        run_screen_transition(style, true, speed);
    }

    EngineServices::Current().Screen.IsFadedOut = false; // mark screen as clear
}

void run_fade_out_effect(ScreenTransitionStyle style, int speed)
{
    EngineServices &services = EngineServices::Current();
    if (should_instant_transition(style))
    {
        if (!Game::Current().Play.KeepScreenDuringInstantTransition)
            set_palette_range(black_palette, 0, 255, 0);
    }
    else if (style == kScrTran_Crossfade || style == kScrTran_Dissolve)
    {
        services.Screen.SavedViewportBitmap = game_frame_to_bmp(false /* fade out */);
    }
    else
    {
        run_screen_transition(style, false, speed);
    }

    // NOTE: the screen could have been faded out prior to transition out
    services.Screen.IsFadedOut |= should_blackout_on_transition(style); // mark screen as faded
}

void current_fade_in_effect()
{
    EngineServices &services = EngineServices::Current();
    Game &game = Game::Current();
    debug_script_log("Transition-in in room %d", game.DisplayedRoom);

    // determine the transition style
    ScreenTransitionStyle trans_style = static_cast<ScreenTransitionStyle>(game.Play.FadeEffect);
    // if a one-off transition was selected, then use it
    if (game.Play.NextScreenTransition >= 0)
    {
        trans_style = static_cast<ScreenTransitionStyle>(game.Play.NextScreenTransition);
        game.Play.NextScreenTransition = -1;
    }

    if (pl_run_plugin_hooks(kPluginEvt_TransitionIn, 0))
    {
        services.Screen.IsFadedOut = false; // mark screen as clear
        return;
    }

    if (game.Play.FastForward)
    {
        services.Screen.IsFadedOut = false; // mark screen as clear
        return;
    }

    const bool ignore_transition = (game.Play.ScreenTint > 0);
    if (((trans_style == kScrTran_Crossfade) || (trans_style == kScrTran_Dissolve)) &&
        (services.Screen.SavedViewportBitmap == nullptr) && !ignore_transition)
    {
        // transition type was not crossfade/dissolve when the screen faded out,
        // but it is now when the screen fades in (Eg. a save game was restored
        // with a different setting). Therefore just fade normally.
        run_fade_out_effect(kScrTran_Fade, 5);
        trans_style = kScrTran_Fade;
    }

    int def_speed = 0;
    if (trans_style == kScrTran_Fade)
    {
        def_speed = 5;
    }
    else if (trans_style == kScrTran_Boxout)
    {
        def_speed = 16;
    }

    // Update drawables, prepare them for the transition-in
    // in case this is called after the game state change but before any update was run
    SyncDrawablesState();
    run_fade_in_effect(trans_style, def_speed);
}

void current_fade_out_effect()
{
    Game &game = Game::Current();
    debug_script_log("Transition-out in room %d", game.DisplayedRoom);
    if (pl_run_plugin_hooks(kPluginEvt_TransitionOut, 0))
        return;

    // get the screen transition type
    ScreenTransitionStyle trans_style = (game.Play.NextScreenTransition >= 0)
                                            ?
                                            // was a temporary transition selected? if so, use it
                                            static_cast<ScreenTransitionStyle>(game.Play.NextScreenTransition)
                                            :
                                            // else use default game setting
                                            static_cast<ScreenTransitionStyle>(game.Play.FadeEffect);

    if (game.Play.FastForward)
    {
        EngineServices::Current().Screen.IsFadedOut |= should_blackout_on_transition(trans_style); // mark as faded
        return;
    }

    int def_speed = 0;
    if (trans_style == kScrTran_Fade)
    {
        def_speed = 5;
    }
    else if (trans_style == kScrTran_Boxout)
    {
        def_speed = 16;
    }

    run_fade_out_effect(trans_style, def_speed);
}

//=============================================================================
//
// Screen script API.
//
//=============================================================================

int Screen_GetScreenWidth()
{
    return Game::Current().Def().GetGameRes().Width;
}

int Screen_GetScreenHeight()
{
    return Game::Current().Def().GetGameRes().Height;
}

bool Screen_GetAutoSizeViewport()
{
    return Game::Current().Viewports.IsAutoRoomViewport();
}

void Screen_SetAutoSizeViewport(bool on)
{
    Game::Current().Viewports.SetAutoRoomViewport(on);
}

ScriptViewport *Screen_GetViewport()
{
    return Game::Current().Viewports.GetScriptViewport(0);
}

int Screen_GetViewportCount()
{
    return Game::Current().Viewports.GetRoomViewportCount();
}

ScriptViewport *Screen_GetAnyViewport(int index)
{
    return Game::Current().Viewports.GetScriptViewport(index);
}

ScriptShaderInstance *Screen_GetShader()
{
    return static_cast<ScriptShaderInstance *>(
        ccGetObjectAddressFromHandle(Game::Current().Play.GetScreenShaderHandle()));
}

void Screen_SetShader(ScriptShaderInstance *shader_inst)
{
    Game &game = Game::Current();
    game.Play.SetScreenShader(shader_inst ? shader_inst->GetID() : ScriptShaderInstance::NullInstanceID,
                              ccReplaceObjectHandle(game.Play.GetScreenShaderHandle(), shader_inst));
}

ScriptUserObject *Screen_ScreenToRoomPoint(int screen_x, int screen_y, bool restrict)
{
    VpPoint vpt = Game::Current().Viewports.ScreenToRoom(screen_x, screen_y, restrict);
    if (vpt.second < 0)
        return nullptr;
    return ScriptStructHelpers::CreatePoint(vpt.first.X, vpt.first.Y);
}

ScriptUserObject *Screen_ScreenToRoomPoint2(int screen_x, int screen_y)
{
    return Screen_ScreenToRoomPoint(screen_x, screen_y, true);
}

ScriptUserObject *Screen_RoomToScreenPoint(int room_x, int room_y)
{
    Point pt = Game::Current().Viewports.RoomToScreen(room_x, room_y);
    return ScriptStructHelpers::CreatePoint(pt.X, pt.Y);
}

void FlipScreen(int direction)
{
    direction = ValidateFlip("FlipScreen", direction);
    Game::Current().Play.ScreenFlip = direction;
}

class ShakeScreenState : public GameLoopState
{
public:
    ShakeScreenState(int severe) : _severe(severe) {}

    // Begin the state, initialize and prepare any resources;
    // returns if the state should continue, or ends instantly
    void Begin() override
    {
        // TODO: support shaking room viewport separately
        // TODO: rely on game speed setting? and/or provide frequency and duration args
        // TODO: unify blocking and non-blocking shake update

        // FIXME: keeping hardcoded 40 shakes with ~50 ms delay between shakes for now,
        // only use this is a factor, and calculate delay and duration params from this.
        int compat_shake_delay = static_cast<int>(50.f / (1000.f / GetGameSpeed()));
        int compat_duration = static_cast<int>(40 * (50.f / (1000.f / GetGameSpeed())));

        _game.Play.ShakeScreenLength = compat_duration;
        _game.Play.ShakeScreenDelay = 2 * compat_shake_delay;
        _game.Play.ShakeScreenAmount = _severe;
        _game.Play.IsMouseCursorShown = false;

        // Optimized variant for software render: create game scene once and shake it
        // TODO: split implementations into two state classes?
        if (!_services.GfxDriver->RequiresFullRedrawEachFrame())
        {
            _services.GfxDriver->ClearDrawLists();
            construct_game_scene();
            _services.GfxDriver->RenderToBackBuffer();
        }
    }
    // End the state, does final actions, releases all resources;
    // should NOT be called if Begin returned FALSE.
    void End() override
    {
        if (!_services.GfxDriver->RequiresFullRedrawEachFrame())
        {
            clear_letterbox_borders();
            render_to_screen();
        }
        _game.Play.IsMouseCursorShown = true;
        _game.Play.ShakeScreenLength = 0;
        _game.Play.ShakeScreenDelay = 0;
        _game.Play.ShakeScreenAmount = 0;
    }
    // Draw the state
    void Draw() override {}
    // Update the state during a game tick;
    // returns whether should continue to run state loop, or stop
    bool Run() override
    {
        // TODO: split implementations into two state classes?
        if (_services.GfxDriver->RequiresFullRedrawEachFrame())
        {
            increment_loop_counter();
            render_graphics();
            update_polled_stuff();
            WaitForNextFrame();
        }
        else
        {
            increment_loop_counter();
            update_shakescreen();
            render_to_screen();
            update_polled_stuff();
            WaitForNextFrame();
        }
        return ++_step < _game.Play.ShakeScreenLength;
    }

private:
    // Held for the life of the state: Run() is the body of a loop
    EngineServices &_services = EngineServices::Current();
    Game &_game = Game::Current();
    int _severe = 0;
    int _step = 0;
};

void ShakeScreen(int severe)
{
    EndSkippingUntilCharStops();

    if (Game::Current().Play.FastForward)
        return;

    // FIXME: we have to sync audio here explicitly, because ShakeScreen
    // does not call any game update function while it works
    sync_audio_playback();

    ShakeScreenState shake(severe);
    shake.Begin();
    while (shake.Run())
        ;
    shake.End();

    sync_audio_playback();
}

void ShakeScreenBackground(int delay, int amount, int length)
{
    Game &game = Game::Current();
    if (delay < 2)
        quit("!ShakeScreenBackground: invalid delay parameter");
    game.Play.ShakeScreenAmount = amount;
    game.Play.ShakeScreenDelay = delay;
    game.Play.ShakeScreenLength = length;
}

void TintScreen(int red, int green, int blue)
{
    Game &game = Game::Current();
    if ((red < 0) || (green < 0) || (blue < 0) || (red > 255) || (green > 255) || (blue > 255))
        quit("!TintScreen: RGB values must be 0-255");

    invalidate_screen();

    if ((red == 0) && (green == 0) && (blue == 0))
    {
        game.Play.ScreenTint = -1;
        return;
    }
    game.Play.ScreenTint = red + (green << 8) + (blue << 16);
}

void FadeOut(int speed)
{
    EndSkippingUntilCharStops();

    if (Game::Current().Play.FastForward)
    {
        EngineServices::Current().Screen.IsFadedOut = true;
        return;
    }

    if (speed <= 0)
        speed = 16;

    // FIXME: we have to sync audio here explicitly, because FadeOut
    // does not call any game update function while it works
    sync_audio_playback();
    run_fade_out_effect(kScrTran_Fade, speed);
    sync_audio_playback();
}

void SetScreenTransition(int new_transition)
{
    if ((new_transition < 0) || (new_transition >= kNumScrTransitions))
        quit("!SetScreenTransition: invalid transition type");

    Game::Current().Play.FadeEffect = new_transition;

    debug_script_log("Screen transition changed");
}

void SetNextScreenTransition(int new_transition)
{
    if ((new_transition < 0) || (new_transition >= kNumScrTransitions))
        quit("!SetNextScreenTransition: invalid transition type");

    Game::Current().Play.NextScreenTransition = new_transition;

    debug_script_log("SetNextScreenTransition engaged");
}

void SetFadeColor(int red, int green, int blue)
{
    Game &game = Game::Current();
    if ((red < 0) || (red > 255) || (green < 0) || (green > 255) || (blue < 0) || (blue > 255))
        quit("!SetFadeColor: Red, Green and Blue must be 0-255");

    game.Play.FadeColorRed = red;
    game.Play.FadeColorGreen = green;
    game.Play.FadeColorBlue = blue;
}

void FadeIn(int speed)
{
    EndSkippingUntilCharStops();

    if (Game::Current().Play.FastForward)
    {
        EngineServices::Current().Screen.IsFadedOut = false;
        return;
    }

    if (speed <= 0)
        speed = 16;

    // Update drawables, prepare them for the transition-in
    // in case this is called after the game state change but before any update was run
    SyncDrawablesState();
    // FIXME: we have to sync audio here explicitly, because FadeIn
    // does not call any game update function while it works
    sync_audio_playback();
    run_fade_in_effect(kScrTran_Fade, speed);
    sync_audio_playback();
}
