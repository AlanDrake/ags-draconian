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
// OpenGL graphics factory
//
//=============================================================================
#pragma once

#include <memory>
#include <vector>

#include "gfx/bitmap.h"
#include "gfx/ddb.h"
#include "gfx/gfxdriverbase.h"
#include "gfx/gfxdriverfactorybase.h"
#include "gfx/ogl_headers.h"
#include "glm/glm.hpp"
#include "util/string.h"
#include "util/version.h"

namespace AGS
{
namespace Engine
{

namespace OGL
{

using Common::Bitmap;
using Common::String;
using Common::Version;

struct OGLVECTOR2D
{
    float x = 0.f;
    float y = 0.f;
};

struct OGLCUSTOMVERTEX
{
    OGLVECTOR2D position;
    float tu = 0.f;
    float tv = 0.f;
};

struct OGLTextureTile : public TextureTile
{
    unsigned int texture = 0;
};

struct OGLTexture : Texture
{
    OGLCUSTOMVERTEX *_vertex = nullptr;
    std::vector<OGLTextureTile> _tiles;

    OGLTexture(const GraphicResolution &res, bool rt) : Texture(res, rt) {}
    OGLTexture(uint32_t id, const GraphicResolution &res, bool rt) : Texture(id, res, rt) {}
    ~OGLTexture() override;
    size_t GetMemSize() const override;
};

class OGLBitmap final : public BaseDDB
{
public:
    uint32_t GetRefID() const override { return _data->ID; }
    bool IsValid() const override { return _data != nullptr; }
    void AttachData(std::shared_ptr<Texture> txdata, int txflags) override
    {
        _data = std::static_pointer_cast<OGLTexture>(txdata);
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

    OGLBitmap() = default;

    OGLBitmap(int width, int height, int color_depth, int txflags)
    {
        _size = Size(width, height);
        _scaledSize = _size;
        _colDepth = color_depth;
        _txFlags = txflags;
    }

    ~OGLBitmap() override;

    OGLTexture *GetTexture() const { return _data.get(); }
    std::shared_ptr<OGLTexture> GetSharedTexture() const { return _data; }
    GLuint GetFbo() const { return _fbo; }
    TextureRenderHint GetRenderHint() const { return _renderHint; }

    void SetTexture(std::shared_ptr<OGLTexture> data, GLuint fbo = 0u, TextureRenderHint hint = kTxHint_Normal)
    {
        _data = data;
        _fbo = fbo;
        _renderHint = hint;
    }

private:
    std::shared_ptr<OGLTexture> _data;
    TextureRenderHint _renderHint = kTxHint_Normal;
    bool _useResampler = false;
    // Optional frame buffer object (for rendering onto a texture)
    GLuint _fbo = 0u;
};

class OGLShader final : public BaseShader
{
public:
    uint32_t GetConstantCount() override;
    String GetConstantName(uint32_t iter_index) override;
    uint32_t GetConstantByIndex(uint32_t iter_index) override;
    uint32_t GetConstantByName(const String &const_name) override;
    void ResetConstants() override;

    // A cap of the number of constants that we support (0..N)
    static const uint32_t ConstantCap = 12u;
    // A place in buffer where we will write non-applied values;
    // this is just to streamline the process and don't litter the code with checks
    static const uint32_t NullConstantIndex = ConstantCap;
    // A cap of the number of texture samplers that we support in shader;
    // note that zero index is reserved for the main texture, so unused
    static const uint32_t SamplersCap = 4u;

    struct ProgramData
    {
        GLuint Program = 0u;
        //---------------------------------------
        // Vector shader
        // Default vector shader attributes
        GLuint A_Position = 0;
        GLuint A_TexCoord = 0;
        // Default vector shader uniforms
        GLuint MVPMatrix = 0; // model transformation matrix

        //---------------------------------------
        // Fragment shader:
        // Standard uniforms
        GLuint Time = 0;            // real time
        GLuint GameFrame = 0;       // game (?) frame
        GLuint Texture[4] = {0};    // texture 0..3 (sprite or render target)
        GLuint TextureDim[4] = {0}; // textures 0..3 dimensions
        GLuint Alpha = 0;           // requested global alpha
        GLuint OutputDim = 0;       // output dimensions

        // Specialized uniforms for built-in shaders
        GLuint TintHSV = 0;
        GLuint TintAmount = 0;
        GLuint TintLuminance = 0;
        GLuint LightingAmount = 0;

        // Constants table: maps constant name to the register
        // in the compiled shader
        std::unordered_map<String, uint32_t> Constants;
        // Ordered list of constants: lets iterate over them using
        // a sequential index. Order is by the register (location)
        // in shader program memory.
        std::vector<std::pair<uint32_t, String>> ConstantsOrdered;
    };

