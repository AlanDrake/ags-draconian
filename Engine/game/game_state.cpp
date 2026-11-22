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
#include "game/game_state.h"

#include <algorithm>

#include "debug/debug_log.h"
#include "game/customproperties.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_version.h"
#include "game/script.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "gfx/gfx_def.h"
#include "media/audio/audio_system.h"
#include "platform/base/engine_services.h"
#include "util/field_table.h"
#include "util/string_utils.h"
#include "util/timer.h"

using namespace AGS::Common;
using namespace AGS::Engine;

const std::array<const char *, kNum_RBS> kRBSwitchNames = {{
    "dummy",                     // kRBS_Dummy
    "smooth_walk",               // kRBO_SmoothWalkTransition
    "gui_text_direction",        // kRBO_ApplyGUITextDirection
    "dialog_opt_text_alignment", // kRBO_ApplyDialogOptionTextAlignment
    "no_textprop_autotranslate", // kRBO_NoTextPropertyAutoTranslate
}};

// The operations of a location reference, for the rows of GameState that hold one. They are here, not beside the
// struct in game_state.h, so that the header does not include field_table.h: only this file's table names the type.
namespace AGS
{
namespace Common
{

// Stored as a list of two integers, the location's type and the object's index
template <>
struct FieldValue<SceneLocationRef>
{
    static bool Equal(const SceneLocationRef &a, const SceneLocationRef &b) { return a == b; }
    static String Print(const SceneLocationRef &value)
    {
        return String::FromFormat("(%d, %d)", value.LocationType, value.ObjectIndex);
    }
    static void Alter(SceneLocationRef &value)
    {
        value.LocationType++;
        value.ObjectIndex++;
    }
    static ValueShape Shape(RecordSchema &) { return ValueShape::ListOf(ValueShape::Of(FieldKind::Int)); }
    static void Write(const SceneLocationRef &value, RecordOutput &out)
    {
        out.WriteCount(2);
        out.WriteInt(value.LocationType);
        out.WriteInt(value.ObjectIndex);
    }
    static void Read(SceneLocationRef &value, RecordInput &in, const ValueShape &saved)
    {
        if (!in.ReadItemCount(saved, 2))
            return;
        FieldValue<int>::Read(value.LocationType, in, saved.Parts[0]);
        FieldValue<int>::Read(value.ObjectIndex, in, saved.Parts[0]);
    }
};

// The timers print, compare and are stored as their map of running timers does; Alter starts one that is not running.
// A read puts the saved timers back through Restore, which skips what Start would refuse.
template <>
struct FieldValue<ScriptTimerSet>
{
    using Map = std::unordered_map<int32_t, int32_t>;
    static bool Equal(const ScriptTimerSet &a, const ScriptTimerSet &b)
    {
        return FieldValue<Map>::Equal(a.Running(), b.Running());
    }
    static String Print(const ScriptTimerSet &value) { return FieldValue<Map>::Print(value.Running()); }
    static void Alter(ScriptTimerSet &value)
    {
        int timer_id = 0;
        while (value.GetPos(timer_id) != 0)
            timer_id++;
        value.Start(timer_id, 1);
    }
    static ValueShape Shape(RecordSchema &schema) { return FieldValue<Map>::Shape(schema); }
    static void Write(const ScriptTimerSet &value, RecordOutput &out) { FieldValue<Map>::Write(value.Running(), out); }
    static void Read(ScriptTimerSet &value, RecordInput &in, const ValueShape &saved)
    {
        Map timers;
        FieldValue<Map>::Read(timers, in, saved);
        if (!in.Ok())
            return;
        value.Clear();
        for (const auto &timer : timers)
            value.Restore(timer.first, timer.second);
    }
};

} // namespace Common
} // namespace AGS

