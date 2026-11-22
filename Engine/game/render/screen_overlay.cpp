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

// What ScreenOverlay::WriteToSavegame writes is saved; the scaled size is computed from the destination size and the
// scale (UpdateDerivedValues)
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

// What AnimatedOverlay::WriteToSavegame writes, all of it saved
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

void ScreenOverlay::SetZOrder(int zorder)
{
    ZOrder = zorder;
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

void ScreenOverlay::SetImage(std::unique_ptr<Common::Bitmap> pic, int offx, int offy)
{
    SetImage(std::move(pic));
    if (Sprite > 0)
    {
        SpriteOffset = Point(offx, offy);
    }
}

void ScreenOverlay::SetSpriteNum(int sprnum)
{
    Game &game = Game::Current();
    ResetImage(IsAutoSize());

    assert(sprnum >= 0 && static_cast<uint32_t>(sprnum) < game.SpriteInfos.size());
    if (sprnum < 0 || static_cast<uint32_t>(sprnum) >= game.SpriteInfos.size())
        return;

    Flags |= kOver_SpriteShared;
    Sprite = sprnum;
    if (IsAutoSize())
        ResizeToImage();
    MarkChanged();
}

void ScreenOverlay::SetSpriteNum(int sprnum, int offx, int offy)
{
    SetSpriteNum(sprnum);
    if (Sprite > 0)
    {
        SpriteOffset = Point(offx, offy);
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
    ScriptOverlay *scover = new ScriptOverlay(ID);
    ScriptHandle = ccRegisterManagedObject(scover, scover);
    return scover;
}

void ScreenOverlay::AssignScriptObject(ScriptOverlay *scover)
{
    ScriptHandle = ccRegisterManagedObject(scover, scover);
}

void ScreenOverlay::DetachScriptObject()
{
    ScriptHandle = 0;
}

void ScreenOverlay::DisposeScriptObject()
{
    if (ScriptHandle <= 0)
        return; // invalid handle

    ScriptOverlay *scover = static_cast<ScriptOverlay *>(ccGetObjectAddressFromHandle(ScriptHandle));
    if (scover)
    {
        // Invalidate script object: this is required in case the object will
        // remain in script mem after disconnecting overlay from it
        scover->Invalidate();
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
                       PivotOffset);
}

int ScreenOverlay::UpdateTimeout()
{
    if (Timeout > 0)
        Timeout--;
    return Timeout;
}

void ScreenOverlay::ReadFromSavegame(Stream *in, int32_t cmp_ver)
{
    ResetImage(true);

    in->ReadInt32(); // ddb 32-bit pointer value (nasty legacy format)
    // overlay images are saved as a part of the dynamic sprite set
    Sprite = in->ReadInt32();
    ID = in->ReadInt32();
    X = in->ReadInt32();
    Y = in->ReadInt32();
    Timeout = in->ReadInt32();
    SpeechCharacterID = in->ReadInt32();
    ScriptHandle = in->ReadInt32();
    Flags = in->ReadInt16();

    int offx = in->ReadInt32();
    int offy = in->ReadInt32();
    SpriteOffset = Point(offx, offy);
    ZOrder = in->ReadInt32();
    Opacity = in->ReadInt32();
    DestSize.Width = in->ReadInt32();
    DestSize.Height = in->ReadInt32();
    if (cmp_ver >= kOverSvgVersion_40026)
    {
        Text = StrUtil::ReadString(in);
    }

    if (cmp_ver < kOverSvgVersion_40024)
    {
        Flags |= kOver_Visible;
    }
    if (cmp_ver < kOverSvgVersion_40028)
    {
        Flags |= kOver_AutoSize;
    }

    BlendMode = (Common::BlendMode)in->ReadInt32();
    // Reserved for colour options
    in->ReadInt32(); // colour flags
    // tint rgb + s (4 uint8)
    TintRed = in->ReadInt8();
    TintGreen = in->ReadInt8();
    TintBlue = in->ReadInt8();
    TintLevel = in->ReadInt8();
    TintLight = in->ReadInt32(); // tint light (or light level)
    // Reserved for transform options
    SpriteTransform = (SpriteTransformFlags)in->ReadInt32(); // sprite transform flags1
    in->ReadInt32();                                         // sprite transform flags2
    Scale.X = in->ReadFloat32();                             // transform scale x
    Scale.Y = in->ReadFloat32();                             // transform scale y
    in->ReadInt32();                                         // transform skew x
    in->ReadInt32();                                         // transform skew y
    Rotation = in->ReadFloat32();                            // transform rotate
    float px = in->ReadFloat32();                            // sprite pivot x
    float py = in->ReadFloat32();                            // sprite pivot y
    float ax = in->ReadFloat32();                            // sprite anchor x
    float ay = in->ReadFloat32();                            // sprite anchor y
    SpriteAnchor = Pointf(ax, ay);
    Pivot = Pointf(px, py);

    // Some of the fields above were not valid in previous versions,
    // and value 0 cannot be default either.
    if (cmp_ver < kOverSvgVersion_40028)
    {
        Scale = Pointf(1.f, 1.f);
    }

    if (cmp_ver >= kOverSvgVersion_40018)
    {
        ShaderID = in->ReadInt32();
        ShaderHandle = in->ReadInt32();
        // valid since kOverSvgVersion_40029
        int pivot_offx = in->ReadInt32();
        int pivot_offy = in->ReadInt32();
        PivotOffset = Point(pivot_offx, pivot_offy);
    }
    else
    {
        ShaderID = 0;
        ShaderHandle = 0;
        SpriteOffset = Point();
    }

    if (cmp_ver < kOverSvgVersion_40029)
    {
        Pivot = Pointf(0.5f, 0.5f);
        PivotOffset = Point();
    }

    // Upgrade legacy transparency, tint and light ranges
    if (cmp_ver < kOverSvgVersion_40034)
    {
        Opacity = GfxDef::LegacyTrans255ToAlpha255(Opacity);
        if (HasTint())
        {
            TintLevel = static_cast<uint8_t>(GfxDef::Value100ToValue255(TintLevel));
            TintLight = GfxDef::Value250ToValue255(TintLight);
        }
        else if (HasLightLevel())
        {
            TintLight = GfxDef::Value100ToValue255(TintLight);
        }
    }

    // Convert magic x,y values from the older saves
    if (cmp_ver < kOverSvgVersion_40005)
    {
        const int OVR_AUTOPLACE = 30000;
        if (!IsRoomLayer() && (X == OVR_AUTOPLACE))
        {
            SetAutoPosition(Y); // character index was stored in y
        }
    }

    // Recalculate derived values
    UpdateDerivedValues();
}

void ScreenOverlay::WriteToSavegame(Stream *out) const
{
    out->WriteInt32(0);      // ddb 32-bit pointer value (nasty legacy format)
    out->WriteInt32(Sprite); // sprite id
    out->WriteInt32(ID);
    out->WriteInt32(X);
    out->WriteInt32(Y);
    out->WriteInt32(Timeout);
    out->WriteInt32(SpeechCharacterID);
    out->WriteInt32(ScriptHandle);
    out->WriteInt16(Flags);
    // since cmp_ver = 1
    out->WriteInt32(SpriteOffset.X);
    out->WriteInt32(SpriteOffset.Y);
    // since cmp_ver = 2
    out->WriteInt32(ZOrder);
    out->WriteInt32(Opacity);
    out->WriteInt32(DestSize.Width);
    out->WriteInt32(DestSize.Height);
    // kOverSvgVersion_40026
    StrUtil::WriteString(Text, out);
    // kOverSvgVersion_400
    out->WriteInt32(BlendMode);
    // Reserved for colour options
    out->WriteInt32(0); // colour flags
    // tint rgb + s (4 uint8)
    out->WriteInt8(TintRed);
    out->WriteInt8(TintGreen);
    out->WriteInt8(TintBlue);
    out->WriteInt8(TintLevel);
    out->WriteInt32(TintLight); // tint light (or light level)
    // Reserved for transform options
    out->WriteInt32(SpriteTransform);  // sprite transform flags1
    out->WriteInt32(0);                // sprite transform flags2
    out->WriteFloat32(Scale.X);        // transform scale x
    out->WriteFloat32(Scale.Y);        // transform scale y
    out->WriteInt32(0);                // transform skew x
    out->WriteInt32(0);                // transform skew y
    out->WriteFloat32(Rotation);       // transform rotate
    out->WriteFloat32(Pivot.X);        // sprite pivot x
    out->WriteFloat32(Pivot.Y);        // sprite pivot y
    out->WriteFloat32(SpriteAnchor.X); // sprite anchor x
    out->WriteFloat32(SpriteAnchor.Y); // sprite anchor y
    // kOverSvgVersion_40018
    out->WriteInt32(ShaderID);
    out->WriteInt32(ShaderHandle);
    // valid since kOverSvgVersion_40029
    out->WriteInt32(PivotOffset.X);
    out->WriteInt32(PivotOffset.Y);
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

    if (AnimWait > 0)
    {
        AnimWait--;
        return true;
    }
    if (!CycleViewAnim(game, View, Loop, Frame, Anim))
        return false;
    CheckViewFrame(View, Loop, Frame, Anim.AudioVolume);
    AnimWait = Anim.Delay + game.Views[View].Loops[Loop].Frames[Frame].Delay;
    return true;
}

void AnimatedOverlay::Reset()
{
    View = -1;
    Loop = Frame = 0;
    Anim = {};
}

void AnimatedOverlay::ReadFromSavegame(Common::Stream *in, int cmp_ver)
{
    // Overlay's id and current view state
    OverlayID = in->ReadInt32();
    Flags = static_cast<uint32_t>(in->ReadInt32());
    View = in->ReadInt16();
    Loop = in->ReadInt16();
    Frame = in->ReadInt16();

    // Animation properties and flow state
    AnimFlowStyle anim_flow = static_cast<AnimFlowStyle>(in->ReadInt8());
    AnimFlowDirection anim_dir_initial = static_cast<AnimFlowDirection>(in->ReadInt8());
    AnimFlowDirection anim_dir_current = static_cast<AnimFlowDirection>(in->ReadInt8());
    in->ReadInt8(); // reserved to fill int32
    int anim_delay = in->ReadInt16();
    AnimWait = in->ReadInt16();
    int anim_volume = in->ReadInt8();
    in->ReadInt8(); // reserved to fill int32
    in->ReadInt8();
    in->ReadInt8();

    Anim = ViewAnimateParams(anim_flow, anim_dir_initial, anim_dir_current, anim_delay, anim_volume);
}

void AnimatedOverlay::WriteToSavegame(Common::Stream *out) const
{
    out->WriteInt32(OverlayID);
    out->WriteInt32(Flags);
    out->WriteInt16(View);
    out->WriteInt16(Loop);
    out->WriteInt16(Frame);
    out->WriteInt8(Anim.Flow);
    out->WriteInt8(Anim.InitialDirection);
    out->WriteInt8(Anim.Direction);
    out->WriteInt8(0); // reserved to fill int32
    out->WriteInt16(Anim.Delay);
    out->WriteInt16(AnimWait);
    out->WriteInt8(static_cast<uint8_t>(Anim.AudioVolume));
    out->WriteInt8(0); // reserved to fill int32
    out->WriteInt8(0);
    out->WriteInt8(0);
}
