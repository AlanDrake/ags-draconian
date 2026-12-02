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
// Direct3D graphics factory
//
//=============================================================================
#pragma once

#include "platform/platform.h"

#if !AGS_PLATFORM_OS_WINDOWS
#error This file should only be included on the Windows build
#endif

#define NOMINMAX
#include <memory>
#define NOMINMAX
#define BITMAP WINDOWS_BITMAP
#include <d3d9.h>
#include <d3dcommon.h>
#include <d3dcompiler.h>
#undef BITMAP
#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "gfx/gfxdriverbase.h"
#include "gfx/gfxdriverfactorybase.h"
#include "gfx/gfxfilter_d3d.h"
#include "util/library.h"
#include "util/math.h"
#include "util/smart_ptr.h"
#include "util/string.h"

namespace AGS
{
namespace Engine
{
namespace D3D
{

using AGS::Common::Bitmap;
using AGS::Common::String;

typedef ComPtr<IDirect3D9> D3DPtr;
typedef ComPtr<IDirect3DDevice9> D3DDevicePtr;
typedef ComPtr<IDirect3DSurface9> D3DSurfacePtr;
typedef ComPtr<IDirect3DTexture9> D3DTexturePtr;
typedef ComPtr<IDirect3DVertexBuffer9> D3DVertexBufferPtr;
typedef ComPtr<IDirect3DPixelShader9> D3DPixelShaderPtr;


struct D3DTextureTile : public TextureTile
{
    D3DTexturePtr texture;
};

struct D3DTexture : Texture
{
    D3DVertexBufferPtr _vertex;
    std::vector<D3DTextureTile> _tiles;

    D3DTexture(const GraphicResolution &res, bool rt) : Texture(res, rt) {}
    D3DTexture(uint32_t id, const GraphicResolution &res, bool rt) : Texture(id, res, rt) {}
    ~D3DTexture() override = default;
    size_t GetMemSize() const override;
};

class D3DBitmap final : public BaseDDB
{
public:
    uint32_t GetRefID() const override { return _data->ID; }
    bool IsValid() const override { return _data != nullptr; }
    void AttachData(std::shared_ptr<Texture> txdata, int txflags) override
    {
        _data = std::static_pointer_cast<D3DTexture>(txdata);
        _size = _data->Res;
        _scaledSize = _size;
        _colDepth = _data->Res.ColorDepth;
        _txFlags = txflags;
    }
    void DetachData() override { _data = nullptr; }
    // Releases internal texture data only, keeping the base struct
    void ReleaseTextureData();

    bool GetUseResampler() const override { return _useResampler; }
    void SetStretch(int width, int height, bool use_resampler) override
    {
        _scaledSize = Size(width, height);
        _useResampler = use_resampler;
    }
    // Rotation is set in degrees clockwise, stored converted to radians
    void SetRotation(float degrees) override { _rotation = -Common::Math::DegreesToRadians(degrees); }

    D3DBitmap() = default;

    D3DBitmap(int width, int height, int color_depth, int txflags)
    {
        _size = Size(width, height);
        _scaledSize = _size;
        _colDepth = color_depth;
        _txFlags = txflags;
    }

    ~D3DBitmap() override = default;

    D3DTexture *GetTexture() const { return _data.get(); }
    std::shared_ptr<D3DTexture> GetSharedTexture() const { return _data; }
    const D3DSurfacePtr &GetRenderSurface() const { return _renderSurface; }
    TextureRenderHint GetRenderHint() const { return _renderHint; }

    void SetTexture(std::shared_ptr<D3DTexture> data, const D3DSurfacePtr &d3d_surface = {},
                    TextureRenderHint hint = kTxHint_Normal)
    {
        _data = data;
        _renderSurface = d3d_surface;
        _renderHint = hint;
    }

private:
    std::shared_ptr<D3DTexture> _data;
    // Optional surface for rendering onto a texture
    D3DSurfacePtr _renderSurface;
    TextureRenderHint _renderHint = kTxHint_Normal;
    bool _useResampler = false;
};

class D3DShader final : public BaseShader
{
public:
    struct ProgramData;

