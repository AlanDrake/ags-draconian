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
// Direct3D 11 graphics driver
//
// Ported from the Direct3D 9 renderer (deleted in 2026, PLAN.md 5.17). Main differences:
//  - no fixed-function pipeline: all rendering goes through a vertex shader
//    and one of the pixel shaders (standard / tint / user-provided);
//  - no device "lost/reset" cycle, so render targets do not have to be
//    released and recreated; a device removed (a GPU hang, a driver update,
//    a disabled adapter) is made again with every resource, empty, and the
//    engine makes its textures again (Ali3DDeviceResetException);
//  - blending is configured using (cached) immutable blend state objects;
//  - swap chain is created and managed through DXGI.
//
// Requires feature level 10.0 or higher. Older GPUs fall back to OpenGL or
// the software renderer.
//
//=============================================================================
#pragma once

#include "platform/platform.h"

#if !AGS_PLATFORM_OS_WINDOWS
#error This file should only be included on the Windows build
#endif

#define NOMINMAX
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#define BITMAP WINDOWS_BITMAP
#include <d3d11.h>
#include <d3d11_4.h>
#include <d3dcommon.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <dxgi1_4.h>
#undef BITMAP
#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "gfx/gfxdriverbase.h"
#include "gfx/gfxdriverfactorybase.h"
#include "util/library.h"
#include "util/math.h"
#include "util/smart_ptr.h"
#include "util/string.h"

namespace AGS
{
namespace Engine
{

namespace D3D11
{

using AGS::Common::Bitmap;
using AGS::Common::String;

// Declare smart ptr for common Direct3D 11 / DXGI interfaces
typedef ComPtr<IDXGIFactory1> DXGIFactoryPtr;
typedef ComPtr<ID3D11Device> D3D11DevicePtr;
typedef ComPtr<ID3D11DeviceContext> D3D11ContextPtr;
typedef ComPtr<ID3D11Texture2D> D3D11Texture2DPtr;
typedef ComPtr<ID3D11ShaderResourceView> D3D11SRVPtr;
typedef ComPtr<ID3D11RenderTargetView> D3D11RTVPtr;
typedef ComPtr<ID3D11Buffer> D3D11BufferPtr;
typedef ComPtr<ID3D11PixelShader> D3D11PixelShaderPtr;


// Signature of D3DCompile (we load the compiler library dynamically)
typedef HRESULT(WINAPI *PFN_D3DCompileFn)(LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
                                          const D3D_SHADER_MACRO *pDefines, ID3DInclude *pInclude, LPCSTR pEntrypoint,
                                          LPCSTR pTarget, UINT Flags1, UINT Flags2, ID3DBlob **ppCode,
                                          ID3DBlob **ppErrorMsgs);

typedef HRESULT(WINAPI *PFN_CreateDXGIFactory1Fn)(REFIID riid, void **ppFactory);

// Entry points and objects that are shared between the factory and the driver
struct D3D11Api
{
    DXGIFactoryPtr Factory;
    PFN_CreateDXGIFactory1Fn CreateFactory = nullptr; // a removed adapter leaves the factory stale
    PFN_D3D11_CREATE_DEVICE CreateDevice = nullptr;
    PFN_D3DCompileFn Compile = nullptr;
};


struct D3D11TextureTile : public TextureTile
{
    D3D11Texture2DPtr texture;
    D3D11SRVPtr srv;
    D3D11RTVPtr rtv; // only for render targets
};

struct D3D11Texture;

// Every live texture of the driver: a removed device loses their resources, which the driver makes again in place,
// so that the pointers the engine holds stay valid. Shared with the textures, which may outlive the driver.
typedef std::unordered_set<D3D11Texture *> D3D11TextureSet;

struct D3D11Texture : Texture
{
    std::vector<D3D11TextureTile> _tiles;
    const bool Opaque = false;

