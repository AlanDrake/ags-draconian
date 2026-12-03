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
// What the hardware-accelerated drivers (Direct3D 11, OpenGL) share: their bitmap's texture and render settings
// (VideoMemoryDDB), and the draw lists with the functions that fill, back up and walk them (VideoMemoryDriverT).
// The driver is the template's first parameter: the template reaches the driver's own drawing calls through it,
// not through a virtual call (each driver declares the template its friend). Included by the drivers only.
//
//=============================================================================
#pragma once

#include <cassert>
#include <memory>
#include <stack>
#include <utility>
#include <vector>

#include "gfx/ali3d_exception.h"
#include "gfx/bitmap.h"
#include "gfx/graphics_driver_base.h"
#include "util/math.h"
#include "util/matrix.h"

namespace AGS
{
namespace Engine
{

// A blend operation and its factors, named after neither API: each driver turns them into its own constants
enum BlendOp : uint8_t
{
    kBlendOp_Add,
    kBlendOp_Subtract,    // source - destination
    kBlendOp_RevSubtract, // destination - source
    kBlendOp_Min,
    kBlendOp_Max,
    kNumBlendOps
};

enum BlendFactor : uint8_t
{
    kBlendFactor_Zero,
    kBlendFactor_One,
    kBlendFactor_SrcColor,
    kBlendFactor_InvSrcColor,
    kBlendFactor_SrcAlpha,
    kBlendFactor_InvSrcAlpha,
    kBlendFactor_DestColor,
    kBlendFactor_InvDestColor,
    kBlendFactor_DestAlpha,
    kBlendFactor_InvDestAlpha,
    kNumBlendFactors
};

struct BlendFunc
{
    BlendOp Op;
    BlendFactor Src;
    BlendFactor Dst;
};

// How the hardware drivers fade a sprite of a blend mode whose blend state ignores the sprite's alpha:
// toward the color the blend leaves the destination unchanged with
enum BlendFade : uint8_t
{
    kBlendFade_None,
    kBlendFade_ToWhite, // Darken, Multiply, Burn
    kBlendFade_ToBlack  // Lighten, Screen, Exclusion, Dodge
};

// How a blend mode is drawn by the blend state of a hardware driver, and the exact formula a pixel shader takes
// in its place (one that reads the destination)
struct BlendModeDraw
{
    bool SetsRGB; // RGB replaces the default color blend (the source over the destination)
    BlendFunc RGB;
    bool SetsAlpha; // Alpha replaces the render target's alpha blend
    BlendFunc Alpha;
    bool AlphaTest;    // pixels of zero alpha are skipped; off for the Copy modes
    bool Twice;        // drawn twice: Dodge, whose blend state is half the real thing
    BlendFade Fade;    // the fade of the sprite's alpha that the blend state cannot do
    int ShaderFormula; // the formula's id in D3D11's standard pixel shader; 0 for none
};

// Indexed by Common::BlendMode
inline constexpr BlendModeDraw kBlendModeDraws[Common::kNumBlendModes] = {
    // Normal: the default blend
    {false, {}, false, {}, true, false, kBlendFade_None, 0},
    // Add (transparency = strength)
    {true, {kBlendOp_Add, kBlendFactor_SrcAlpha, kBlendFactor_One}, false, {}, true, false, kBlendFade_None, 1},
    // Darken
    {true, {kBlendOp_Min, kBlendFactor_One, kBlendFactor_One}, false, {}, true, false, kBlendFade_ToWhite, 2},
    // Lighten
    {true, {kBlendOp_Max, kBlendFactor_One, kBlendFactor_One}, false, {}, true, false, kBlendFade_ToBlack, 3},
    // Multiply
    {true, {kBlendOp_Add, kBlendFactor_Zero, kBlendFactor_SrcColor}, false, {}, true, false, kBlendFade_ToWhite, 4},
    // Screen
    {true, {kBlendOp_Add, kBlendFactor_One, kBlendFactor_InvSrcColor}, false, {}, true, false, kBlendFade_ToBlack, 5},
    // Burn: an approximation of linear burn; darker than it should be even when transparent
    {true,
     {kBlendOp_Subtract, kBlendFactor_DestColor, kBlendFactor_InvDestColor},
     false,
     {},
     true,
     false,
     kBlendFade_ToWhite,
     6},
    // Subtract (transparency = strength)
    {true, {kBlendOp_RevSubtract, kBlendFactor_SrcAlpha, kBlendFactor_One}, false, {}, true, false, kBlendFade_None, 7},
    // Exclusion
    {true,
     {kBlendOp_Add, kBlendFactor_InvDestColor, kBlendFactor_InvSrcColor},
     false,
     {},
     true,
     false,
     kBlendFade_ToBlack,
     8},
    // Dodge: a fake color dodge, half the strength of the real thing, so drawn twice
    {true, {kBlendOp_Add, kBlendFactor_DestColor, kBlendFactor_One}, false, {}, true, true, kBlendFade_ToBlack, 9},
    // The Copy modes: the render targets hold premultiplied alpha, so the color is copied as SrcAlpha, Zero;
    // the alpha test is off, or a source of zero alpha would be skipped
    // Copy
    {true,
     {kBlendOp_Add, kBlendFactor_SrcAlpha, kBlendFactor_Zero},
     true,
     {kBlendOp_Add, kBlendFactor_One, kBlendFactor_Zero},
     false,
     false,
     kBlendFade_None,
     0},
    // CopyRGB
    {true,
     {kBlendOp_Add, kBlendFactor_DestAlpha, kBlendFactor_Zero},
     true,
     {kBlendOp_Add, kBlendFactor_Zero, kBlendFactor_One},
     false,
     false,
     kBlendFade_None,
     0},
    // CopyAlpha: does not really work where the destination is not opaque, as its colors are premultiplied
    {true,
     {kBlendOp_Add, kBlendFactor_Zero, kBlendFactor_SrcAlpha},
     true,
     {kBlendOp_Add, kBlendFactor_One, kBlendFactor_Zero},
     false,
     false,
     kBlendFade_None,
     0},
};

// The blend modes that a pixel shader computes from a copy of the destination, the same code for both hardware
// drivers: BlendColor takes BlendModeDraw::ShaderFormula as its mode. Written with GLSL's names; the HLSL defines
// vec3, vec4 and mix as its own before it. Follows the software renderer (Common/gfx/blender.cpp):
//  - d is the destination color, s the source color, n the sprite's alpha;
//  - each result is mix(d, op(s, d), n); Add is d + s * n instead;
//  - BlendWithDestination then weights the result by the texel's own alpha, as _blender_mask_alpha32 does.
inline constexpr char kBlendShaderSrc[] = R"SHADER(
vec3 BlendColor(int mode, vec3 d, vec3 s, float n)
{
    if (mode == 1) return min(d + s * n, 1.0);                                          // Add
    if (mode == 2) return mix(d, min(s, d), n);                                         // Darken
    if (mode == 3) return mix(d, max(s, d), n);                                         // Lighten
    if (mode == 4) return mix(d, s * d, n);                                             // Multiply
    if (mode == 5) return mix(d, 1.0 - (1.0 - s) * (1.0 - d), n);                       // Screen
    if (mode == 6) return mix(d, clamp(s + d - 1.0, 0.0, 1.0), n);                      // Burn (linear)
    if (mode == 7) return mix(d, clamp(d - s, 0.0, 1.0), n);                            // Subtract
    if (mode == 8) return mix(d, s + d - 2.0 * s * d, n);                               // Exclusion
    return mix(d, clamp(d / max(1.0 - s, 1.0 / 255.0), 0.0, 1.0), n);                   // Dodge
}

// c: the sprite's color (lit, not premultiplied), sa: its texel's alpha, n: the sprite's alpha, d4: the destination
// pixel; has_alpha: the target holds premultiplied colors and an alpha channel (a render target)
vec4 BlendWithDestination(int mode, vec3 c, float sa, float n, vec4 d4, bool has_alpha)
{
    vec3 d = d4.rgb;
    if (has_alpha)
        d = (d4.a > 0.0) ? clamp(d4.rgb / d4.a, 0.0, 1.0) : vec3(0.0, 0.0, 0.0);
    vec3 r = BlendColor(mode, d, c, n);
    // the result stays premultiplied on a target that has alpha
    vec3 rgb = r * sa + d * (1.0 - sa);
    float a_out = has_alpha ? (1.0 - (1.0 - sa) * (1.0 - d4.a)) : d4.a;
    return vec4(rgb, a_out);
}
)SHADER";

// What a sprite is drawn with, the same for both hardware drivers: VideoMemoryDriverT::DescribeSprite fills it once
// per sprite; each driver turns it into its shader, constants and blend state
struct SpriteDraw
{
    int Alpha = 255;        // the batch's alpha times the sprite's, 0 to 255
    int TintSat = 0;        // the tint's saturation, 0 to 255; 0 for no tint
    float TintHSV[3] = {};  // the tint's hue (0 to 1), saturation and value, when TintSat > 0
    float TintAmount = 0.f; // TintSat as 0 to 1
    int LightLevel = 0;     // -255 to 255; 0 for none
    const BlendModeDraw *Blend = nullptr;
    bool Linear = false;              // smooth scaling of a resampled sprite: sampled linearly
    float QuadX = 0.f, QuadY = 0.f;   // the whole sprite's quad, its left-top corner in batch coordinates
    float RatioX = 1.f, RatioY = 1.f; // the quad's size per texture pixel
};

// One texture tile's quad, as glmex::transform2d takes it: its position from the middle of the render size (y up),
// its size (negative where flipped), its rotation in radians and its pivot
struct TileQuad
{
    float X, Y;
    float Width, Height;
    float Rotation;
    float PivotX, PivotY;
};


// A bitmap of a hardware-accelerated driver: a texture of type TTexture (shared with the texture cache), and how to
// draw it
template <class TTexture>
class VideoMemoryDDB : public BaseDDB
{
public:
    using TextureType = TTexture;