    D3DShader(const String &name);
    D3DShader(const String &name, D3DShader::ProgramData &&data);
    D3DShader(const String &name, const D3DShader &copy_shader);
    ~D3DShader() override = default;

    uint32_t GetConstantCount() override;
    String GetConstantName(uint32_t iter_index) override;
    uint32_t GetConstantByIndex(uint32_t iter_index) override;
    uint32_t GetConstantByName(const String &const_name) override;
    void ResetConstants() override;

    // A single constant register size *in floats*
    static const uint32_t ConstantSize = 4u;
    // A cap of the number of constant registers that we support (0..N)
    static const uint32_t ConstantCap = 12u;
    // A place in buffer where we will write non-applied values;
    // this is just to streamline the process and don't litter the code with checks
    static const uint32_t NullConstantIndex = ConstantCap;
    // A cap of the number of texture samplers that we support in shader;
    // note that zero index is reserved for the main texture, so unused
    static const uint32_t SamplersCap = 4u;

    struct ProgramData
    {
        D3DPixelShaderPtr ShaderPtr;

        struct Register
        {
            uint32_t Index = 0u; // register index
            uint32_t Off = 0u;   // actual memory offset

            Register() = default;
            Register(uint32_t reg_index) { *this = reg_index; }
            Register &operator=(uint32_t reg_index)
            {
                Index = reg_index;
                Off = reg_index * ConstantSize;
                return *this;
            }
        };
        //---------------------------------------
        // Fragment shader:
        // Standard constants register number
        Register Time;                    // real time
        Register GameFrame;               // game frame
        Register TextureDim[SamplersCap]; // texture (0..3) dimensions
        Register Alpha;                   // requested global alpha
        Register OutputDim;               // output dimensions

        // Specialized constants for built-in shaders
        Register TintHSV;        // float4
        Register TintAlphaLight; // float4

        // Constants table: maps constant name to the index/register
        // in the compiled shader
        std::unordered_map<String, uint32_t> Constants;
        // Ordered list of constants: lets iterate over them using
        // a sequential index. Order is by the register (location)
        // in shader program memory.
        std::vector<std::pair<uint32_t, String>> ConstantsOrdered;
    };

    bool IsValid() const { return _data.ShaderPtr != nullptr; }
    const D3DShader::ProgramData &GetData() const { return _data; }

private:
    ProgramData _data;
};

class D3DShaderInstance final : public BaseShaderInstance
{
public:
    D3DShaderInstance(D3DShader *shader, const String &name);
    ~D3DShaderInstance() override = default;

    IGraphicShader *GetShader() override { return _shader; }

    void SetShaderConstantF(uint32_t const_index, float value) override;
    void SetShaderConstantF2(uint32_t const_index, float x, float y) override;
    void SetShaderConstantF3(uint32_t const_index, float x, float y, float z) override;
    void SetShaderConstantF4(uint32_t const_index, float x, float y, float z, float w) override;

    size_t GetConstantDataSize() override;
    void GetConstantData(std::vector<float> &data) override;

    const D3DShader::ProgramData &GetShaderData() const { return _shader->GetData(); }
    float *GetConstantData() { return _constantData.data(); }
    size_t GetConstantDataSize() const { return _constantData.size(); }

    void SetShaderSampler(uint32_t sampler_index, std::shared_ptr<Texture> tex) override;

    struct Sampler
    {
        std::shared_ptr<D3DTexture> Tex;
        // Cached data for quicker access without extra null checks
        IDirect3DTexture9 *TexPtr = nullptr;
        Size TexSize;

        Sampler() = default;
        Sampler(std::shared_ptr<D3DTexture> tex);
    };

    const std::vector<Sampler> &GetShaderSamplers() const { return _samplers; }

private:
    // FIXME: provide reference counting of shader ptr
    D3DShader *_shader = nullptr;
    // Constant buffer data, applied each time a shader is used in render
    std::vector<float> _constantData;
    std::vector<Sampler> _samplers;
};

class D3DGfxModeList final : public IGfxModeList
{
public:
    D3DGfxModeList(const D3DPtr &direct3d, int display_index, D3DFORMAT d3d_format);
    ~D3DGfxModeList() override = default;