    D3D11Texture(const GraphicResolution &res, bool rt, bool opaque, std::shared_ptr<D3D11TextureSet> registry)
        : Texture(res, rt),
          Opaque(opaque),
          _registry(std::move(registry))
    {
        _registry->insert(this);
    }
    ~D3D11Texture() override { _registry->erase(this); }
    size_t GetMemSize() const override;

private:
    std::shared_ptr<D3D11TextureSet> _registry;
};

class D3D11Bitmap final : public BaseDDB
{
public:
    uint32_t GetRefID() const override { return _data->ID; }
    bool IsValid() const override { return _data != nullptr; }
    void AttachData(std::shared_ptr<Texture> txdata, int txflags) override
    {
        _data = std::static_pointer_cast<D3D11Texture>(txdata);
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

    D3D11Bitmap() = default;

    D3D11Bitmap(int width, int height, int color_depth, int txflags)
    {
        _size = Size(width, height);
        _scaledSize = _size;
        _colDepth = color_depth;
        _txFlags = txflags;
    }

    ~D3D11Bitmap() override = default;

    D3D11Texture *GetTexture() const { return _data.get(); }
    std::shared_ptr<D3D11Texture> GetSharedTexture() const { return _data; }
    // Returns render target view, if this DDB is a render target (otherwise null)
    D3D11RTVPtr GetRenderTargetView() const
    {
        return (_data && !_data->_tiles.empty()) ? _data->_tiles[0].rtv : D3D11RTVPtr();
    }
    TextureRenderHint GetRenderHint() const { return _renderHint; }

    void SetTexture(std::shared_ptr<D3D11Texture> data, TextureRenderHint hint = kTxHint_Normal)
    {
        _data = data;
        _renderHint = hint;
    }

private:
    // Direct3D texture data
    std::shared_ptr<D3D11Texture> _data;
    // Render parameters
    TextureRenderHint _renderHint = kTxHint_Normal;
    bool _useResampler = false;
};

class D3D11Shader final : public BaseShader
{
public:
    struct ProgramData;

    D3D11Shader(const String &name);
    D3D11Shader(const String &name, D3D11Shader::ProgramData &&data);
    D3D11Shader(const String &name, const D3D11Shader &copy_shader);
    ~D3D11Shader() override = default;

    uint32_t GetConstantCount() override;
    String GetConstantName(uint32_t iter_index) override;
    // Get a registered constant's location, by its sequential index;
    // returns UINT32_MAX if no such constant exists
    uint32_t GetConstantByIndex(uint32_t iter_index) override;
    // Looks up for the constant in a shader. Returns a valid index if such shader is registered,
    // and constant is present in that shader, or UINT32_MAX on failure.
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

    // Shader data wrapped in a struct, for easier referencing
    struct ProgramData
    {
        D3D11PixelShaderPtr ShaderPtr;
        // What the shader was made from: a removed device loses it, and the compiler may be missing
        std::vector<uint8_t> Bytecode;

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
    const D3D11Shader::ProgramData &GetData() const { return _data; }
    // A recovery after a removed device releases the pixel shader, and makes it again from the bytecode
    void SetPixelShader(D3D11PixelShaderPtr shader_ptr) { _data.ShaderPtr = std::move(shader_ptr); }

private:
    ProgramData _data;
};

class D3D11ShaderInstance final : public BaseShaderInstance
{
public:
    D3D11ShaderInstance(D3D11Shader *shader, const String &name);
    ~D3D11ShaderInstance() override = default;

    IGraphicShader *GetShader() override { return _shader; }

    void SetShaderConstantF(uint32_t const_index, float value) override;
    void SetShaderConstantF2(uint32_t const_index, float x, float y) override;
    void SetShaderConstantF3(uint32_t const_index, float x, float y, float z) override;
    void SetShaderConstantF4(uint32_t const_index, float x, float y, float z, float w) override;

    size_t GetConstantDataSize() override;
    void GetConstantData(std::vector<float> &data) override;

    const D3D11Shader::ProgramData &GetShaderData() const { return _shader->GetData(); }
    float *GetConstantData() { return _constantData.data(); }
    size_t GetConstantDataSize() const { return _constantData.size(); }

    void SetShaderSampler(uint32_t sampler_index, std::shared_ptr<Texture> tex) override;

    struct Sampler
    {
        std::shared_ptr<D3D11Texture> Tex;
        // Not the view: a recovery after a removed device makes the texture's view again
        Size TexSize;

