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
// ScreenOverlay is a simple sprite container with no advanced functions.
// Contains an id of a sprite, which may be either owned by overlay, or shared
// to whole game similar to how other objects use sprites.
// May logically exist either on UI or room layer.
//
// TODO: historically overlay objects contained an actual bitmap in them.
// This was remade into having a dynamic sprite allocated exclusively for
// overlay. But sprites do not have any kind of a ref count of their own
// (unless exported into script as DynamicSprite), so we have to keep an
// overlay's flag, which tells that the sprite it references must be deleted
// on overlay's disposal. This should be improved at some point, by devising
// a better kind of a sprite's ownership mechanic.
//
//=============================================================================
#pragma once

#include <climits>
#include <functional>
#include <memory>

#include "game/dynobj/script_overlay.h"
#include "game/runtime_defines.h"
#include "game/world/entity_state.h"
#include "gfx/gfx_def.h"
#include "gfx/graphicspace.h"
#include "util/string.h"

// Forward declaration
namespace AGS
{
namespace Common
{
class Bitmap;
class Stream;
class GraphicSpace;
template <typename T>
struct FieldTable;
} // namespace Common
} // namespace AGS
namespace AGS
{
namespace Engine
{
class IDriverDependantBitmap;
}
} // namespace AGS
struct EngineServices;

// Overlay behavior flags
// NOTE: currently serialized as uint16
enum OverlayFlags
{
    // kOver_PositionAtRoomXY is now redundant, but is kept for safety and backwards compat;
    // must be set strictly along with kOver_RoomLayer
    kOver_PositionAtRoomXY = 0x0002, // room-relative position
    kOver_RoomLayer = 0x0004,        // work in room layer (as opposed to UI)
    kOver_SpriteShared = 0x0008,     // reference shared sprite (as opposed to exclusive)
    kOver_AutoPosition = 0x0010,     // autoposition over a linked Character (speech)
    kOver_HasTint = 0x0020,
    kOver_HasLightLevel = 0x0040,
    kOver_Visible = 0x0100,
    kOver_AutoSize = 0x0200 // autoresize whenever the graphic changes
};

// Before 4.0: 1 (3.5.0.28) offset x,y; 2 (3.6.0.8) z, transparency; 3 (3.6.0.25) merged options into flags;
// 4 (3.6.1.8) don't save owned sprites (use dynamic sprites); 3060303 visible flag must be on by default;
// 3060304 text property
enum OverlaySvgVersion
{
    kOverSvgVersion_400 = 4000000,   // blend mode, etc
    kOverSvgVersion_40005 = 4000005, // no magic values stored in x,y
    kOverSvgVersion_40018 = 4000018, // shaders
    kOverSvgVersion_40024 = 4000024, // sync with 3.6.3.3 (visible flag on by default)
    kOverSvgVersion_40026 = 4000026, // sync with 3.6.3.4 (text property)
    kOverSvgVersion_40028 = 4000028, // autosize flag, scale field is valid
    kOverSvgVersion_40029 = 4000029, // rotation pivot
    kOverSvgVersion_40034 = 4000034, // opacity instead of transparency, full tint and light ranges
    kOverSvgVersion_Current = kOverSvgVersion_40034
};