    int GetModeCount() const override { return _modeCount; }

    bool GetMode(int index, DisplayMode &mode) const override;

private:
    D3DPtr _direct3d;
    int _displayIndex = 0;
    UINT _adapterIndex = 0u;
    D3DFORMAT _pixelFormat;
    int _modeCount = 0;
};

struct CUSTOMVERTEX
{
    D3DVECTOR position; // The position.
    D3DVECTOR normal;
    FLOAT tu, tv; // The texture coordinates.
};

struct D3DSpriteBatch : VMSpriteBatch
{
    // Optional render target's surface
    D3DSurfacePtr RenderSurface;

    D3DSpriteBatch() = default;
    D3DSpriteBatch(uint32_t id, const Rect &view, const glm::mat4 &matrix, const glm::mat4 &vp_matrix,
                   const SpriteColorTransform &color)
        : VMSpriteBatch(id, view, matrix, vp_matrix, color)
    {
    }
    D3DSpriteBatch(uint32_t id, D3DBitmap *render_target, const Rect &view, const glm::mat4 &matrix,
                   const glm::mat4 &vp_matrix, const SpriteColorTransform &color)
        : VMSpriteBatch(id, render_target, view, matrix, vp_matrix, color)
    {
        if (render_target)
            RenderSurface = render_target->GetRenderSurface();
    }
};

typedef SpriteDrawListEntry<D3DBitmap> D3DDrawListEntry;
typedef std::vector<D3DSpriteBatch> D3DSpriteBatches;


class D3DGraphicsDriver : public VideoMemoryGraphicsDriver
{
public:
    D3DGraphicsDriver(const D3DPtr &d3d);
    ~D3DGraphicsDriver() override;

    ///////////////////////////////////////////////////////
    // Identification
    //
    const char *GetDriverID() override { return "D3D9"; }
    const char *GetDriverName() override { return "Direct3D 9"; }

    ///////////////////////////////////////////////////////
    // Attributes
    //
    bool ShouldReleaseRenderTargets() override { return true; }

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

    typedef std::shared_ptr<D3DGfxFilter> PD3DFilter;
    void SetGraphicsFilter(PD3DFilter filter);
    void UnInit();

    ///////////////////////////////////////////////////////
    // Miscelaneous setup
    //
    bool DoesSupportVsyncToggle() override { return _capsVsync; }
    void RenderSpritesAtScreenResolution(bool enabled) override { _renderAtScreenRes = enabled; };
    void UseSmoothScaling(bool enabled) override { _smoothScaling = enabled; }
    bool SupportsGammaControl() override;
    void SetGamma(int new_gamma) override;

    ///////////////////////////////////////////////////////
    // Texture management
    //
    int GetCompatibleBitmapFormat(int color_depth) override;
    uint64_t GetAvailableTextureMemory() override;
    IDriverDependantBitmap *CreateDDB() override;
    IDriverDependantBitmap *CreateDDB(int width, int height, int color_depth, int txflags) override;
    IDriverDependantBitmap *CreateRenderTargetDDB(int width, int height, int color_depth, int txflags) override;
    void UpdateDDBFromBitmap(IDriverDependantBitmap *ddb, const Bitmap *bitmap) override;
    void DestroyDDB(IDriverDependantBitmap *ddb) override;

    Texture *CreateTexture(int width, int height, int color_depth, int txflags) override;
    void UpdateTexture(Texture *txdata, const Bitmap *bitmap, bool opaque) override;
    std::shared_ptr<Texture> GetTexture(IDriverDependantBitmap *ddb) override;

    ///////////////////////////////////////////////////////
    // Shader management
    //
    const char *GetShaderPrecompiledExtension() override { return "fxo"; }
    const char *GetShaderSourceExtension() override { return "hlsl"; }
    const char *GetShaderDefinitionExtension() override { return "d3ddef"; }
    IGraphicShader *CreateShaderProgram(const String &name, const char *fragment_shader_src,
                                        const ShaderDefinition *def) override;
    IGraphicShader *CreateShaderProgram(const String &name, const std::vector<uint8_t> &compiled_data,
                                        const ShaderDefinition *def) override;
    void DeleteShaderProgram(IGraphicShader *shader) override;
    IShaderInstance *CreateShaderInstance(IGraphicShader *shader, const String &name) override;
    void DeleteShaderInstance(IShaderInstance *shader_inst) override;