namespace
{

// Saved: in the "Game State" block (savegame_blocks.cpp) unless the row names another one.
// Transient: set and cleared as the game runs; a restored game has the initializer, or what the game's start or the
// restore gives it, which the row says.
constexpr FieldRow<GameState> kGameStateFields[] = {
    Field<&GameState::UsedMode>("UsedMode"),
    Field<&GameState::UserInterfaceDisabledCount>("UserInterfaceDisabledCount"),
    Field<&GameState::GlobalScriptTimer>("GlobalScriptTimer"),
    Field<&GameState::DebugMode>("DebugMode"),
    Field<&GameState::MessageTimeLeft>("MessageTimeLeft"),
    Field<&GameState::UsedInventory>("UsedInventory"),
    Field<&GameState::TextReadingSpeed>("TextReadingSpeed"),
    Field<&GameState::GlobalSpeechAnimationDelay>("GlobalSpeechAnimationDelay"),
    Field<&GameState::InventoryItemWidth>("InventoryItemWidth"),
    Field<&GameState::InventoryItemHeight>("InventoryItemHeight"),
    Field<&GameState::TextShadowColor>("TextShadowColor"),
    Field<&GameState::SwapPortraitSide>("SwapPortraitSide"),
    Field<&GameState::SpeechTextWindowGui>("SpeechTextWindowGui"),
    Field<&GameState::FollowingRoomDelay>("FollowingRoomDelay"),
    Field<&GameState::SkipDisplay>("SkipDisplay"),
    Field<&GameState::NoMultiLoopRepeat>("NoMultiLoopRepeat"),
    Field<&GameState::InventoryActivated>("InventoryActivated"),
    Field<&GameState::NoTextBackgroundWhenVoice>("NoTextBackgroundWhenVoice"),
    Field<&GameState::MaxDialogOptionWidth>("MaxDialogOptionWidth"),
    Field<&GameState::NoHighColorFadeIn>("NoHighColorFadeIn"),
    Field<&GameState::BackgroundSpeechGameSpeed>("BackgroundSpeechGameSpeed"),
    Field<&GameState::KeepBackgroundSpeechOnDisplay>("KeepBackgroundSpeechOnDisplay"),
    Field<&GameState::UnfactorSpeechFromTextLength>("UnfactorSpeechFromTextLength"),
    Field<&GameState::SpeechMusicDrop>("SpeechMusicDrop"),
    Field<&GameState::RunningCutsceneSkipStyle>("RunningCutsceneSkipStyle"),
    Field<&GameState::FastForward>("FastForward"),
    Field<&GameState::GameSpeedModifier>("GameSpeedModifier"),
    Field<&GameState::PreviousGameData>("PreviousGameData"),
    Field<&GameState::ReplayHotkeyUnused>("ReplayHotkeyUnused"),
    Field<&GameState::DialogOptionsPaddingX>("DialogOptionsPaddingX"),
    Field<&GameState::DialogOptionsPaddingY>("DialogOptionsPaddingY"),
    Field<&GameState::NarratorSpeech>("NarratorSpeech"),
    Field<&GameState::LipSyncSpeed>("LipSyncSpeed"),
    Field<&GameState::SpeechAnimationStopTimeMargin>("SpeechAnimationStopTimeMargin"),
    Field<&GameState::DisableAntialiasing>("DisableAntialiasing"),
    Field<&GameState::TextReadingSpeedModifier>("TextReadingSpeedModifier"),
    Field<&GameState::TextAlignment>("TextAlignment"),
    Field<&GameState::SpeechBubbleWidth>("SpeechBubbleWidth"),
    Field<&GameState::MinDialogOptionWidth>("MinDialogOptionWidth"),
    Field<&GameState::DisableDialogParser>("DisableDialogParser"),
    Field<&GameState::TopBarBackColor>("TopBarBackColor"),
    Field<&GameState::TopBarTextColor>("TopBarTextColor"),
    Field<&GameState::TopBarBorderColor>("TopBarBorderColor"),
    Field<&GameState::TopBarBorderWidth>("TopBarBorderWidth"),
    Field<&GameState::TopBarY>("TopBarY"),
    Field<&GameState::ScreenshotWidth>("ScreenshotWidth"),
    Field<&GameState::ScreenshotHeight>("ScreenshotHeight"),
    Field<&GameState::TopBarFont>("TopBarFont"),
    Field<&GameState::SpeechTextAlignment>("SpeechTextAlignment"),
    Field<&GameState::AutoUseWalkToPoints>("AutoUseWalkToPoints"),
    Field<&GameState::GreyOutInventory>("GreyOutInventory"),
    Field<&GameState::SpeechSkipKey>("SpeechSkipKey"),
    Field<&GameState::AbortKey>("AbortKey"),
    Field<&GameState::FadeColorRed>("FadeColorRed"),
    Field<&GameState::FadeColorGreen>("FadeColorGreen"),
    Field<&GameState::FadeColorBlue>("FadeColorBlue"),
    Field<&GameState::ShowSingleDialogOption>("ShowSingleDialogOption"),
    Field<&GameState::KeepScreenDuringInstantTransition>("KeepScreenDuringInstantTransition"),
    Field<&GameState::ReadDialogOptionColor>("ReadDialogOptionColor"),
    // during a "dialog_request" callback only, which run_dialog_request reads right after the callback
    Field<&GameState::DialogRequestResult>("DialogRequestResult", FieldRole::Transient),
    Field<&GameState::IsSpeechCustomPortraitPlacement>("IsSpeechCustomPortraitPlacement"),
    Field<&GameState::SpeechPortraitOffsetX>("SpeechPortraitOffsetX"),
    Field<&GameState::SpeechPortraitY>("SpeechPortraitY"),
    Field<&GameState::SpeechDisplayPostTimeMs>("SpeechDisplayPostTimeMs"),
    Field<&GameState::DialogOptionsHighlightColor>("DialogOptionsHighlightColor"),
    // the player's region, whose "walks onto" event runs when it changes (the restore's room load keeps the saved one)
    Field<&GameState::PlayerRegionID>("PlayerRegionID"),
    Field<&GameState::CheckInteractionOnly>("CheckInteractionOnly"),
    Field<&GameState::BgAnimWait>("BgAnimWait"),
    Field<&GameState::WaitCounter>("WaitCounter"),
    // how the last blocking wait ended (SetWaitSkipResult; Game.BlockingWaitSkipped), set to 0 at the start of every wait
    Field<&GameState::WaitSkippedBy>("WaitSkippedBy"),
    Field<&GameState::WaitSkippedByData>("WaitSkippedByData"),
    Field<&GameState::MouseBounds>("MouseBounds"),
    Field<&GameState::FadeEffect>("FadeEffect"),
    Field<&GameState::AudioMasterVolume>("AudioMasterVolume"),
    Field<&GameState::ScreenFlip>("ScreenFlip"),
    Field<&GameState::SpeechVoiceMode>("SpeechVoiceMode"),
    Field<&GameState::SpeechSkipStyle>("SpeechSkipStyle"),
    Field<&GameState::AlwaysWaitForSpeechText>("AlwaysWaitForSpeechText"),
    Field<&GameState::SpeechOverlayZOrder>("SpeechOverlayZOrder"),
    Field<&GameState::SpeechVolume>("SpeechVolume"),
    Field<&GameState::NormalFont>("NormalFont"),
    Field<&GameState::SpeechFont>("SpeechFont"),
    // the height of font 0 as loaded when the game starts (StartGameValues)
    Field<&GameState::StandardGuiTextHeight>("StandardGuiTextHeight", FieldRole::Derived),
    Field<&GameState::WaitSkipType>("WaitSkipType"),
    Field<&GameState::SwapPortraitLastCharacter>("SwapPortraitLastCharacter"),
    // the speech portrait's side: the character that spoke before the last one (_displayspeech), saved with the last
    // one; a room change sets both to -1 (unload_old_room)
    Field<&GameState::SwapPortraitLastLastCharacter>("SwapPortraitLastLastCharacter"),
    Field<&GameState::ConversationDepth>("ConversationDepth"),
    Field<&GameState::ScreenTint>("ScreenTint"),
    Field<&GameState::ParsedWords>("ParsedWords"),
    Field<&GameState::BadParsedWord>("BadParsedWord"),
    Field<&GameState::IsMouseInputEnabled>("IsMouseInputEnabled"),
    Field<&GameState::IsMouseCursorShown>("IsMouseCursorShown"),
    Field<&GameState::ShakeScreenDelay>("ShakeScreenDelay"),
    Field<&GameState::ShakeScreenAmount>("ShakeScreenAmount"),
    Field<&GameState::ShakeScreenLength>("ShakeScreenLength"),
    Field<&GameState::AmbientTintRed>("AmbientTintRed"),
    Field<&GameState::AmbientTintGreen>("AmbientTintGreen"),
    Field<&GameState::AmbientTintBlue>("AmbientTintBlue"),
    Field<&GameState::AmbientTintLevel>("AmbientTintLevel"),
    Field<&GameState::AmbientTintLight>("AmbientTintLight"),
    Field<&GameState::IsAmbientTintEnabled>("IsAmbientTintEnabled"),
    Field<&GameState::SkipUntilCharacterStops>("SkipUntilCharacterStops"),
    // the location under the mouse (GetLocationName), which the update finds again from the mouse at every frame; a
    // save does not hold it
    Field<&GameState::LastNamedLocation>("LastNamedLocation", FieldRole::Transient),
    // the location Mouse.SaveCursorUntilItLeaves saved the cursor at (UpdateSavedCursorOverLocation), which gives the
    // two below their meaning: the cursor goes back to them when the mouse leaves it
    Field<&GameState::LocationNameSaveCursor>("LocationNameSaveCursor"),
    Field<&GameState::RestoreCursorModeTo>("RestoreCursorModeTo"),
    Field<&GameState::RestoreCursorImageTo>("RestoreCursorImageTo"),
    Field<&GameState::CrossfadingOutChannel>("CrossfadingOutChannel"),
    Field<&GameState::CrossfadeStep>("CrossfadeStep"),
    Field<&GameState::CrossfadeOutVolumePerStep>("CrossfadeOutVolumePerStep"),
    Field<&GameState::CrossfadeInitialVolumeOut>("CrossfadeInitialVolumeOut"),
    Field<&GameState::CrossfadingInChannel>("CrossfadingInChannel"),
    Field<&GameState::CrossfadeInVolumePerStep>("CrossfadeInVolumePerStep"),
    Field<&GameState::CrossfadeFinalVolumeIn>("CrossfadeFinalVolumeIn"),
    Field<&GameState::NewMusicQueueSize>("NewMusicQueueSize"),
    Field<&GameState::NewMusicQueue>("NewMusicQueue"),
    Field<&GameState::LastParserEntry>("LastParserEntry"),
    Field<&GameState::GameName>("GameName"),
    Field<&GameState::GroundLevelAreasDisabled>("GroundLevelAreasDisabled"),
    Field<&GameState::NextScreenTransition>("NextScreenTransition"),
    Field<&GameState::TemporarilyTurnedOffCharacter>("TemporarilyTurnedOffCharacter"),
    // the GUIs by their z-order (prepare_gui_runtime, which a restore calls, and update_gui_zorder)
    Field<&GameState::GuiDrawOrder>("GuiDrawOrder", FieldRole::Derived),
    Field<&GameState::DoOnceTokens>("DoOnceTokens"),
    Field<&GameState::MinimumTextDisplayTimeMs>("MinimumTextDisplayTimeMs"),
    Field<&GameState::IgnoreUserInputAfterTextTimeoutMs>("IgnoreUserInputAfterTextTimeoutMs"),
    // in the "Audio" block
    Field<&GameState::DefaultAudioTypeVolumes>("DefaultAudioTypeVolumes"),
    Field<&GameState::DialogOptionsGuiX>("DialogOptionsGuiX"),
    Field<&GameState::DialogOptionsGuiY>("DialogOptionsGuiY"),
    Field<&GameState::DialogOptionsTextAlignment>("DialogOptionsTextAlignment"),
    Field<&GameState::DialogOptionsFont>("DialogOptionsFont"),
    Field<&GameState::DialogOptionsZOrder>("DialogOptionsZOrder"),
    Field<&GameState::FaceDirectionRatio>("FaceDirectionRatio"),
    // in the "GUI" block
    Field<&GameState::GuiProperties>("GuiProperties"),
    Field<&GameState::GuiControlProperties>("GuiControlProperties"),
    Field<&GameState::HasSpeechVoice>("HasSpeechVoice"),
    Field<&GameState::IsSpeechVoiceBlocking>("IsSpeechVoiceBlocking"),
    // the speech's time on screen after its text or voice (update.cpp); every speech sets it false at its start
    Field<&GameState::IsSpeechInPostState>("IsSpeechInPostState", FieldRole::Transient),
    // the number of the game's overlays: counted as overlays are added and removed, and counted again from the overlays
    // a restored or resumed game has (restore_overlays)
    Field<&GameState::OverlayCount>("OverlayCount", FieldRole::Derived),
    // the overlays of the blocking display and speech on screen and the speech's script handles (add_screen_overlay,
    // remove_screen_overlay): none is on screen at a restore, and the restored overlays do not set them
    Field<&GameState::CompleteOverlayID>("CompleteOverlayID", FieldRole::Transient),
    Field<&GameState::TextOverlayID>("TextOverlayID", FieldRole::Transient),
    Field<&GameState::SpeechTextScriptHandle>("SpeechTextScriptHandle", FieldRole::Transient),
    Field<&GameState::SpeechPortraitScriptHandle>("SpeechPortraitScriptHandle", FieldRole::Transient),
    // from the shake's fields and the loop counter, at every update (update_shakescreen)
    Field<&GameState::ShakeScreenOffsetY>("ShakeScreenOffsetY", FieldRole::Derived),
    // the game's "dev_error_text", translated by the translation in use (StartGameValues, ApplyTranslation)
    Field<&GameState::GameErrorText>("GameErrorText", FieldRole::Derived),
    // from the engine's configuration (ApplyBehaviorOptions, which a restore calls)
    Field<&GameState::RBSwitches>("RBSwitches", FieldRole::Derived),
    Field<&GameState::ScreenShaderID>("ScreenShaderID"),
    Field<&GameState::ScreenShaderHandle>("ScreenShaderHandle"),
    Field<&GameState::CursorShaderID>("CursorShaderID"),
    Field<&GameState::CursorShaderHandle>("CursorShaderHandle"),
    // a point in real time (SetIgnoreInput); a restore sets it to now (ClearIgnoreInput), not the initializer (the
    // clock's epoch): either ends the wait
    Field<&GameState::IgnoreUserInputUntilTime>("IgnoreUserInputUntilTime", FieldRole::Transient),
    Field<&GameState::ScriptTimers>("ScriptTimers"),
};
static_assert(FieldsCoverStruct(kGameStateFields), "GameState: a field has no row in kGameStateFields");

} // namespace