    OGLShader(const String &name);
    OGLShader(const String &name, OGLShader::ProgramData &&data);
    OGLShader(const String &name, const OGLShader &copy_shader);
    ~OGLShader() override;

    bool IsValid() const { return _data.Program != 0u; }
    const OGLShader::ProgramData &GetData() const { return _data; }

private:
    OGLShader::ProgramData _data;
};

class OGLShaderInstance final : public BaseShaderInstance
{
public:
    OGLShaderInstance(OGLShader *shader, const String &name);
    ~OGLShaderInstance() override = default;

    IGraphicShader *GetShader() override { return _shader; }

    void SetShaderConstantF(uint32_t const_index, float value) override;
    void SetShaderConstantF2(uint32_t const_index, float x, float y) override;
    void SetShaderConstantF3(uint32_t const_index, float x, float y, float z) override;
    void SetShaderConstantF4(uint32_t const_index, float x, float y, float z, float w) override;

    size_t GetConstantDataSize() override;
    void GetConstantData(std::vector<float> &data) override;

    void SetShaderSampler(uint32_t sampler_index, std::shared_ptr<Texture> tex) override;

    struct ConstantValue
    {
        static const uint32_t AllocSize = 4 * sizeof(float);

        uint32_t Loc = 0u;  // constant location in program
        uint32_t Size = 0u; // size of the constant, in floats
        float Val[4] = {};

        ConstantValue() = default;
        ConstantValue(uint32_t loc, uint32_t size, float x = 0.f, float y = 0.f, float z = 0.f, float w = 0.f)
            : Loc(loc),
              Size(size)
        {
            Val[0] = x;
            Val[1] = y;
            Val[2] = z;
            Val[3] = w;
        }
    };

    struct Sampler
    {
        std::shared_ptr<OGLTexture> Tex;
        // Cached data for quicker access without extra null checks
        GLuint TexID = 0u;
        Size TexSize;

        Sampler() = default;
        Sampler(std::shared_ptr<OGLTexture> tex);
    };

    const OGLShader::ProgramData &GetShaderData() const { return _shader->GetData(); }
    const std::vector<ConstantValue> &GetConstantData() { return _constantData; }
    const std::vector<Sampler> &GetShaderSamplers() const { return _samplers; }

private:
    void SetConstant(uint32_t const_index, uint32_t size, float x = 0.f, float y = 0.f, float z = 0.f, float w = 0.f);

    OGLShader *_shader = nullptr;
    // Constant buffer data, applied each time a shader is used in render
    std::vector<ConstantValue> _constantData;
    std::vector<Sampler> _samplers;
};

struct OGLSpriteBatch : VMSpriteBatch
{
    // Optional render target's frame buffer
    uint32_t Fbo = 0u;

    OGLSpriteBatch() = default;
    OGLSpriteBatch(uint32_t id, const Rect &view, const glm::mat4 &matrix, const glm::mat4 &vp_matrix,
                   const SpriteColorTransform &color)
        : VMSpriteBatch(id, view, matrix, vp_matrix, color)
    {
    }
    OGLSpriteBatch(uint32_t id, OGLBitmap *render_target, const Rect view, const glm::mat4 &matrix,
                   const glm::mat4 &vp_matrix, const SpriteColorTransform &color)
        : VMSpriteBatch(id, render_target, view, matrix, vp_matrix, color),
          Fbo(render_target ? render_target->GetFbo() : 0u)
    {
    }

    // The render target to draw to, 0 for the current backbuffer
    GLuint GetTarget() const { return Fbo; }
    // The render target was deleted: the batch is not drawn
    void ResetTarget()
    {
        RenderTarget = nullptr;
        Fbo = 0u;
        Skip = true;
    }
};

typedef SpriteDrawListEntry<OGLBitmap> OGLDrawListEntry;
typedef std::vector<OGLSpriteBatch> OGLSpriteBatches;


class OGLDisplayModeList : public IGfxModeList
{
public:
    OGLDisplayModeList(const std::vector<DisplayMode> &modes) : _modes(modes) {}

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

class OGLGraphicsDriver : public VideoMemoryGraphicsDriver
{
    // First, in this order: the next commit moves them into the base classes (_gamma into
    // VideoMemoryGraphicsDriver, the rest into VideoMemoryDriverT) at the same offsets
    // Gamma, in percents: a display adjustment drawn on the frame that goes to the screen only
    int _gamma = 100;
    // Sprite batches (parent scene nodes)
    OGLSpriteBatches _spriteBatches;
    // List of sprites to render
    std::vector<OGLDrawListEntry> _spriteList;
    // TODO: these draw list backups are needed only for the fade-in/out effects
    // find out if it's possible to reimplement these effects in main drawing routine.
    SpriteBatchDescs _backupBatchDescs;
    std::vector<std::pair<size_t, size_t>> _backupBatchRange;
    OGLSpriteBatches _backupBatches;
    std::vector<OGLDrawListEntry> _backupSpriteList;
    // Texture for rendering in native resolution
    OGLBitmap *_nativeSurface = nullptr;

public:
    OGLGraphicsDriver();
    ~OGLGraphicsDriver() override;