    uint32_t GetRefID() const override { return _data->ID; }
    bool IsValid() const override { return _data != nullptr; }
    void AttachData(std::shared_ptr<Texture> txdata, int txflags) override
    {
        _data = std::static_pointer_cast<TTexture>(txdata);
        _size = _data->Res;
        _scaledSize = _size;
        _colDepth = _data->Res.ColorDepth;
        _txFlags = txflags;
    }
    void DetachData() override { _data = nullptr; }

    bool GetUseResampler() const override { return _useResampler; }
    void SetStretch(int width, int height, bool use_resampler) override
    {
        _scaledSize = Size(width, height);
        _useResampler = use_resampler;
    }
    // Rotation is set in degrees clockwise, stored converted to radians
    void SetRotation(float degrees) override { _rotation = -Common::Math::DegreesToRadians(degrees); }

    TTexture *GetTexture() const { return _data.get(); }
    std::shared_ptr<TTexture> GetSharedTexture() const { return _data; }
    TextureRenderHint GetRenderHint() const { return _renderHint; }

protected:
    VideoMemoryDDB() = default;
    VideoMemoryDDB(int width, int height, int color_depth, int txflags)
    {
        _size = Size(width, height);
        _scaledSize = _size;
        _colDepth = color_depth;
        _txFlags = txflags;
    }