FieldTable<GameState> GameState::Fields()
{
    return {"GameState", kGameStateFields};
}

void GameState::SetRBSwitches(const std::array<bool, kNum_RBS> &overrides)
{
    std::copy(overrides.begin(), overrides.end(), RBSwitches.begin());
}

void GameState::SetScreenShader(int shader_id, int shader_handle)
{
    ScreenShaderID = shader_id;
    ScreenShaderHandle = shader_handle;
}

void GameState::SetCursorShader(int shader_id, int shader_handle)
{
    CursorShaderID = shader_id;
    CursorShaderHandle = shader_handle;
}

bool GameState::IsIgnoringInput() const
{
    return Clock::now() < IgnoreUserInputUntilTime;
}

void GameState::SetIgnoreInput(int timeout_ms)
{
    if (Clock::now() + std::chrono::milliseconds(timeout_ms) > IgnoreUserInputUntilTime)
        IgnoreUserInputUntilTime = Clock::now() + std::chrono::milliseconds(timeout_ms);
}

void GameState::ClearIgnoreInput()
{
    IgnoreUserInputUntilTime = Clock::now();
}

bool GameState::IsInWait() const
{
    // wait counter is either
    // * positive, and then there's a wait with timeout;
    // * negative, and then there's a wait without timeout;
    // * zero, which means there's no wait
    return WaitCounter != 0;
}