        Sampler() = default;
        Sampler(std::shared_ptr<D3D11Texture> tex);
    };

    const std::vector<Sampler> &GetShaderSamplers() const { return _samplers; }

private:
    // FIXME: provide reference counting of shader ptr
    D3D11Shader *_shader = nullptr;
    // Constant buffer data, applied each time a shader is used in render
    std::vector<float> _constantData;
    std::vector<Sampler> _samplers;
};

class D3D11GfxModeList final : public IGfxModeList
{
public:
    D3D11GfxModeList(const DXGIFactoryPtr &factory, int display_index, DXGI_FORMAT format);
    ~D3D11GfxModeList() override = default;

    int GetModeCount() const override { return static_cast<int>(_modes.size()); }

    bool GetMode(int index, DisplayMode &mode) const override;

private:
    int _displayIndex = 0;
    std::vector<DXGI_MODE_DESC> _modes;
};

// Vertex used for drawing all the sprites: a unit quad, which is transformed by the
// world matrix in the vertex shader.
struct D3D11Vertex
{
    float x, y, z; // The position.
    float u, v;    // The texture coordinates.
};

// D3D11 renderer's sprite batch
struct D3D11SpriteBatch : VMSpriteBatch
{
    // Optional render target's view
    D3D11RTVPtr RenderView;

    D3D11SpriteBatch() = default;
    D3D11SpriteBatch(uint32_t id, const Rect &view, const glm::mat4 &matrix, const glm::mat4 &vp_matrix,
                     const SpriteColorTransform &color)
        : VMSpriteBatch(id, view, matrix, vp_matrix, color)
    {
    }
    D3D11SpriteBatch(uint32_t id, D3D11Bitmap *render_target, const Rect &view, const glm::mat4 &matrix,
                     const glm::mat4 &vp_matrix, const SpriteColorTransform &color)
        : VMSpriteBatch(id, render_target, view, matrix, vp_matrix, color)
    {
        if (render_target)
            RenderView = render_target->GetRenderTargetView();
    }

    // The render target to draw to, null for the current backbuffer
    ID3D11RenderTargetView *GetTarget() const { return RenderView.get(); }
    // The render target was deleted: the batch is not drawn
    void ResetTarget()
    {
        RenderTarget = nullptr;
        RenderView = nullptr;
        Skip = true;
    }
};

typedef SpriteDrawListEntry<D3D11Bitmap> D3D11DrawListEntry;
typedef std::vector<D3D11SpriteBatch> D3D11SpriteBatches;

// Blend function for either RGB or Alpha channels
struct D3D11BlendFunc
{
    D3D11_BLEND_OP Op = D3D11_BLEND_OP_ADD;
    D3D11_BLEND Src = D3D11_BLEND_SRC_ALPHA;
    D3D11_BLEND Dst = D3D11_BLEND_INV_SRC_ALPHA;
    D3D11BlendFunc() = default;
    D3D11BlendFunc(D3D11_BLEND_OP op, D3D11_BLEND src, D3D11_BLEND dst) : Op(op), Src(src), Dst(dst) {}
};

// Complete blend setup, used as a cache key for blend state objects
struct D3D11BlendDesc
{
    D3D11BlendFunc RGB;
    D3D11BlendFunc Alpha;

    uint32_t GetKey() const
    {
        auto pack = [](const D3D11BlendFunc &f) -> uint32_t
        { return (uint32_t(f.Op) & 7u) | ((uint32_t(f.Src) & 31u) << 3) | ((uint32_t(f.Dst) & 31u) << 8); };
        return pack(RGB) | (pack(Alpha) << 13);
    }
};


class D3D11GraphicsDriver : public VideoMemoryGraphicsDriver
{
    // First, in this order: the next commit moves them into the base classes (_gamma into
    // VideoMemoryGraphicsDriver, the rest into VideoMemoryDriverT) at the same offsets
    // Gamma, in percents: a display adjustment drawn on the frame that goes to the screen only
    int _gamma = 100;
    // Sprite batches (parent scene nodes)
    D3D11SpriteBatches _spriteBatches;
    // List of sprites to render
    std::vector<D3D11DrawListEntry> _spriteList;
    // TODO: these draw list backups are needed only for the fade-in/out effects
    // find out if it's possible to reimplement these effects in main drawing routine.
    SpriteBatchDescs _backupBatchDescs;
    std::vector<std::pair<size_t, size_t>> _backupBatchRange;
    D3D11SpriteBatches _backupBatches;
    std::vector<D3D11DrawListEntry> _backupSpriteList;
    // Texture for rendering in native resolution
    D3D11Bitmap *_nativeSurface = nullptr;

public:
    D3D11GraphicsDriver(const D3D11Api &api);
    ~D3D11GraphicsDriver() override;