// What an overlay is: its place, its graphic and how it is drawn, its timeout and its script object. ScreenOverlay
// holds it, with what the drawing of the overlay keeps.
struct ScreenOverlayState
{
    // Overlay's ID
    int ID = -1;
    int Flags = kOver_Visible | kOver_AutoSize; // OverlayFlags
    // Note that x,y are overlay's properties, that define its position in script;
    // but real drawn position is x + offx, y + offy;
    int X = 0;
    int Y = 0;
    int Sprite = 0;
    AGS::Common::SpriteTransformFlags SpriteTransform = AGS::Common::kSprTf_None;
    // Fixed sprite offset (translation);
    // also used as a border/padding offset for the tiled text windows
    Point SpriteOffset;
    // Graphic anchor (relative alignment)
    Pointf SpriteAnchor; // default: top-left
    // Relative rotation pivot
    Pointf Pivot = Pointf(0.5f, 0.5f); // default: center
    // Relative rotation pivot offset (in pixels)
    Point PivotOffset;
    // The size to stretch the texture to
    // TODO: figure out what to do with this, considering the "scale" property, keep or deprecate?
    Size DestSize;
    // at the moment this property is *merged* with the regular scale factor
    Pointf Scale = Pointf(1.f, 1.f);
    // Calculated final size, derived from scale & destination size
    Size ScaledSize;
    float Rotation = 0.f;
    int ZOrder = INT_MIN;
    int Opacity = 255;
    uint8_t TintRed = 0u;
    uint8_t TintGreen = 0u;
    uint8_t TintBlue = 0u;
    uint8_t TintLevel = 0u;
    int TintLight = 0; // -255 to 255 (comply to objects and characters)
    AGS::Common::BlendMode BlendMode = AGS::Common::kBlend_Normal;
    // TODO: a RAII wrapper over managed handle, that auto releases the reference
    int ShaderID = 0;
    int ShaderHandle = 0;
    // Timeout for automatic removal, 0 means disabled
    int Timeout = 0;
    // Optional textual description
    AGS::Common::String Text;
    // Index of a Character whose speech (blocking or bg) this overlay represents;
    // TODO: redesign this, store the overlay's reference in character instead,
    // overlay should not have such data as its member.
    int SpeechCharacterID = -1;
    int ScriptHandle = 0;

    // One row per field above (util/field_table.h); the struct stays an aggregate so that they can be counted
    static AGS::Common::FieldTable<ScreenOverlayState> Fields();
};

class ScreenOverlay : private ScreenOverlayState
{
public:
    typedef std::function<void(ScreenOverlay &over)> PfnOverlayRemoved;

    ScreenOverlay() = default;
    ScreenOverlay(int id) { ID = id; }
    // Makes an overlay of a state, with the values derived from it computed
    explicit ScreenOverlay(const ScreenOverlayState &state);
    ScreenOverlay(ScreenOverlay &&);
    ~ScreenOverlay();

    ScreenOverlay &operator=(ScreenOverlay &&);

    // The overlay's state, which a save holds
    const ScreenOverlayState &GetState() const { return *this; }

