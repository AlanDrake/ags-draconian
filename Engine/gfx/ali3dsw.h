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
// Software graphics factory, draws raw bitmaps onto a virtual screen,
// converts to SDL_Texture and finally presents with SDL_Renderer.
//
// TODO: replace nearest-neighbour software filter with SDL's own accelerated
// scaling, maybe add more filter types if SDL renderer supports them.
// Only keep Hqx filter as a software option (might need to change how the
// filter code works).
//
//=============================================================================
#pragma once
#include <memory>

#include <SDL.h>

#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "gfx/gfxdriverbase.h"
#include "gfx/gfxdriverfactorybase.h"
#include "gfx/gfxfilter_sdl_renderer.h"
#include "platform/platform.h"
#include "util/math.h"

namespace AGS
{
namespace Engine
{
namespace ALSW
{

using AGS::Common::Bitmap;

class ALSoftwareBitmap final : public BaseDDB
{
public:
    uint32_t GetRefID() const override { return UINT32_MAX /* not supported */; }

    bool IsValid() const override { return _bmp != nullptr; }
    void AttachData(std::shared_ptr<Texture> txdata, int txflags) override { /* not supported */ }
    void DetachData() override { _bmp = nullptr; }

    // Rotation is set in degrees clockwise
    void SetRotation(float rotation) override { _rotation = rotation; }
    // Software renderer expects DDBs to have tint already applied
    void SetLightLevel(int /*light_level*/) override {}
    void SetTint(int /*red*/, int /*green*/, int /*blue*/, int /*tint_saturation*/) override {}

    ALSoftwareBitmap() = default;

    ALSoftwareBitmap(int width, int height, int color_depth, int txflags)
    {
        _size = Size(width, height);
        _scaledSize = _size;
        _colDepth = color_depth;
        _txFlags = txflags;
    }

    ALSoftwareBitmap(Bitmap *bmp, int txflags)
    {
        _bmp = bmp;
        _size = bmp->GetSize();
        _scaledSize = _size;
        _colDepth = bmp->GetColorDepth();
        _txFlags = txflags;
    }

    ~ALSoftwareBitmap() override = default;

    Bitmap *GetBitmap() const { return _bmp; }

    void SetBitmap(Bitmap *bmp)
    {
        _bmp = bmp;
        _size = bmp->GetSize();
        _colDepth = bmp->GetColorDepth();
    }

private:
    Bitmap *_bmp = nullptr;
};


class SDLRendererGfxModeList : public IGfxModeList
{
public:
    SDLRendererGfxModeList(const std::vector<DisplayMode> &modes) : _modes(modes) {}

    int GetModeCount() const override { return _modes.size(); }

    bool GetMode(int index, DisplayMode &mode) const override
    {
        if (index >= 0 && (size_t)index < _modes.size())
        {
            mode = _modes[index];
            return true;
        }
        return false;
    }

private:
    std::vector<DisplayMode> _modes;
};


typedef SpriteDrawListEntry<ALSoftwareBitmap> ALDrawListEntry;
// Software renderer's sprite batch
struct ALSpriteBatch
{
    uint32_t ID = 0u;
    // Clipping viewport, also used as a destination for blitting optional Surface;
    // in *relative* coordinates to parent surface.
    Rect Viewport;
    // Optional model transformation, to be applied to each sprite
    SpriteTransform Transform;
    // Intermediate surface which will be drawn upon and transformed if necessary
    std::shared_ptr<Bitmap> Surface;
    // Helper surface: in case more than one transformation is required
    std::unique_ptr<Bitmap> HelpSurface;
    // Whether surface is a parent surface's region (e.g. virtual screen)
    bool IsParentRegion = false;
    // Tells whether the surface is treated as opaque or transparent
    bool Opaque = false;
};
typedef std::vector<ALSpriteBatch> ALSpriteBatches;


class SDLRendererGraphicsDriver : public GraphicsDriverBase
{
public:
    SDLRendererGraphicsDriver();
    ~SDLRendererGraphicsDriver() override;

    ///////////////////////////////////////////////////////
    // Identification
    //
    const char *GetDriverID() override { return "Software"; }
    const char *GetDriverName() override { return "SDL 2D Software renderer"; }

    ///////////////////////////////////////////////////////
    // Attributes
    //
    bool RequiresFullRedrawEachFrame() override { return false; }
    bool HasAcceleratedTransform() override { return false; }
    bool UsesMemoryBackBuffer() override { return true; }
    bool ShouldReleaseRenderTargets() override { return false; }

    ///////////////////////////////////////////////////////
    // Miscellaneous setup
    //
    void SetGlobalShaderConstants(const GlobalShaderConstants &constants) override { /* not supported */ }