int GameState::GetWaitCounter() const
{
    return WaitCounter;
}

int GameState::GetWaitSkipType() const
{
    return WaitSkipType;
}

void GameState::SetWaitSkipResult(int skipped_by, int data)
{
    WaitCounter = 0;
    WaitSkippedBy = skipped_by;
    WaitSkippedByData = data;
}

int GameState::GetWaitSkipResult() const
{ // NOTE: we remove timer flag to make timeout reason = 0
    return ((WaitSkippedBy & ~SKIP_AUTOTIMER) << SKIP_RESULT_TYPE_SHIFT) | (WaitSkippedByData & SKIP_RESULT_DATA_MASK);
}

bool GameState::IsBlockingVoiceSpeech() const
{
    return HasSpeechVoice && IsSpeechVoiceBlocking;
}

bool GameState::IsNonBlockingVoiceSpeech() const
{
    return HasSpeechVoice && !IsSpeechVoiceBlocking;
}

bool GameState::ShouldPlayVoiceSpeech() const
{
    return !FastForward && (SpeechVoiceMode != kSpeech_TextOnly) && EngineServices::Current().VoiceAvail;
}

bool GameState::ShouldPlayVoiceSpeechNonBlocking() const
{
    return !FastForward && EngineServices::Current().VoiceAvail;
}

