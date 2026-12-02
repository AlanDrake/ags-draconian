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
#include "game/world/room_object.h"

#include "debug/debug_log.h"
#include "game/common_defines.h"
#include "game/dynobj/cc_object.h"
#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/game_state.h"
#include "game/runtime_defines.h"
#include "game/script.h"
#include "game/world/object.h"
#include "game/world/room.h"
#include "game/world/room_context.h"
#include "game/world/room_state.h"
#include "game/world/view_frame.h"
#include "gfx/gfx_def.h"
#include "main/update.h"
#include "util/common.h"
#include "util/field_table.h"
#include "util/stream.h"
#include "util/string_utils.h"

using namespace AGS::Common;

namespace
{

// The roles of RoomObject's play state (the definition's part has its rows in room_def.cpp). The graphic space is an
// opaque row: UpdateGraphicSpace computes it, it is not compared and not saved.
constexpr FieldRow<RoomObjectState> kRoomObjectStateFields[] = {
    // the parts a character has too (entity_state.h; their tables are in object.cpp)
    BaseFields<RoomObjectState, GraphicState>("Graphic"),
    BaseFields<RoomObjectState, ViewAnimState>("ViewAnim"),
    BaseFields<RoomObjectState, MoveState>("Move"),
    BaseFields<RoomObjectState, FrameSoundState>("FrameSound"),
    // computed at every update from the view frame that the object shows, View, Loop and Frame (update_object_scale), 0
    // for a plain sprite: a save does not hold them, and a restored object has them again at its first update
    Field<&RoomObjectState::FrameOffsetX>("FrameOffsetX", FieldRole::Derived),
    Field<&RoomObjectState::FrameOffsetY>("FrameOffsetY", FieldRole::Derived),
    Field<&RoomObjectState::View>("View"),
    Field<&RoomObjectState::PropertyOverrides>("PropertyOverrides"),
    OpaqueField<&RoomObjectState::Space>("Space"),
};
static_assert(FieldsCoverStruct(kRoomObjectStateFields),
              "RoomObjectState: a field has no row in kRoomObjectStateFields");

// The live object's own table: its two parts. No FieldsCoverStruct: the class is no aggregate, and declares no data
constexpr FieldRow<RoomObject> kRoomObjectFields[] = {
    BaseFields<RoomObject, RoomObjectDef>("Def"),
    BaseFields<RoomObject, RoomObjectState>("State"),
};

} // namespace

FieldTable<RoomObjectState> RoomObjectState::Fields()
{
    return {"RoomObjectState", kRoomObjectStateFields};
}

FieldTable<RoomObject> RoomObject::Fields()
{
    return {"RoomObject", kRoomObjectFields};
}

void RoomObject::RebindDefinition(const RoomObjectDef &def)
{
    ID = def.ID;
    ScriptName = def.ScriptName;
    Room = def.Room;
    GetEvents() = def.GetEvents();
    Interactions = def.Interactions;
    Properties = def.Properties;
}

int RoomObject::get_width() const
{
    // FIXME: don't use the game context here, instead make sure last_width is always valid
    if (Width == 0)
        return Game::Current().SpriteInfos[Sprite].Width;
    return Width;
}

int RoomObject::get_height() const
{
    // FIXME: don't use the game context here, instead make sure last_height is always valid
    if (Height == 0)
        return Game::Current().SpriteInfos[Sprite].Height;
    return Height;
}

int RoomObject::get_baseline() const
{
    if (Baseline < 1)
        return Y;
    return Baseline;
}

void RoomObject::UpdateCyclingView(Game &game, int ref_id)
{
    if (!is_enabled())
        return;
    if (IsMoving())
    {
        MoveList &move_list = *get_movelist(game, MoveListID);
        // If we support smooth walk, then keep moving even across multiple stages,
        // until all the "current move" is not depleted OR until we have to turn.
        for (MoveResult move_result = kMoveResult_Continue;
             ((move_result = do_movelist_move(game, MoveListID, X, Y, move_result == kMoveResult_Continue)) ==
              kMoveResult_NextStage) &&
             !Math::IsFloatZero(move_list.StageSteps);)
        {
        }

        if (!IsMoving())
            OnStopMoving();
    }
    if (!is_animating())
        return;
    if (View == RoomObject::NoView)
        return;
    const ViewAnimStep step = StepViewAnim(game, View, Loop, Frame, Anim, AnimWait);
    if (step == ViewAnimStep::Wait)
        return;
    if (step == ViewAnimStep::End)
        Anim = ViewAnimateParams();

    // the object shows the frame, also the one where the animation stopped (the first one after OnceAndReset)
    const int sprite = game.Views[View].Loops[Loop].Frames[Frame].Sprite;
    if (sprite > UINT16_MAX)
        debug_script_warn("Object's (id %d) sprite %d is outside of internal range (%d), reset to 0", ref_id, sprite,
                          UINT16_MAX);
    Sprite = Math::InRangeOrDef<uint16_t>(sprite, 0);

    if (step == ViewAnimStep::NewFrame)
        CheckViewFrame();
}

void RoomObject::OnStopMoving()
{
    // Release movelist
    if (IsMoving())
    {
        remove_movelist(MoveListID);
        MoveListID = kNoMoveList;
    }
    // If we have a movelist reference attached, then invalidate and dec refcount
    if (MoveListHandle > 0)
    {
        release_script_movelist(MoveListHandle);
        MoveListHandle = 0;
    }
}

// Calculate wanted frame sound volume based on multiple factors
int RoomObject::GetFrameSoundVolume() const
{
    // NOTE: room objects don't have "scale volume" flag at the moment
    return ::CalcFrameSoundVolume(AnimationVolume, Anim.AudioVolume);
}

void RoomObject::CheckViewFrame()
{
    ObjectEvent obj_event(kScTypeRoom,
                          RuntimeScriptValue().SetScriptObject(&Game::Current().ScObjects[ID], &ccDynamicObject));
    ::CheckViewFrame(View, Loop, Frame, GetFrameSoundVolume(), AudioPanning, AudioSpeed, obj_event, &GetEvents(),
                     kRoomObjectEvent_OnFrameEvent);
}

bool RoomObject::RunFrameEvent(int view, int loop, int frame)
{
    ObjectEvent obj_event(kScTypeRoom,
                          RuntimeScriptValue().SetScriptObject(&Game::Current().ScObjects[ID], &ccDynamicObject));
    return ::RunViewFrameEvent(view, loop, frame, obj_event, &GetEvents(), kRoomObjectEvent_OnFrameEvent);
}

void RoomObject::UpdateGraphicSpace()
{
    const GraphicFlip flip = (View != RoomObject::NoView) ? GetViewFrameFlip(View, Loop, Frame, Sprite) : kFlip_None;
    Space =
        GraphicSpace(X, Y, GraphicAnchor,             // origin
                     Size(SpriteWidth, SpriteHeight), // source sprite size
                     Size(Width, Height),             // destination size (scaled)
                     // real graphical aabb (maybe with extra offsets)
                     RectWH(FrameOffsetX + GraphicOffset.X, FrameOffsetY + GraphicOffset.Y, SpriteWidth, SpriteHeight),
                     Rotation, Pivot, PivotOffset, kOriginRule_MirrorAround, flip);
}
