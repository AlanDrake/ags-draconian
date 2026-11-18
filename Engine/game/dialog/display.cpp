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
#include "game/dialog/display.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "debug/debug_log.h"
#include "device/sys_events.h"
#include "font/agsfontrenderer.h"
#include "font/fonts.h"
#include "game/dialog/dialog.h"
#include "game/dialog/speech.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_loop_state.h"
#include "game/game_state.h"
#include "game/input/joystick.h"
#include "game/input/touch.h"
#include "game/lib/string.h"
#include "game/render/draw.h"
#include "game/render/overlay.h"
#include "game/render/screen_overlay.h"
#include "game/system.h"
#include "game/translation.h"
#include "game/ui/gui.h"
#include "game/ui/mouse.h"
#include "game/world/character.h"
#include "gfx/blender.h"
#include "gfx/gfx_util.h"
#include "gfx/sprite_cache.h"
#include "gui/guibutton.h"
#include "gui/guimain.h"
#include "main/game_run.h"
#include "media/audio/audio_system.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/engine_services.h"
#include "util/common.h"
#include "util/string_utils.h"
#include "util/timer.h"

using namespace AGS;
using namespace AGS::Common;
using namespace AGS::Common::BitmapHelper;

bool display_check_user_input(int skip);

// Game state of a displayed blocking message
class DisplayMessageState : public GameLoopState
{
public:
    DisplayMessageState(int over_type, int timer, int skip_style)
        : _overType(over_type),
          _timer(timer),
          _skipStyle(skip_style)
    {
    }

    // Begin the state, initialize and prepare any resources
    void Begin() override {}
    // End the state, release all resources
    void End() override
    {
        remove_screen_overlay(_overType);
        invalidate_screen();
    }
    // Draw the state
    void Draw() override { render_graphics(); }
    // Update the state during a game tick
    bool Run() override
    {
        Game &game = Game::Current();
        sys_evt_process_pending();

        update_audio_system_on_game_loop();
        UpdateCursorAndDrawables();

        Draw();

        // Handle player's input, break the loop if requested
        bool do_break = display_check_user_input(_skipStyle);
        if (do_break)
            return false;

        update_polled_stuff();

        if (game.Play.FastForward == 0)
        {
            WaitForNextFrame();
        }

        _timer--;

        // Special behavior when coupled with a blocking voice-over
        if (game.Play.IsSpeechVoiceBlocking)
        {
            // extend life of text if the voice hasn't finished yet
            if (AudioChans::ChannelIsPlaying(SCHAN_SPEECH) && (game.Play.FastForward == 0))
            {
                if (_timer <= 1)
                    _timer = 1;
            }
            // if the voice has finished, and we're not required to wait for text, then remove the speech
            else if (!game.Play.AlwaysWaitForSpeechText)
            {
                _timer = 0;
            }
        }
        // Test for the timed auto-skip
        if ((_timer < 1) && (_skipStyle & SKIP_AUTOTIMER))
        {
            game.Play.SetWaitSkipResult(SKIP_AUTOTIMER);
            game.Play.SetIgnoreInput(game.Play.IgnoreUserInputAfterTextTimeoutMs);
            return false;
        }
        // if skipping cutscene, don't get stuck on No Auto Remove text boxes
        if ((_timer < 1) && (game.Play.FastForward))
            return false;

        return true; // continue running
    }

private:
    int _overType = 0;
    int _timer = 0;
    int _skipStyle = 0;
};


DisplayTextPosition get_textpos_from_scriptcoords(int x, int y, bool for_speech)
{
    int text_pos = kDisplayTextPos_Normal;
    if (for_speech)
    {
        if (x < 0)
            text_pos |= kDisplayTextPos_OvercharX;
        if (y < 0)
            text_pos |= kDisplayTextPos_OvercharY;
    }
    else
    {
        if (x < 0)
            text_pos |= kDisplayTextPos_ScreenCenterX;
        if (y < 0)
            text_pos |= kDisplayTextPos_ScreenCenterY;
    }
    return (DisplayTextPosition)text_pos;
}

