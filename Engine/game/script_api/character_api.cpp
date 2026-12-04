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
//
// Script bindings registered by RegisterCharacterAPI().
//
//=============================================================================
#include "game/dynobj/script_motion_path.h"
#include "game/dynobj/script_pathfinder.h"
#include "game/dynobj/script_shader.h"
#include "game/game.h"
#include "game/script.h"
#include "game/script_api/bindings.h"
#include "game/translation.h"
#include "game/world/character.h"
#include "script/dynobj/cc_dynamic_array.h"
#include "script/script_api.h"
#include "script/script_runtime.h"

using namespace AGS::Common;
using namespace AGS::Engine;

//=============================================================================
//
// Exclusive variadic API implementation for Plugins
//
//=============================================================================

void ScPl_Character_Say(Character *ch, const char *text, ...)
{
    API_PLUGIN_SCRIPT_SPRINTF(text);
    Character_Say(ch, scsf_buffer);
}

void ScPl_Character_SayAt(Character *ch, int x, int y, int width, const char *text, ...)
{
    API_PLUGIN_SCRIPT_SPRINTF(text);
    Character_SayAt(ch, x, y, width, scsf_buffer);
}

ScriptOverlay *ScPl_Character_SayBackground(Character *ch, const char *text, ...)
{
    API_PLUGIN_SCRIPT_SPRINTF(text);
    return Character_SayBackground(ch, scsf_buffer);
}

void ScPl_Character_Think(Character *ch, const char *text, ...)
{
    API_PLUGIN_SCRIPT_SPRINTF(text);
    Character_Think(ch, scsf_buffer);
}