    ///////////////////////////////////////////////////////
    // Identification
    //
    const char *GetDriverID() override { return "OGL"; }
    const char *GetDriverName() override { return "OpenGL"; }

    ///////////////////////////////////////////////////////
    // Mode initialization
    //
    bool SetDisplayMode(const DisplayMode &mode) override;
    void UpdateDeviceScreen(const Size &screen_size) override;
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
    void RenderSpritesAtScreenResolution(bool enabled) override;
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
    const char *GetShaderPrecompiledExtension() override { return ""; }
    const char *GetShaderSourceExtension() override { return "glsl"; }
    const char *GetShaderDefinitionExtension() override { return ""; }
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
    // Sets up GL objects not related to particular display mode
    bool FirstTimeInit();
    // Creates the window and GL context, unless the window is already an OpenGL one
    bool InitGlScreen(const DisplayMode &mode);
    bool CreateWindowAndGlContext(const DisplayMode &mode);
    void DeleteWindowAndGlContext();
    void InitGlParams(const DisplayMode &mode);
    void SetupDefaultVertices();
    void CreateVirtualScreen();
    void SetupViewport();
    void TestRenderToTexture();
    // Returns false if any of the standard shaders failed to compile
    bool CreateStandardShaders();
    void DeleteShaders();
    // Configure native resolution render target, that is used in render-to-texture mode
    void SetupNativeTarget();
    void ReleaseDisplayMode();

    ///////////////////////////////////////////////////////
    // Texture management: implementation
    //
    void AdjustSizeToNearestSupportedByCard(int *width, int *height);
    void UpdateTextureRegion(OGLTextureTile *tile, const Bitmap *bitmap, bool opaque);

    ///////////////////////////////////////////////////////
    // Shader management: implementation
    //
    bool CreateShaderProgram(OGLShader::ProgramData &prg, const String &name, const char *vertex_shader_src,
                             const char *fragment_shader_src);
    void AssignBaseShaderArgs(OGLShader::ProgramData &prg);
    void UpdateGlobalShaderArgValues();
    void OutputShaderLog(GLuint obj_id, const String &shader_name, const char *step_name, bool is_shader,
                         bool as_error);

    //
    // Specialized shaders
    OGLShader *CreateTransparencyShader(const OGLShader *fallback_shader);
    OGLShader *CreateTintShader(const OGLShader *fallback_shader);
    OGLShader *CreateLightShader(const OGLShader *fallback_shader);
    OGLShader *CreateDarkenByAlphaShader(const OGLShader *fallback_shader);
    OGLShader *CreateLightenByAlphaShader(const OGLShader *fallback_shader);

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
        GLuint Fbo = 0u;
        // FIXME: replace RendSize with explicit render coordinate offset? merge with ortho matrix?
        Size SurfSize; // actual surface size
        Size RendSize; // coordinate grid size (for centering sprites)
        // Viewport and scissor rect, in OpenGL screen coordinates (0,0 is at left-bottom)
        Rect Viewport;
        glm::mat4 Projection;
        PlaneScaling Scaling;
        int Filter = 0;
        int TxClamp = 0;

        BackbufferState() = default;
        BackbufferState(GLuint fbo, const Size &surf_size, const Size &rend_size, const Rect &view,
                        const glm::mat4 &proj, const PlaneScaling &scale, int filter, int txclamp)
            : Fbo(fbo),
              SurfSize(surf_size),
              RendSize(rend_size),
              Viewport(view),
              Projection(proj),
              Scaling(scale),
              Filter(filter),
              TxClamp(txclamp)
        {
        }
        ~BackbufferState() = default;

        GLuint GetTarget() const { return Fbo; }
    };

