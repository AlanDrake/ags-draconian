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
#include "game/render/screen_overlay.h"

#include "game/game.h"
#include "game/game_context.h"
#include "game/game_def.h"
#include "game/render/dynamic_sprite.h"
#include "game/world/object.h"
#include "game/world/view_frame.h"
#include "gfx/bitmap.h"
#include "gfx/sprite_cache.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/field_table.h"
#include "util/stream.h"
#include "util/string_utils.h"

using namespace AGS;
using namespace AGS::Common;

namespace
{

// An overlay's state is saved whole (the "Overlays" block) but the scaled size, which is computed from the destination
// size and the scale (UpdateDerivedValues)
constexpr FieldRow<ScreenOverlayState> kScreenOverlayStateFields[] = {
    Field<&ScreenOverlayState::ID>("ID"),
    Field<&ScreenOverlayState::Flags>("Flags"),
    Field<&ScreenOverlayState::X>("X"),
    Field<&ScreenOverlayState::Y>("Y"),
    Field<&ScreenOverlayState::Sprite>("Sprite"),
    Field<&ScreenOverlayState::SpriteTransform>("SpriteTransform"),
    Field<&ScreenOverlayState::SpriteOffset>("SpriteOffset"),
    Field<&ScreenOverlayState::SpriteAnchor>("SpriteAnchor"),
    Field<&ScreenOverlayState::Pivot>("Pivot"),
    Field<&ScreenOverlayState::PivotOffset>("PivotOffset"),
    Field<&ScreenOverlayState::DestSize>("DestSize"),
    Field<&ScreenOverlayState::Scale>("Scale"),
    Field<&ScreenOverlayState::ScaledSize>("ScaledSize", FieldRole::Derived),
    Field<&ScreenOverlayState::Rotation>("Rotation"),
    Field<&ScreenOverlayState::ZOrder>("ZOrder"),
    Field<&ScreenOverlayState::Opacity>("Opacity"),
    Field<&ScreenOverlayState::TintRed>("TintRed"),
    Field<&ScreenOverlayState::TintGreen>("TintGreen"),
    Field<&ScreenOverlayState::TintBlue>("TintBlue"),
    Field<&ScreenOverlayState::TintLevel>("TintLevel"),
    Field<&ScreenOverlayState::TintLight>("TintLight"),
    Field<&ScreenOverlayState::BlendMode>("BlendMode"),
    Field<&ScreenOverlayState::ShaderID>("ShaderID"),
    Field<&ScreenOverlayState::ShaderHandle>("ShaderHandle"),
    Field<&ScreenOverlayState::Timeout>("Timeout"),
    Field<&ScreenOverlayState::Text>("Text"),
    Field<&ScreenOverlayState::SpeechCharacterID>("SpeechCharacterID"),
    Field<&ScreenOverlayState::ScriptHandle>("ScriptHandle"),
};
static_assert(FieldsCoverStruct(kScreenOverlayStateFields),
              "ScreenOverlayState: a field has no row in kScreenOverlayStateFields");

// An animation's state, saved whole (the "AnimatedOverlays" block)
constexpr FieldRow<AnimatedOverlayState> kAnimatedOverlayStateFields[] = {
    BaseFields<AnimatedOverlayState, ViewAnimState>("ViewAnim"),
    Field<&AnimatedOverlayState::OverlayID>("OverlayID"),
    Field<&AnimatedOverlayState::Flags>("Flags"),
    Field<&AnimatedOverlayState::View>("View"),
};
static_assert(FieldsCoverStruct(kAnimatedOverlayStateFields),
              "AnimatedOverlayState: a field has no row in kAnimatedOverlayStateFields");

} // namespace

FieldTable<ScreenOverlayState> ScreenOverlayState::Fields()
{
    return {"Overlay", kScreenOverlayStateFields};
}

FieldTable<AnimatedOverlayState> AnimatedOverlayState::Fields()
{
    return {"AnimatedOverlay", kAnimatedOverlayStateFields};
}

ScreenOverlay::ScreenOverlay(const ScreenOverlayState &state) : ScreenOverlayState(state)
{
    UpdateDerivedValues();
}

ScreenOverlay::ScreenOverlay(ScreenOverlay &&over)
{
    *this = std::move(over);
}

void ScreenOverlay::UpdateDerivedValues()
{
    ScaledSize = Size(DestSize.Width * Scale.X, DestSize.Height * Scale.Y);
}

ScreenOverlay::~ScreenOverlay()
{
    if (Sprite > 0 && !IsSpriteShared())
        free_dynamic_sprite(Sprite);
}

// TODO: this may be avoided if we somehow make (dynamic) sprites reference counted when assigning ID too
ScreenOverlay &ScreenOverlay::operator=(ScreenOverlay &&over)
{
    *this = over;
    over.Sprite = 0;
    return *this;
}

Pointf ScreenOverlay::GetEffectivePivot() const
{
    return Pivot + Pointf((static_cast<float>(PivotOffset.X) / ScaledSize.Width),
                          (static_cast<float>(PivotOffset.Y) / ScaledSize.Height));
}