    ///////////////////////////////////////////////////////
    // Mode initialization
    //
    bool SetDisplayMode(const DisplayMode &mode) override;
    void UpdateDeviceScreen(const Size &screen_sz) override;
    bool SetNativeResolution(const GraphicResolution &native_res) override;
    bool SetRenderFrame(const Rect &dst_rect) override;
    int GetDisplayDepthForNativeDepth(int native_color_depth) const override;
    IGfxModeList *GetSupportedModeList(int display_index, int color_depth) override;
    bool IsModeSupported(const DisplayMode &mode) override;
    PGfxFilter GetGraphicsFilter() const override;

    typedef std::shared_ptr<SDLRendererGfxFilter> PSDLRenderFilter;
    void SetGraphicsFilter(PSDLRenderFilter filter);
    void UnInit();

    ///////////////////////////////////////////////////////
    // Miscellaneous setup
    //
    bool DoesSupportVsyncToggle() override { return (SDL_VERSION_ATLEAST(2, 0, 18)) && _capsVsync; }
    void RenderSpritesAtScreenResolution(bool /*enabled*/) override {}
    void UseSmoothScaling(bool /*enabled*/) override {}
    bool SupportsGammaControl() override;
    void SetGamma(int new_gamma) override;

    ///////////////////////////////////////////////////////
    // Texture management
    //
    int GetCompatibleBitmapFormat(int color_depth) override;
    // Returns available texture memory in bytes, or 0 if this query is not supported
    uint64_t GetAvailableTextureMemory() override { return 0; /* not using textures for sprites anyway */ }
    IDriverDependantBitmap *CreateDDB() override;
    IDriverDependantBitmap *CreateDDB(int width, int height, int color_depth, int txflags) override;
    IDriverDependantBitmap *CreateDDB(std::shared_ptr<Texture> txdata, int txflags) override
    {
        return nullptr; /* not supported */
    }
    IDriverDependantBitmap *CreateDDBFromBitmap(const Bitmap *bitmap, int txflags) override;
    IDriverDependantBitmap *CreateRenderTargetDDB(int width, int height, int color_depth, int txflags) override;
    void UpdateDDBFromBitmap(IDriverDependantBitmap *ddb, const Bitmap *bitmap) override;
    void DestroyDDB(IDriverDependantBitmap *ddb) override;

    Texture *CreateTexture(int, int, int, int) override { return nullptr; /* not supported */ }
    Texture *CreateTexture(const Bitmap *, int) override { return nullptr; /* not supported */ }
    void UpdateTexture(Texture *txdata, const Bitmap *, bool) override { /* not supported */ }
    std::shared_ptr<Texture> GetTexture(IDriverDependantBitmap *ddb) override { return nullptr; /* not supported */ }

    ///////////////////////////////////////////////////////
    // Shader management
    //
    const char *GetShaderPrecompiledExtension() override { return ""; }
    const char *GetShaderSourceExtension() override { return ""; }
    const char *GetShaderDefinitionExtension() override { return ""; }
    // Creates shader program from the source code, registers it under given name;
    // not supported in software driver, always fails.
    IGraphicShader *CreateShaderProgram(const String &name, const char *fragment_shader_src,
                                        const ShaderDefinition *def) override
    {
        return nullptr;
    }
    // Creates shader program from the compiled data, registers it under given name;
    // not supported in software driver, always fails.
    IGraphicShader *CreateShaderProgram(const String &name, const std::vector<uint8_t> &compiled_data,
                                        const ShaderDefinition *def) override
    {
        return nullptr;
    }
    void DeleteShaderProgram(IGraphicShader *shader) override { /* do nothing */ }
    // Creates shader instance for the given shader;
    // not supported in software driver, always fails.
    IShaderInstance *CreateShaderInstance(IGraphicShader *shader, const String &name) override { return nullptr; }
    void DeleteShaderInstance(IShaderInstance *shader_inst) override { /* do nothing */ }

    ///////////////////////////////////////////////////////
    // Preparing a scene
    //
    void DrawSprite(int x, int y, IDriverDependantBitmap *ddb) override { DrawSprite(x, y, x, y, ddb); }
    void DrawSprite(int ox, int oy, int ltx, int lty, IDriverDependantBitmap *ddb) override;
    void AddRenderEvent(int evt, int param) override;
    void SetScreenFade(int red, int green, int blue) override;
    void SetScreenTint(int red, int green, int blue) override;
    void SetScreenShader(IShaderInstance *shinst) override { /*do nothing*/ }
    void SetStageScreen(const Size &sz, int x = 0, int y = 0) override;
    void RedrawLastFrame(uint32_t /*batch_skip_filter*/) override
    {
        // we already have a last frame on a virtual screen,
        // but batch skipping is currently not supported
    }