void RegisterCharacterAPI(ScriptAPIVersion /*base_api*/, ScriptAPIVersion /*compat_api*/)
{
    ScFnRegister character_api[] = {
        ScStatic<&Character_GetAtRoomXY2>("Character::GetAtRoomXY^2"),
        ScStatic<&Character_GetAtScreenXY2>("Character::GetAtScreenXY^2"),
        ScStatic<&Character_GetAtRoomXY>("Character::GetAtRoomXY^3"),
        ScStatic<&Character_GetAtScreenXY>("Character::GetAtScreenXY^3"),
        // [OBSOLETE] GetByName => GetByScriptName
        ScStatic<&Character_GetByName>("Character::GetByName"),
        ScStatic<&Character_GetByName>("Character::GetByScriptName"),

        ScMethod<&Character_AddInventory>("Character::AddInventory^2"),
        ScMethod<&Character_AddWaypoint>("Character::AddWaypoint^2"),
        ScMethod<&Character_Animate5>("Character::Animate^5"),
        ScMethod<&Character_Animate6>("Character::Animate^6"),
        ScMethod<&Character_Animate>("Character::Animate^7"),
        ScMethod<&Character_ChangeRoom>("Character::ChangeRoom^3"),
        ScMethod<&Character_ChangeRoomSetLoop>("Character::ChangeRoom^4"),
        ScMethod<&Character_ChangeRoomAutoPosition>("Character::ChangeRoomAutoPosition^2"),
        ScMethod<&Character_ChangeView>("Character::ChangeView^1"),
        ScMethod<&Character_FaceCharacter>("Character::FaceCharacter^2"),
        ScMethod<&Character_FaceDirection>("Character::FaceDirection^2"),
        ScMethod<&Character_FaceLocation>("Character::FaceLocation^3"),
        ScMethod<&Character_FaceObject>("Character::FaceObject^2"),
        ScMethod<&Character_FollowCharacter>("Character::FollowCharacter^3"),
        ScMethod<&Character_GetGraphicPosition, ScManagedBy<globalDynamicArray>>("Character::GetGraphicPosition^0"),
        ScMethod<&Character_GetGraphicBoundBox, ScManagedBy<globalDynamicArray>>("Character::GetGraphicBoundBox^0"),
        ScMethod<&Character_GetProperty>("Character::GetProperty^1"),
        ScMethod<&Character_GetPropertyText>("Character::GetPropertyText^2"),
        ScMethod<&Character_GetTextProperty>("Character::GetTextProperty^1"),
        ScMethod<&Character_SetProperty>("Character::SetProperty^2"),
        ScMethod<&Character_SetTextProperty>("Character::SetTextProperty^2"),
        ScMethod<&Character_HasInventory>("Character::HasInventory^1"),
        ScMethod<&Character_IsCollidingWithChar>("Character::IsCollidingWithChar^1"),
        ScMethod<&Character_IsCollidingWithObject>("Character::IsCollidingWithObject^1"),
        ScMethod<&Character_IsInteractionAvailable>("Character::IsInteractionAvailable^1"),
        ScMethod<&Character_LockView>("Character::LockView^1"),
        ScMethod<&Character_LockViewEx>("Character::LockView^2"),
        ScMethod<&Character_LockViewAlignedEx>("Character::LockViewAligned^4"),
        ScMethod<&Character_LockViewAnchored>("Character::LockViewAnchored^6"),
        ScMethod<&Character_LockViewFrameEx>("Character::LockViewFrame^4"),
        ScMethod<&Character_LockViewOffsetEx>("Character::LockViewOffset^4"),
        ScMethod<&Character_LoseInventory>("Character::LoseInventory^1"),
        ScMethod<&Character_LoseInventoryAt>("Character::LoseInventoryAt^1"),
        ScMethod<&Character_Move>("Character::Move^4"),
        ScMethod<&Character_MovePath>("Character::MovePath^4"),
        ScMethod<&Character_MoveStraight>("Character::MoveStraight^3"),
        ScMethod<&Character_PlaceOnWalkableArea>("Character::PlaceOnWalkableArea^0"),
        ScMethod<&Character_RemoveTint>("Character::RemoveTint^0"),
        ScMethod<&Character_RunFrameEvent, ScVoidResult>("Character::RunFrameEvent^3"),
        ScMethod<&Character_RunInteraction>("Character::RunInteraction^1"),
        ScMethodFormat<&Character_Say>("Character::Say^101", ScPl_Character_Say),
        // old non-variadic variants
        ScMethodFormat<&Character_SayAt>("Character::SayAt^4", Character_SayAt),
        ScMethodFormat<&Character_SayBackground>("Character::SayBackground^1", Character_SayBackground),
        // newer variadic variants
        ScMethodFormat<&Character_SayAt>("Character::SayAt^104", ScPl_Character_SayAt),
        ScMethodFormat<&Character_SayBackground>("Character::SayBackground^101", ScPl_Character_SayBackground),
        ScMethod<&Character_SetAsPlayer>("Character::SetAsPlayer^0"),
        ScMethod<&Character_SetIdleView>("Character::SetIdleView^2"),
        ScMethod<&Character_SetLightLevel>("Character::SetLightLevel^1"),
        ScMethod<&Character_SetSpeed>("Character::SetWalkSpeed^2"),
        ScMethod<&Character_StopMoving>("Character::StopMoving^0"),
        ScMethodFormat<&Character_Think>("Character::Think^101", ScPl_Character_Think),
        ScMethod<&Character_Tint>("Character::Tint^5"),
        ScMethod<&Character_UnlockView>("Character::UnlockView^0"),
        ScMethod<&Character_UnlockViewEx>("Character::UnlockView^1"),
        ScMethod<&Character_Walk>("Character::Walk^4"),
        ScMethod<&Character_WalkPath>("Character::WalkPath^4"),
        ScMethod<&Character_WalkStraight>("Character::WalkStraight^3"),
        ScMethod<&Character_WalkDirection>("Character::WalkDirection^2"),

        ScMethod<&Character_GetActiveInventory>("Character::get_ActiveInventory"),
        ScMethod<&Character_SetActiveInventory>("Character::set_ActiveInventory"),
        ScMethod<&Character_GetAnimating>("Character::get_Animating"),
        ScMethod<&FieldGetter<Character, &Character::AnimationDelay>>("Character::get_AnimationSpeed"),
        ScMethod<&FieldSetter<Character, &Character::AnimationDelay>>("Character::set_AnimationSpeed"),
        ScMethod<&FieldGetter<Character, &Character::AnimationVolume>>("Character::get_AnimationVolume"),
        ScMethod<&Character_SetAudioVolume>("Character::set_AnimationVolume"),
        ScMethod<&FieldGetter<Character, &Character::AudioPanning>>("Character::get_AudioPanning"),
        ScMethod<&Character_SetAudioPanning>("Character::set_AudioPanning"),
        ScMethod<&FieldGetter<Character, &Character::AudioSpeed>>("Character::get_AudioSpeed"),
        ScMethod<&Character_SetAudioSpeed>("Character::set_AudioSpeed"),
        ScMethod<&FieldGetter<Character, &Character::AnimationVolume>>("Character::get_AudioVolume"),
        ScMethod<&Character_SetAudioVolume>("Character::set_AudioVolume"),
        ScMethod<&Character_GetBaseline>("Character::get_Baseline"),
        ScMethod<&FieldSetter<Character, &Character::Baseline>>("Character::set_Baseline"),
        ScMethod<&FieldGetter<Character, &Character::BlinkInterval>>("Character::get_BlinkInterval"),
        ScMethod<&Character_SetBlinkInterval>("Character::set_BlinkInterval"),
        ScMethod<&Character_GetBlinkView>("Character::get_BlinkView"),
        ScMethod<&Character_SetBlinkView>("Character::set_BlinkView"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NOBLINKANDTHINK, false>>(
            "Character::get_BlinkWhileThinking"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_NOBLINKANDTHINK, false>>(
            "Character::set_BlinkWhileThinking"),
        ScMethod<&FieldGetter<Character, &Character::BlockingHeight>>("Character::get_BlockingHeight"),
        ScMethod<&FieldSetter<Character, &Character::BlockingHeight>>("Character::set_BlockingHeight"),
        ScMethod<&FieldGetter<Character, &Character::BlockingWidth>>("Character::get_BlockingWidth"),
        ScMethod<&FieldSetter<Character, &Character::BlockingWidth>>("Character::set_BlockingWidth"),
        ScMethod<&FieldGetter<Character, &Character::BlockingX>>("Character::get_BlockingRectX"),
        ScMethod<&FieldSetter<Character, &Character::BlockingX>>("Character::set_BlockingRectX"),
        ScMethod<&FieldGetter<Character, &Character::BlockingY>>("Character::get_BlockingRectY"),
        ScMethod<&FieldSetter<Character, &Character::BlockingY>>("Character::set_BlockingRectY"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NOINTERACT, false>>("Character::get_Clickable"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_NOINTERACT, false>>("Character::set_Clickable"),
        ScMethod<&Character_GetDestinationX>("Character::get_DestinationX"),
        ScMethod<&Character_GetDestinationY>("Character::get_DestinationY"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NODIAGONAL, false>>("Character::get_DiagonalLoops"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_NODIAGONAL, false>>("Character::set_DiagonalLoops"),
        ScMethod<&Character_GetName>("Character::get_DisplayName"),
        ScMethod<&Character_SetName>("Character::set_DisplayName"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_ENABLED, true, bool>>("Character::get_Enabled"),
        ScMethod<&Character_SetEnabled>("Character::set_Enabled"),
        ScMethod<&Character_GetFollowing>("Character::get_Following"),
        ScMethod<&FieldGetter<Character, &Character::Frame>>("Character::get_Frame"),
        ScMethod<&FieldSetter<Character, &Character::Frame>>("Character::set_Frame"),
        ScMethod<&FieldGetter<Character, &Character::ID>>("Character::get_ID"),
        ScMethod<&FieldGetter<Character, &Character::IdleDelay>>("Character::get_IdleDelay"),
        ScMethod<&FieldGetter<Character, &Character::IdleTimeLeft>>("Character::get_IdleTime"),
        ScMethod<&Character_GetIdleView>("Character::get_IdleView"),
        ScMethod<&FieldGetter<Character, &Character::IdleAnimationDelay>>("Character::get_IdleAnimationDelay"),
        ScMethod<&FieldSetter<Character, &Character::IdleAnimationDelay>>("Character::set_IdleAnimationDelay"),
        ScMethod<&Character_GetIInventoryQuantity>("Character::geti_InventoryQuantity"),
        ScMethod<&Character_SetIInventoryQuantity>("Character::seti_InventoryQuantity"),
        // [DEPRECATED] IgnoreLighting => UseRegionTint, which has the opposite meaning
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NOLIGHTING, true>>("Character::get_IgnoreLighting"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_NOLIGHTING, true>>("Character::set_IgnoreLighting"),
        ScMethod<&Character_GetInventoryCount>("Character::get_InventoryCount"),
        ScMethod<&Character_GetInventory>("Character::geti_Inventory"),
        ScMethod<&FieldGetter<Character, &Character::Loop>>("Character::get_Loop"),
        ScMethod<&Character_SetLoop>("Character::set_Loop"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_MANUALSCALING, true>>("Character::get_ManualScaling"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_MANUALSCALING, true>>("Character::set_ManualScaling"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_ANTIGLIDE, true>>(
            "Character::get_MovementLinkedToAnimation"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_ANTIGLIDE, true>>(
            "Character::set_MovementLinkedToAnimation"),
        ScMethod<&Character_GetMoving>("Character::get_Moving"),
        // [OBSOLETE] Name => DisplayName
        ScMethod<&Character_GetName>("Character::get_Name"),
        ScMethod<&Character_SetName>("Character::set_Name"),
        ScMethod<&Character_GetNormalView>("Character::get_NormalView"),
        ScMethod<&FieldGetter<Character, &Character::PreviousRoom>>("Character::get_PreviousRoom"),
        ScMethod<&FieldGetter<Character, &Character::Room>>("Character::get_Room"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_SCALEMOVESPEED, true>>("Character::get_ScaleMoveSpeed"),
        ScMethod<&Character_SetScaleMoveSpeed>("Character::set_ScaleMoveSpeed"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_SCALEVOLUME, true>>("Character::get_ScaleVolume"),
        ScMethod<&Character_SetScaleVolume>("Character::set_ScaleVolume"),
        ScMethod<&Character_GetScaling>("Character::get_Scaling"),
        ScMethod<&Character_SetScaling>("Character::set_Scaling"),
        ScMethod<&Character_GetScriptName>("Character::get_ScriptName"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NOBLOCKING, false>>("Character::get_Solid"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_NOBLOCKING, false>>("Character::set_Solid"),
        ScMethod<&Character_GetSpeaking>("Character::get_Speaking"),
        ScMethod<&Character_GetSpeakingFrame>("Character::get_SpeakingFrame"),
        ScMethod<&Character_GetSpeechAnimationDelay>("Character::get_SpeechAnimationDelay"),
        ScMethod<&Character_SetSpeechAnimationDelay>("Character::set_SpeechAnimationDelay"),
        ScMethod<&FieldGetter<Character, &Character::SpeechColor>>("Character::get_SpeechColor"),
        ScMethod<&FieldSetter<Character, &Character::SpeechColor>>("Character::set_SpeechColor"),
        ScMethod<&Character_GetSpeechView>("Character::get_SpeechView"),
        ScMethod<&Character_SetSpeechView>("Character::set_SpeechView"),
        ScMethod<&Character_GetThinking>("Character::get_Thinking"),
        ScMethod<&Character_GetThinkingFrame>("Character::get_ThinkingFrame"),
        ScMethod<&Character_GetThinkView>("Character::get_ThinkView"),
        ScMethod<&Character_SetThinkView>("Character::set_ThinkView"),
        ScMethod<&FieldGetter<Character, &Character::Opacity>>("Character::get_Opacity"),
        ScMethod<&Character_SetOpacity>("Character::set_Opacity"),
        // [OBSOLETE] Transparency => Opacity
        ScMethod<&Character_GetTransparency>("Character::get_Transparency"),
        ScMethod<&Character_SetTransparency>("Character::set_Transparency"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NOTURNWHENWALK, false>>(
            "Character::get_TurnBeforeWalking"),
        ScMethod<&Character_SetTurnBeforeWalking>("Character::set_TurnBeforeWalking"),
        ScMethod<&FlagGetter<Character, &Character::RuntimeFlags, kCharf_Turning, true, bool>>(
            "Character::get_Turning"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_TURNWHENFACE, true>>("Character::get_TurnWhenFacing"),
        ScMethod<&Character_SetTurnWhenFacing>("Character::set_TurnWhenFacing"),
        ScMethod<&Character_GetView>("Character::get_View"),
        ScMethod<&FieldGetter<Character, &Character::WalkSpeedX>>("Character::get_WalkSpeedX"),
        ScMethod<&Character_GetWalkSpeedY>("Character::get_WalkSpeedY"),
        ScMethod<&FieldGetter<Character, &Character::X>>("Character::get_X"),
        ScMethod<&Character_SetX>("Character::set_X"),
        ScMethod<&FieldGetter<Character, &Character::X>>("Character::get_x"),
        ScMethod<&Character_SetX>("Character::set_x"),
        ScMethod<&FieldGetter<Character, &Character::Y>>("Character::get_Y"),
        ScMethod<&Character_SetY>("Character::set_Y"),
        ScMethod<&FieldGetter<Character, &Character::Y>>("Character::get_y"),
        ScMethod<&Character_SetY>("Character::set_y"),
        ScMethod<&FieldGetter<Character, &Character::Z>>("Character::get_Z"),
        ScMethod<&Character_SetZ>("Character::set_Z"),
        ScMethod<&FieldGetter<Character, &Character::Z>>("Character::get_z"),
        ScMethod<&Character_SetZ>("Character::set_z"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_HASLIGHT, true, bool>>(
            "Character::get_HasExplicitLight"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_HASTINT, true>>("Character::get_HasExplicitTint"),
        ScMethod<&Character_GetLightLevel>("Character::get_LightLevel"),
        ScMethod<&Character_GetTintBlue>("Character::get_TintBlue"),
        ScMethod<&Character_GetTintGreen>("Character::get_TintGreen"),
        ScMethod<&Character_GetTintRed>("Character::get_TintRed"),
        ScMethod<&Character_GetTintSaturation>("Character::get_TintSaturation"),
        ScMethod<&Character_GetTintLuminance>("Character::get_TintLuminance"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_VISIBLE, true, bool>>("Character::get_Visible"),
        ScMethod<&Character_SetVisible>("Character::set_Visible"),

        ScMethod<&FieldGetter<Character, &Character::BlendMode>>("Character::get_BlendMode"),
        ScMethod<&Character_SetBlendMode>("Character::set_BlendMode"),
        ScMethod<&FieldGetter<Character, &Character::GraphicAnchor, &Pointf::X>>("Character::get_GraphicAnchorX"),
        ScMethod<&Character_SetGraphicAnchorX, ScUndefinedResult>("Character::set_GraphicAnchorX"),
        ScMethod<&FieldGetter<Character, &Character::GraphicAnchor, &Pointf::Y>>("Character::get_GraphicAnchorY"),
        ScMethod<&Character_SetGraphicAnchorY, ScUndefinedResult>("Character::set_GraphicAnchorY"),
        ScMethod<&FieldGetter<Character, &Character::GraphicOffset, &Point::X>>("Character::get_GraphicOffsetX"),
        ScMethod<&Character_SetGraphicOffsetX>("Character::set_GraphicOffsetX"),
        ScMethod<&FieldGetter<Character, &Character::GraphicOffset, &Point::Y>>("Character::get_GraphicOffsetY"),
        ScMethod<&Character_SetGraphicOffsetY>("Character::set_GraphicOffsetY"),
        ScMethod<&FieldGetter<Character, &Character::Rotation>>("Character::get_GraphicRotation"),
        ScMethod<&Character_SetRotation, ScUndefinedResult>("Character::set_GraphicRotation"),
        ScMethod<&FieldGetter<Character, &Character::Pivot, &Pointf::X>>("Character::get_GraphicPivotX"),
        ScMethod<&FieldSetter<Character, &Character::Pivot, &Pointf::X>, ScUndefinedResult>(
            "Character::set_GraphicPivotX"),
        ScMethod<&FieldGetter<Character, &Character::Pivot, &Pointf::Y>>("Character::get_GraphicPivotY"),
        ScMethod<&FieldSetter<Character, &Character::Pivot, &Pointf::Y>, ScUndefinedResult>(
            "Character::set_GraphicPivotY"),
        ScMethod<&FieldGetter<Character, &Character::PivotOffset, &Point::X>>("Character::get_GraphicPivotOffsetX"),
        ScMethod<&FieldSetter<Character, &Character::PivotOffset, &Point::X>>("Character::set_GraphicPivotOffsetX"),
        ScMethod<&FieldGetter<Character, &Character::PivotOffset, &Point::Y>>("Character::get_GraphicPivotOffsetY"),
        ScMethod<&FieldSetter<Character, &Character::PivotOffset, &Point::Y>>("Character::set_GraphicPivotOffsetY"),
        ScMethod<&FlagGetter<Character, &Character::Flags, CHF_NOLIGHTING, false, bool>>(
            "Character::get_UseRegionTint"),
        ScMethod<&FlagSetter<Character, &Character::Flags, CHF_NOLIGHTING, false>>("Character::set_UseRegionTint"),
        ScMethod<&Character_GetViewAnchorX>("Character::get_ViewAnchorX"),
        ScMethod<&Character_GetViewAnchorY>("Character::get_ViewAnchorY"),
        ScMethod<&Character_GetViewOffsetX>("Character::get_ViewOffsetX"),
        ScMethod<&Character_GetViewOffsetY>("Character::get_ViewOffsetY"),

        ScMethod<&FieldGetter<Character, &Character::FaceDirectionRatio>>("Character::get_FaceDirectionRatio"),
        ScMethod<&FieldSetter<Character, &Character::FaceDirectionRatio>, ScUndefinedResult>(
            "Character::set_FaceDirectionRatio"),
        ScMethod<&Character_GetMotionPath>("Character::get_MotionPath"),
        ScMethod<&Character_GetPathFinder>("Character::get_PathFinder"),

        ScMethod<&Character_GetShader>("Character::get_Shader"),
        ScMethod<&Character_SetShader>("Character::set_Shader"),
    };

    ccAddExternalFunctions(character_api);
}