    int GetID() const { return ID; }
    int GetX() const { return X; }
    int GetY() const { return Y; }
    // Get position of a overlay's sprite (may be displayed with an offset relative to overlay's pos)
    // FIXME: rethink this method's purpose, as this does not account for full transform (scaling, rotate)
    Point GetDrawPos() const { return Point(X + SpriteOffset.X, Y + SpriteOffset.Y); }
    const Pointf &GetSpriteAnchor() const { return SpriteAnchor; }
    const Point &GetSpriteOffset() const { return SpriteOffset; }
    const Size &GetDestinationSize() const { return DestSize; }
    int GetDestinationWidth() const { return DestSize.Width; }
    int GetDestinationHeight() const { return DestSize.Height; }
    Pointf GetScale() const { return Scale; }
    const Size &GetScaledSize() const { return ScaledSize; }
    int GetScaledWidth() const { return ScaledSize.Width; }
    int GetScaledHeight() const { return ScaledSize.Height; }
    float GetRotation() const { return Rotation; }
    const Pointf &GetPivot() const { return Pivot; }
    const Point &GetPivotOffset() const { return PivotOffset; }
    Pointf GetEffectivePivot() const;
    bool IsSpriteShared() const { return (Flags & kOver_SpriteShared) != 0; }
    bool IsAutoPosition() const { return (Flags & kOver_AutoPosition) != 0; }
    bool IsAutoSize() const { return (Flags & kOver_AutoSize) != 0; }
    bool IsRoomLayer() const { return (Flags & kOver_RoomLayer) != 0; }
    bool IsVisible() const { return (Flags & kOver_Visible) != 0; }
    int GetOpacity() const { return Opacity; }
    AGS::Common::BlendMode GetBlendMode() const { return BlendMode; }
    AGS::Common::GraphicFlip GetFlip() const { return AGS::Common::GfxDef::GetFlipFromFlags(SpriteTransform); }
    bool HasTint() const { return (Flags & kOver_HasTint) != 0; }
    bool HasLightLevel() const { return (Flags & kOver_HasLightLevel) != 0; }
    int GetTintLevel() const { return TintLevel; }
    int GetTintR() const { return TintRed; }
    int GetTintG() const { return TintGreen; }
    int GetTintB() const { return TintBlue; }
    int GetTintLight() const { return TintLight; }
    int GetZOrder() const { return ZOrder; }
    // Gets actual overlay's image
    AGS::Common::Bitmap *GetImage(EngineServices &services) const;
    // Get this overlay's sprite id
    int GetSpriteNum() const { return Sprite; }
    // Get this overlay's graphic's dimensions (unscaled)
    Size GetGraphicSize() const;
    const AGS::Common::String &GetText() const { return Text; }
    // Gets shader id
    int GetShaderID() const { return ShaderID; }
    // Gets script shader's managed handle
    int GetShaderHandle() const { return ShaderHandle; }
    int GetTimeout() const { return Timeout; }
    int GetCharacterRef() const { return SpeechCharacterID; }
    int GetScriptHandle() const { return ScriptHandle; }
    void SetRoomLayer(bool on)
    {
        on ? Flags |= (kOver_RoomLayer | kOver_PositionAtRoomXY) : Flags &= ~(kOver_RoomLayer | kOver_PositionAtRoomXY);
    }
    void SetVisible(bool on) { on ? Flags |= kOver_Visible : Flags &= ~kOver_Visible; }
    // Assigns an automatic alignment to the given character's pos
    void SetAutoPosition(int for_character, int x = 0, int y = 0);
    // Assigns a fixed position in the current space (screen or room coordinates)
    void SetFixedPosition(int x, int y);
    // Sets whether the overlay should resize itself whenever the graphic changes
    void SetAutoSize(bool auto_size);
    void SetSpriteAnchor(const Pointf &anchor);
    void SetSpriteOffset(const Point &offset);
    void SetDestinationSize(int w, int h);
    void SetScale(float sx, float sy);
    void SetRotation(float rotation);
    void SetPivot(const Pointf &pivot);
    void SetPivotOffset(const Point &pivot_offset);
    // Assigns a shader to overlay
    void SetZOrder(int zorder);
    // Assigns an exclusive image to this overlay; the image will be stored as a dynamic sprite
    // in a sprite cache, but owned by this overlay and therefore disposed at its disposal
    void SetImage(std::unique_ptr<AGS::Common::Bitmap> pic);
    void SetImage(std::unique_ptr<AGS::Common::Bitmap> pic, int offx, int offy);
    // Assigns a shared sprite to this overlay
    void SetSpriteNum(int sprnum);
    void SetSpriteNum(int sprnum, int offx, int offy);
    // Sets this overlay's description
    void SetText(const AGS::Common::String &text);
    // Assigns flip setting
    void SetFlip(AGS::Common::GraphicFlip flip);
    // Assigns overlay opacity (0 - 255)
    void SetOpacity(int alpha);
    // Assigns blend mode
    void SetBlendMode(AGS::Common::BlendMode blend_mode);
    // Assigns tint settings
    void SetTint(int red, int green, int blue, int opacity, int luminance);
    // Assigns light level
    void SetLightLevel(int light_level);
    // Removes tint and light level
    void RemoveTint();
    // Assigns a shader to overlay
    void SetShader(int shader_id, int shader_handle);
    // Removes a shader reference
    void RemoveShader();
    // Assigns a role of character's speech
    void SetAsSpeech(int char_id, int timeout);
    // Creates a script object associated with this overlay.
    ScriptOverlay *CreateScriptObject();
    // Registers the provided script object, and attaches to this overlay
    // TODO: revise this, not a particularly secure design.
    void AssignScriptObject(ScriptOverlay *scover);
    // Resets script object handle (script object will remain in script memory)
    void DetachScriptObject();
    // Sets a callback to run whenever overlay's Dispose method is called
    void SetRemoveCallback(PfnOverlayRemoved remove_cb);