    std::shared_ptr<TTexture> _data;
    TextureRenderHint _renderHint = kTxHint_Normal;
    bool _useResampler = false;
};


// The draw lists of a hardware-accelerated driver and what fills, backs up and walks them. TDriver is the driver,
// TBitmap its VideoMemoryDDB, TBatch its sprite batch (a VMSpriteBatch with GetTarget and ResetTarget).
// The driver provides, for the template:
//   _currentBackbuffer        its backbuffer state, with RendSize and GetTarget()
//   SetRenderTarget(const TBatch *batch, Size &rend_sz, bool clear)   a batch's render target, or the backbuffer
//   SetScissor(const Rect &clip, bool render_on_texture), ResetScissor()
//   RenderSprite(const DrawListEntry *entry, const glm::mat4 &batch_matrix, const SpriteColorTransform &color,
//                const Size &rend_sz)    draws one sprite: called per sprite and frame
//   GetStageCallbackData()    what a plugin's stage callback receives
//   UpdateTextureRegion(tile, const Bitmap *bitmap, bool opaque)   copies a bitmap to one tile of a texture
template <class TDriver, class TBitmap, class TBatch>
class VideoMemoryDriverT : public VideoMemoryGraphicsDriver
{
public:
    ///////////////////////////////////////////////////////
    // Texture management
    //
    // Creates a "raw" DDB, without pixel initialization.
    IDriverDependantBitmap *CreateDDB() override;
    // Creates a "raw" DDB, without pixel initialization.
    IDriverDependantBitmap *CreateDDB(int width, int height, int color_depth, int txflags) override;
    void UpdateDDBFromBitmap(IDriverDependantBitmap *ddb, const Bitmap *bitmap) override;
    void DestroyDDB(IDriverDependantBitmap *ddb) override;
    void UpdateTexture(Texture *txdata, const Bitmap *bitmap, bool opaque) override;
    std::shared_ptr<Texture> GetTexture(IDriverDependantBitmap *ddb) override;

    ///////////////////////////////////////////////////////
    // Preparing a scene
    //
    void DrawSprite(int x, int y, IDriverDependantBitmap *ddb) override { DrawSprite(x, y, x, y, ddb); }
    // Adds sprite to the active batch, providing it's origin position and auxiliary
    // position of the left-top image corner in the same coordinate space
    void DrawSprite(int ox, int oy, int ltx, int lty, IDriverDependantBitmap *ddb) override;
    void AddRenderEvent(int evt, int param) override;
    void SetScreenFade(int red, int green, int blue) override;
    // Adds tint overlay fx to the active batch
    // TODO: redesign this to allow various post-fx per sprite batch?
    void SetScreenTint(int red, int green, int blue) override;
    void SetScreenShader(IShaderInstance *shinst) override;
    void RedrawLastFrame(uint32_t batch_skip_filter) override;

protected:
    using DrawListEntry = SpriteDrawListEntry<TBitmap>;