std::unique_ptr<Bitmap> create_textual_image(const char *text, const DisplayTextLooks &look, color_t text_color, int &x,
                                             int &y, int &adjusted_x, int &adjusted_y, int width, int font,
                                             const TopBarSettings *topbar)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    //
    // Configure the textual image
    //

    const bool use_speech_textwindow =
        (look.Style == kDisplayTextStyle_TextWindow) && (game.Options[OPT_SPEECHTYPE] >= kSpeechStyle_SierraBackground);
    const bool use_thought_gui = (look.AsThought) && (game.Options[OPT_THOUGHTGUI] > 0);

    int gui_id = -1;
    if (use_speech_textwindow)
        gui_id = game.Play.SpeechTextWindowGui;
    else if (use_thought_gui)
        gui_id = game.Options[OPT_THOUGHTGUI];

    const int screen_padding = 5; // historical limit of text placement from any screen border
    const int padding = get_textwindow_padding(gui_id);
    const int padding_scaled = padding;
    const int padding_doubled_scaled = padding * 2; // padding on both sides of the text

    break_up_text_into_lines(text, Lines, width - 2 * padding, font);
    DisplayVars disp(get_font_linespacing(font), get_text_lines_height(font, Lines.Count()));

    if (topbar)
    {
        // ensure that the window is wide enough to display any top bar text
        int top_bar_width = get_text_width_outlined(topbar->Text.GetCStr(), topbar->Font);
        top_bar_width += (game.Play.TopBarBorderWidth + 2) * 2;
        if (game.TextLayout.LongestLine < top_bar_width)
            game.TextLayout.LongestLine = top_bar_width;
    }

    const Rect &ui_view = game.Viewports.GetUIViewport();
    // Center the text in the middle of the screen
    if ((look.Position & kDisplayTextPos_ScreenCenterY) != 0)
    {
        y = ui_view.GetHeight() / 2 - disp.FullTextHeight / 2 - padding;
    }
    // If ordered to place around the character, then align by the text's bottom and clamp to screen
    else if ((look.Position & kDisplayTextPos_OvercharY) != 0)
    {
        y -= disp.FullTextHeight;
        y = adjust_y_for_guis(y);
        y = Math::Clamp(y, screen_padding, ui_view.GetHeight() - screen_padding - disp.FullTextHeight);
    }
    else
    {
        // NOTE: this is possibly an accidental mistake, but historically
        // this Y pos fixup is also applied for SayAt, which results in
        // text's origin being a left-bottom rather than left-top.
        // Maybe this could be fixed in some future versions...
        if (look.Style == kDisplayTextStyle_Overchar)
        {
            y -= disp.FullTextHeight;
            y = adjust_y_for_guis(y);
            y = std::max(y, screen_padding); // lower if beyond upper screen edge
        }

        // If ordered to clamp to the screen, then do so
        if ((look.Position & kDisplayTextPos_ClampToScreenHeight) != 0)
        {
            y = Math::Clamp(y, screen_padding, ui_view.GetHeight() - screen_padding - disp.FullTextHeight);
        }
    }

    // If longest line is shorter than the requested width,
    // and shrink is allowed, then shrink the text window
    if ((look.AllowShrink != kDisplayTextShrink_None) && (game.TextLayout.LongestLine < width - padding_doubled_scaled))
    {
        // shrink the width of the dialog box to fit the text
        const int old_width = width;
        width = game.TextLayout.LongestLine + padding_doubled_scaled;
        // shift the dialog box right to align it, if necessary
        if ((look.AllowShrink == kDisplayTextShrink_Right) && (x >= 0))
            x += (old_width - width);
    }

    // Center the text in the middle of the screen
    if ((look.Position & kDisplayTextPos_ScreenCenterX) != 0)
    {
        x = ui_view.GetWidth() / 2 - width / 2;
    }
    // If ordered to place around the character, then center-align, and clamp to the screen
    else if ((look.Position & kDisplayTextPos_OvercharX) != 0)
    {
        x -= width / 2;
        x = adjust_x_for_guis(x, y);
        x = Math::Clamp(x, screen_padding, ui_view.GetWidth() - screen_padding - width);
    }
    // Finally, if only ordered to clamp to the screen, then do so
    else if ((look.Position & kDisplayTextPos_ClampToScreenWidth) != 0)
    {
        x = Math::Clamp(x, screen_padding, ui_view.GetWidth() - screen_padding - width);
    }

    //
    // Create the textual image (may also adjust some params in the process)
    //
    std::unique_ptr<Bitmap> text_window_ds;

    // may later change if usingGUI, needed to avoid changing original coordinates
    adjusted_x = x;
    adjusted_y = y;

    // if it's an empty speech line, don't draw anything
    if ((strlen(text) < 1) || (strcmp(text, "  ") == 0) || (width == 0))
    {
        // Both callers make an overlay out of the result, which needs a bitmap;
        // TODO: let the overlay of an empty line have no bitmap
        return std::unique_ptr<Bitmap>(BitmapHelper::CreateTransparentBitmap(2, 2, game_def.GetColorDepth()));
    }

    if (look.Style != kDisplayTextStyle_MessageBox)
    {
        // Textual overlay purposed for character speech
        int text_left = 0, text_top = padding_scaled, area_width = width - padding * 2;
        bool draw_background = false;

        DisplayTextLooks fix_look = look;
        if (use_speech_textwindow)
        {
            draw_background = true;
        }
        else if (use_thought_gui)
        {
            // make it treat it as drawing inside a window now
            fix_look.Style = kDisplayTextStyle_TextWindow;
            draw_background = true;
        }

        if (draw_background)
        {
            text_window_ds = draw_text_window_and_bar(topbar, disp, &text_left, &text_top, &adjusted_x, &adjusted_y,
                                                      &width, nullptr, gui_id);
        }
        else
        {
            const int bmp_width = std::max(2, width);
            const int bmp_height = std::max(2, disp.FullTextHeight + padding_doubled_scaled);
            text_window_ds.reset(
                BitmapHelper::CreateTransparentBitmap(bmp_width, bmp_height, game_def.GetColorDepth()));
        }

        // Assign final text color, either use passed parameter, or TextWindow property
        if (fix_look.Style == kDisplayTextStyle_TextWindow)
        {
            if (!fix_look.PreserveTextColor && (gui_id >= 0) &&
                ((game.Options[OPT_SPEECHTYPE] >= kSpeechStyle_SierraBackground) || (fix_look.AsThought)))
                text_color = text_window_ds->GetCompatibleColor(game.Guis[gui_id].GetFgColor());
            else
                text_color = text_window_ds->GetCompatibleColor(text_color);
        }
        else
        {
            text_color = text_window_ds->GetCompatibleColor(text_color);
        }

        // Print the lines of text
        for (size_t i = 0; i < Lines.Count(); ++i)
        {
            int line_y = text_top + static_cast<int>(i) * disp.Linespacing;
            // if it's inside a text box then don't centre the text
            if (fix_look.Style == kDisplayTextStyle_TextWindow)
            {
                wouttext_aligned(text_window_ds.get(), text_left, line_y, area_width, font, text_color,
                                 Lines[i].GetCStr(), game.Play.TextAlignment);
            }
            else
            {
                wouttext_aligned(text_window_ds.get(), text_left, line_y, width, font, text_color, Lines[i].GetCStr(),
                                 game.Play.SpeechTextAlignment);
            }
        }
    }
    else
    {
        // Textual overlay purposed for the standard message box
        int xoffs, yoffs, area_width = width - padding * 2;
        color_t window_text_color =
            GUI::GetStandardColorForBitmap(15); // standard message box color (may be adjusted inside draw_text_window)
        text_window_ds = draw_text_window_and_bar(topbar, disp, &xoffs, &yoffs, &adjusted_x, &adjusted_y, &width,
                                                  &window_text_color);

        if (!look.PreserveTextColor)
            text_color = window_text_color;

        text_color = text_window_ds->GetCompatibleColor(text_color);

        adjust_y_coordinate_for_text(&yoffs, font);

        for (size_t i = 0; i < Lines.Count(); ++i)
            wouttext_aligned(text_window_ds.get(), xoffs, yoffs + static_cast<int>(i) * disp.Linespacing, area_width,
                             font, text_color, Lines[i].GetCStr(), game.Play.TextAlignment);
    }
    return text_window_ds;
}