    ///////////////////////////////////////////////////////
    // Preparing a scene
    //
    void DrawSprite(int x, int y, IDriverDependantBitmap *ddb) override { DrawSprite(x, y, x, y, ddb); }
    void DrawSprite(int ox, int oy, int ltx, int lty, IDriverDependantBitmap *ddb) override;
    void AddRenderEvent(int evt, int param) override;
    void SetScreenFade(int red, int green, int blue) override;
    // TODO: redesign this to allow various post-fx per sprite batch?
    void SetScreenTint(int red, int green, int blue) override;
    void SetScreenShader(IShaderInstance *shinst) override;
    void RedrawLastFrame(uint32_t batch_skip_filter) override;

    ///////////////////////////////////////////////////////
    // Rendering and presenting
    //
    void ClearRectangle(int x1, int y1, int x2, int y2, RGB *color_to_use) override;
    void Render() override;
    void Render(int xoff, int yoff, Common::GraphicFlip flip) override;
    void Render(IDriverDependantBitmap *target) override;
    void RenderToBackBuffer() override;

    // Clears screen rect, coordinates are expected in display resolution
    void ClearScreenRect(const Rect &r, RGB *color_to_use);

    ///////////////////////////////////////////////////////
    // Additional operations
    //
    void GetCopyOfScreenIntoDDB(IDriverDependantBitmap *target, uint32_t batch_skip_filter = 0u) override;
    bool GetCopyOfScreenIntoBitmap(Bitmap *destination, const Rect *src_rect, bool at_native_res,
                                   GraphicResolution *want_fmt, uint32_t batch_skip_filter = 0u) override;

protected:
    bool SetVsyncImpl(bool vsync, bool &vsync_res) override;

    IDriverDependantBitmap *CreateDDB(std::shared_ptr<Texture> txdata, int txflags) override;

    size_t GetLastDrawEntryIndex() override { return _spriteList.size(); }

private:
    ///////////////////////////////////////////////////////
    // Mode initialization: implementation
    //
    void OnModeSet(const DisplayMode &mode) override;
    bool CreateDisplayMode(const DisplayMode &mode);
    // Called when the direct3d device is created for the first time
    bool FirstTimeInit();
    void InitializeD3DState();
    void CreateVirtualScreen();
    void SetupViewport();
    void SetupDefaultVertices();
    // Creates the tint shader; false if the device lacks Pixel Shader 2.0 or the shader failed
    bool CreateStandardShaders();
    void ResetDeviceIfNecessary();
    HRESULT ResetDeviceAndRestore();
    HRESULT ResetD3DDevice();
    void ReleaseDisplayMode();

    ///////////////////////////////////////////////////////
    // Texture management: implementation
    //
    void AdjustSizeToNearestSupportedByCard(int *width, int *height);
    void UpdateTextureRegion(D3DTextureTile *tile, const Bitmap *bitmap, bool opaque);
    // For tracked render targets, disposes only the internal texture data
    void ReleaseRenderTargetData();
    // For tracked render targets, recreates the internal texture data
    void RecreateRenderTargets();
    int _gamma;

    ///////////////////////////////////////////////////////
    // Shader management: implementation
    //
    // TODO: should we let configure syntax level and optimization level, entrypoint name?
    // TODO: move to the most modern compile target supported by Direct3D? ("ps_4_0_level_9_3")
    const char *DefaultShaderCompileTarget = "ps_2_b"; // same as "ps_2_0", but higher capabilities
    const UINT DefaultShaderCompileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    const char *DefaultShaderEntryPoint = "main";

    bool CreateShaderProgram(D3DShader::ProgramData &prg, const String &name, const uint8_t *data_ptr);
    bool CreateShaderProgramFromResource(D3DShader::ProgramData &prg, const String &name, const char *resource_name);
    void AssignBaseShaderArgs(D3DShader::ProgramData &prg, const ShaderDefinition *def);
    void UpdateGlobalShaderArgValues();
    void OutputShaderLog(ComPtr<ID3DBlob> &out_errors, const String &shader_name, bool as_error);