    // Disposes overlay's resources. Disposes script object (if one was created).
    // Calls remove callback, if one is set.
    // TODO: revise this, figure out if it's safe to call one from destructor,
    // might need to double check the ScreenOverlay's removal from storage
    void OnRemove();
    // Recalculates overlay's transform matrix and AABB
    void UpdateGraphicSpace(EngineServices &services);
    // Decrements timeout by one tick
    int UpdateTimeout();

    // Returns Overlay's graphic space params
    inline const AGS::Common::GraphicSpace &GetGraphicSpace() const { return _gs; }

    // Tells if Overlay has graphically changed recently
    bool HasChanged() const { return _hasChanged; }
    // Manually marks overlay as graphically changed
    void MarkChanged() { _hasChanged = true; }
    // Clears changed flag
    void ClearChanged() { _hasChanged = false; }
    // Marks that the overlay's image has changed and the texture has to be updated
    void MarkImageChanged();

    // Reads an overlay in the legacy save format (the "Overlays" component)
    void ReadFromSavegame(AGS::Common::Stream *in, int32_t cmp_ver);

private:
    // Computes the values derived from the state (ScaledSize), as a restored overlay has them
    void UpdateDerivedValues();
    void ResetImage(bool reset_size);
    void ResizeToImage();
    // Disposes an associated script object, if one was created earlier;
    // releases internal reference if one was made
    // (script object may exist while there are user refs)
    void DisposeScriptObject();

    ScreenOverlay(const ScreenOverlay &) = default;
    ScreenOverlay &operator=(const ScreenOverlay &) = default;

    PfnOverlayRemoved _removeCb;

    AGS::Common::GraphicSpace _gs;
    bool _hasChanged = false;
};


enum AnimatedOverlayFlags
{
    kAnimOver_PauseWithGame = 0x0001
};

enum AnimOverlaySvgVersion
{
    kAnimOverSvgVersion_40024 = 4000024, // initial
};

class Game;
struct ViewFrameDef;
using ViewFrame = ViewFrameDef;

// The view animation of an overlay: which overlay, how it animates (AnimatedOverlayFlags) and where it is in the view
// (the base: Loop, Frame, AnimWait, which is the game loops left before the next frame, and Anim)
struct AnimatedOverlayState : public ViewAnimState
{
    int OverlayID = -1;
    uint32_t Flags = 0u; // AnimatedOverlayFlags
    // current animation status
    int View = -1;

    // One row per field above and one for the base (util/field_table.h); the struct stays an aggregate so that they can
    // be counted
    static AGS::Common::FieldTable<AnimatedOverlayState> Fields();
};

class AnimatedOverlay : private AnimatedOverlayState
{
public:
    AnimatedOverlay() = default;
    AnimatedOverlay(int over_id, uint32_t flags)
    {
        OverlayID = over_id;
        Flags = flags;
    }
    // Makes an animation of a state
    explicit AnimatedOverlay(const AnimatedOverlayState &state) : AnimatedOverlayState(state) {}

    // The animation's state, which a save holds
    const AnimatedOverlayState &GetState() const { return *this; }

    int GetOverID() const { return OverlayID; }
    bool IsAnimating() const { return Anim.IsValid(); }
    bool GetPauseWithGame() const { return (Flags & kAnimOver_PauseWithGame) != 0; }
    int GetView() const { return View; }
    int GetLoop() const { return Loop; }
    int GetFrame() const { return Frame; }
    const ViewFrame *GetViewFrame(Game &game) const;

    void Begin(int view, int loop, int frame, const ViewAnimateParams &params);
    bool UpdateOnce(Game &game);
    void Reset();

    // Reads an animation in the legacy save format (the "AnimatedOverlays" component)
    void ReadFromSavegame(AGS::Common::Stream *in, int cmp_ver);
};