    ///////////////////////////////////////////////////////
    // Identification
    //
    const char *GetDriverID() override { return "D3D11"; }
    const char *GetDriverName() override { return "Direct3D 11"; }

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
    // Creates a "raw" DDB, without pixel initialization.
    IDriverDependantBitmap *CreateDDB() override;
    // Creates a "raw" DDB, without pixel initialization.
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
    // Precompiled shaders are compiled DXBC (shader model 4+), not compatible with the Direct3D 9 ".fxo"
    const char *GetShaderPrecompiledExtension() override { return "cso"; }
    const char *GetShaderSourceExtension() override { return "hlsl"; }
    const char *GetShaderDefinitionExtension() override { return "d3ddef"; }
    // Creates shader program from the source code, registers it under given name,
    // returns IGraphicShader, or null on failure.
    IGraphicShader *CreateShaderProgram(const String &name, const char *fragment_shader_src,
                                        const ShaderDefinition *def) override;
    // Creates shader program from the compiled data, registers it under given name,
    // returns IGraphicShader, or null on failure.
    IGraphicShader *CreateShaderProgram(const String &name, const std::vector<uint8_t> &compiled_data,
                                        const ShaderDefinition *def) override;
    void DeleteShaderProgram(IGraphicShader *shader) override;
    IShaderInstance *CreateShaderInstance(IGraphicShader *shader, const String &name) override;
    void DeleteShaderInstance(IShaderInstance *shader_inst) override;

    ///////////////////////////////////////////////////////
    // Preparing a scene
    //
    void DrawSprite(int x, int y, IDriverDependantBitmap *ddb) override { DrawSprite(x, y, x, y, ddb); }
    // Adds sprite to the active batch, providing it's origin position and auxiliary
    // position of the left-top image corner in the same coordinate space
    void DrawSprite(int ox, int oy, int ltx, int lty, IDriverDependantBitmap *bitmap) override;
    void AddRenderEvent(int evt, int param) override;
    void SetScreenFade(int red, int green, int blue) override;
    // Adds tint overlay fx to the active batch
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

    // The coordinates are in display resolution
    void ClearScreenRect(const Rect &r, RGB *color_to_use);

    ///////////////////////////////////////////////////////
    // Additional operations
    //
    void GetCopyOfScreenIntoDDB(IDriverDependantBitmap *target, uint32_t batch_skip_filter = 0u) override;
    bool GetCopyOfScreenIntoBitmap(Bitmap *destination, const Rect *src_rect, bool at_native_res,
                                   GraphicResolution *want_fmt, uint32_t batch_skip_filter = 0u) override;

protected:
    bool SetVsyncImpl(bool vsync, bool &vsync_res) override;
    void OnSetFilter() override;

    IDriverDependantBitmap *CreateDDB(std::shared_ptr<Texture> txdata, int txflags) override;