// Handles player's input during blocking display() call;
// returns if the display loop should break.
bool display_check_user_input(int skip)
{
    Game &game = Game::Current();
    bool state_handled = false;
    for (InputType type = kInputNone; ags_hasinputevent_ready(type);)
    { // NOTE: must handle them all in case there were engine's hotkeys too
        switch (type)
        {
        case kInputKeyboard:
        {
            KeyInput ki;
            if (!run_service_key_controls(ki) || game.Play.FastForward || state_handled)
                continue; // handled by engine layer, or fast-forwarded, or resolved
            if (check_skip_cutscene_keypress(ki.Key))
            {
                state_handled = true;
            }
            else if ((skip & SKIP_KEYPRESS) != 0 && !game.Play.IsIgnoringInput() && !IsAGSServiceKey(ki.Key))
            {
                // check if it requires a specific keypress
                if ((game.Play.SpeechSkipKey == 0) || (ki.CompatKey == game.Play.SpeechSkipKey))
                {
                    game.Play.SetWaitKeySkip(ki);
                    state_handled = true; // stop display
                }
            }
            break;
        }
        case kInputMouse:
        {
            eAGSMouseButton mbut;
            if (!run_service_mb_controls(mbut) || game.Play.FastForward || state_handled)
                continue; // handled by engine layer, or fast-forwarded, or resolved
            if (check_skip_cutscene_mclick(mbut))
            {
                state_handled = true;
            }
            else if ((skip & SKIP_MOUSECLICK) != 0 && !game.Play.IsIgnoringInput())
            {
                game.Play.SetWaitSkipResult(SKIP_MOUSECLICK, mbut);
                state_handled = true; // stop display
            }
            break;
        }
        case kInputGamepad:
        {
            GamepadInput gbut;
            if (!run_service_gamepad_controls(gbut) || game.Play.FastForward || state_handled)
                continue; // handled by engine layer, or fast-forwarded, or resolved
            eAGSGamepad_Button gbn = gbut.Button;
            if (check_skip_cutscene_gamepad(gbn))
            {
                state_handled = true; // stop display
            }
            else if ((skip & SKIP_GAMEPAD) != 0 && !game.Play.IsIgnoringInput() &&
                     is_default_gamepad_skip_button_pressed(gbn))
            {
                game.Play.SetWaitSkipResult(SKIP_GAMEPAD, gbn);
                state_handled = true; // stop display
            }
            break;
        }
        case kInputTouch:
        {
            TouchInput ti;
            if (!run_service_touch_controls(ti) || game.Play.FastForward || state_handled)
                continue; // handled by engine layer, or fast-forwarded, or resolved
            // TODO: check skip cutscene? we might check if it's "skip by mouse" here
            if ((skip & SKIP_TOUCH) != 0 && (ti.Phase == TouchPhase::Down) && !game.Play.IsIgnoringInput())
            {
                game.Play.SetWaitSkipResult(SKIP_TOUCH);
                state_handled = true; // stop display
            }
            break;
        }
        default: ags_drop_next_inputevent(); break;
        }
    }
    ags_check_mouse_wheel(); // poll always, otherwise it accumulates
    return state_handled;
}

ScreenOverlay *display_main(int x, int y, int width, const char *text, const TopBarSettings *topbar,
                            DisplayTextType disp_type, int over_id, const DisplayTextLooks &look, int font,
                            color_t text_color, int autoplace_at_char, bool roomlayer)
{
    Game &game = Game::Current();
    //
    // Prepare for the message display
    //

    // if it's a normal message box and the game was being skipped,
    // ensure that the screen is up to date before the message box
    // is drawn on top of it
    // TODO: is this really necessary anymore?
    if ((game.Play.SkipUntilCharacterStops >= 0) && (disp_type == kDisplayText_MessageBox))
        render_graphics();

    // TODO: should this really be called regardless of message type?
    // display_main may be called even for custom textual overlays
    EndSkippingUntilCharStops();

    if (topbar)
    {
        // a message with a top bar (DisplayTopBar) blocks like speech, not like a message box
        disp_type = kDisplayText_Speech;
    }

    if ((look.Style == kDisplayTextStyle_PlainText || look.Style == kDisplayTextStyle_Overchar) &&
        (disp_type < kDisplayText_NormalOverlay))
    {
        // Update the GUI disabled state in advance of the adjust_x/y_for_guis calls;
        // this is done to avoid display box moved away from GUIs that will be hidden
        // FIXME: this is a misleading hack, find a way to do this without tweaking
        // game.Play.UserInterfaceDisabledCount.
        game.Play.UserInterfaceDisabledCount++;
        update_gui_disabled_status();
        game.Play.UserInterfaceDisabledCount--;
    }

    // Remove any previous blocking texts if necessary
    if (disp_type < kDisplayText_NormalOverlay)
        remove_screen_overlay(game.Play.TextOverlayID);

    // If fast-forwarding, then skip any blocking message immediately
    if (game.Play.FastForward && (disp_type < kDisplayText_NormalOverlay))
    {
        game.Play.SetWaitSkipResult(SKIP_AUTOTIMER);
        post_display_cleanup();
        return nullptr;
    }

    //
    // Configure and create an overlay object
    //

    switch (disp_type)
    {
    case kDisplayText_MessageBox: over_id = OVER_TEXTMSG; break;
    case kDisplayText_Speech: over_id = OVER_TEXTSPEECH; break;
    case kDisplayText_NormalOverlay:
        // must be either OVER_CUSTOM flag or precreated overlay id
        assert(over_id == OVER_CUSTOM || over_id >= OVER_FIRSTFREE);
        if (over_id != OVER_CUSTOM && OVER_CUSTOM < OVER_FIRSTFREE)
            over_id = OVER_CUSTOM;
        break;
    }

    int adjusted_x, adjusted_y;
    auto text_window_ds =
        create_textual_image(text, look, text_color, x, y, adjusted_x, adjusted_y, width, font, topbar);

    size_t new_over_id =
        add_screen_overlay(roomlayer, x, y, over_id, std::move(text_window_ds), adjusted_x - x, adjusted_y - y);
    auto *over = get_overlay(new_over_id); // FIXME: optimize return value
    over->SetText(text);

    if (autoplace_at_char >= 0)
    {
        over->SetAutoPosition(autoplace_at_char);
        autoposition_overlay(*over);
    }

    // If it's a non-blocking overlay type, then we're done here
    if (disp_type == kDisplayText_NormalOverlay)
    {
        return over;
    }

    //
    // Wait for the blocking text to timeout or until skipped by another command
    //

    if (disp_type == kDisplayText_MessageBox)
    {
        int countdown = GetTextDisplayTime(text);
        int skip_setting = user_to_internal_skip_speech((SkipSpeechStyle)game.Play.SkipDisplay);

        DisplayMessageState disp_state(OVER_TEXTMSG, countdown, skip_setting);
        disp_state.Begin();
        while (disp_state.Run())
            ;
        disp_state.End();
    }
    else
    { /* kDisplayText_Speech */
        // Run full game updates until overlay is removed
        GameLoopUntilNoOverlay();
    }

    //
    // Post-message cleanup
    //
    post_display_cleanup();
    return nullptr;
}