Bitmap *ScreenOverlay::GetImage(EngineServices &services) const
{
    return services.Sprites[Sprite];
}

Size ScreenOverlay::GetGraphicSize() const
{
    Game &game = Game::Current();
    return Size(game.SpriteInfos[Sprite].Width, game.SpriteInfos[Sprite].Height);
}

void ScreenOverlay::SetAutoPosition(int for_character, int x, int y)
{
    Flags |= kOver_AutoPosition;
    SpeechCharacterID = for_character;
    X = x;
    Y = y;
}

void ScreenOverlay::SetFixedPosition(int x, int y)
{
    Flags &= ~kOver_AutoPosition;
    SpeechCharacterID = -1;
    X = x;
    Y = y;
}

void ScreenOverlay::SetAutoSize(bool auto_size)
{
    if (!IsAutoSize() && auto_size)
    {
        ResizeToImage();
    }
    Flags = (Flags & ~kOver_AutoSize) | (kOver_AutoSize * auto_size);
}

void ScreenOverlay::SetSpriteAnchor(const Pointf &anchor)
{
    SpriteAnchor = Pointf::Clamp(anchor, Pointf(), Pointf(1.f, 1.f));
}

void ScreenOverlay::SetSpriteOffset(const Point &offset)
{
    SpriteOffset = offset;
}

void ScreenOverlay::SetDestinationSize(int w, int h)
{
    if ((w == DestSize.Width) && (h == DestSize.Height))
        return;
    Flags &= ~kOver_AutoSize;
    DestSize = Size(w, h);
    ScaledSize = Size(DestSize.Width * Scale.X, DestSize.Height * Scale.Y);
    MarkChanged();
}

void ScreenOverlay::SetScale(float sx, float sy)
{
    const auto scale = Pointf(sx, sy);
    if (Scale != scale)
    {
        Scale = Pointf(sx, sy);
        ScaledSize = Size(DestSize.Width * Scale.X, DestSize.Height * Scale.Y);
        MarkChanged();
    }
}

void ScreenOverlay::SetRotation(float rotation)
{
    Rotation = rotation;
    MarkChanged();
}

void ScreenOverlay::SetPivot(const Pointf &pivot)
{
    Pivot = pivot;
    MarkChanged();
}

void ScreenOverlay::SetPivotOffset(const Point &pivot_offset)
{
    PivotOffset = pivot_offset;
    MarkChanged();
}

void ScreenOverlay::SetOpacity(int alpha)
{
    Opacity = alpha;
}

void ScreenOverlay::SetBlendMode(Common::BlendMode blend_mode)
{
    BlendMode = blend_mode;
}

void ScreenOverlay::SetZOrder(int z_order)
{
    ZOrder = z_order;
}

void ScreenOverlay::ResetImage(bool reset_size)
{
    if (Sprite > 0 && !IsSpriteShared())
        free_dynamic_sprite(Sprite);
    Sprite = 0;
    Flags &= ~(kOver_SpriteShared);
    if (reset_size)
    {
        DestSize = {};
        ScaledSize = {};
    }
}

void ScreenOverlay::ResizeToImage()
{
    Game &game = Game::Current();
    if ((Sprite > 0) && (static_cast<uint32_t>(Sprite) < game.SpriteInfos.size()))
    {
        DestSize = Size(game.SpriteInfos[Sprite].Width, game.SpriteInfos[Sprite].Height);
        ScaledSize = Size(DestSize.Width * Scale.X, DestSize.Height * Scale.Y);
    }
    else
    {
        DestSize = {};
        ScaledSize = {};
    }
}

void ScreenOverlay::SetImage(std::unique_ptr<Common::Bitmap> pic)
{
    ResetImage(IsAutoSize());

    if (pic)
    {
        Sprite = add_dynamic_sprite(std::move(pic), SPF_OBJECTOWNED);
        if (IsAutoSize())
            ResizeToImage();
    }
    MarkChanged();
}

void ScreenOverlay::SetImage(std::unique_ptr<Common::Bitmap> pic, int offset_x, int offset_y)
{
    SetImage(std::move(pic));
    if (Sprite > 0)
    {
        SpriteOffset = Point(offset_x, offset_y);
    }
}

void ScreenOverlay::SetSpriteNum(int sprite_id)
{
    Game &game = Game::Current();
    ResetImage(IsAutoSize());

    assert(sprite_id >= 0 && static_cast<uint32_t>(sprite_id) < game.SpriteInfos.size());
    if (sprite_id < 0 || static_cast<uint32_t>(sprite_id) >= game.SpriteInfos.size())
        return;

    Flags |= kOver_SpriteShared;
    Sprite = sprite_id;
    if (IsAutoSize())
        ResizeToImage();
    MarkChanged();
}

void ScreenOverlay::SetSpriteNum(int sprite_id, int offset_x, int offset_y)
{
    SetSpriteNum(sprite_id);
    if (Sprite > 0)
    {
        SpriteOffset = Point(offset_x, offset_y);
    }
}