    size_t GetLastDrawEntryIndex() override { return _spriteList.size(); }

private:
    ///////////////////////////////////////////////////////
    // Mode initialization: implementation
    //
    void OnModeSet(const DisplayMode &mode) override;
    bool CreateDisplayMode(const DisplayMode &mode);
    // Creates D3D11 device, immediate context and a windowed swap chain
    bool CreateDeviceAndSwapChain(void *hwnd, int display_index, const DisplayMode &mode);
    // Adjusts swap chain buffers and fullscreen state to the given mode
    bool SetSwapChainMode(const DisplayMode &mode, bool first_time);
    // Resizes swap chain buffers; all views on the backbuffer must be released prior
    HRESULT ResizeSwapChain(int width, int height);
    bool CreateBackbufferView();
    void ReleaseBackbufferView();
    // Called when the direct3d device is created for the first time
    bool FirstTimeInit();
    // Creates all device-dependant objects: shaders, states, buffers
    bool CreateDeviceObjects();
    void ReleaseDeviceObjects();
    void InitializeRenderState();
    void CreateVirtualScreen();
    void SetupViewport();
    // Create shader programs for sprite tinting and changing light level
    bool CreateStandardShaders();
    // Delete all shader programs
    void DeleteShaders();
    // Called before a frame is drawn: makes the device again if it was removed, and returns to exclusive fullscreen
    // if the swap chain left it (alt-tab). A frame of the engine's render loop (notify_engine) then ends with
    // Ali3DDeviceResetException, after which the engine makes its textures again; Ali3DException if the device
    // could not be made again.
    void CheckDeviceState(bool notify_engine);
    // Tells if a failed call failed because the device was removed; if so, marks the device lost, and the next
    // CheckDeviceState makes it again
    bool OnDeviceRemoved(HRESULT hr);
    // Makes the device, the swap chain and every resource of the driver again after the device was removed:
    // the textures and shaders in place, empty
    void RecoverDevice();
    void ReleaseDevice();
    bool RestoreDevice();
    // Makes the GPU resources of a texture's tile, without contents
    HRESULT CreateTileResources(D3D11TextureTile &tile, bool render_target, bool opaque);
    // Sets the native surface as the target of the native backbuffer state
    void SetNativeBackbuffer();
    // Unset parameters and release resources related to the display mode
    void ReleaseDisplayMode();
    // An SDL event watch: DXGI leaves exclusive fullscreen when the window loses the focus, and leaves the window on
    // the desktop; it is minimized, as Direct3D 9 does (CheckDeviceState returns to fullscreen with the focus)
    static int OnWindowEvent(void *data, union SDL_Event *event);

    ///////////////////////////////////////////////////////
    // Texture management: implementation
    //
    void UpdateTextureRegion(D3D11TextureTile *tile, const Bitmap *bitmap, bool opaque);
    // Copies pixels from a texture region into a bitmap
    void ReadTextureIntoBitmap(ID3D11Texture2D *src, const Rect &src_rc, bool force_opaque, Bitmap *destination);

    ///////////////////////////////////////////////////////
    // Shader management: implementation
    //
    // Compiles HLSL source, returns null on failure
    ComPtr<ID3DBlob> CompileShader(const char *src, const char *name, const char *entry, const char *target, UINT flags,
                                   bool log_as_error);
    // Creates shader program using provided compiled data
    bool CreateShaderProgram(D3D11Shader::ProgramData &prg, const String &name, const void *data_ptr, size_t data_size);
    void AssignBaseShaderArgs(D3D11Shader::ProgramData &prg, const ShaderDefinition *def);
    void UpdateGlobalShaderArgValues();
    void OutputShaderLog(ComPtr<ID3DBlob> &out_errors, const String &shader_name, bool as_error);
    // Writes constants to the pixel shader constant buffer; false if the device was removed (no draw then)
    bool UploadPSConstants(const float *data, size_t byte_size);
    // Writes world-view-projection matrix to the vertex shader constant buffer; false as above
    bool UploadVSConstants(const glm::mat4 &wvp);
    // Returns a cached blend state object for the given settings
    ID3D11BlendState *GetBlendState(const D3D11BlendDesc &desc);

    //
    // Specialized shaders
    D3D11Shader *CreateTintShader(const D3D11Shader *fallback_shader);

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
        D3D11RTVPtr View;
        // FIXME: replace RendSize with explicit render coordinate offset? merge with ortho matrix?
        Size SurfSize; // actual surface size
        Size RendSize; // coordinate grid size (for centering sprites)
        Rect Viewport;
        glm::mat4 Projection;
        PlaneScaling Scaling;
        bool LinearFilter = false;