void display_at(int x, int y, int width, const char *text, const TopBarSettings *topbar)
{
    Game &game = Game::Current();
    EndSkippingUntilCharStops();
    // Start voice-over, if requested by the tokens in speech text
    try_auto_play_speech(text, text, game.Play.NarratorSpeech);

    display_main(x, y, width, text, topbar, kDisplayText_MessageBox, 0 /* no overid */,
                 DisplayTextLooks(kDisplayTextStyle_MessageBox, get_textpos_from_scriptcoords(x, y, false),
                                  kDisplayTextShrink_Left),
                 game.Play.NormalFont, 0, -1 /* no autoplace */, false /* screen layer */);

    // Stop any blocking voice-over, if was started by this function
    if (game.Play.IsBlockingVoiceSpeech())
        stop_voice_speech();
}

void post_display_cleanup()
{
    Game &game = Game::Current();
    game.Play.MessageTimeLeft = -1;
    game.Play.IsSpeechInPostState = false;
}

bool try_auto_play_speech(const char *text, const char *&replace_text, int char_id)
{
    int voice_num;
    const char *src = parse_voiceover_token(text, &voice_num);
    if (src == text)
        return false; // no token

    if (voice_num <= 0)
        quit("DisplaySpeech: auto-voice symbol '&' not followed by valid integer");

    replace_text = src; // skip voice tag
    if (play_voice_speech(char_id, voice_num))
    {
        // if Voice Only, then blank out the text
        if (Game::Current().Play.SpeechVoiceMode == kSpeech_VoiceOnly)
            replace_text = "  ";
        return true;
    }
    return false;
}

int GetTextDisplayLength(const char *text)
{
    // Skip voice-over token from the length calculation if required
    if (Game::Current().Play.UnfactorSpeechFromTextLength != 0)
        text = skip_voiceover_token(text);
    return static_cast<int>(strlen(text));
}

// Calculates lipsync frame duration (or duration per character) in game loops.
// NOTE: historical formula was this:
//   the `LoopsPerCharacter` of the game's lip-sync state (`Game::LipSync`) = (((text_len / game.Play.LipSyncSpeed) + 1) * fps) / text_len;
// But because of a precision loss due integer division this resulted in "jumping" values.
// The new formula uses float division, and coefficent found experimentally to make
// results match the old formula in certain key text lengths, for backwards compatibility.
static int CalcLipsyncFrameDuration(int text_len, int fps)
{
    return static_cast<int>((((static_cast<float>(text_len) / Game::Current().Play.LipSyncSpeed) + 0.75f) * fps) /
                            text_len);
}

int GetTextDisplayTime(const char *text, int can_be_relative)
{
    Game &game = Game::Current();
    int text_len = 0;
    auto fps = ::lround(get_game_fps());

    // if it's background speech, make it stay relative to game speed
    if ((can_be_relative == 1) && (game.Play.BackgroundSpeechGameSpeed == 1))
        fps = 40; // NOTE: should be a fixed constant here, not game speed value

    if (game.TextLayout.SourceTextLength >= 0)
    {
        // sync to length of original text, to make sure any animations
        // and music sync up correctly
        text_len = game.TextLayout.SourceTextLength;
        game.TextLayout.SourceTextLength = -1;
    }
    else
    {
        text_len = GetTextDisplayLength(text);
    }

    if (text_len <= 0)
        return 0;

    if (game.Play.TextReadingSpeed + game.Play.TextReadingSpeedModifier <= 0)
        quit("!Text speed is zero; unable to display text. Check your game.text_speed settings.");

    // Store how many game loops per character of text
    game.LipSync.LoopsPerCharacter = CalcLipsyncFrameDuration(text_len, fps);

    int display_time_ms = ((text_len / (game.Play.TextReadingSpeed + game.Play.TextReadingSpeedModifier)) + 1) * 1000;
    if (display_time_ms < game.Play.MinimumTextDisplayTimeMs)
        display_time_ms = game.Play.MinimumTextDisplayTimeMs;

    return (display_time_ms * fps) / 1000;
}