    IDriverDependantBitmap *CreateDDB(std::shared_ptr<Texture> txdata, int txflags) override;

    size_t GetLastDrawEntryIndex() override { return _spriteList.size(); }
    void InitSpriteBatch(size_t index, const SpriteBatchDesc &desc) override;
    void ResetAllBatches() override;
    void BackupDrawLists();
    void RestoreDrawLists();
    void ClearDrawBackups();
    // Mark certain sprite batches to be skipped at the next render
    void FilterSpriteBatches(uint32_t skip_filter);

    // Renders the sprite batches on the current backbuffer, and on the render targets of the batches that have one
    void RenderSpriteBatches();
    size_t RenderSpriteBatch(const TBatch &batch, size_t from, const Size &rend_sz);

    // What a sprite is drawn with, from its bitmap and its batch's color transform; called per sprite and frame
    static void DescribeSprite(const TBitmap &bitmap, int draw_x, int draw_y, const SpriteColorTransform &color,
                               bool smooth_scaling, SpriteDraw &draw);
    // The quad of one tile of the sprite's texture, centered on a render size of rend_sz
    static TileQuad GetTileQuad(const TBitmap &bitmap, const TextureTile &tile, const SpriteDraw &draw,
                                const Size &rend_sz);

    // Sprite batches (parent scene nodes)
    std::vector<TBatch> _spriteBatches;
    // List of sprites to render
    std::vector<DrawListEntry> _spriteList;
    // TODO: these draw list backups are needed only for the fade-in/out effects
    // find out if it's possible to reimplement these effects in main drawing routine.
    SpriteBatchDescs _backupBatchDescs;
    std::vector<std::pair<size_t, size_t>> _backupBatchRange;
    std::vector<TBatch> _backupBatches;
    std::vector<DrawListEntry> _backupSpriteList;
    // Texture for rendering in native resolution
    TBitmap *_nativeSurface = nullptr;
};


template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::RenderSpriteBatches()
{
    TDriver &drv = static_cast<TDriver &>(*this);
    assert(drv._currentBackbuffer);
    // Close unended batches, and issue a warning
    assert(_actSpriteBatch == UINT32_MAX);
    while (_actSpriteBatch != UINT32_MAX)
        EndSpriteBatch();

    if (_spriteBatchDesc.size() == 0)
    {
        return; // no batches - no render
    }

    // Render all the sprite batches with necessary transformations;
    // some of them may be rendered to a separate texture instead.
    // For these we save their IDs in a stack (rt_parents).
    // The top of the stack lets us know which batch's RT we are using.
    std::stack<uint32_t> rt_parents;
    const auto back_buffer = drv._currentBackbuffer->GetTarget();
    auto cur_rt = back_buffer;                       // current render target
    Size rend_sz = drv._currentBackbuffer->RendSize; // current rt surface size

    const size_t last_batch_to_rend = _spriteBatchDesc.size() - 1;
    for (size_t cur_bat = 0u, last_bat = 0u, cur_spr = 0u; last_bat <= last_batch_to_rend;)
    {
        const auto &batch = _spriteBatches[cur_bat];
        // Test if we are entering this batch (and not continuing after coming back from nested)
        const bool new_batch = cur_bat == last_bat;
        if (new_batch)
        {
            // If batch introduces a new render target, or the first using backbuffer, then remember it
            if (rt_parents.empty() || batch.RenderTarget)
                rt_parents.push(cur_bat); // push new RT parent
            else
                rt_parents.push(rt_parents.top()); // copy same current parent
        }

        // If this batch has ANY sprites in it at all (own, or nested),
        // then we would need to update render target; otherwise there's no need
        if (_spriteBatchRange[cur_bat].first < _spriteBatchRange[cur_bat].second)
        {
            // If render target is different in this batch, then set it up
            const auto &rt_parent = _spriteBatches[rt_parents.top()];
            const auto want_rt = rt_parent.GetTarget() ? rt_parent.GetTarget() : back_buffer;
            if (cur_rt != want_rt)
            {
                cur_rt = want_rt;
                drv.SetRenderTarget(&rt_parent, rend_sz, new_batch);
            }
        }

        // Render immediate batch sprites, if any, update cur_spr iterator;
        // we know that the batch has sprites, if next sprite in list belongs to it ("node" ref)
        if ((cur_spr < _spriteList.size()) && (cur_bat == _spriteList[cur_spr].node))
        {
            // Now set clip (scissor), and render sprites
            drv.SetScissor(batch.Viewport, (cur_rt != back_buffer));
            _stageMatrixes.World = batch.Matrix;
            _rendSpriteBatch = batch.ID;
            cur_spr = RenderSpriteBatch(batch, cur_spr, rend_sz);
            // at this point cur_spr iterator is updated past the last sprite in a sequence;
            // this may be the end of batch, but also may also be a beginning of a sub-batch
        }

        // Test if we're exiting current batch (and not going into nested ones):
        // if there's no sprites belonging to this batch (direct, or nested),
        // and if there's no nested batches (even if empty ones)
        const uint32_t was_bat = cur_bat;
        while ((cur_bat != UINT32_MAX) && (cur_spr >= _spriteBatchRange[cur_bat].second) &&
               ((last_bat == last_batch_to_rend) || (_spriteBatchDesc[last_bat + 1].Parent != cur_bat)))
        {
            rt_parents.pop(); // pop RT ref from the history
            // Back to the parent batch
            cur_bat = _spriteBatchDesc[cur_bat].Parent;
        }

        // If we stayed at the same batch, this means that there are still nested batches;
        // if there's no batches in the stack left, this means we got to move forward anyway.
        if ((was_bat == cur_bat) || (cur_bat == UINT32_MAX))
        {
            cur_bat = ++last_bat;
        }
    }

    drv.SetRenderTarget(nullptr, rend_sz, false);
    _rendSpriteBatch = UINT32_MAX;
    _stageMatrixes.World = _spriteBatches[0].Matrix;
    drv.ResetScissor();
}

template <class TDriver, class TBitmap, class TBatch>
size_t VideoMemoryDriverT<TDriver, TBitmap, TBatch>::RenderSpriteBatch(const TBatch &batch, size_t from,
                                                                       const Size &rend_sz)
{
    if (batch.Skip)
    {
        for (; (from < _spriteList.size()) && (_spriteList[from].node == batch.ID); ++from)
            ;
        return from;
    }

    for (; (from < _spriteList.size()) && (_spriteList[from].node == batch.ID); ++from)
    {
        const auto &e = _spriteList[from];
        if (e.skip)
            continue;

        switch (reinterpret_cast<uintptr_t>(e.ddb))
        {
        case DRAWENTRY_STAGECALLBACK:
            // raw-draw plugin support
            int sx, sy;
            if (auto *ddb = DoSpriteEvtCallback(e.x, static_cast<TDriver *>(this)->GetStageCallbackData(), sx, sy))
            {
                auto stage_entry = DrawListEntry(static_cast<TBitmap *>(ddb), batch.ID, sx, sy);
                static_cast<TDriver *>(this)->RenderSprite(&stage_entry, batch.Matrix, batch.Color, rend_sz);
            }
            break;
        default: static_cast<TDriver *>(this)->RenderSprite(&e, batch.Matrix, batch.Color, rend_sz); break;
        }
    }
    return from;
}

template <class TDriver, class TBitmap, class TBatch>
inline void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::DescribeSprite(const TBitmap &bitmap, int draw_x, int draw_y,
                                                                         const SpriteColorTransform &color,
                                                                         bool smooth_scaling, SpriteDraw &draw)
{
    draw.Alpha = (color.Alpha * bitmap.GetAlpha()) / 255;
    int tint_r, tint_g, tint_b;
    bitmap.GetTint(tint_r, tint_g, tint_b, draw.TintSat);
    if (draw.TintSat > 0)
    {
        rgb_to_hsv(tint_r, tint_g, tint_b, &draw.TintHSV[0], &draw.TintHSV[1], &draw.TintHSV[2]);
        draw.TintHSV[0] /= 360.0f; // In HSV, Hue is 0-360
        draw.TintAmount = (float)draw.TintSat / 255.0f;
    }
    draw.LightLevel = bitmap.GetLightLevel();
    const Common::BlendMode blend_mode = bitmap.GetBlendMode();
    draw.Blend = &kBlendModeDraws[(blend_mode >= 0 && blend_mode < Common::kNumBlendModes) ? blend_mode : 0];
    draw.Linear = smooth_scaling && bitmap.GetUseResampler() && (bitmap.GetSizeToRender() != bitmap.GetSize());

    // The whole sprite's quad, placed by its origin
    float width, height;
    bitmap.GetQuad(draw_x, draw_y, draw.QuadX, draw.QuadY, width, height);
    draw.RatioX = width / (float)bitmap.GetWidth();
    draw.RatioY = height / (float)bitmap.GetHeight();
}

template <class TDriver, class TBitmap, class TBatch>
inline TileQuad VideoMemoryDriverT<TDriver, TBitmap, TBatch>::GetTileQuad(const TBitmap &bitmap,
                                                                          const TextureTile &tile,
                                                                          const SpriteDraw &draw, const Size &rend_sz)
{
    const bool flip_x = (bitmap.GetFlip() & Common::kFlip_Horizontal) != 0;
    const bool flip_y = (bitmap.GetFlip() & Common::kFlip_Vertical) != 0;
    const float width = tile.width * draw.RatioX;
    const float height = tile.height * draw.RatioY;
    float x_offset, y_offset;
    if (flip_x)
        x_offset = (bitmap.GetWidth() - (tile.x + tile.width)) * draw.RatioX;
    else
        x_offset = tile.x * draw.RatioX;
    if (flip_y)
        y_offset = (bitmap.GetHeight() - (tile.y + tile.height)) * draw.RatioY;
    else
        y_offset = tile.y * draw.RatioY;

    TileQuad quad;
    quad.X = draw.QuadX + x_offset;
    quad.Y = draw.QuadY + y_offset;
    // Setup translation and scaling matrices
    quad.Width = width;
    quad.Height = height;
    if (flip_x)
    {
        // The usual transform changes 0..1 into 0..width
        // So first negate it (which changes 0..w into -w..0)
        quad.Width = -quad.Width;
        // and now shift it over to make it 0..w again
        quad.X += width;
    }
    if (flip_y)
    {
        quad.Height = -quad.Height;
        quad.Y += height;
    }
    // Center inside a rendering rect
    // FIXME: this should be a part of a projection matrix, afaik
    quad.X = (-(rend_sz.Width / 2.0f)) + quad.X;
    quad.Y = (rend_sz.Height / 2.0f) - quad.Y; // inverse axis

    // Setup rotation and pivot
    quad.Rotation = bitmap.GetRotation();
    const Pointf &pivot = bitmap.GetPivot();
    quad.PivotX = -(quad.Width * pivot.X);
    quad.PivotY = (quad.Height * pivot.Y);
    return quad;
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::InitSpriteBatch(size_t index, const SpriteBatchDesc &desc)
{
    using Common::Math::DegreesToRadians;
    namespace glmex = Common::glmex;
    // Render target size, depends on whether this batch will render to a
    // intermediate texture, or the final surface of _srcRect size.
    const Size rt_size =
        desc.RenderTarget ? Size(desc.RenderTarget->GetWidth(), desc.RenderTarget->GetHeight()) : _srcRect.GetSize();

    // Create transformation matrix for this batch
    const float pivot_x = -rt_size.Width * 0.5f + desc.SizeRef.Width * desc.Transform.Pivot.X;
    const float pivot_y = -rt_size.Height * 0.5f + desc.SizeRef.Height * desc.Transform.Pivot.Y;

    // Inverse transformation, because it should affect the textures drawn within this batch,
    // and these should be transitioned opposite to the scene's transition.
    const glm::mat4 inv_transform =
        glmex::make_inv_transform2d((float)desc.Transform.X, (float)-desc.Transform.Y, desc.Transform.ScaleX,
                                    desc.Transform.ScaleY, DegreesToRadians(desc.Transform.Rotate), pivot_x, -pivot_y);
    // Translate scaled node into Top-Left screen coordinates
    const float scaled_off_x = rt_size.Width * ((1.f - desc.Transform.ScaleX) * 0.5f);
    const float scaled_off_y = rt_size.Height * ((1.f - desc.Transform.ScaleY) * 0.5f);
    glm::mat4 model = glmex::translate(-scaled_off_x, -(-scaled_off_y));
    model = model * inv_transform;

    // Apply node flip: this is implemented as a negative scaling.
    // TODO: find out if possible to merge with normal scale
    float flip_sx = 1.f, flip_sy = 1.f;
    switch (desc.Flip)
    {
    case Common::kFlip_Vertical: flip_sx = -flip_sx; break;
    case Common::kFlip_Horizontal: flip_sy = -flip_sy; break;
    case Common::kFlip_Both:
        flip_sx = -flip_sx;
        flip_sy = -flip_sy;
        break;
    default: break;
    }
    glm::mat4 flip_matrix = glmex::scale(flip_sx, flip_sy);
    model = flip_matrix * model;

    // Also create separate viewport transformation matrix:
    // it will use a slightly different set of transforms,
    // because the viewport's coordinates origin is different from sprites.
    glm::mat4 mat_viewport =
        glmex::make_transform2d((float)desc.Transform.X, (float)desc.Transform.Y, desc.Transform.ScaleX,
                                desc.Transform.ScaleY, DegreesToRadians(desc.Transform.Rotate), pivot_x, -pivot_y);
    glm::mat4 vp_flip_off =
        glmex::translate(rt_size.Width * ((1.f - flip_sx) * 0.5f), rt_size.Height * ((1.f - flip_sy) * 0.5f));
    mat_viewport = flip_matrix * mat_viewport;
    mat_viewport = vp_flip_off * mat_viewport;

    // Apply parent batch's settings, if preset;
    // except when the new batch is started on a separate texture
    Rect viewport = desc.Viewport;
    if ((desc.Parent != UINT32_MAX) && !desc.RenderTarget)
    {
        const auto &parent = _spriteBatches[desc.Parent];
        // Combine sprite matrix with the parent's
        model = parent.Matrix * model;
        // Combine viewport's matrix with the parent's
        mat_viewport = parent.ViewportMat * mat_viewport;

        // Transform this node's viewport using (only!) parent's matrix,
        // and don't let child viewport go outside the parent's bounds.
        if (!viewport.IsEmpty())
        {
            viewport = glmex::full_transform(viewport, parent.ViewportMat);
            viewport = ClampToRect(parent.Viewport, viewport);
        }
        else
        {
            viewport = parent.Viewport;
        }
    }
    else if (viewport.IsEmpty())
    {
        viewport = RectWH(rt_size);
    }

    if (_spriteBatches.size() <= index)
        _spriteBatches.resize(index + 1);
    _spriteBatches[index] =
        TBatch(index, (TBitmap *)desc.RenderTarget, viewport, model, mat_viewport, desc.Transform.Color);

    // Preset stage screen for plugin raw drawing
    SetStageScreen(index, viewport.GetSize());
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::ResetAllBatches()
{
    _spriteBatches.clear();
    _spriteList.clear();
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::ClearDrawBackups()
{
    _backupBatchDescs.clear();
    _backupBatchRange.clear();
    _backupBatches.clear();
    _backupSpriteList.clear();
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::BackupDrawLists()
{
    _backupBatchDescs = _spriteBatchDesc;
    _backupBatchRange = _spriteBatchRange;
    _backupBatches = _spriteBatches;
    _backupSpriteList = _spriteList;
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::RestoreDrawLists()
{
    _spriteBatchDesc = _backupBatchDescs;
    _spriteBatchRange = _backupBatchRange;
    _spriteBatches = _backupBatches;
    _spriteList = _backupSpriteList;
    _actSpriteBatch = UINT32_MAX;
    _drawListsRestored = true;
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::FilterSpriteBatches(uint32_t skip_filter)
{
    if (skip_filter == 0)
        return;
    for (size_t i = 0; i < _spriteBatchDesc.size(); ++i)
    {
        if (_spriteBatchDesc[i].FilterFlags & skip_filter)
        {
            const auto range = _spriteBatchRange[i];
            for (size_t spr = range.first; spr < range.second; ++spr)
                _spriteList[spr].skip = true;
        }
    }
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::RedrawLastFrame(uint32_t skip_filter)
{
    RestoreDrawLists();
    FilterSpriteBatches(skip_filter);
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::DrawSprite(int ox, int oy, int /*ltx*/, int /*lty*/,
                                                              IDriverDependantBitmap *ddb)
{
    assert(_actSpriteBatch != UINT32_MAX);
    _spriteList.push_back(DrawListEntry((TBitmap *)ddb, _actSpriteBatch, ox, oy));
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::AddRenderEvent(int evt, int param)
{
    assert(_actSpriteBatch != UINT32_MAX);
    _spriteList.push_back(DrawListEntry(nullptr, _actSpriteBatch, evt, param));
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::DestroyDDB(IDriverDependantBitmap *ddb)
{
    // Remove deleted render target DDB from batches backup
    auto *txdata = ((TBitmap *)ddb)->GetTexture();
    if (txdata && txdata->RenderTarget)
    {
        for (auto &backup_rt : _backupBatches)
        {
            if (backup_rt.RenderTarget == ddb)
                backup_rt.ResetTarget();
        }
    }
    // Remove deleted DDB from spritelist backup
    for (auto &backup_spr : _backupSpriteList)
    {
        if (backup_spr.ddb == ddb)
            backup_spr.skip = true;
    }
    delete (TBitmap *)ddb;
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::UpdateDDBFromBitmap(IDriverDependantBitmap *ddb,
                                                                       const Bitmap *bitmap)
{
    // FIXME: what to do if texture is shared??
    TBitmap *target = (TBitmap *)ddb;
    UpdateTexture(target->GetTexture(), bitmap, target->IsOpaque());
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::UpdateTexture(Texture *txdata, const Bitmap *bitmap, bool opaque)
{
    const int color_depth = bitmap->GetColorDepth();
    if (bitmap->GetColorDepth() != txdata->Res.ColorDepth)
        throw Ali3DException("UpdateDDBFromBitmap: mismatched color depths");
    if (txdata->Res.Width != bitmap->GetWidth() || txdata->Res.Height != bitmap->GetHeight())
        throw Ali3DException("UpdateDDBFromBitmap: mismatched bitmap size");

    // Converting an 8-bit bitmap without a palette is a programming error; the conversion then uses
    // whatever palette Allegro has selected
    assert(color_depth != 8 || _indexedPalette);
    const bool use_palette = color_depth == 8 && _indexedPalette;
    if (use_palette)
        select_palette(_indexedPalette);

    auto *vm_data = reinterpret_cast<typename TBitmap::TextureType *>(txdata);
    for (auto &tile : vm_data->_tiles)
    {
        static_cast<TDriver *>(this)->UpdateTextureRegion(&tile, bitmap, opaque);
    }

    if (use_palette)
        unselect_palette();
}

template <class TDriver, class TBitmap, class TBatch>
IDriverDependantBitmap *VideoMemoryDriverT<TDriver, TBitmap, TBatch>::CreateDDB()
{
    return new TBitmap();
}

template <class TDriver, class TBitmap, class TBatch>
IDriverDependantBitmap *VideoMemoryDriverT<TDriver, TBitmap, TBatch>::CreateDDB(int width, int height, int color_depth,
                                                                                int txflags)
{
    using TTexture = typename TBitmap::TextureType;
    if (color_depth != GetCompatibleBitmapFormat(color_depth))
        throw Ali3DException("CreateDDB: bitmap color depth not supported");
    TBitmap *ddb = new TBitmap(width, height, color_depth, txflags);
    ddb->SetTexture(
        std::shared_ptr<TTexture>(reinterpret_cast<TTexture *>(CreateTexture(width, height, color_depth, txflags))));
    return ddb;
}

template <class TDriver, class TBitmap, class TBatch>
IDriverDependantBitmap *VideoMemoryDriverT<TDriver, TBitmap, TBatch>::CreateDDB(std::shared_ptr<Texture> txdata,
                                                                                int txflags)
{
    if (txdata->Res.ColorDepth != GetCompatibleBitmapFormat(txdata->Res.ColorDepth))
        throw Ali3DException("CreateDDB: bitmap color depth not supported");
    // Use the existing texture directly, do not allocate a new one
    TBitmap *ddb = new TBitmap(txdata->Res.Width, txdata->Res.Height, txdata->Res.ColorDepth, txflags);
    ddb->SetTexture(std::static_pointer_cast<typename TBitmap::TextureType>(txdata));
    return ddb;
}

template <class TDriver, class TBitmap, class TBatch>
std::shared_ptr<Texture> VideoMemoryDriverT<TDriver, TBitmap, TBatch>::GetTexture(IDriverDependantBitmap *ddb)
{
    return std::static_pointer_cast<Texture>((reinterpret_cast<TBitmap *>(ddb))->GetSharedTexture());
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::SetScreenFade(int red, int green, int blue)
{
    assert(_actSpriteBatch != UINT32_MAX);
    TBitmap *ddb = static_cast<TBitmap *>(MakeFx(red, green, blue));
    ddb->SetStretch(_spriteBatches[_actSpriteBatch].Viewport.GetWidth(),
                    _spriteBatches[_actSpriteBatch].Viewport.GetHeight(), false);
    ddb->SetAlpha(255);
    _spriteList.push_back(DrawListEntry(ddb, _actSpriteBatch, 0, 0));
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::SetScreenTint(int red, int green, int blue)
{
    assert(_actSpriteBatch != UINT32_MAX);
    if (red == 0 && green == 0 && blue == 0)
        return;
    TBitmap *ddb = static_cast<TBitmap *>(MakeFx(red, green, blue));
    ddb->SetStretch(_spriteBatches[_actSpriteBatch].Viewport.GetWidth(),
                    _spriteBatches[_actSpriteBatch].Viewport.GetHeight(), false);
    ddb->SetAlpha(128);
    _spriteList.push_back(DrawListEntry(ddb, _actSpriteBatch, 0, 0));
}

template <class TDriver, class TBitmap, class TBatch>
void VideoMemoryDriverT<TDriver, TBitmap, TBatch>::SetScreenShader(IShaderInstance *shinst)
{
    // TODO: expand this to not depend on whether we use a native-resolution surface or not;
    // ideally this setup has to be done outside of gfx driver
    if (_nativeSurface)
        _nativeSurface->SetShader(shinst);
}

} // namespace Engine
} // namespace AGS