        BackbufferState() = default;
        BackbufferState(const D3D11RTVPtr &view, const Size &surf_size, const Size &rend_size, const Rect &view_rc,
                        const glm::mat4 &proj, const PlaneScaling &scale, bool linear_filter);
        BackbufferState(D3D11RTVPtr &&view, const Size &surf_size, const Size &rend_size, const Rect &view_rc,
                        const glm::mat4 &proj, const PlaneScaling &scale, bool linear_filter);
        BackbufferState(const BackbufferState &state) = default;
        BackbufferState(BackbufferState &&state) = default;
        ~BackbufferState() = default;

        BackbufferState &operator=(const BackbufferState &state) = default;
        BackbufferState &operator=(BackbufferState &&state) = default;

        ID3D11RenderTargetView *GetTarget() const { return View.get(); }
    };

    void RenderAndPresent(bool clear_draw_lists);
    // for_display: the frame goes to the screen (and gets the gamma); a copy of the screen is rendered without it
    void RenderImpl(bool clear_draw_lists, bool for_display);
    void RenderToSurface(BackbufferState *state, bool clear_draw_lists);
    void Present();
    // Set current backbuffer state, which properties are used when refering to backbuffer
    void SetBackbufferState(BackbufferState *state, bool clear);
    // Binds pipeline state which is common for all the sprite drawing
    void ApplyBaseState();
    void SetD3DViewport(const Rect &rc);
    // Sets the scissor (render clip), clip rect is passed in the "native" coordinates.
    // Optionally pass render_on_texture if the rendering is done to texture, in native coords,
    // otherwise we assume it is set on a whole screen, scaled to the screen coords.
    void SetScissor(const Rect &clip, bool render_on_texture = false);
    // Turns the scissor off, after the sprite batches
    void ResetScissor() { _context->RSSetState(_rsNoScissor.get()); }
    // Configures rendering mode for the render target, depending on its properties
    // TODO: find a good way to merge with SetRenderTarget
    void SetRenderTarget(const D3D11SpriteBatch *batch, Size &surface_sz, bool clear);
    // Assigns shader constants for post fx (rendering final game image)
    void SetupPostFx(D3D11Bitmap *surface, const BackbufferState &buffer_state);
    void RenderSpriteBatches();
    size_t RenderSpriteBatch(const D3D11SpriteBatch &batch, size_t from, const Size &rend_sz);
    void RenderSprite(const D3D11DrawListEntry *entry, const glm::mat4 &batch_matrix, const SpriteColorTransform &color,
                      const Size &rend_sz);
    // What a plugin's stage callback receives as its data: the ID3D11Device (Direct3D 9 gave IDirect3DDevice9)
    intptr_t GetStageCallbackData() const { return reinterpret_cast<intptr_t>(_device.get()); }
    // Draws the gamma, a whole-screen gray, over the frame on the screen backbuffer
    void RenderSoftwareGamma();
    // blend_override: the blend state to use in place of the one that the bitmap's blend mode gives
    void RenderTexture(D3D11Bitmap *bitmap, int draw_x, int draw_y, const glm::mat4 &batch_matrix,
                       const SpriteColorTransform &color, const Size &rend_sz,
                       const D3D11BlendDesc *blend_override = nullptr);
    // Cleans up render state after rendering a scene
    void PostRenderCleanup();
    // Copies the area of the current render target that the given quad (unit quad
    // transformed by "wvp") is going to cover into a scratch texture, so that the
    // pixel shader can read the destination colors for blend modes that need it.
    // Returns the scratch texture's view, or null if the quad covers nothing.
    ID3D11ShaderResourceView *CopyBlendDestination(const glm::mat4 &wvp);


    D3D11Api _api;
    D3D11DevicePtr _device;
    D3D11ContextPtr _context;
    ComPtr<ID3D11DeviceContext1> _context1; // optional, for partial clears
    ComPtr<IDXGISwapChain> _swapChain;
    D3D_FEATURE_LEVEL _featureLevel = D3D_FEATURE_LEVEL_10_0;
    UINT _maxTextureSize = 8192;
    DXGI_SWAP_CHAIN_DESC _scDesc{};
    D3D11RTVPtr _backbufferView;
    bool _isFullscreen = false;
    bool _vsync = false;