bool ShouldAntiAliasText()
{
    Game &game = Game::Current();
    return (game.Def().GetColorDepth() >= 24) && (game.Options[OPT_ANTIALIASFONTS] != 0);
}

// Draw outline that is calculated from the text font, not derived from an outline font
static void wouttextxy_AutoOutline(Bitmap *ds, size_t font, int32_t color, BlendMode blend_mode, const char *text,
                                   int &x, int &y)
{
    const FontDef &finfo = get_fontinfo(font);
    int const thickness = finfo.AutoOutlineThickness;
    auto const style = finfo.AutoOutlineStyle;
    if (thickness <= 0)
        return;

    // We use 32-bit stencils in any case when alpha-blending is required
    // because blending works correctly if there's an actual color
    // on the destination bitmap (and our intermediate bitmaps are transparent).
    int const ds_cd = ds->GetColorDepth();
    bool const alpha_blend =
        (ds_cd == 32) && !is_bitmap_font(font) &&
        ((Game::Current().Options[OPT_ANTIALIASFONTS] != 0) || (geta32(color) < 255) || (blend_mode != kBlend_Normal));
    int const stencil_cd = alpha_blend ? 32 : ds_cd;

    const int t_width = get_text_width(text, font);
    // Horizontal extent lets us know if any glyphs have negative horizontal offset
    const auto t_extent_hor = get_font_surface_hextent(font);
    const auto t_extent_ver = get_font_surface_vextent(font);
    const int t_height = t_extent_ver.second - t_extent_ver.first + 1;
    if (t_width == 0 || t_height == 0)
        return;
    // Prepare stencils
    const int t_xoff = (t_extent_hor.first < 0 ? t_extent_hor.first : 0);
    const int t_yoff = t_extent_ver.first;
    Bitmap *text_stencil, *outline_stencil;
    alloc_font_outline_buffers(font, &text_stencil, &outline_stencil, t_width + (-t_xoff) * 2, t_height, stencil_cd);
    text_stencil->ClearTransparent();
    outline_stencil->ClearTransparent();
    // Ready text stencil
    // Note we are drawing with x off, in case some glyphs have negative offsets
    // and appear further to the left (we create stencil with extra space in that case);
    // and y off, in case some font's glyphs exceed font's ascender
    // NOTE: t_xoff here will only fix the outline, but this won't resolve e.g. parts
    // of leftmost glyph positioned outside of a gui control or an overlay.
    // Render the outline stencil using the font renderer's solid-color mode.
    wouttextxy_stencil(text_stencil, -t_xoff, -t_yoff, font, color, blend_mode, text);
    // Anti-aliased TTFs require to be alpha-blended, not blit,
    // or the alpha values will be plain copied and final image will be broken.
    void (Bitmap::*pfn_drawstencil)(const Bitmap *src, int dst_x, int dst_y);
    if (alpha_blend)
    { // NOTE: we must set out blender AFTER wouttextxy, or it will be overidden
        SetBlender(blend_mode, 0xFF);
        pfn_drawstencil = &Bitmap::TransBlendBlt;
    }
    else
    {
        pfn_drawstencil = &Bitmap::MaskedBlit;
    }

    // move start of text so that the outline doesn't drop off the bitmap;
    // move by glyph offset in case the stencil was drawn with offset
    x += thickness + t_xoff;
    int const outline_y = y + t_yoff;
    y += thickness;

    // What we do here: first we paint text onto outline_stencil offsetting vertically;
    // then we paint resulting outline_stencil onto final dest offsetting horizontally.
    int largest_y_diff_reached_so_far = -1;
    for (int x_diff = thickness; x_diff >= 0; x_diff--)
    {
        // Integer arithmetics: In the following, we use terms k*(k + 1) to account for rounding.
        //     (k + 0.5)^2 == k*k + 2*k*0.5 + 0.5^2 == k*k + k + 0.25 ==approx. k*(k + 1)
        int y_term_limit = thickness * (thickness + 1);
        if (FontDef::kRounded == style)
            y_term_limit -= x_diff * x_diff;

        // extend the outline stencil to the top and bottom
        for (int y_diff = largest_y_diff_reached_so_far + 1; y_diff <= thickness && y_diff * y_diff <= y_term_limit;
             y_diff++)
        {
            (outline_stencil->*pfn_drawstencil)(text_stencil, 0, thickness - y_diff);
            if (y_diff > 0)
                (outline_stencil->*pfn_drawstencil)(text_stencil, 0, thickness + y_diff);
            largest_y_diff_reached_so_far = y_diff;
        }

        // stamp the outline stencil to the left and right of the text
        (ds->*pfn_drawstencil)(outline_stencil, x - x_diff, outline_y);
        if (x_diff > 0)
            (ds->*pfn_drawstencil)(outline_stencil, x + x_diff, outline_y);
    }

    x -= t_xoff; // remove glyph offset from the final text position (keep std text pos)
}

// Draw an outline if requested, then draw the text on top
void wouttext_outline(Bitmap *ds, int x, int y, int font, color_t text_color, color_t outline_color,
                      BlendMode blend_mode, const char *text)
{
    size_t const text_font = static_cast<size_t>(font);
    // Draw outline (a backdrop) if requested
    int const outline_font = get_font_outline(font);
    if (outline_font >= 0)
        wouttextxy(ds, x, y, static_cast<size_t>(outline_font), outline_color, blend_mode, text);
    else if (outline_font == FONT_OUTLINE_AUTO)
        wouttextxy_AutoOutline(ds, text_font, outline_color, blend_mode, text, x, y);
    else
        ; // no outline

    // FIXME: there's a problem with auto-outlining while using translucent text color:
    // because auto-outlining is implemented by drawing same text with another color,
    // and then drawing actual text on top, the translucent text will appear not above
    // background, but above *outline*, which results in combining text + outline alphas.
    // For a correct *automatic* behavior, we'd have to somehow clear the outline pixels
    // right below the text pixels, or use blender variants that discard dest alpha.

    // Draw text on top
    wouttextxy(ds, x, y, text_font, text_color, blend_mode, text);
}