void ScreenOverlay::SetText(const String &text)
{
    Text = text;
}

void ScreenOverlay::MarkImageChanged()
{
    game_sprite_updated(Sprite);
}

void ScreenOverlay::SetFlip(GraphicFlip flip)
{
    SpriteTransform = GfxDef::GetFlagsFromFlip(flip);
    MarkChanged();
}

void ScreenOverlay::SetTint(int red, int green, int blue, int opacity, int luminance)
{
    TintRed = red;
    TintGreen = green;
    TintBlue = blue;
    TintLevel = opacity;
    TintLight = luminance;
    Flags &= ~kOver_HasLightLevel;
    Flags |= kOver_HasTint;
    MarkChanged();
}

void ScreenOverlay::SetLightLevel(int light_level)
{
    TintLevel = TintRed = TintGreen = TintBlue = 0;
    TintLight = light_level;
    Flags &= ~kOver_HasTint;
    Flags |= kOver_HasLightLevel;
    MarkChanged();
}

void ScreenOverlay::RemoveTint()
{
    Flags &= ~(kOver_HasTint | kOver_HasLightLevel);
    MarkChanged();
}

void ScreenOverlay::SetShader(int shader_id, int shader_handle)
{
    ShaderID = shader_id;
    ShaderHandle = shader_handle;
    MarkChanged();
}

void ScreenOverlay::RemoveShader()
{
    // release shader reference
    ccRemoveObjectHandle(GetShaderHandle());
    ShaderID = 0;
    ShaderHandle = 0;
    MarkChanged();
}

void ScreenOverlay::SetAsSpeech(int char_id, int timeout)
{
    SpeechCharacterID = char_id;
    Timeout = timeout;
}

ScriptOverlay *ScreenOverlay::CreateScriptObject()
{
    ScriptOverlay *script_overlay = new ScriptOverlay(ID);
    ScriptHandle = ccRegisterManagedObject(script_overlay, script_overlay);
    return script_overlay;
}

void ScreenOverlay::AssignScriptObject(ScriptOverlay *script_overlay)
{
    ScriptHandle = ccRegisterManagedObject(script_overlay, script_overlay);
}

void ScreenOverlay::DetachScriptObject()
{
    ScriptHandle = 0;
}

void ScreenOverlay::DisposeScriptObject()
{
    if (ScriptHandle <= 0)
        return; // invalid handle

    ScriptOverlay *script_overlay = static_cast<ScriptOverlay *>(ccGetObjectAddressFromHandle(ScriptHandle));
    if (script_overlay)
    {
        // Invalidate script object: this is required in case the object will
        // remain in script mem after disconnecting overlay from it
        script_overlay->Invalidate();
        ccAttemptDisposeObject(ScriptHandle);
        ScriptHandle = 0;
    }
}

void ScreenOverlay::SetRemoveCallback(PfnOverlayRemoved remove_cb)
{
    _removeCb = remove_cb;
}

void ScreenOverlay::OnRemove()
{
    SetImage(nullptr);
    RemoveShader();
    DisposeScriptObject();
    if (_removeCb)
        _removeCb(*this);
}

void ScreenOverlay::UpdateGraphicSpace(EngineServices &services)
{
    Bitmap *pic = GetImage(services);
    _gs = GraphicSpace(X, Y, SpriteAnchor,                      // origin
                       Size(pic->GetWidth(), pic->GetHeight()), // source sprite size
                       ScaledSize,
                       // real graphical aabb (maybe with extra offsets)
                       RectWH(SpriteOffset.X, SpriteOffset.Y, pic->GetWidth(), pic->GetHeight()), Rotation, Pivot,
                       PivotOffset, kOriginRule_Classic, GetFlip());
}

int ScreenOverlay::UpdateTimeout()
{
    if (Timeout > 0)
        Timeout--;
    return Timeout;
}

const ViewFrame *AnimatedOverlay::GetViewFrame(Game &game) const
{
    return &game.Views[View].Loops[Loop].Frames[Frame];
}

void AnimatedOverlay::Begin(int view, int loop, int frame, const ViewAnimateParams &params)
{
    View = view;
    Loop = loop;
    Frame = SetFirstAnimFrame(view, loop, frame, params.InitialDirection);
    Anim = params;
    CheckViewFrame(View, Loop, Frame, Anim.AudioVolume);
    AnimWait = Anim.Delay + Game::Current().Views[View].Loops[Loop].Frames[Frame].Delay;
}

bool AnimatedOverlay::UpdateOnce(Game &game)
{
    if (!Anim.IsValid())
        return false;

    const ViewAnimStep step = StepViewAnim(game, View, Loop, Frame, Anim, AnimWait);
    if (step == ViewAnimStep::NewFrame)
        CheckViewFrame(View, Loop, Frame, Anim.AudioVolume);
    return step != ViewAnimStep::End;
}

void AnimatedOverlay::Reset()
{
    View = -1;
    Loop = Frame = 0;
    Anim = {};
}