    ///////////////////////////////////////////////////////
    // Rendering and presenting
    //
    void ClearRectangle(int x1, int y1, int x2, int y2, RGB *color_to_use) override;
    void Render() override;
    void Render(int xoff, int yoff, Common::GraphicFlip flip) override;
    void Render(IDriverDependantBitmap *target) override;
    void RenderToBackBuffer() override;

    ///////////////////////////////////////////////////////
    // Additional operations
    //
    void GetCopyOfScreenIntoDDB(IDriverDependantBitmap *target, uint32_t batch_skip_filter = 0u) override;
    bool GetCopyOfScreenIntoBitmap(Bitmap *destination, const Rect *src_rect, bool at_native_res,
                                   GraphicResolution *want_fmt, uint32_t batch_skip_filter = 0u) override;
    Bitmap *GetMemoryBackBuffer() override;
    void SetMemoryBackBuffer(Bitmap *back_buffer) override;
    Bitmap *GetStageBackBuffer(bool mark_dirty) override;
    void SetStageBackBuffer(Bitmap *back_buffer) override;
    bool GetStageMatrixes(RenderMatrixes & /*rm*/) override { return false; /* not supported */ }

protected:
    bool SetVsyncImpl(bool vsync, bool &vsync_res) override;
    size_t GetLastDrawEntryIndex() override { return _spriteList.size(); }

private:
    ///////////////////////////////////////////////////////
    // Mode initialization: implementation
    //
    // Use gfx filter to create a new virtual screen
    void CreateVirtualScreen();
    void DestroyVirtualScreen();
    // Unset parameters and release resources related to the display mode
    void ReleaseDisplayMode();

    ///////////////////////////////////////////////////////
    // Preparing a scene: implementation
    //
    void InitSpriteBatch(size_t index, const SpriteBatchDesc &desc) override;
    void ResetAllBatches() override;

    ///////////////////////////////////////////////////////
    // Rendering and presenting: implementation
    //
    // Renders single sprite batch on the precreated surface
    size_t RenderSpriteBatch(const ALSpriteBatch &batch, size_t from, Common::Bitmap *surface, int surf_offx,
                             int surf_offy);
    // Copy raw screen bitmap pixels to the SDL texture
    void BlitToTexture();
    // Render SDL texture on screen
    void Present(int xoff = 0, int yoff = 0, Common::GraphicFlip flip = Common::kFlip_None);


    PSDLRenderFilter _filter;

    bool _hasGamma = false;
    Uint16 _defaultGammaRed[256]{};
    Uint16 _defaultGammaGreen[256]{};
    Uint16 _defaultGammaBlue[256]{};
    int _gamma = 100;

    SDL_Renderer *_renderer = nullptr;
    SDL_Texture *_screenTex = nullptr;
    bool _isDirectX = false;     // records if created DirectX based renderer
    int _fullscreenDisplay = -1; // a display where exclusive fullscreen was created
    // Wraps the locked pixels of the screen texture, so that the virtual screen is copied with one Blit
    Bitmap _texPixels;
    unsigned char *_lastTexPixels = nullptr;
    int _lastTexPitch = -1;

    // Original virtual screen created and managed by the renderer.
    std::unique_ptr<Bitmap> _origVirtualScreen;
    // Current virtual screen bitmap; may be either pointing to _origVirtualScreen,
    // or provided by external user (for example - plugin).
    // Its pixels are copied to the video texture to be presented by SDL_Renderer.
    Bitmap *virtualScreen;
    // Stage screen meant for particular rendering stages, may be referencing
    // actual virtual screen or separate bitmap of different size that is
    // blitted to virtual screen at the stage finalization.
    Bitmap *_stageVirtualScreen;
    int _tint_red, _tint_green, _tint_blue;

    // Sprite batches (parent scene nodes)
    ALSpriteBatches _spriteBatches;
    // List of sprites to render
    std::vector<ALDrawListEntry> _spriteList;
};


class SDLRendererGraphicsFactory : public GfxDriverFactoryBase<SDLRendererGraphicsDriver, SDLRendererGfxFilter>
{
public:
    ~SDLRendererGraphicsFactory() override;

    size_t GetFilterCount() const override;
    const GfxFilterInfo *GetFilterInfo(size_t index) const override;
    String GetDefaultFilterID() const override;

    static SDLRendererGraphicsFactory *GetFactory();

private:
    SDLRendererGraphicsDriver *EnsureDriverCreated() override;
    SDLRendererGfxFilter *CreateFilter(const String &id) override;

    static SDLRendererGraphicsFactory *_factory;
};

} // namespace ALSW
} // namespace Engine
} // namespace AGS