void wouttext_outline(Common::Bitmap *ds, int x, int y, int font, color_t text_color, const char *text)
{
    const color_t outline_color = ds->GetCompatibleColor(Game::Current().Play.TextShadowColor);
    wouttext_outline(ds, x, y, font, text_color, outline_color, kBlend_Normal, text);
}

void wouttext_outline(Bitmap *ds, int x, int y, int font, color_t text_color, BlendMode blend_mode, const char *text)
{
    const color_t outline_color = ds->GetCompatibleColor(Game::Current().Play.TextShadowColor);
    wouttext_outline(ds, x, y, font, text_color, outline_color, blend_mode, text);
}

void wouttext_aligned(Bitmap *ds, int x, int y, int area_width, int font, color_t text_color, color_t outline_color,
                      const char *text, HorAlignment align)
{
    if (align & kMAlignHCenter)
        x = x + (area_width / 2) - (get_text_width_outlined(text, font) / 2);
    else if (align & kMAlignRight)
        x = x + (area_width - get_text_width_outlined(text, font));

    wouttext_outline(ds, x, y, font, text_color, outline_color, kBlend_Normal, text);
}

void wouttext_aligned(Bitmap *ds, int x, int y, int area_width, int font, color_t text_color, const char *text,
                      HorAlignment align)
{
    int const outline_color = ds->GetCompatibleColor(Game::Current().Play.TextShadowColor);
    wouttext_aligned(ds, x, y, area_width, font, text_color, outline_color, text, align);
}

void do_corner(Bitmap *ds, int sprite_id, int x, int y, int off_x, int off_y)
{
    Game &game = Game::Current();
    if (sprite_id < 0)
        return;
    if (!EngineServices::Current().Sprites.DoesSpriteExist(sprite_id))
    {
        sprite_id = 0;
    }

    x = x + off_x * game.SpriteInfos[sprite_id].Width;
    y = y + off_y * game.SpriteInfos[sprite_id].Height;
    draw_gui_sprite(ds, sprite_id, x, y);
}

int get_but_pic(GUIMain *gui, GUITextWindowBorder border)
{
    int btn_id = gui->GetControlID(border);
    return btn_id >= 0 ? Game::Current().GuiButtons[btn_id].GetNormalImage() : 0;
}

void draw_button_background(Bitmap *ds, int x1, int y1, int x2, int y2, GUIMain *gui)
{
    Game &game = Game::Current();
    if (gui == nullptr)
    {
        // Standard window
        color_t draw_color = GUI::GetStandardColorForBitmap(15);
        ds->FillRect(Rect(x1, y1, x2, y2), draw_color);
        draw_color = GUI::GetStandardColorForBitmap(16);
        ds->DrawRect(Rect(x1, y1, x2, y2), draw_color);
    }
    else
    {
        // Custom text window
        if (gui->GetBgColor() != 0)
            ds->FillRect(Rect(x1, y1, x2, y2), MakeColor(gui->GetBgColor()));

        const int left_right_width = game.SpriteInfos[get_but_pic(gui, kTW_Left)].Width;
        const int top_bottom_height = game.SpriteInfos[get_but_pic(gui, kTW_Top)].Height;
        // GUI middle space
        if (gui->GetBgImage() > 0)
        {
            // offset the background image and clip it so that it is drawn
            // such that the border graphics can have a transparent outside
            // edge
            int bg_x = x1 - left_right_width / 2;
            int bg_y = y1 - top_bottom_height / 2;
            ds->SetClip(Rect(bg_x, bg_y, x2 + left_right_width / 2, y2 + top_bottom_height / 2));
            int bg_end_x = x2;
            int bg_end_y = y2;
            int bg_start_y = bg_y;
            while (bg_x <= bg_end_x)
            {
                bg_y = bg_start_y;
                while (bg_y <= bg_end_y)
                {
                    draw_gui_sprite(ds, gui->GetBgImage(), bg_x, bg_y);
                    bg_y += game.SpriteInfos[gui->GetBgImage()].Height;
                }
                bg_x += game.SpriteInfos[gui->GetBgImage()].Width;
            }
            // return to normal clipping rectangle
            ds->ResetClip();
        }
        // Vertical borders
        ds->SetClip(Rect(x1 - left_right_width, y1, x2 + 1 + left_right_width, y2));
        for (int border_y = y1; border_y <= y2; border_y += game.SpriteInfos[get_but_pic(gui, kTW_Left)].Height)
        {
            do_corner(ds, get_but_pic(gui, kTW_Left), x1, border_y, -1, 0);     // left side
            do_corner(ds, get_but_pic(gui, kTW_Right), x2 + 1, border_y, 0, 0); // right side
        }
        // Horizontal borders
        ds->SetClip(Rect(x1, y1 - top_bottom_height, x2, y2 + 1 + top_bottom_height));
        for (int border_x = x1; border_x <= x2; border_x += game.SpriteInfos[get_but_pic(gui, kTW_Top)].Width)
        {
            do_corner(ds, get_but_pic(gui, kTW_Top), border_x, y1, 0, -1);       // top side
            do_corner(ds, get_but_pic(gui, kTW_Bottom), border_x, y2 + 1, 0, 0); // bottom side
        }
        ds->ResetClip();
        // Four corners
        do_corner(ds, get_but_pic(gui, kTW_TopLeft), x1, y1, -1, -1);
        do_corner(ds, get_but_pic(gui, kTW_BottomLeft), x1, y2 + 1, -1, 0);
        do_corner(ds, get_but_pic(gui, kTW_TopRight), x2 + 1, y1, 0, -1);
        do_corner(ds, get_but_pic(gui, kTW_BottomRight), x2 + 1, y2 + 1, 0, 0);
    }
}

