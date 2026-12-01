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
// Runtime room object definition.
//
//=============================================================================
#pragma once

#include "game/common_defines.h"
#include "game/room_def.h"
#include "game/world/entity_state.h"
#include "gfx/graphicspace.h"
#include "util/string_types.h"

class Game;

// The play state of a room object: what exists only while the game runs. RoomObject holds it with its definition. The
// parts a character has too are its bases (entity_state.h): the graphic fields (tint, Scale, Rotation, the sprite's
// size...), the view animation (Loop, Frame, AnimWait, Anim), the move list and the frame sounds' volume, panning and
// speed. It is never made on its own: RoomObject holds it.
struct RoomObjectState : public GraphicState, public ViewAnimState, public MoveState, public FrameSoundState
{
    static constexpr uint16_t NoView = UINT16_MAX;

    // The offsets of the view frame that the object shows, 0 while it shows a plain sprite (View is NoView) or a frame
    // that the game's views do not have; computed at every update (update_object_scale) from View, Loop and Frame, which
    // a save holds, so a save does not hold them
    int FrameOffsetX = 0, FrameOffsetY = 0;
    uint16_t View = NoView; // only used to track animation - 'Sprite' holds the current sprite
    // The custom properties' values that the script set during play (Object.SetProperty); the room file's are the
    // definition's Properties
    AGS::Common::StringIMap PropertyOverrides;
    // the graphic space of the sprite; RoomObject::UpdateGraphicSpace computes it from the other fields
    AGS::Common::GraphicSpace Space;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<RoomObjectState> Fields();
};

// An object of a room, as the game changes it: its definition's fields, which start as a copy of what the room
// file says, and its play state. The objects of a room are in the room's state (RoomState), by object id, and are
// kept between visits to the room. The definition's Sprite (0 to 65535), Baseline and the four values of
// BlockingRect stay within 16 bits while the game runs: the legacy save format holds them so (PLAN.md 5.12).
class RoomObject : public AGS::Common::RoomObjectDef, public RoomObjectState
{
public:
    RoomObject() = default;
    // Starts an object from its definition
    explicit RoomObject(const AGS::Common::RoomObjectDef &def) : RoomObjectDef(def) {}

    // The rows of both parts (util/field_table.h): a list of objects is compared and stored element by element. The
    // graphic space is an opaque row of the state: listed, neither compared nor saved, computed from the other fields
    // (UpdateGraphicSpace).
    static AGS::Common::FieldTable<RoomObject> Fields();

    // Takes again from the definition what a room state does not keep between visits, and so what a save does not
    // hold: the id, the script name, the room number, the events, the interactions and the custom properties as the
    // room file gives them. The rest of the definition's fields and the play state stay as the game left them.
    void RebindDefinition(const AGS::Common::RoomObjectDef &def);

    int get_width() const;
    int get_height() const;
    int get_baseline() const;

    // Tells if the "enabled" flag is set
    inline bool is_enabled() const { return (Flags & OBJF_ENABLED) != 0; }
    // Tells if the "visible" flag is set
    inline bool is_visible() const { return (Flags & OBJF_VISIBLE) != 0; }
    // Tells if the object is actually meant to be displayed on screen;
    // this combines both "enabled" and "visible" factors.
    inline bool is_displayed() const { return is_enabled() && is_visible(); }
    inline bool has_explicit_light() const { return (Flags & OBJF_HASLIGHT) != 0; }
    inline bool has_explicit_tint() const { return (Flags & OBJF_HASTINT) != 0; }
    inline bool is_animating() const { return Anim.IsValid(); }
    inline int get_anim_repeat() const { return Anim.IsRepeating(); }
    inline bool get_anim_forwards() const { return Anim.IsForward(); }
    inline int get_anim_delay() const { return Anim.Delay; }
    inline void set_enabled(bool on) { Flags = (Flags & ~OBJF_ENABLED) | (OBJF_ENABLED * on); }
    inline void set_visible(bool on) { Flags = (Flags & ~OBJF_VISIBLE) | (OBJF_VISIBLE * on); }
    inline void set_animating(AnimFlowStyle repeat, AnimFlowDirection dir, int delay, int anim_volume = 100)
    {
        Anim = ViewAnimateParams(repeat, dir, delay, anim_volume);
    }

    inline const AGS::Common::GraphicSpace &GetGraphicSpace() const { return Space; }
    void UpdateGraphicSpace();

    void UpdateCyclingView(Game &game, int ref_id);
    void OnStopMoving();
    // Calculate wanted frame sound volume based on multiple factors
    int GetFrameSoundVolume() const;
    // Process the current animation frame for the room object:
    // play linked sounds, and so forth.
    void CheckViewFrame();
    // Run the arbitrary frame's event if one is associated and character has a handler
    bool RunFrameEvent(int view, int loop, int frame);
};