    void RenderAndPresent(bool clear_draw_lists);
    // for_display: the frame goes to the screen (and gets the gamma); a copy of the screen is rendered without it
    void RenderImpl(bool clear_draw_lists, bool for_display);
    void RenderToSurface(BackbufferState *state, bool clear_draw_lists);
    // TODO: find a good way to merge with SetRenderTarget
    void SetBackbufferState(BackbufferState *state, bool clear);
    // Sets the scissor (render clip), clip rect is passed in the "native" coordinates.
    // render_on_texture: the rendering is done to a texture of the current surface size, in native coords;
    // otherwise we assume it is set on a whole screen, scaled to the screen coords.
    void SetScissor(const Rect &clip, bool render_on_texture);
    // Turns the scissor off, after the sprite batches
    void ResetScissor() { glDisable(GL_SCISSOR_TEST); }
    // Configures rendering mode for the render target, depending on its properties
    void SetRenderTarget(const OGLSpriteBatch *batch, Size &rend_sz, bool clear);
    // Assigns shader constants for post fx (rendering final game image)
    void SetupPostFx(OGLBitmap *surface, const BackbufferState &backbuffer_state);
    void RenderSpriteBatches();
    size_t RenderSpriteBatch(const OGLSpriteBatch &batch, size_t from, const Size &rend_sz);
    void RenderSprite(const OGLDrawListEntry *entry, const glm::mat4 &batch_matrix, const SpriteColorTransform &color,
                      const Size &rend_sz);
    // What a plugin's stage callback receives as its data: nothing for OpenGL
    intptr_t GetStageCallbackData() const { return 0; }
    struct BlendOpState;
    // blend_override: the blend to use in place of the one that the bitmap's blend mode gives
    void RenderTexture(OGLBitmap *bitmap, int draw_x, int draw_y, const glm::mat4 &batch_matrix,
                       const SpriteColorTransform &color, const Size &rend_sz,
                       const BlendOpState *blend_override = nullptr);
    void PostRenderCleanup();

    void SetBlendOpUniform(GLenum blend_op, GLenum src_factor, GLenum dst_factor);
    // Sets blend settings for RGB only, and keeps previously set alpha blend settings
    void SetBlendOpRGB(GLenum rgb_op, GLenum srgb_factor, GLenum drgb_factor);
    // Sets blend settings with separate op for alpha, and saves used alpha params
    void SetBlendOpRGBAlpha(GLenum rgb_op, GLenum srgb_factor, GLenum drgb_factor, GLenum alpha_op, GLenum sa_factor,
                            GLenum da_factor);


    bool _firstTimeInit = false;
    SDL_Window *_sdlWindow = nullptr;
    SDL_GLContext _sdlGlContext = nullptr;
    OGLCUSTOMVERTEX defaultVertices[4];
    bool _smoothScaling = false;

    // Built-in shaders
    // TODO: RAII-wrapper for IGraphicShader / OGLShader pointer
    std::unique_ptr<OGLShader> _transparencyShader;
    std::unique_ptr<OGLShader> _tintShader;
    std::unique_ptr<OGLShader> _lightShader;
    std::unique_ptr<OGLShader> _darkenbyAlphaShader;
    std::unique_ptr<OGLShader> _lightenByAlphaShader;
    // Custom shader references: these are currently required for updating global constants
    std::vector<OGLShader *> _customShaders;

    int device_screen_physical_width;
    int device_screen_physical_height;

    // Final fbo, depends on platform we run on
    GLint _screenFramebuffer = 0u;
    bool _glCapsNonPowerOfTwo = false;
    // These two flags define whether driver can, and should (respectively)
    // render sprites to texture, and then texture to screen, as opposed to
    // rendering to screen directly. This is known as supersampling mode
    bool _canRenderToTexture{};
    bool _doRenderToTexture{};
    BackbufferState _screenBackbuffer;
    BackbufferState _nativeBackbuffer;
    BackbufferState *_currentBackbuffer = nullptr;
    // Projection matrix and size of the currently set render target
    glm::mat4 _curProjection;
    Size _curSurfaceSize;

    // Saved blend settings
    struct BlendOpState
    {
        GLenum Op{}, Src{}, Dst{};
        BlendOpState() = default;
        BlendOpState(GLenum op, GLenum src, GLenum dst) : Op(op), Src(src), Dst(dst) {}
    };

    // Saved alpha channel blend settings for the current render target
    BlendOpState _rtBlendAlpha{};
    // Saved current blend settings exclusive for alpha channel; for convenience,
    // because GL does not have functions for setting ONLY RGB or ONLY alpha ops.
    BlendOpState _blendAlpha{};
    // Draws the gamma, a whole-screen gray, over the frame on the screen backbuffer
    void RenderSoftwareGamma();
};


class OGLGraphicsFactory : public GfxDriverFactoryBase<OGLGraphicsDriver>
{
public:
    ~OGLGraphicsFactory() override;


    static OGLGraphicsFactory *GetFactory();

private:
    OGLGraphicsDriver *EnsureDriverCreated() override;

    static OGLGraphicsFactory *_factory;
};

} // namespace OGL
} // namespace Engine
} // namespace AGS