int get_textwindow_border_width(int gui_id)
{
    Game &game = Game::Current();
    if (gui_id < 0)
        return 0;

    if (!game.Guis[gui_id].IsTextWindow())
    {
        debug_script_warn("GUI %d is set as text window but is not actually a text window GUI", gui_id);
        return 0;
    }

    int border_width = game.SpriteInfos[get_but_pic(&game.Guis[gui_id], kTW_Left)].Width +
                       game.SpriteInfos[get_but_pic(&game.Guis[gui_id], kTW_Right)].Width;

    return border_width;
}

int get_textwindow_top_border_height(int gui_id)
{
    Game &game = Game::Current();
    if (gui_id < 0)
        return 0;

    if (!game.Guis[gui_id].IsTextWindow())
    {
        debug_script_warn("GUI %d is set as text window but is not actually a text window GUI", gui_id);
        return 0;
    }

    return game.SpriteInfos[get_but_pic(&game.Guis[gui_id], kTW_Top)].Height;
}

int get_textwindow_padding(int gui_id)
{
    Game &game = Game::Current();
    int result;

    if (gui_id < 0)
        gui_id = game.Options[OPT_TWCUSTOM];
    if (gui_id > 0 && gui_id < game.Def().GuiCount)
        result = game.Guis[gui_id].GetPadding();
    else
        result = TEXTWINDOW_PADDING_DEFAULT;

    return result;
}

std::unique_ptr<Bitmap> draw_text_window(int *text_x, int *text_y, int *x, int *y, int *width, color_t *set_text_color,
                                         int override_height, int gui_id, const DisplayVars &disp)
{
    Game &game = Game::Current();
    const GameDef &game_def = game.Def();
    std::unique_ptr<Bitmap> text_window;

    if (gui_id < 0)
        gui_id = game.Options[OPT_TWCUSTOM];

    // Assertions
    if (gui_id > 0)
    {
        if (gui_id >= game_def.GuiCount)
        {
            debug_script_warn("Invalid GUI %d specified as text window (valid range: 1..%d)", gui_id,
                              game_def.GuiCount);
            gui_id = 0;
        }
        else if (!game.Guis[gui_id].IsTextWindow())
        {
            debug_script_warn("GUI %d is set as text window but is not actually a text window GUI", gui_id);
            gui_id = 0;
        }
    }

    if (override_height == 0)
        override_height = disp.FullTextHeight;
    const int padding = get_textwindow_padding(gui_id);

    if (gui_id <= 0)
    {
        const int padding_doubled_scaled = padding * 2;
        text_window.reset(BitmapHelper::CreateTransparentBitmap(width[0], override_height + padding_doubled_scaled,
                                                                game_def.GetColorDepth()));
        Bitmap *ds = text_window.get();
        draw_button_background(ds, 0, 0, ds->GetWidth() - 1, ds->GetHeight() - 1, nullptr);
        if (set_text_color)
            *set_text_color = GUI::GetStandardColor(16);
        text_x[0] = 3;
        text_y[0] = 3;
    }
    else
    {
        int corner_sprite = get_but_pic(&game.Guis[gui_id], kTW_TopLeft);

        width[0] += get_textwindow_border_width(gui_id);
        x[0] -= game.SpriteInfos[corner_sprite].Width;
        y[0] -= game.SpriteInfos[corner_sprite].Height;

        text_window.reset(BitmapHelper::CreateTransparentBitmap(
            width[0], override_height + (padding * 2) + game.SpriteInfos[corner_sprite].Height * 2,
            game_def.GetColorDepth()));
        Bitmap *ds = text_window.get();
        int xoffs = game.SpriteInfos[corner_sprite].Width, yoffs = game.SpriteInfos[corner_sprite].Height;
        draw_button_background(ds, xoffs, yoffs, (ds->GetWidth() - xoffs) - 1, (ds->GetHeight() - yoffs) - 1,
                               &game.Guis[gui_id]);
        if (set_text_color)
            *set_text_color = game.Guis[gui_id].GetFgColor();
        text_x[0] = xoffs + padding;
        text_y[0] = yoffs + padding;
    }
    return text_window;
}

std::unique_ptr<Bitmap> draw_text_window_and_bar(const TopBarSettings *topbar, const DisplayVars &disp, int *text_x,
                                                 int *text_y, int *x, int *y, int *width, color_t *set_text_color,
                                                 int gui_id)
{
    Game &game = Game::Current();
    std::unique_ptr<Bitmap> text_window_bmp =
        draw_text_window(text_x, text_y, x, y, width, set_text_color, 0 /*use disp*/, gui_id, disp);

    if (topbar)
    {
        // top bar on the dialog window with character's name
        // create an enlarged window, then free the old one
        Bitmap *ds = text_window_bmp.get();
        std::unique_ptr<Bitmap> text_window_top(
            BitmapHelper::CreateBitmap(ds->GetWidth(), ds->GetHeight() + topbar->Height, game.Def().GetColorDepth()));
        text_window_top->Blit(ds, 0, 0, 0, topbar->Height, ds->GetWidth(), ds->GetHeight());
        text_window_bmp = std::move(text_window_top);
        ds = text_window_bmp.get();

        // draw the top bar
        color_t draw_color = ds->GetCompatibleColor(game.Play.TopBarBackColor);
        ds->FillRect(Rect(0, 0, ds->GetWidth() - 1, topbar->Height - 1), draw_color);
        if (game.Play.TopBarBackColor != game.Play.TopBarBorderColor)
        {
            // draw the border
            draw_color = ds->GetCompatibleColor(game.Play.TopBarBorderColor);
            for (int j = 0; j < game.Play.TopBarBorderWidth; j++)
                ds->DrawRect(Rect(j, j, ds->GetWidth() - (j + 1), topbar->Height - (j + 1)), draw_color);
        }

        // draw the text
        int bar_text_x = (ds->GetWidth() / 2) - get_text_width_outlined(topbar->Text.GetCStr(), topbar->Font) / 2;
        color_t text_color = ds->GetCompatibleColor(game.Play.TopBarTextColor);
        wouttext_outline(ds, bar_text_x, game.Play.TopBarBorderWidth + 1, topbar->Font, text_color,
                         topbar->Text.GetCStr());

        // adjust the text Y position
        text_y[0] += topbar->Height;
    }

    return text_window_bmp;
}