bool GameState::ShouldAASprites() const
{
    return EngineServices::Current().Config.AntialiasSprites && (DisableAntialiasing == 0);
}

void ScriptTimerSet::Start(int timer_id, int timeout)
{
    assert(timer_id >= 0 && timeout > 0);
    if (timer_id >= 0 && timeout > 0)
    {
        _timers[timer_id] = timeout;
    }
}

void ScriptTimerSet::Stop(int timer_id)
{
    assert(timer_id >= 0);
    auto it = _timers.find(timer_id);
    if (it != _timers.end())
        _timers.erase(it);
}

int ScriptTimerSet::GetPos(int timer_id) const
{
    auto it = _timers.find(timer_id);
    if (it != _timers.end())
        return it->second;
    return 0;
}

bool ScriptTimerSet::Check(int timer_id)
{
    // The timer logic is that it counts down to 1, where stays
    // *until* user checks for its expiration in script.
    // Only then the timer is removed.
    auto it = _timers.find(timer_id);
    if (it != _timers.end())
    {
        if (it->second == 1)
        {
            _timers.erase(it);
            return true;
        }
    }
    return false;
}

void ScriptTimerSet::Update()
{
    // The timer logic is that it counts down to 1, where stays
    // *until* user checks for its expiration in script.
    for (auto &timer : _timers)
    {
        if (timer.second > 1)
            timer.second--;
    }
}

void ScriptTimerSet::Restore(int timer_id, int ticks_left)
{
    if (timer_id >= 0 && ticks_left > 0)
        _timers[timer_id] = ticks_left;
}