    //
    // Specialized shaders
    D3DShader *CreateTintShader(const D3DShader *fallback_shader);

    ///////////////////////////////////////////////////////
    // Preparing a scene: implementation
    //
    void InitSpriteBatch(size_t index, const SpriteBatchDesc &desc) override;
    void ResetAllBatches() override;
    void BackupDrawLists();
    void RestoreDrawLists();
    void ClearDrawBackups();
    // Mark certain sprite batches to be skipped at the next render
    void FilterSpriteBatches(uint32_t skip_filter);

    ///////////////////////////////////////////////////////
    // Rendering and presenting: implementation
    //
    // TODO: find a way to merge this with Render Targets from sprite batches,
    // have a SINGLE STACK of "render target states", where backbuffer is at the bottom
    struct BackbufferState
    {
        D3DSurfacePtr Surface;
        // FIXME: replace RendSize with explicit render coordinate offset? merge with ortho matrix?
        Size SurfSize; // actual surface size
        Size RendSize; // coordinate grid size (for centering sprites)
        Rect Viewport;
        glm::mat4 Projection;
        PlaneScaling Scaling;
        int Filter = 0;

        BackbufferState() = default;
        BackbufferState(const D3DSurfacePtr &surface, const Size &surf_size, const Size &rend_size, const Rect &view,
                        const glm::mat4 &proj, const PlaneScaling &scale, int filter);
        BackbufferState(D3DSurfacePtr &&surface, const Size &surf_size, const Size &rend_size, const Rect &view,
                        const glm::mat4 &proj, const PlaneScaling &scale, int filter);
        BackbufferState(const BackbufferState &state) = default;
        BackbufferState(BackbufferState &&state) = default;
        ~BackbufferState() = default;

        BackbufferState &operator=(const BackbufferState &state) = default;
        BackbufferState &operator=(BackbufferState &&state) = default;
    };

    void RenderAndPresent(bool clear_draw_lists);
    void RenderImpl(bool clear_draw_lists);
    void RenderToSurface(BackbufferState *state, bool clear_draw_lists);
    void SetBackbufferState(BackbufferState *state, bool clear);
    // Sets a Direct3D viewport for the current render target, and the half-pixel
    // offset for rendering rend_sz units (projection size) on this viewport.
    void SetD3DViewport(const Rect &rc, const Size &rend_sz);
    // Sets the scissor (render clip), clip rect is passed in the "native" coordinates.
    // Optionally pass render_on_texture if the rendering is done to texture, in native coords,
    // otherwise we assume it is set on a whole screen, scaled to the screen coords.
    void SetScissor(const Rect &clip, bool render_on_texture = false);
    // Configures rendering mode for the render target, depending on its properties
    // TODO: find a good way to merge with SetBackbufferState
    void SetRenderTarget(const D3DSpriteBatch *batch, Size &surface_sz, bool clear);
    // Assigns shader constants for post fx (rendering final game image)
    void SetupPostFx(D3DBitmap *surface, const BackbufferState &backbuffer_state);
    void RenderSpriteBatches();
    size_t RenderSpriteBatch(const D3DSpriteBatch &batch, size_t from, const Size &rend_sz);
    void RenderSprite(const D3DDrawListEntry *entry, const glm::mat4 &global_matrix, const SpriteColorTransform &color,
                      const Size &rend_sz);
    void RenderTexture(D3DBitmap *bitmap, int draw_x, int draw_y, const glm::mat4 &global_matrix,
                       const SpriteColorTransform &color, const Size &rend_sz);
    void PostRenderCleanup();

    void SetBlendOpUniform(D3DBLENDOP blend_op, D3DBLEND src_factor, D3DBLEND dst_factor);
    // Sets blend settings for RGB only, and keeps previously set alpha blend settings
    void SetBlendOpRGB(D3DBLENDOP blend_op, D3DBLEND src_factor, D3DBLEND dst_factor);
    // Sets blend settings for alpha channel
    void SetBlendOpAlpha(D3DBLENDOP blend_op, D3DBLEND src_factor, D3DBLEND dst_factor);