    // A removed device: every texture of the driver, made again in place by a recovery
    std::shared_ptr<D3D11TextureSet> _textures = std::make_shared<D3D11TextureSet>();
    // The game's shaders, made again from their bytecode by a recovery (the built-in ones are made as at the start)
    std::unordered_set<D3D11Shader *> _shaders;
    // The device was removed: a call failed with DXGI_ERROR_DEVICE_REMOVED; the next frame makes it again
    bool _deviceLost = false;
    // The device was made again, and the engine has not been told yet (its textures are empty)
    bool _texturesReset = false;
    // Frames of the render loop drawn; a frame listed in the environment variable AGS_TEST_D3D11_DEVICE_RESET
    // goes through the recovery as if the device was removed (a test: no configuration reaches it)
    uint32_t _frameCount = 0u;
    std::vector<uint32_t> _testResetFrames;

    // Pipeline objects
    ComPtr<ID3D11VertexShader> _vertexShader;
    ComPtr<ID3D11InputLayout> _inputLayout;
    D3D11BufferPtr _vertexBuffer;    // unit quad
    D3D11BufferPtr _vsConstBuffer;   // world-view-projection
    D3D11BufferPtr _psConstBuffer;   // pixel shader constants (any shader)
    D3D11PixelShaderPtr _psStandard; // replaces the fixed function texturing
    ComPtr<ID3D11SamplerState> _samplerPoint;
    ComPtr<ID3D11SamplerState> _samplerLinear;
    ComPtr<ID3D11SamplerState> _samplerAux; // for shader's extra samplers
    ComPtr<ID3D11RasterizerState> _rsNoScissor;
    ComPtr<ID3D11RasterizerState> _rsScissor;
    std::unordered_map<uint32_t, ComPtr<ID3D11BlendState>> _blendStates;

    int _fullscreenDisplay = -1; // a display where exclusive fullscreen was created
    bool _smoothScaling = false;
    bool _renderAtScreenRes = false;
    // Projection matrix of the currently set render target
    glm::mat4 _curProjection;

    // Built-in shaders
    // TODO: RAII-wrapper for IGraphicShader / D3D11Shader pointer
    std::unique_ptr<D3D11Shader> _dummyShader;
    std::unique_ptr<D3D11Shader> _tintShader;

    BackbufferState _screenBackbuffer;
    BackbufferState _nativeBackbuffer;
    const BackbufferState *_currentBackbuffer = nullptr;

    // Saved alpha channel blend settings for the current render target
    D3D11BlendFunc _rtBlendAlpha{};

    // Render target that is currently set for drawing (non-owning), its viewport,
    // and whether it stores a meaningful (premultiplied) alpha channel; the latter
    // is only true for render target textures, not for the screen or native surface.
    ID3D11RenderTargetView *_curRTV = nullptr;
    Rect _curViewport;
    bool _rtHasAlpha = false;

    // Scratch copies of the render target contents, for shader-side blend modes.
    // Kept per texture format and only ever grown, so that alternating between
    // render targets of different sizes does not recreate them every time.
    struct BlendScratch
    {
        D3D11Texture2DPtr Tex;
        D3D11SRVPtr SRV;
        UINT Width = 0u;
        UINT Height = 0u;
    };
    std::unordered_map<UINT, BlendScratch> _blendScratch;
};


class D3D11GraphicsFactory : public GfxDriverFactoryBase<D3D11GraphicsDriver>
{
public:
    ~D3D11GraphicsFactory() override;


    static D3D11GraphicsFactory *GetFactory();

private:
    D3D11GraphicsFactory() = default;

    D3D11GraphicsDriver *EnsureDriverCreated() override;

    bool Init();

    static D3D11GraphicsFactory *_factory;
    //
    // NOTE: the libraries are wrapped in static objects, which means that they
    // are only unloaded at the very program exit. This follows the Direct3D 9
    // implementation, where unloading d3d9.dll before window is destroyed
    // caused problems (at least under WinXP). It is unclear whether the same
    // applies to DXGI / Direct3D 11, but there is no benefit in unloading
    // these early either.
    static Library _libDXGI;
    static Library _libD3D11;
    static Library _libCompiler;
    D3D11Api _api;
};

} // namespace D3D11
} // namespace Engine
} // namespace AGS