void DisplayAtYImpl(int ypos, const char *text, const TopBarSettings *topbar, bool as_speech);

void Display(AGS_FORMAT_STRING_ARG const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    String text = String::FromFormatV(get_translation(format), ap);
    va_end(ap);
    DisplayAtY(-1, text.GetCStr());
}

void DisplaySimple(const char *text)
{
    DisplayAtY(-1, text);
}

void DisplayMB(const char *text)
{
    DisplayAtYImpl(-1, text, nullptr, false);
}

void DisplayTopBar(int ypos, int text_color, int back_color, const char *title, const char *text)
{
    Game &game = Game::Current();
    if (ypos > 0)
        game.Play.TopBarY = ypos;
    if (text_color > 0)
        game.Play.TopBarTextColor = text_color;
    if (back_color > 0)
        game.Play.TopBarBackColor = back_color;

    int font;
    // the font set by the game (game.Play.TopBarFont), or the normal one
    if (game.Play.TopBarFont >= 0)
        font = game.Play.TopBarFont;
    else
        font = game.Play.NormalFont;
    int height = get_font_height_outlined(font) + game.Play.TopBarBorderWidth * 2 + 1;

    // get_translation sets Game::TextLayout.SourceTextLength, which GetTextDisplayTime below reads for the text: keep the text's.
    // FIXME: refactor Game::TextLayout.SourceTextLength and get rid of this hack (see display.h)
    const int text_source_length = game.TextLayout.SourceTextLength;
    const TopBarSettings topbar(get_translation(title), font, height);
    game.TextLayout.SourceTextLength = text_source_length;

    // DisplaySpeech normally sets this up, but since we're not going via it...
    if (game.Play.SpeechSkipStyle & SKIP_AUTOTIMER)
        game.Play.MessageTimeLeft = GetTextDisplayTime(text);

    DisplayAtYImpl(game.Play.TopBarY, text, &topbar, game.Options[OPT_ALWAYSSPCH] != 0);
}

void DisplayAt(int x, int y, int width, const char *text)
{
    Game &game = Game::Current();
    if (EngineServices::Current().Screen.IsFadedOut)
        debug_script_warn("Blocking Display call during fade-out.");

    if (width < 1)
        width = game.Viewports.GetUIViewport().GetWidth() / 2;
    if (x < 0)
        x = game.Viewports.GetUIViewport().GetWidth() / 2 - width / 2;
    display_at(x, y, width, text, nullptr);
}

// Shows the text at the vertical position ypos (-1: automatic) as a message box, or as speech of the player
// character if as_speech is set; topbar is an optional top bar of the message box (ignored for speech).
// Translates the text.
void DisplayAtYImpl(int ypos, const char *text, const TopBarSettings *topbar, bool as_speech)
{
    Game &game = Game::Current();
    const Rect &ui_view = game.Viewports.GetUIViewport();
    if ((ypos < -1) || (ypos >= ui_view.GetHeight()))
        quitprintf("!DisplayAtY: invalid Y co-ordinate supplied (used: %d; valid: 0..%d)", ypos, ui_view.GetHeight());
    if (EngineServices::Current().Screen.IsFadedOut)
        debug_script_warn("Blocking Display call during fade-out.");

    // Display("") ... a bit of a stupid thing to do, so ignore it
    if (text[0] == 0)
        return;

    if (as_speech)
    {
        // Message displayed as speech, using current speech style
        DisplaySpeechAt(-1, ypos, -1, game.PlayerCharacterID, text);
    }
    else
    {
        // Normal "Display" in text box
        display_at(-1, ypos, ui_view.GetWidth() / 2 + ui_view.GetWidth() / 4, get_translation(text), topbar);
    }
}

void DisplayAtY(int ypos, const char *text)
{
    DisplayAtYImpl(ypos, text, nullptr, Game::Current().Options[OPT_ALWAYSSPCH] != 0);
}

void DisplaySpeechAt(int x, int y, int width, int char_id, const char *text)
{
    display_speech(get_translation(text), char_id, x, y, width, true /*not auto-pos*/, false /* not thought */);
}

// [DEPRECATED] left only for use in Display, replace/merge with modern function
static int CreateTextOverlay(int x, int y, int width, int font, int text_color, const char *text, int over_type,
                             DisplayTextStyle style, int speech_for_char)
{
    // allow DisplaySpeechBackground to be shrunk
    DisplayTextShrink allow_shrink = (speech_for_char >= 0) ? kDisplayTextShrink_Left : kDisplayTextShrink_None;
    auto *over = Overlay_CreateTextCore(false, x, y, width, font, text_color, text, over_type, style, allow_shrink,
                                        speech_for_char);
    return over ? over->GetID() : 0;
}

// [DEPRECATED] but still used by Character_SayBackground, might merge since there are no other instances
int DisplaySpeechBackground(int char_id, const char *text)
{
    Game &game = Game::Current();
    // remove any previous background speech for this character
    // TODO: have a map character -> bg speech over?
    const auto &overs = get_overlays();
    for (size_t i = 0; i < overs.size(); ++i)
    {
        if (overs[i].GetCharacterRef() == char_id)
        {
            remove_screen_overlay(i);
            break;
        }
    }

    int over_id = CreateTextOverlay(0, 0, game.Viewports.GetUIViewport().GetWidth() / 2, game.Play.SpeechFont,
                                    game.Characters[char_id].SpeechColor, get_translation(text), OVER_CUSTOM,
                                    kDisplayTextStyle_Overchar, char_id);

    auto *over = get_overlay(over_id);
    over->SetAsSpeech(char_id, GetTextDisplayTime(text, 1));
    return over_id;
}