    PD3DFilter _filter;

    D3DPtr direct3d;
    D3DPRESENT_PARAMETERS d3dpp;
    D3DDevicePtr direct3ddevice;
    D3DDEVICE_CREATION_PARAMETERS direct3dcreateparams;
    D3DCAPS9 direct3ddevicecaps;
    D3DGAMMARAMP defaultgammaramp;
    D3DGAMMARAMP currentgammaramp;
    // Default vertex buffer, for textures that don't have one
    D3DVertexBufferPtr vertexbuffer;
    // Texture for rendering in native resolution
    D3DBitmap *_nativeSurface = nullptr;
    CUSTOMVERTEX defaultVertices[4];
    String previousError;        // FIXME: find out why is this necessary, rewrite?
    int _fullscreenDisplay = -1; // a display where exclusive fullscreen was created
    bool _smoothScaling = false;
    float _pixelRenderXOffset = 0.f;
    float _pixelRenderYOffset = 0.f;
    float _originWidthAdjust = 0.f;
    float _originHeightAdjust = 0.f;
    bool _renderAtScreenRes = false;

    // Built-in shaders
    // TODO: RAII-wrapper for IGraphicShader / D3DShader pointer
    std::unique_ptr<D3DShader> _dummyShader;
    std::unique_ptr<D3DShader> _tintShader;

    BackbufferState _screenBackbuffer;
    BackbufferState _nativeBackbuffer;
    const BackbufferState *_currentBackbuffer = nullptr;

    // Render target DDB references, for keeping track of them,
    // and resetting during device reset.
    std::vector<D3DBitmap *> _renderTargets;
    // Sprite batches (parent scene nodes)
    D3DSpriteBatches _spriteBatches;
    std::vector<D3DDrawListEntry> _spriteList;
    // TODO: these draw list backups are needed only for the fade-in/out effects
    // find out if it's possible to reimplement these effects in main drawing routine.
    // TODO: if not above, refactor and implement Desc backup in the base class
    SpriteBatchDescs _backupBatchDescs;
    std::vector<std::pair<size_t, size_t>> _backupBatchRange;
    D3DSpriteBatches _backupBatches;
    std::vector<D3DDrawListEntry> _backupSpriteList;

    // Saved blend settings
    struct BlendOpState
    {
        D3DBLENDOP Op{};
        D3DBLEND Src{}, Dst{};
        BlendOpState() = default;
        BlendOpState(D3DBLENDOP op, D3DBLEND src, D3DBLEND dst) : Op(op), Src(src), Dst(dst) {}
    };

    // Saved alpha channel blend settings for the current render target
    BlendOpState _rtBlendAlpha{};
    void RenderSoftwareGamma();
};


class D3DGraphicsFactory : public GfxDriverFactoryBase<D3DGraphicsDriver, D3DGfxFilter>
{
public:
    ~D3DGraphicsFactory() override;

    size_t GetFilterCount() const override;
    const GfxFilterInfo *GetFilterInfo(size_t index) const override;
    String GetDefaultFilterID() const override;

    static D3DGraphicsFactory *GetFactory();

private:
    D3DGraphicsFactory() = default;

    D3DGraphicsDriver *EnsureDriverCreated() override;
    D3DGfxFilter *CreateFilter(const String &id) override;

    bool Init();

    static D3DGraphicsFactory *_factory;
    //
    // IMPORTANT NOTE: since the Direct3d9 device is created with
    // D3DCREATE_MULTITHREADED behavior flag, once it is created the d3d9.dll may
    // only be unloaded after window is destroyed, as noted in the MSDN's article
    // on "D3DCREATE"
    // (http://msdn.microsoft.com/en-us/library/windows/desktop/bb172527.aspx).
    // Otherwise window becomes either destroyed prematurely or broken (details
    // are unclear).
    //
    // For the purpose of avoiding this problem, we have a static library wrapper
    // that unloads library only at the very program exit (except cases of device
    // creation failure).
    //
    // TODO: find out if there is better solution.
    //
    static Library _library;
    D3DPtr _direct3d;
};

} // namespace D3D
} // namespace Engine
} // namespace AGS
