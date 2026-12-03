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
#include "gfx/ogl_headers.h"

#if AGS_HAS_OPENGL
#include <algorithm>
#include <cassert>
#include <cmath>

#include <SDL.h>

#include "debug/out.h"
#include "device/sys_events.h"
#include "gfx/ali3dexception.h"
#include "gfx/ali3dogl.h"
#include "gfx/gfx_def.h"
#include "platform/base/agsplatformdriver.h"
#include "platform/base/sys_main.h"
#include "util/matrix.h"
#include "util/timer.h"

// OpenGL Mathematics Library. We could include only the features we need to decrease compilation time.
#include "glad/glad.h"
#include "glm/ext.hpp"
#include "glm/glm.hpp"

#if AGS_OPENGL_ES2
float get_device_scale();

const char *fbo_extension_string = "GL_OES_framebuffer_object";

#define glGenFramebuffersEXT        glGenFramebuffers
#define glDeleteFramebuffersEXT     glDeleteFramebuffers
#define glBindFramebufferEXT        glBindFramebuffer
#define glCheckFramebufferStatusEXT glCheckFramebufferStatus
#define glFramebufferTexture2DEXT   glFramebufferTexture2D

#define GL_FRAMEBUFFER_EXT          GL_FRAMEBUFFER
#define GL_FRAMEBUFFER_COMPLETE_EXT GL_FRAMEBUFFER_COMPLETE
#define GL_COLOR_ATTACHMENT0_EXT    GL_COLOR_ATTACHMENT0

#endif //AGS_OPENGL_ES2

namespace AGS
{
namespace Engine
{
namespace OGL
{

using namespace AGS::Common;

// Converts rectangle in top->down coordinates into OpenGL's native bottom->up coordinates
Rect TopDownRect(const Rect &rect, int surface_height)
{
    return RectWH(rect.Left, surface_height - 1 - rect.Bottom, rect.GetWidth(), rect.GetHeight());
}


OGLTexture::~OGLTexture()
{
    for (auto &tile : _tiles)
        glDeleteTextures(1, &tile.texture);
    if (_vertex)
    {
        delete[] _vertex;
    }
}

size_t OGLTexture::GetMemSize() const
{
    // FIXME: a proper size in video memory, check OpenGL docs
    size_t sz = 0u;
    for (const auto &tile : _tiles)
        sz += tile.allocWidth * tile.allocHeight * 4;
    return sz;
}

OGLBitmap::~OGLBitmap()
{
    if (_fbo)
        glDeleteFramebuffersEXT(1, &_fbo);
}

OGLShader::OGLShader(const String &name) : BaseShader(name) {}

OGLShader::OGLShader(const String &name, OGLShader::ProgramData &&data) : BaseShader(name), _data(std::move(data)) {}

OGLShader::OGLShader(const String &name, const OGLShader &copy_shader) : BaseShader(name), _data(copy_shader.GetData())
{
}

OGLShader::~OGLShader()
{
    if (_data.Program != 0)
        glDeleteProgram(_data.Program);
}

inline bool OGLShader_ConstantOrder(const std::pair<uint32_t, String> c1, const std::pair<uint32_t, String> c2)
{
    return c1.first < c2.first;
}

uint32_t OGLShader::GetConstantCount()
{
    return _data.Constants.size();
}

String OGLShader::GetConstantName(uint32_t iter_index)
{
    if (iter_index >= _data.ConstantsOrdered.size())
        return {};
    return _data.ConstantsOrdered[iter_index].second;
}

uint32_t OGLShader::GetConstantByIndex(uint32_t iter_index)
{
    if (iter_index >= _data.ConstantsOrdered.size())
        return {};
    return _data.ConstantsOrdered[iter_index].first;
}

uint32_t OGLShader::GetConstantByName(const String &const_name)
{
    if (_data.Program == 0)
        return UINT32_MAX;

    auto it_found = _data.Constants.find(const_name);
    if (it_found != _data.Constants.end())
        return it_found->second;

    GLint index = glGetUniformLocation(_data.Program, const_name.GetCStr());
    if (index < 0)
        return UINT32_MAX;

    _data.Constants[const_name] = index;
    auto constant = std::make_pair(index, const_name);
    _data.ConstantsOrdered.insert(std::upper_bound(_data.ConstantsOrdered.begin(), _data.ConstantsOrdered.end(),
                                                   constant, OGLShader_ConstantOrder),
                                  constant);
    return index;
}

void OGLShader::ResetConstants()
{
    if (_data.Program == 0u)
        return;

    GLint uni_count;
    glGetProgramiv(_data.Program, GL_ACTIVE_UNIFORMS, &uni_count);
    if (uni_count == 0)
        return;

    glUseProgram(_data.Program);
    for (int i = 0; i < uni_count; ++i)
    {
        GLint size;
        GLenum type;
        glGetActiveUniform(_data.Program, i, 0, nullptr, &size, &type, nullptr);
        // NOTE: currently we only support float1->float4 types (float vectors) as custom constants,
        // so reset only these
        switch (type)
        {
        case GL_FLOAT: glUniform1f(i, 0.f); break;
        case GL_FLOAT_VEC2: glUniform2f(i, 0.f, 0.f); break;
        case GL_FLOAT_VEC3: glUniform3f(i, 0.f, 0.f, 0.f); break;
        case GL_FLOAT_VEC4: glUniform4f(i, 0.f, 0.f, 0.f, 0.f); break;
        default: break;
        }
    }
}

OGLShaderInstance::OGLShaderInstance(OGLShader *shader, const String &name) : BaseShaderInstance(name), _shader(shader)
{
    _constantData.resize(OGLShader::NullConstantIndex + 1);
    _samplers.resize(OGLShader::SamplersCap);
}

void OGLShaderInstance::SetShaderConstantF(uint32_t const_index, float value)
{
    SetConstant(const_index, 1u, value);
}

void OGLShaderInstance::SetShaderConstantF2(uint32_t const_index, float x, float y)
{
    SetConstant(const_index, 2u, x, y);
}

void OGLShaderInstance::SetShaderConstantF3(uint32_t const_index, float x, float y, float z)
{
    SetConstant(const_index, 3u, x, y, z);
}

void OGLShaderInstance::SetShaderConstantF4(uint32_t const_index, float x, float y, float z, float w)
{
    SetConstant(const_index, 4u, x, y, z, w);
}

void OGLShaderInstance::SetConstant(uint32_t const_index, uint32_t size, float x, float y, float z, float w)
{
    // Cap the constant index for safety
    if (const_index >= OGLShader::ConstantCap)
        return;

    assert(size <= 4u);
    size = std::min(size, 4u);
    _constantData[const_index] = ConstantValue(const_index, size, x, y, z, w);
}

size_t OGLShaderInstance::GetConstantDataSize()
{
    if (_constantData.size() == 0)
        return 0u;

    uint32_t last_location = 0u;
    for (const auto &c : _constantData)
        last_location = std::max(c.Loc, last_location);
    return (last_location + 1) * ConstantValue::AllocSize;
}

void OGLShaderInstance::GetConstantData(std::vector<float> &data)
{
    data.resize(GetConstantDataSize());
    for (const auto &c : _constantData)
    {
        size_t pos = c.Loc * ConstantValue::AllocSize;
        data[pos + 0] = c.Val[0];
        data[pos + 1] = c.Val[1];
        data[pos + 2] = c.Val[2];
        data[pos + 3] = c.Val[3];
    }
}

OGLShaderInstance::Sampler::Sampler(std::shared_ptr<OGLTexture> tex)
{
    Tex = tex;
    if (tex)
    {
        TexID = tex->_tiles[0].texture;
        TexSize = Size(tex->_tiles[0].width, tex->_tiles[0].height);
    }
}

void OGLShaderInstance::SetShaderSampler(uint32_t sampler_index, std::shared_ptr<Texture> tex)
{
    if (sampler_index < 1u || sampler_index > _samplers.size())
        return;

    _samplers[sampler_index] = Sampler(std::dynamic_pointer_cast<OGLTexture>(tex));
}


OGLGraphicsDriver::OGLGraphicsDriver()
{
    device_screen_physical_width = 0;
    device_screen_physical_height = 0;

    _firstTimeInit = false;
    _nativeSurface = nullptr;
    _canRenderToTexture = false;
    _doRenderToTexture = false;
    SetupDefaultVertices();

    // Shifts comply to GL_RGBA
    _vmem_r_shift_32 = 0;
    _vmem_g_shift_32 = 8;
    _vmem_b_shift_32 = 16;
    _vmem_a_shift_32 = 24;
}

void OGLGraphicsDriver::SetupDefaultVertices()
{
    defaultVertices[0].position.x = 0.0f;
    defaultVertices[0].position.y = 0.0f;
    defaultVertices[0].tu = 0.0;
    defaultVertices[0].tv = 0.0;

    defaultVertices[1].position.x = 1.0f;
    defaultVertices[1].position.y = 0.0f;
    defaultVertices[1].tu = 1.0;
    defaultVertices[1].tv = 0.0;

    defaultVertices[2].position.x = 0.0f;
    defaultVertices[2].position.y = -1.0f;
    defaultVertices[2].tu = 0.0;
    defaultVertices[2].tv = 1.0;

    defaultVertices[3].position.x = 1.0f;
    defaultVertices[3].position.y = -1.0f;
    defaultVertices[3].tu = 1.0;
    defaultVertices[3].tv = 1.0;
}

void OGLGraphicsDriver::UpdateDeviceScreen(const Size & /*screen_size*/)
{
    SDL_GL_GetDrawableSize(_sdlWindow, &device_screen_physical_width, &device_screen_physical_height);
    Debug::Printf("OpenGL: notified of device screen updated to %d x %d, resizing viewport",
                  device_screen_physical_width, device_screen_physical_height);
    _mode.Width = device_screen_physical_width;
    _mode.Height = device_screen_physical_height;
}

void OGLGraphicsDriver::RenderSpritesAtScreenResolution(bool enabled)
{
    if (_canRenderToTexture)
    {
        _doRenderToTexture = !enabled;
    }

    if (_doRenderToTexture)
        glDisable(GL_SCISSOR_TEST);
}

bool OGLGraphicsDriver::IsModeSupported(const DisplayMode &mode)
{
    if (mode.Width <= 0 || mode.Height <= 0)
    {
        SDL_SetError("Invalid resolution parameters: %d x %d", mode.Width, mode.Height);
        return false;
    }
    if (mode.ColorDepth != 32)
    {
        SDL_SetError("Display color depth not supported: %d", mode.ColorDepth);
        return false;
    }
    return true;
}

// GLES2 may have no MIN and MAX blend equations: where the blend shader does not draw Darken and Lighten (a custom
// shader, a tint), they draw as Normal there (0: no blend state)
#ifdef GL_MIN
static const GLenum kGLBlendMin = GL_MIN;
#else
static const GLenum kGLBlendMin = 0;
#endif
#ifdef GL_MAX
static const GLenum kGLBlendMax = GL_MAX;
#else
static const GLenum kGLBlendMax = 0;
#endif
// OpenGL's terms of the blend functions of the shared blend table (kBlendModeDraws), by BlendOp and BlendFactor
static const GLenum kGLBlendOps[kNumBlendOps] = {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, kGLBlendMin,
                                                 kGLBlendMax};
static const GLenum kGLBlendFactors[kNumBlendFactors] = {GL_ZERO,      GL_ONE,
                                                         GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR,
                                                         GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                                                         GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR,
                                                         GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA};

void OGLGraphicsDriver::SetBlendOpUniform(GLenum blend_op, GLenum src_factor, GLenum dst_factor)
{
    SetBlendOpRGBAlpha(blend_op, src_factor, dst_factor, blend_op, src_factor, dst_factor);
}

void OGLGraphicsDriver::SetBlendOpRGB(GLenum rgb_op, GLenum srgb_factor, GLenum drgb_factor)
{
    glBlendEquationSeparate(rgb_op, _blendAlpha.Op);
    glBlendFuncSeparate(srgb_factor, drgb_factor, _blendAlpha.Src, _blendAlpha.Dst);
}

void OGLGraphicsDriver::SetBlendOpRGBAlpha(GLenum rgb_op, GLenum srgb_factor, GLenum drgb_factor, GLenum alpha_op,
                                           GLenum sa_factor, GLenum da_factor)
{
    glBlendEquationSeparate(rgb_op, alpha_op);
    glBlendFuncSeparate(srgb_factor, drgb_factor, sa_factor, da_factor);
    _blendAlpha = BlendOpState(alpha_op, sa_factor, da_factor);
}

bool OGLGraphicsDriver::FirstTimeInit()
{
    // Test capabilities
    TestRenderToTexture();

    // https://registry.khronos.org/OpenGL/extensions/ARB/ARB_texture_non_power_of_two.txt
    const char *exts = (const char *)glGetString(GL_EXTENSIONS);
    _glCapsNonPowerOfTwo = strstr(exts, "GL_ARB_texture_non_power_of_two") != nullptr;

    if (!CreateStandardShaders())
    {
        // The transparency shader is the one that we must have
        if (!_transparencyShader || !_transparencyShader->IsValid())
        {
            Debug::Printf(kDbgMsg_Error,
                          "ERROR: OpenGL: failed to compile standard shaders, graphics driver will not be usable.");
            return false;
        }
        Debug::Printf(kDbgMsg_Error, "ERROR: OpenGL: one or more standard shaders failed to compile, the game may run "
                                     "but have unexpected visuals.");
    }

    _firstTimeInit = true;
    return true;
}

bool OGLGraphicsDriver::InitGlScreen(const DisplayMode &mode)
{
    SDL_Window *window = sys_get_window();
    if (window == nullptr || (SDL_GetWindowFlags(window) & SDL_WINDOW_OPENGL) == 0)
    {
        if (!CreateWindowAndGlContext(mode))
            return false;
    }
    else
    {
#if (AGS_SUPPORT_MULTIDISPLAY)
        sys_window_fit_in_display(mode.DisplayIndex);
#endif
        sys_window_set_style(mode.Mode, Size(mode.Width, mode.Height));
        sys_window_bring_to_front();
    }

    SDL_GL_GetDrawableSize(_sdlWindow, &device_screen_physical_width, &device_screen_physical_height);
    _mode.Width = device_screen_physical_width;
    _mode.Height = device_screen_physical_height;
    return true;
}

void OGLGraphicsDriver::InitGlParams(const DisplayMode &mode)
{
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);

    glEnable(GL_BLEND);
    SetBlendOpUniform(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    _rtBlendAlpha = BlendOpState(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    _capsVsync = SDL_GL_SetSwapInterval(mode.Vsync ? 1 : 0) == 0;
    if (mode.Vsync && !_capsVsync)
        Debug::Printf(kDbgMsg_Warn, "OpenGL: SetVsync (%d) failed: %s", mode.Vsync, SDL_GetError());

    // View matrix is always identity in OpenGL renderer, use the workaround to fill it with GL format
    _stageMatrixes.View = glm::mat4(1.0);
}

bool OGLGraphicsDriver::CreateWindowAndGlContext(const DisplayMode &mode)
{
    // First setup GL attributes before creating SDL GL window
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Error occured setting attribute SDL_GL_CONTEXT_PROFILE_MASK: %s",
                    SDL_GetError());
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Error occured setting attribute SDL_GL_CONTEXT_MAJOR_VERSION: %s",
                    SDL_GetError());
#if AGS_OPENGL_ES2
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Error occured setting attribute SDL_GL_CONTEXT_MINOR_VERSION: %s",
                    SDL_GetError());
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_EGL, 1) != 0)
    {
        Debug::Printf(kDbgMsg_Warn, "Error occured setting attribute SDL_GL_CONTEXT_EGL: %s", SDL_GetError());
    }
#else
    if (SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Error occured setting attribute SDL_GL_CONTEXT_MINOR_VERSION: %s",
                    SDL_GetError());
#endif
    // minimum number of bits for the depth buffer
    if (SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Error occured setting attribute SDL_GL_DEPTH_SIZE: %s",
                    SDL_GetError());
    if (SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8) != 0 || SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8) != 0 ||
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8) != 0)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Error occured setting one of the attributes SDL_GL_(RED|GREEN| BLUE)_SIZE: %s", SDL_GetError());
    }
    if (SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Error occured setting attribute SDL_GL_DOUBLEBUFFER: %s",
                    SDL_GetError());

    SDL_Window *sdl_window =
        sys_window_create("", mode.DisplayIndex, mode.Width, mode.Height, mode.Mode, SDL_WINDOW_OPENGL);
    if (!sdl_window)
    {
        Debug::Printf(kDbgMsg_Error, "Error opening window for OpenGL: %s", SDL_GetError());
        return false;
    }

    SDL_GLContext sdlgl_ctx = SDL_GL_CreateContext(sdl_window);
    if (sdlgl_ctx == NULL)
    {
        Debug::Printf(kDbgMsg_Error, "Error creating OpenGL context: %s", SDL_GetError());
        sys_window_destroy();
        return false;
    }

    if (SDL_GL_MakeCurrent(sdl_window, sdlgl_ctx) != 0)
    {
        Debug::Printf(kDbgMsg_Error, "Error setting current OpenGL context: %s", SDL_GetError());
        SDL_GL_DeleteContext(sdlgl_ctx);
        sys_window_destroy();
        return false;
    }
#if AGS_OPENGL_ES2
    if (!gladLoadGLES2Loader((GLADloadproc)SDL_GL_GetProcAddress))
    {
        Debug::Printf(kDbgMsg_Error, "Failed to load glad with gladLoadGLES2Loader");
    }
#else
    if (!gladLoadGL())
    {
        Debug::Printf(kDbgMsg_Error, "Failed to load GL.");
        return false;
    }
#endif
    _sdlWindow = sdl_window;
    _sdlGlContext = sdlgl_ctx;
#if AGS_PLATFORM_OS_IOS
    // The SDL implementation of the iOS OpenGL view (SDL_uikitopenglview.m) generates its own framebuffer to target the renderbuffer
    // Instead of using framebuffer 0, we ask OpenGL to get the current framebuffer.
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &_screenFramebuffer);
#endif

    const char *gl_version = (const char *)glGetString(GL_VERSION);
    const char *gl_vendor = (const char *)glGetString(GL_VENDOR);
    const char *gl_renderer = (const char *)glGetString(GL_RENDERER);
    String adapter_info =
        String::FromFormat("\tOpenGL: %s\n\tVendor: %s\n\tRenderer: %s", gl_version, gl_vendor, gl_renderer);
    Debug::Printf(kDbgMsg_Info, "OpenGL adapter info:\n%s", adapter_info.GetCStr());
    return true;
}

void OGLGraphicsDriver::DeleteWindowAndGlContext()
{
    SDL_GL_MakeCurrent(nullptr, nullptr);
    if (_sdlGlContext)
    {
        SDL_GL_DeleteContext(_sdlGlContext);
    }
    _sdlGlContext = nullptr;
    sys_window_destroy();
    _sdlWindow = nullptr;
}

inline bool CanDoFrameBuffer()
{
// TODO: untangle the nested #if branches
#if AGS_OPENGL_ES2
    return true;
#else
#ifdef GLAPI
    return GLAD_GL_EXT_framebuffer_object != 0;
#else
#if AGS_PLATFORM_OS_IOS
    const char *fbo_extension_string = "GL_OES_framebuffer_object";
#else
    const char *fbo_extension_string = "GL_EXT_framebuffer_object";
#endif
    const char *extensions = (const char *)glGetString(GL_EXTENSIONS);
    return extensions && strstr(extensions, fbo_extension_string) != NULL;
#endif
#endif
}

void OGLGraphicsDriver::TestRenderToTexture()
{
    if (CanDoFrameBuffer())
    {
        _canRenderToTexture = true;
    }
    else
    {
        _canRenderToTexture = false;
        Debug::Printf(kDbgMsg_Warn, "WARNING: OpenGL extension 'GL_EXT_framebuffer_object' not supported, rendering to "
                                    "texture mode will be disabled.");
    }

    if (!_canRenderToTexture)
        _doRenderToTexture = false;
}

bool OGLGraphicsDriver::CreateStandardShaders()
{
#if AGS_OPENGL_ES2
    if (!GLAD_GL_ES_VERSION_2_0)
#else
    if (!GLAD_GL_VERSION_2_0)
#endif
    {
        Debug::Printf(kDbgMsg_Error, "ERROR: Shaders require a minimum of OpenGL 2.0 support.");
        return false;
    }

    _transparencyShader.reset(CreateTransparencyShader(nullptr));
    _tintShader.reset(CreateTintShader(_transparencyShader.get()));
    _lightShader.reset(CreateLightShader(_transparencyShader.get()));
    _darkenbyAlphaShader.reset(CreateDarkenByAlphaShader(_transparencyShader.get()));
    _lightenByAlphaShader.reset(CreateLightenByAlphaShader(_transparencyShader.get()));
    _blendShader.reset(CreateBlendShader());
    return _transparencyShader->IsValid() && _tintShader->IsValid() && _lightShader->IsValid() &&
           _darkenbyAlphaShader->IsValid() && _lightenByAlphaShader->IsValid();
}

void OGLGraphicsDriver::DeleteShaders()
{
    _transparencyShader = nullptr;
    _tintShader = nullptr;
    _lightShader = nullptr;
    _darkenbyAlphaShader = nullptr;
    _lightenByAlphaShader = nullptr;
    _blendShader = nullptr;
}


static const auto default_vertex_shader_src = ""
#if AGS_OPENGL_ES2
                                              "#version 100 \n"
#else
                                              "#version 120 \n"
#endif
                                              R"EOS(
uniform mat4    iMVPMatrix;

attribute vec2  a_Position;
attribute vec2  a_TexCoord;

varying vec2    vTexCoord;

void main() {
    vTexCoord = a_TexCoord;
    gl_Position = iMVPMatrix * vec4(a_Position.xy, 0.0, 1.0);
}

)EOS";


static const auto transparency_fragment_shader_src = ""
#if AGS_OPENGL_ES2
                                                     "#version 100 \n"
                                                     "precision mediump float; \n"
#else
                                                     "#version 120 \n"
#endif
                                                     R"EOS(
uniform sampler2D   iTexture;
uniform float       iAlpha;

varying vec2        vTexCoord;

void main()
{
    vec4 src_col = texture2D(iTexture, vTexCoord);
    gl_FragColor = vec4(src_col.xyz, src_col.w * iAlpha);
}
)EOS";


// NOTE: this shader emulates "historical" AGS software tinting; it is not
// necessarily "proper" tinting in modern terms.
// The RGB-HSV-RGB conversion found in the Internet (copyright unknown);
// Color processing is replicated from Direct3D shader by Chris Jones
// (Engine/resource/tintshaderLegacy.fx).

// Uniforms:
// iTexture - the sprite texture,
// iAlpha - the global alpha,
// iTintHSV - tint color in HSV,
// iTintAmount - tint amount,
// iTintLuminance - tint luminance.

static const auto tint_fragment_shader_src = ""
#if AGS_OPENGL_ES2
                                             "#version 100 \n"
                                             "precision mediump float; \n"
#else
                                             "#version 120 \n"
#endif
                                             R"EOS(
uniform sampler2D   iTexture;
uniform float       iAlpha;

uniform vec3        iTintHSV;
uniform float       iTintAmount;
uniform float       iTintLuminance;

varying vec2        vTexCoord;

vec3 rgb2hsv(vec3 c)
{
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));

    float d = q.x - min(q.w, q.y);
    const float e = 1.0e-10;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

vec3 hsv2rgb(vec3 c)
{
    vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
    return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
}

float getValue(vec3 color)
{
    float colorMax = max (color[0], color[1]);
    colorMax = max (colorMax, color[2]);
    return colorMax;
}

void main()
{
    vec4 src_col = texture2D(iTexture, vTexCoord);

    float lum = getValue(src_col.xyz);
    lum = max(lum - (1.0 - iTintLuminance), 0.0);
    vec3 new_col = (hsv2rgb(vec3(iTintHSV[0], iTintHSV[1], lum)) * iTintAmount + src_col.xyz * (1.0 - iTintAmount));
    gl_FragColor = vec4(new_col, src_col.w * iAlpha);
}
)EOS";


// NOTE: due to how the lighting works in AGS, this is combined MODULATE / ADD shader.
// if the light is < 0, then MODULATE operation is used, otherwise ADD is used.
// NOTE: it's been said that using branching in shaders produces inefficient code.
// If that will ever become a real problem, we can easily split this shader in two.

// Uniforms:
// iTexture - the sprite texture,
// iAlpha - the global alpha,
// iLight - light level.

static const auto light_fragment_shader_src = ""
#if AGS_OPENGL_ES2
                                              "#version 100 \n"
                                              "precision mediump float; \n"
#else
                                              "#version 120 \n"
#endif
                                              R"EOS(
uniform sampler2D   iTexture;
uniform float       iAlpha;
uniform float       iLight;

varying vec2        vTexCoord;

void main()
{
    vec4 src_col = texture2D(iTexture, vTexCoord);

   if (iLight >= 0.0)
       gl_FragColor = vec4(src_col.xyz + vec3(iLight, iLight, iLight), src_col.w * iAlpha);
   else
       gl_FragColor = vec4(src_col.xyz * (1.0 + iLight), src_col.w * iAlpha);
}
)EOS";

// Blend mode workaround: fades to black by alpha (see RenderTexture)
static const auto darkenbyalpha_fragment_shader_src = ""
#if AGS_OPENGL_ES2
                                                      "#version 100 \n"
                                                      "precision mediump float; \n"
#else
                                                      "#version 120 \n"
#endif
                                                      R"EOS(
uniform sampler2D   iTexture;
uniform float       iAlpha;

varying vec2        vTexCoord;

void main()
{
    vec4 src_col = texture2D(iTexture, vTexCoord);
    gl_FragColor = vec4(src_col.xyz * iAlpha, src_col.w * iAlpha);
}
)EOS";


// Blend mode workaround: fades to white by alpha (see RenderTexture)
static const auto lightenbyalpha_fragment_shader_src = ""
#if AGS_OPENGL_ES2
                                                       "#version 100 \n"
                                                       "precision mediump float; \n"
#else
                                                       "#version 120 \n"
#endif
                                                       R"EOS(
uniform sampler2D   iTexture;
uniform float       iAlpha;

varying vec2        vTexCoord;

void main()
{
    float invalpha = 1.0 - iAlpha;
    vec4 src_col = texture2D(iTexture, vTexCoord);
    gl_FragColor = vec4(src_col.xyz + invalpha - (src_col.xyz*invalpha), src_col.w);
}
)EOS";

// The blend modes that read the destination: what D3D11's standard pixel shader does for them. Its source is
// blend_fragment_shader_version, the shared kBlendShaderSrc and blend_fragment_shader_src; on GLES2 at the highest
// precision the GPU has, as Burn and Dodge divide.
static const char *blend_fragment_shader_version =
#if AGS_OPENGL_ES2
    "#version 100 \n"
    "#ifdef GL_FRAGMENT_PRECISION_HIGH \n"
    "precision highp float; \n"
    "#else \n"
    "precision mediump float; \n"
    "#endif \n";
#else
    "#version 120 \n";
#endif

// Uniforms:
// iTexture - the sprite texture,
// iDstTexture - the copy of the framebuffer under the sprite, at the framebuffer's coordinates (CopyBlendDestination),
// iDstSize - the copy's size,
// iAlpha - the sprite's alpha,
// iBlendMode - BlendModeDraw::ShaderFormula,
// iLightOp, iLightFactor - the light level: 0 multiplies the color by the factor, 1 adds the factor,
// iHasAlpha - 1 where the framebuffer holds premultiplied colors and alpha (a render target),
// iPremul - 1 for a premultiplied sprite texture.
static const char *blend_fragment_shader_src = R"EOS(
uniform sampler2D   iTexture;
uniform sampler2D   iDstTexture;
uniform vec2        iDstSize;
uniform float       iAlpha;
uniform int         iBlendMode;
uniform float       iLightOp;
uniform float       iLightFactor;
uniform float       iHasAlpha;
uniform float       iPremul;

varying vec2        vTexCoord;

void main()
{
    vec4 t = texture2D(iTexture, vTexCoord);
    // a premultiplied sprite has to be converted back before it can be blended
    if (iPremul > 0.5 && t.a > 0.0)
        t.rgb /= t.a;
    vec3 c = (iLightOp < 0.5) ? t.rgb * iLightFactor : clamp(t.rgb + iLightFactor, 0.0, 1.0);
    // nothing to draw if the sprite is fully transparent
    if (t.a * iAlpha < 0.5 / 255.0)
        discard;
    vec4 d4 = texture2D(iDstTexture, gl_FragCoord.xy / iDstSize);
    gl_FragColor = BlendWithDestination(iBlendMode, c, t.a, iAlpha, d4, iHasAlpha > 0.5);
}
)EOS";


OGLShader *OGLGraphicsDriver::CreateTransparencyShader(const OGLShader *fallback_shader)
{
    OGLShader::ProgramData prg;
    if (CreateShaderProgram(prg, "Transparency", default_vertex_shader_src, transparency_fragment_shader_src))
    {
        AssignBaseShaderArgs(prg);
        return new OGLShader("Transparency", std::move(prg));
    }
    else if (fallback_shader)
    {
        return new OGLShader("Transparency", *fallback_shader);
    }
    return new OGLShader("Transparency");
}

OGLShader *OGLGraphicsDriver::CreateTintShader(const OGLShader *fallback_shader)
{
    OGLShader::ProgramData prg;
    if (CreateShaderProgram(prg, "Tinting", default_vertex_shader_src, tint_fragment_shader_src))
    {
        AssignBaseShaderArgs(prg);
        prg.TintHSV = glGetUniformLocation(prg.Program, "iTintHSV");
        prg.TintAmount = glGetUniformLocation(prg.Program, "iTintAmount");
        prg.TintLuminance = glGetUniformLocation(prg.Program, "iTintLuminance");
        return new OGLShader("Tinting", std::move(prg));
    }
    else if (fallback_shader)
    {
        return new OGLShader("Tinting", *fallback_shader);
    }
    return new OGLShader("Tinting");
}

OGLShader *OGLGraphicsDriver::CreateLightShader(const OGLShader *fallback_shader)
{
    OGLShader::ProgramData prg;
    if (CreateShaderProgram(prg, "Lighting", default_vertex_shader_src, light_fragment_shader_src))
    {
        AssignBaseShaderArgs(prg);
        prg.LightingAmount = glGetUniformLocation(prg.Program, "iLight");
        return new OGLShader("Lighting", std::move(prg));
    }
    else if (fallback_shader)
    {
        return new OGLShader("Lighting", *fallback_shader);
    }
    return new OGLShader("Lighting");
}

OGLShader *OGLGraphicsDriver::CreateDarkenByAlphaShader(const OGLShader *fallback_shader)
{
    OGLShader::ProgramData prg;
    if (CreateShaderProgram(prg, "DarkenByAlpha", default_vertex_shader_src, darkenbyalpha_fragment_shader_src))
    {
        AssignBaseShaderArgs(prg);
        return new OGLShader("DarkenByAlpha", std::move(prg));
    }
    else if (fallback_shader)
    {
        return new OGLShader("DarkenByAlpha", *fallback_shader);
    }
    return new OGLShader("DarkenByAlpha");
}

OGLShader *OGLGraphicsDriver::CreateLightenByAlphaShader(const OGLShader *fallback_shader)
{
    OGLShader::ProgramData prg;
    if (CreateShaderProgram(prg, "LightenByAlpha", default_vertex_shader_src, lightenbyalpha_fragment_shader_src))
    {
        AssignBaseShaderArgs(prg);
        return new OGLShader("LightenByAlpha", std::move(prg));
    }
    else if (fallback_shader)
    {
        return new OGLShader("LightenByAlpha", *fallback_shader);
    }
    return new OGLShader("LightenByAlpha");
}

OGLShader *OGLGraphicsDriver::CreateBlendShader()
{
    const String src =
        String::FromFormat("%s%s%s", blend_fragment_shader_version, kBlendShaderSrc, blend_fragment_shader_src);
    OGLShader::ProgramData prg;
    if (!CreateShaderProgram(prg, "Blend", default_vertex_shader_src, src.GetCStr()))
        return nullptr;
    AssignBaseShaderArgs(prg);
    prg.DstTexture = glGetUniformLocation(prg.Program, "iDstTexture");
    prg.DstSize = glGetUniformLocation(prg.Program, "iDstSize");
    prg.BlendMode = glGetUniformLocation(prg.Program, "iBlendMode");
    prg.LightOp = glGetUniformLocation(prg.Program, "iLightOp");
    prg.LightFactor = glGetUniformLocation(prg.Program, "iLightFactor");
    prg.HasAlpha = glGetUniformLocation(prg.Program, "iHasAlpha");
    prg.Premul = glGetUniformLocation(prg.Program, "iPremul");
    return new OGLShader("Blend", std::move(prg));
}

bool OGLGraphicsDriver::CreateShaderProgram(OGLShader::ProgramData &prg, const String &name,
                                            const char *vertex_shader_src, const char *fragment_shader_src)
{
    GLint result;

    GLint vertex_shader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertex_shader, 1, &vertex_shader_src, nullptr);
    glCompileShader(vertex_shader);
    glGetShaderiv(vertex_shader, GL_COMPILE_STATUS, &result);
    if (result == GL_FALSE)
    {
        OutputShaderLog(vertex_shader, name, "vertex shader compilation", true, true);
        glDeleteShader(vertex_shader);
        return false;
    }

    GLint fragment_shader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragment_shader, 1, &fragment_shader_src, nullptr);
    glCompileShader(fragment_shader);
    glGetShaderiv(fragment_shader, GL_COMPILE_STATUS, &result);
    if (result == GL_FALSE)
    {
        OutputShaderLog(fragment_shader, name, "fragment shader compilation", true, true);
        glDeleteShader(vertex_shader);
        glDeleteShader(fragment_shader);
        return false;
    }

    GLuint program = glCreateProgram();
    glAttachShader(program, vertex_shader);
    glAttachShader(program, fragment_shader);
    glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &result);
    // NOTE: the linker will also repeat warnings from the vertex and fragment shaders
    OutputShaderLog(program, name, "program linking", false, result == GL_FALSE);
    if (result == GL_FALSE)
    {
        glDeleteShader(vertex_shader);
        glDeleteShader(fragment_shader);
        glDeleteProgram(program);
        return false;
    }

    glDetachShader(program, vertex_shader);
    glDetachShader(program, fragment_shader);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);

    prg.Program = program;
    Debug::Printf("OpenGL: \"%s\" shader program created successfully", name.GetCStr());

    // TODO: consider using glGetActiveUniform to retrieve a list of uniforms and default values (idk if needed?)
    // See https://docs.gl/gl4/glGetActiveUniform

    return true;
}

void OGLGraphicsDriver::AssignBaseShaderArgs(OGLShader::ProgramData &prg)
{
    prg.A_Position = glGetAttribLocation(prg.Program, "a_Position");
    prg.A_TexCoord = glGetAttribLocation(prg.Program, "a_TexCoord");
    prg.MVPMatrix = glGetUniformLocation(prg.Program, "iMVPMatrix");
    prg.Time = glGetUniformLocation(prg.Program, "iTime");
    prg.GameFrame = glGetUniformLocation(prg.Program, "iGameFrame");
    prg.Texture[0] = glGetUniformLocation(prg.Program, "iTexture");
    if (prg.Texture[0] == -1)
        prg.Texture[0] = glGetUniformLocation(prg.Program, "iTexture0");
    prg.Texture[1] = glGetUniformLocation(prg.Program, "iTexture1");
    prg.Texture[2] = glGetUniformLocation(prg.Program, "iTexture2");
    prg.Texture[3] = glGetUniformLocation(prg.Program, "iTexture3");
    prg.TextureDim[0] = glGetUniformLocation(prg.Program, "iTextureDim");
    if (prg.TextureDim[0] == -1)
        prg.TextureDim[0] = glGetUniformLocation(prg.Program, "iTextureDim0");
    prg.TextureDim[1] = glGetUniformLocation(prg.Program, "iTextureDim1");
    prg.TextureDim[2] = glGetUniformLocation(prg.Program, "iTextureDim2");
    prg.TextureDim[3] = glGetUniformLocation(prg.Program, "iTextureDim3");
    prg.Alpha = glGetUniformLocation(prg.Program, "iAlpha");
    prg.OutputDim = glGetUniformLocation(prg.Program, "iOutputDim");
    glEnableVertexAttribArray(prg.A_Position);
    glEnableVertexAttribArray(prg.A_TexCoord);
}

void OGLGraphicsDriver::UpdateGlobalShaderArgValues()
{
    for (auto &sh : _customShaders)
    {
        const auto &prg = sh->GetData();
        if (prg.Program == 0u)
            continue;

        glUseProgram(prg.Program);
        glUniform1f(prg.Time, _globalShaderConst.Time);
        glUniform1i(prg.GameFrame, _globalShaderConst.GameFrame);
    }
    glUseProgram(0);
}

void OGLGraphicsDriver::OutputShaderLog(GLuint obj_id, const String &shader_name, const char *step_name, bool is_shader,
                                        bool as_error)
{
    GLint log_len;
    if (is_shader)
        glGetShaderiv(obj_id, GL_INFO_LOG_LENGTH, &log_len);
    else
        glGetProgramiv(obj_id, GL_INFO_LOG_LENGTH, &log_len);

    // If we don't expect errors, then skip empty logs
    if (log_len == 0 && !as_error)
        return;

    std::vector<GLchar> error_log(log_len);
    if (log_len > 0)
    {
        if (is_shader)
            glGetShaderInfoLog(obj_id, log_len, &log_len, error_log.data());
        else
            glGetProgramInfoLog(obj_id, log_len, &log_len, error_log.data());
    }

    const MessageType mt = as_error ? kDbgMsg_Error : kDbgMsg_Debug;
    if (as_error)
        Debug::Printf(mt, "ERROR: OpenGL: shader \"%s\" %s:", shader_name.GetCStr(), step_name);
    else
        Debug::Printf(mt, "OpenGL: shader \"%s\" %s:", shader_name.GetCStr(), step_name);
    if (!error_log.empty())
    {
        Debug::Printf(mt, "----------------------------------------");
        Debug::Printf(mt, "%s", error_log.data());
        Debug::Printf(mt, "----------------------------------------");
    }
    else
    {
        Debug::Printf(mt, "Shader output log was empty.");
    }
}

void OGLGraphicsDriver::SetupNativeTarget()
{
    if (_nativeSurface)
    {
        DestroyDDB(_nativeSurface);
        _nativeSurface = nullptr;
        _nativeBackbuffer = BackbufferState();
    }

    // NOTE: ability to render to texture depends on OGL context, which is
    // created in SetDisplayMode, therefore creation of textures require
    // both native size set and context capabilities test passed.
    if (!IsNativeSizeValid() || !_canRenderToTexture)
        return;

    const Size surf_size = _srcRect.GetSize();
    _nativeSurface =
        (OGLBitmap *)CreateRenderTargetDDB(surf_size.Width, surf_size.Height, _mode.ColorDepth, kTxFlags_Opaque);
    auto projection = glm::ortho(0.0f, (float)surf_size.Width, 0.0f, (float)surf_size.Height, 0.0f, 1.0f);
    _nativeBackbuffer = BackbufferState(_nativeSurface->GetFbo(), surf_size, _srcRect.GetSize(),
                                        RectWH(0, 0, surf_size.Width, surf_size.Height), projection, PlaneScaling(),
                                        GL_NEAREST, GL_CLAMP);
}

void OGLGraphicsDriver::SetupViewport()
{
    if (!IsModeSet() || !IsRenderFrameValid())
        return;

    Rect viewport = TopDownRect(_dstRect, device_screen_physical_height);
    auto projection = glm::ortho(0.0f, (float)_srcRect.GetWidth(), 0.0f, (float)_srcRect.GetHeight(), 0.0f, 1.0f);
    const bool linear = _filter && _filter->Linear;
    // Linear: prevent sprite pixels mixing with "texture border" pixels sometimes
    // See: https://stackoverflow.com/questions/56823126/how-is-gl-clamp-in-opengl-different-from-gl-clamp-to-edge
    const int txfilter = linear ? GL_LINEAR : GL_NEAREST;
    const int txclamp = linear ? GL_CLAMP_TO_EDGE : GL_CLAMP;
    _screenBackbuffer = BackbufferState(_screenFramebuffer, Size(_mode.Width, _mode.Height), _srcRect.GetSize(),
                                        viewport, projection, _scaling, txfilter, txclamp);
}

void OGLGraphicsDriver::OnSetFilter()
{
    // the engine sets the filter after the display mode: the screen's backbuffer takes it again
    SetupViewport();
}

bool OGLGraphicsDriver::SetDisplayMode(const DisplayMode &mode)
{
    ReleaseDisplayMode();

    if (mode.ColorDepth < 32)
    {
        SDL_SetError("OpenGL driver does not support non-32bit display mode");
        return false;
    }

    if (_initGfxCallback != nullptr)
        _initGfxCallback(nullptr);

    try
    {
        if (!InitGlScreen(mode))
            return false;
        if (!_firstTimeInit && !FirstTimeInit())
            return false;
        InitGlParams(mode);
    }
    catch (Ali3DException exception)
    {
        SDL_SetError("%s", exception.Message.GetCStr());
        return false;
    }

    OnInit();

    // On certain platforms OpenGL renderer ignores requested screen sizes
    // and uses values imposed by the operating system (device).
    DisplayMode final_mode = mode;
    final_mode.DisplayIndex = sys_get_window_display_index();
    final_mode.Width = device_screen_physical_width;
    final_mode.Height = device_screen_physical_height;
    OnModeSet(final_mode);

    // If we already have a native size set, then update virtual screen and setup backbuffer texture immediately
    CreateVirtualScreen();
    SetupNativeTarget();
    // If we already have a render frame configured, then setup viewport and backbuffer mappings immediately
    SetupViewport();
    return true;
}

void OGLGraphicsDriver::CreateVirtualScreen()
{
    if (!IsModeSet() || !IsNativeSizeValid())
        return;
    // Preset initial stage screen for plugin raw drawing
    SetStageScreen(0, _srcRect.GetSize());
}

bool OGLGraphicsDriver::SetNativeResolution(const GraphicResolution &native_res)
{
    OnSetNativeRes(native_res);
    SetupNativeTarget();
    // If we already have a gfx mode set, then update virtual screen immediately
    CreateVirtualScreen();
    return !_srcRect.IsEmpty();
}

bool OGLGraphicsDriver::SetRenderFrame(const Rect &dst_rect)
{
    if (!IsNativeSizeValid())
        return false;
    OnSetRenderFrame(dst_rect);
    // Also make sure viewport and backbuffer mappings are updated using new native & destination rectangles
    SetupViewport();
    return !_dstRect.IsEmpty();
}

IGfxModeList *OGLGraphicsDriver::GetSupportedModeList(int display_index, int color_depth)
{
    std::vector<DisplayMode> modes{};
    sys_get_desktop_modes(display_index, modes, color_depth);
    if ((modes.size() == 0) && color_depth == 32)
    {
        // Pretend that 24-bit are 32-bit
        sys_get_desktop_modes(display_index, modes, 24);
        for (auto &m : modes)
        {
            m.ColorDepth = 32;
        }
    }
    return new OGLDisplayModeList(modes);
}

void OGLGraphicsDriver::ReleaseDisplayMode()
{
    if (!IsModeSet())
        return;

    _screenBackbuffer = BackbufferState();

    OnModeReleased();
    ClearDrawLists();
    ClearDrawBackups();
    DestroyFxPool();
    DestroyAllStageScreens();

    sys_window_set_style(kWnd_Windowed);
}

void OGLGraphicsDriver::UnInit()
{
    OnUnInit();
    ReleaseDisplayMode();

    if (_nativeSurface)
    {
        DestroyDDB(_nativeSurface);
        _nativeSurface = nullptr;
        _nativeBackbuffer = BackbufferState();
    }

    DeleteShaders();
    for (auto &scratch : _blendScratch)
    {
        if (scratch.Tex)
            glDeleteTextures(1, &scratch.Tex);
        scratch = BlendScratch();
    }
    DeleteWindowAndGlContext();
    sys_window_destroy();
}

OGLGraphicsDriver::~OGLGraphicsDriver()
{
    OGLGraphicsDriver::UnInit();
}

void OGLGraphicsDriver::ClearRectangle(int /*x1*/, int /*y1*/, int /*x2*/, int /*y2*/, RGB * /*color_to_use*/)
{
    // NOTE: this function is practically useless at the moment, because OGL redraws whole game frame each time
}

void OGLGraphicsDriver::GetCopyOfScreenIntoDDB(IDriverDependantBitmap *target, uint32_t batch_skip_filter)
{
    // If we normally render in screen res, restore last frame's lists and
    // render in native res on the given target
    // Also force re-render last frame if we require batch filtering
    if (!_doRenderToTexture || (batch_skip_filter != 0))
    {
        bool old_render_res = _doRenderToTexture;
        _doRenderToTexture = true;
        RedrawLastFrame(batch_skip_filter);
        Render(target);
        _doRenderToTexture = old_render_res;
    }
    else
    {
        // If we normally render in native res, then simply render backbuffer contents
        OGLBitmap *bitmap = (OGLBitmap *)target;
        Size surf_sz = bitmap->GetSize();
        BackbufferState backbuffer =
            BackbufferState(bitmap->GetFbo(), surf_sz, surf_sz, RectWH(0, 0, surf_sz.Width, surf_sz.Height),
                            glm::ortho(0.0f, (float)surf_sz.Width, 0.0f, (float)surf_sz.Height, 0.0f, 1.0f),
                            PlaneScaling(), GL_NEAREST, GL_CLAMP);
        SetBackbufferState(&backbuffer, true);
        SetupPostFx(_nativeSurface, backbuffer);
        RenderTexture(_nativeSurface, 0, 0, glmex::identity(), SpriteColorTransform(), surf_sz);
    }
}

bool OGLGraphicsDriver::GetCopyOfScreenIntoBitmap(Bitmap *destination, const Rect *src_rect, bool at_native_res,
                                                  GraphicResolution *want_fmt, uint32_t batch_skip_filter)
{
    // Currently don't support copying in screen resolution when we are rendering in native
    if (_doRenderToTexture)
        at_native_res = true;

    Rect copy_from = src_rect ? *src_rect : _srcRect;
    if (!at_native_res)
        copy_from = _scaling.ScaleRange(copy_from);
    if (destination->GetColorDepth() != _mode.ColorDepth || destination->GetSize() != copy_from.GetSize())
    {
        if (want_fmt)
            *want_fmt = GraphicResolution(copy_from.GetWidth(), copy_from.GetHeight(), _mode.ColorDepth);
        return false;
    }

    // If we are rendering sprites at the screen resolution, re-render last frame: to the native surface if
    // native res is requested, else to the back buffer, as the front buffer is not ours to read (black while the
    // session is locked or the display is off) and the shown frame holds the gamma, which a copy has none of.
    // Also force re-render last frame if we require batch filtering
    if (!_doRenderToTexture || (batch_skip_filter != 0))
    {
        bool old_render_res = _doRenderToTexture;
        _doRenderToTexture = at_native_res;
        RedrawLastFrame(batch_skip_filter);
        RenderImpl(true, false /* not for display */);
        _doRenderToTexture = old_render_res;
    }

    if (at_native_res)
    {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, _nativeSurface->GetFbo());
    }
    else
    {
#if !AGS_OPENGL_ES2
        glReadBuffer(GL_BACK);
#endif
    }

    // Retrieve the backbuffer pixels
    // NOTE: this is currently hardcoded to read from a 32-bit display mode
    const int bpp = 32 / 8;
    const int buf_sz = copy_from.GetWidth() * copy_from.GetHeight() * bpp;
    std::vector<uint8_t> buffer(buf_sz);
    glReadPixels(copy_from.Left, copy_from.Top, copy_from.GetWidth(), copy_from.GetHeight(), GL_RGBA, GL_UNSIGNED_BYTE,
                 buffer.data());

    // Now convert from OGL RGBA to the bitmap's 32-bit format, the rows go bottom to top;
    // the screen's alpha channel holds junk (or nothing), so a copy of it is opaque
    const bool force_opaque = !at_native_res;
    uint8_t *src_ptr = buffer.data();
    for (int y = destination->GetHeight() - 1; y >= 0; y--)
    {
        unsigned int *dst_ptr = reinterpret_cast<unsigned int *>(&destination->GetScanLineForWriting(y)[0]);
        for (int dx = 0, sx = 0; dx < destination->GetWidth(); ++dx, sx = dx * bpp)
        {
            dst_ptr[dx] =
                makeacol32(src_ptr[sx + 0], src_ptr[sx + 1], src_ptr[sx + 2], force_opaque ? 0xFF : src_ptr[sx + 3]);
        }
        src_ptr += copy_from.GetWidth() * bpp;
    }

    // The surface read holds the frame without the skipped batches: the whole frame is drawn again, so that a
    // read-back that does not draw reads the screen
    if (batch_skip_filter != 0)
    {
        RedrawLastFrame(0u);
        RenderImpl(true, false /* not for display */);
    }
    return true;
}

void OGLGraphicsDriver::Render(int /*xoff*/, int /*yoff*/, GraphicFlip /*flip*/)
{
    RenderAndPresent(true);
}

void OGLGraphicsDriver::RenderToBackBuffer()
{
    RenderImpl(true, true);
}

void OGLGraphicsDriver::Render(IDriverDependantBitmap *target)
{
    OGLBitmap *bitmap = (OGLBitmap *)target;
    Size surf_sz = bitmap->GetSize();
    BackbufferState backbuffer =
        BackbufferState(bitmap->GetFbo(), surf_sz, surf_sz, RectWH(0, 0, surf_sz.Width, surf_sz.Height),
                        glm::ortho(0.0f, (float)surf_sz.Width, 0.0f, (float)surf_sz.Height, 0.0f, 1.0f), PlaneScaling(),
                        GL_NEAREST, GL_CLAMP);
    RenderToSurface(&backbuffer, true);
}

void OGLGraphicsDriver::RenderSprite(const OGLDrawListEntry *entry, const glm::mat4 &batch_matrix,
                                     const SpriteColorTransform &color, const Size &rend_sz)
{
    RenderTexture(entry->ddb, entry->x, entry->y, batch_matrix, color, rend_sz);
}

void OGLGraphicsDriver::RenderTexture(OGLBitmap *bitmap, int draw_x, int draw_y, const glm::mat4 &batch_matrix,
                                      const SpriteColorTransform &color, const Size &rend_sz,
                                      const BlendOpState *blend_override)
{
    SpriteDraw draw;
    DescribeSprite(*bitmap, draw_x, draw_y, color, _smoothScaling, draw);
    const int alpha = draw.Alpha;
    const int light_lev = draw.LightLevel;
    const BlendModeDraw &mode = *draw.Blend;

    const OGLShader::ProgramData *program = nullptr;
    const bool do_tint = draw.TintSat > 0 && _tintShader->GetData().Program > 0;
    const bool do_light = draw.TintSat == 0 && light_lev != 0 && _lightShader->GetData().Program > 0;
    // Blend modes that have to read the destination are computed by the blend shader, as D3D11 does. Custom
    // shaders and the tint shader cannot do this, so they keep the (approximate) blend states below.
    const int shader_blend_id = (!bitmap->GetShader() && !do_tint && _blendShader) ? mode.ShaderFormula : 0;
    const bool shader_blend = shader_blend_id > 0;
    if (bitmap->GetShader())
    {
        // Use custom shader
        OGLShaderInstance *shader_inst = static_cast<OGLShaderInstance *>(bitmap->GetShader());
        program = &shader_inst->GetShaderData();
        glUseProgram(program->Program);

        // Apply custom constants
        // TODO: investigate if there's a more optimal way to do this,
        // something similar to how Direct3D applies all constants as a buffer.
        // See: https://www.khronos.org/opengl/wiki/Uniform_Buffer_Object
        for (const auto &c : shader_inst->GetConstantData())
        {
            switch (c.Size)
            {
            case 1: glUniform1f(c.Loc, c.Val[0]); break;
            case 2: glUniform2f(c.Loc, c.Val[0], c.Val[1]); break;
            case 3: glUniform3f(c.Loc, c.Val[0], c.Val[1], c.Val[2]); break;
            case 4: glUniform4f(c.Loc, c.Val[0], c.Val[1], c.Val[2], c.Val[3]); break;
            default: break;
            }
        }

        const auto &samplers = shader_inst->GetShaderSamplers();
        for (uint32_t i = 1u; i < samplers.size(); ++i)
        {
            if (program->Texture[i] > 0)
            {
                glActiveTexture(GL_TEXTURE0 + i);
                glBindTexture(GL_TEXTURE_2D, samplers[i].TexID);
                glUniform1i(program->Texture[i], i);
                glUniform2f(program->TextureDim[i], samplers[i].TexSize.Width, samplers[i].TexSize.Height);
            }
        }
    }
    else if (do_tint)
    {
        // Use tinting shader
        program = &_tintShader->GetData();

        const float luminance = (light_lev > 0) ? (float)light_lev / 255.0f : 1.0f;

        glUseProgram(program->Program);
        glUniform3f(program->TintHSV, draw.TintHSV[0], draw.TintHSV[1], draw.TintHSV[2]);
        glUniform1f(program->TintAmount, draw.TintAmount);
        glUniform1f(program->TintLuminance, luminance);
    }
    else if (shader_blend)
    {
        program = &_blendShader->GetData();
        // The light level as D3D11's standard pixel shader takes it
        float light_op = 0.f, light_factor = 1.f;
        if ((light_lev >= -255) && (light_lev < 0))
        {
            light_factor = (255 + light_lev) / 255.f;
        }
        else if (light_lev > 0)
        {
            light_op = 1.f;
            light_factor = light_lev / 255.f;
        }
        glUseProgram(program->Program);
        glUniform1i(program->BlendMode, shader_blend_id);
        glUniform1f(program->LightOp, light_op);
        glUniform1f(program->LightFactor, light_factor);
        glUniform1f(program->HasAlpha, _rtHasAlpha ? 1.f : 0.f);
        glUniform1f(program->Premul, (bitmap->GetRenderHint() == kTxHint_PremulAlpha) ? 1.f : 0.f);
        glUniform1i(program->DstTexture, BlendDestUnit);
    }
    else if (do_light)
    {
        // Use light shader
        program = &_lightShader->GetData();
        float n_light_lev = 1.0f;

        // Light level parameter in DDB is measured in units of 1/255,
        // and contains two ranges: -255 to -1 is darker range and
        // 1 to 255 is brighter range.
        // (light level of 0 means "default color")
        if ((light_lev >= -255) && (light_lev < 0))
        {
            // darkening the sprite
            n_light_lev = light_lev / 255.f; // darker, uses MODULATE op
        }
        else if (light_lev > 0)
        {
            // 1 to 255
            n_light_lev = light_lev / 255.f; // brighter, uses ADD op
        }

        glUseProgram(program->Program);
        glUniform1f(program->LightingAmount, n_light_lev);
    }
    else
    {
        // The blend modes that the blend state cannot fade by the sprite's alpha are faded by a shader
        const OGLShader *shader;
        switch (mode.Fade)
        {
        case kBlendFade_ToWhite: shader = _lightenByAlphaShader.get(); break;
        case kBlendFade_ToBlack: shader = _darkenbyAlphaShader.get(); break;
        default: shader = _transparencyShader.get(); break;
        }

        program = &shader->GetData();
        glUseProgram(program->Program);
    }

    glUniform1i(program->Texture[0], 0);
    glUniform2f(program->TextureDim[0], bitmap->GetWidth(), bitmap->GetHeight());
    glUniform1f(program->Alpha, alpha / 255.0f);

    const auto *txdata = bitmap->GetTexture();
    for (size_t ti = 0; ti < txdata->_tiles.size(); ++ti)
    {
        const TileQuad quad = GetTileQuad(*bitmap, txdata->_tiles[ti], draw, rend_sz);
        //
        // IMPORTANT: in OpenGL order of transformation is REVERSE to the order of commands!
        //
        glm::mat4 transform = _curProjection;
        // Origin is at the middle of the surface
        transform = glmex::translate(transform, rend_sz.Width / 2.0f, rend_sz.Height / 2.0f);

        // Global batch transform
        transform = transform * batch_matrix;
        // Self sprite transform (first scale, then rotate and then translate, reversed)
        transform = glmex::transform2d(transform, quad.X, quad.Y, quad.Width, quad.Height, quad.Rotation, quad.PivotX,
                                       quad.PivotY);

        glUniformMatrix4fv(program->MVPMatrix, 1, GL_FALSE, glm::value_ptr(transform));

        if (shader_blend)
        {
            // Give the blend shader the current contents of the area it is about to replace
            const Size dst_size = CopyBlendDestination(transform);
            if (dst_size.IsNull())
                continue; // this tile is completely off the framebuffer
            glUniform2f(program->DstSize, (float)dst_size.Width, (float)dst_size.Height);
        }

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, txdata->_tiles[ti].texture);

        if (draw.Linear)
        {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        else
        {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, _currentBackbuffer->Filter);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, _currentBackbuffer->Filter);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, _currentBackbuffer->TxClamp);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, _currentBackbuffer->TxClamp);
        }

        if (txdata->_vertex != nullptr)
        {
            glVertexAttribPointer(program->A_Position, 2, GL_FLOAT, GL_FALSE, sizeof(OGLCUSTOMVERTEX),
                                  &(txdata->_vertex[ti * 4].position));
            glVertexAttribPointer(program->A_TexCoord, 2, GL_FLOAT, GL_FALSE, sizeof(OGLCUSTOMVERTEX),
                                  &(txdata->_vertex[ti * 4].tu));
        }
        else
        {
            glVertexAttribPointer(program->A_Position, 2, GL_FLOAT, GL_FALSE, sizeof(OGLCUSTOMVERTEX),
                                  &(defaultVertices[0].position));
            glVertexAttribPointer(program->A_TexCoord, 2, GL_FLOAT, GL_FALSE, sizeof(OGLCUSTOMVERTEX),
                                  &(defaultVertices[0].tu));
        }

        // Treat special render modes
        switch (bitmap->GetRenderHint())
        {
        case kTxHint_PremulAlpha:
            glBlendColor(alpha / 255.0f, alpha / 255.0f, alpha / 255.0f, 1.f);
            SetBlendOpRGB(GL_FUNC_ADD, GL_CONSTANT_COLOR, GL_ONE_MINUS_SRC_ALPHA);
            break;
        default: break;
        }

        // FIXME: user blend modes break the above special blend necessary for rendering RT textures
        // Blend modes
        if (shader_blend) // the shader gives the final color and alpha: they replace the framebuffer's
            SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_ONE, GL_ZERO, GL_FUNC_ADD, GL_ONE, GL_ZERO);
        else if (mode.SetsAlpha)
            SetBlendOpRGBAlpha(kGLBlendOps[mode.RGB.Op], kGLBlendFactors[mode.RGB.Src], kGLBlendFactors[mode.RGB.Dst],
                               kGLBlendOps[mode.Alpha.Op], kGLBlendFactors[mode.Alpha.Src],
                               kGLBlendFactors[mode.Alpha.Dst]);
        else if (mode.SetsRGB && kGLBlendOps[mode.RGB.Op] != 0)
            SetBlendOpRGB(kGLBlendOps[mode.RGB.Op], kGLBlendFactors[mode.RGB.Src], kGLBlendFactors[mode.RGB.Dst]);

        // NOTE: without the blend shader, the Darken, Multiply, Burn, Lighten, Screen, Exclusion and Dodge modes get
        // their transparency from the fade-by-alpha shaders chosen above: glTexEnvi does not work together with a
        // shader

        if (blend_override)
            SetBlendOpUniform(blend_override->Op, blend_override->Src, blend_override->Dst);

        // workaround: extra render pass for the blend modes that cannot be achieved with one
        if (mode.Twice && !shader_blend)
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        // Restore default blending mode, using render target's settings
        // FIXME: set everything prior to a texture drawing instead?
        SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, _rtBlendAlpha.Op, _rtBlendAlpha.Src,
                           _rtBlendAlpha.Dst);
    }
    glUseProgram(0);
}

Size OGLGraphicsDriver::CopyBlendDestination(const glm::mat4 &wvp)
{
    // The part of the framebuffer covered by the quad; GetQuadArea counts rows from the top, GL from the bottom
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    const Size target = _curSurfaceSize;
    const Rect area = GetQuadArea(wvp, RectWH(vp[0], target.Height - (vp[1] + vp[3]), vp[2], vp[3]), target);
    if (area.IsEmpty())
        return Size();
    const int copy_y = target.Height - 1 - area.Bottom;

#if AGS_OPENGL_ES2
    GLint alpha_bits = 0;
    glGetIntegerv(GL_ALPHA_BITS, &alpha_bits);
    const bool fb_alpha = alpha_bits > 0;
#else
    const bool fb_alpha = true; // desktop GL copies a framebuffer without alpha as opaque
#endif
    // The scratch texture keeps the framebuffer's coordinates, so the shader reads it at gl_FragCoord
    BlendScratch &scratch = _blendScratch[fb_alpha ? 1 : 0];
    glActiveTexture(GL_TEXTURE0 + BlendDestUnit);
    if (!scratch.Tex || scratch.Width < target.Width || scratch.Height < target.Height)
    {
        if (!scratch.Tex)
            glGenTextures(1, &scratch.Tex);
        scratch.Width = std::max(scratch.Width, target.Width);
        scratch.Height = std::max(scratch.Height, target.Height);
        const GLenum format = fb_alpha ? GL_RGBA : GL_RGB;
        glBindTexture(GL_TEXTURE_2D, scratch.Tex);
        glTexImage2D(GL_TEXTURE_2D, 0, format, scratch.Width, scratch.Height, 0, format, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, scratch.Tex);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, area.Left, copy_y, area.Left, copy_y, area.GetWidth(), area.GetHeight());
    glActiveTexture(GL_TEXTURE0);
    return Size(scratch.Width, scratch.Height);
}

void OGLGraphicsDriver::PostRenderCleanup()
{
    // Reset textures in all stages which we use in shaders, etc
    for (uint32_t i = 0; i <= BlendDestUnit; ++i)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    glActiveTexture(0);
    glUseProgram(0);
}

void OGLGraphicsDriver::RenderAndPresent(bool clear_draw_lists)
{
    RenderImpl(clear_draw_lists, true);
    SDL_GL_SwapWindow(_sdlWindow);
}

void OGLGraphicsDriver::RenderImpl(bool clear_draw_lists, bool for_display)
{
    if (_doRenderToTexture)
    {
        RenderToSurface(&_nativeBackbuffer, clear_draw_lists);
    }
    else
    {
        RenderToSurface(&_screenBackbuffer, clear_draw_lists);
    }

    if (_doRenderToTexture)
    {
        // Draw native texture on a real backbuffer
        SetBackbufferState(&_screenBackbuffer, true);
        SetupPostFx(_nativeSurface, _screenBackbuffer);
        RenderTexture(_nativeSurface, 0, 0, glmex::identity(), SpriteColorTransform(), _srcRect.GetSize());
        glFinish();
    }

    // The screen backbuffer holds the whole frame now; the gamma is drawn on a frame that is shown only
    if (for_display)
    {
        RenderSoftwareGamma();
        glFinish();
    }
}

void OGLGraphicsDriver::RenderToSurface(BackbufferState *state, bool clear_draw_lists)
{
    SetBackbufferState(state, true);
    _stageMatrixes.Projection = _currentBackbuffer->Projection;
    UpdateGlobalShaderArgValues();
    RenderSpriteBatches();
    glFinish();
    PostRenderCleanup();

    if (clear_draw_lists)
    {
        if (!_drawListsRestored)
            BackupDrawLists();
        ClearDrawLists();
    }
    ResetFxPool();
}

void OGLGraphicsDriver::SetBackbufferState(BackbufferState *state, bool clear)
{
    _currentBackbuffer = state;
    _curProjection = state->Projection;
    _curSurfaceSize = state->SurfSize;
    _rtHasAlpha = false;
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, state->Fbo);
    const Rect &viewport = _currentBackbuffer->Viewport;
    glViewport(viewport.Left, viewport.Top, viewport.GetWidth(), viewport.GetHeight());
    glScissor(viewport.Left, viewport.Top, viewport.GetWidth(), viewport.GetHeight());

    if (clear)
    {
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
    }
}

void OGLGraphicsDriver::SetScissor(const Rect &clip, bool render_on_texture)
{
    // Adjust a clipping rect to either whole screen, or a target texture
    Rect scissor;
    if (!clip.IsEmpty())
    {
        scissor = render_on_texture ? clip : _currentBackbuffer->Scaling.ScaleRange(clip);
        int surface_h = render_on_texture ? _curSurfaceSize.Height : _currentBackbuffer->SurfSize.Height;
        scissor = TopDownRect(scissor, surface_h);
    }
    else
    {
        scissor = render_on_texture ? RectWH(_curSurfaceSize) : _currentBackbuffer->Viewport;
    }
    glScissor(scissor.Left, scissor.Top, scissor.GetWidth(), scissor.GetHeight());
}

void OGLGraphicsDriver::SetRenderTarget(const OGLSpriteBatch *batch, Size &rend_sz, bool clear)
{
    if (batch && batch->RenderTarget)
    {
        // Assign an arbitrary render target, and setup render params
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, batch->Fbo);
        const Size surface_sz = Size(batch->RenderTarget->GetWidth(), batch->RenderTarget->GetHeight());
        _curSurfaceSize = surface_sz;
        rend_sz = surface_sz;
        _curProjection = glm::ortho(0.0f, (float)surface_sz.Width, 0.0f, (float)surface_sz.Height, 0.0f, 1.0f);
        glViewport(0, 0, surface_sz.Width, surface_sz.Height);
        // Configure rules for merging sprite alpha values onto a
        // render target, which also contains alpha channel.
        SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_FUNC_ADD, GL_ONE_MINUS_DST_ALPHA,
                           GL_ONE);
        _rtBlendAlpha = BlendOpState(GL_FUNC_ADD, GL_ONE_MINUS_DST_ALPHA, GL_ONE);
    }
    else
    {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, _currentBackbuffer->Fbo);
        _curSurfaceSize = _currentBackbuffer->SurfSize;
        rend_sz = _currentBackbuffer->RendSize;
        _curProjection = _currentBackbuffer->Projection;
        const Rect &viewport = _currentBackbuffer->Viewport;
        glViewport(viewport.Left, viewport.Top, viewport.GetWidth(), viewport.GetHeight());
        glScissor(viewport.Left, viewport.Top, viewport.GetWidth(), viewport.GetHeight());
        // Return back to default alpha merging rules
        SetBlendOpUniform(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        _rtBlendAlpha = BlendOpState(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    _rtHasAlpha = (batch && batch->RenderTarget);

    if (clear)
    {
        glDisable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
    }
}

void OGLGraphicsDriver::SetupPostFx(OGLBitmap *surface, const BackbufferState &backbuffer_state)
{
    OGLShaderInstance *shader = static_cast<OGLShaderInstance *>(surface->GetShader());
    if (!shader)
        return;

    glUseProgram(shader->GetShaderData().Program);
    glUniform2f(shader->GetShaderData().OutputDim,
                backbuffer_state.Scaling.X.ScaleDistance(surface->GetWidthToRender()),
                backbuffer_state.Scaling.Y.ScaleDistance(surface->GetHeightToRender()));
}

void OGLGraphicsDriver::UpdateTextureRegion(OGLTextureTile *tile, const Bitmap *bitmap, bool opaque)
{
    const int texture_width = tile->allocWidth;
    const int texture_height = tile->allocHeight;

    int tile_x = 0, tile_y = 0, tile_width = tile->width, tile_height = tile->height;
    if (texture_width > tile->width)
    {
        int tex_off_x = std::min(texture_width - tile->width - 1, 1);
        tile_x = tex_off_x;
        tile_width += 1 + tex_off_x;
    }
    if (texture_height > tile->height)
    {
        int tex_off_y = std::min(texture_height - tile->height - 1, 1);
        tile_y = tex_off_y;
        tile_height += 1 + tex_off_y;
    }

    const bool use_linear_filtering = (_filter && _filter->Linear) || (_smoothScaling && !opaque);
    uint8_t *orig_ptr = new uint8_t[sizeof(int) * tile_width * tile_height];
    const int pitch = tile_width * sizeof(int);
    uint8_t *mem_ptr = orig_ptr + pitch * tile_y + tile_x * sizeof(int);

    TextureTile fixed_tile;
    fixed_tile.x = tile->x;
    fixed_tile.y = tile->y;
    fixed_tile.width = std::min(tile->width, tile_width);
    fixed_tile.height = std::min(tile->height, tile_height);

    if (opaque)
        BitmapToVideoMemOpaque(bitmap, &fixed_tile, mem_ptr, pitch);
    else
        BitmapToVideoMem(bitmap, &fixed_tile, mem_ptr, pitch, use_linear_filtering);

    // Mimic the behaviour of GL_CLAMP_TO_EDGE for the tile edges
    // NOTE: on some platforms GL_CLAMP_TO_EDGE does not work with the version of OpenGL we're using.
    // TODO: test the GL version to see if this is even necessary?!
    // Info on CLAMP types:
    // https://docs.gl/gl2/glTexParameter
    // https://stackoverflow.com/questions/56823126/how-is-gl-clamp-in-opengl-different-from-gl-clamp-to-edge
    if (tile->width < tile_width)
    {
        if (tile_x > 0)
        {
            for (int y = 0; y < tile_height; y++)
            {
                unsigned int *edge_left_col =
                    reinterpret_cast<unsigned int *>(orig_ptr + y * pitch + (tile_x - 1) * sizeof(int));
                unsigned int *bm_left_col =
                    reinterpret_cast<unsigned int *>(orig_ptr + y * pitch + (tile_x) * sizeof(int));
                *edge_left_col = *bm_left_col & 0x00FFFFFF;
            }
        }
        for (int y = 0; y < tile_height; y++)
        {
            unsigned int *edge_right_col =
                reinterpret_cast<unsigned int *>(orig_ptr + y * pitch + (tile_x + tile->width) * sizeof(int));
            unsigned int *bm_right_col = edge_right_col - 1;
            *edge_right_col = *bm_right_col & 0x00FFFFFF;
        }
    }
    if (tile->height < tile_height)
    {
        if (tile_y > 0)
        {
            unsigned int *edge_top_row = reinterpret_cast<unsigned int *>(orig_ptr + pitch * (tile_y - 1));
            unsigned int *bm_top_row = reinterpret_cast<unsigned int *>(orig_ptr + pitch * (tile_y));
            for (int x = 0; x < tile_width; x++)
            {
                edge_top_row[x] = bm_top_row[x] & 0x00FFFFFF;
            }
        }
        unsigned int *edge_bottom_row = reinterpret_cast<unsigned int *>(orig_ptr + pitch * (tile_y + tile->height));
        unsigned int *bm_bottom_row = reinterpret_cast<unsigned int *>(orig_ptr + pitch * (tile_y + tile->height - 1));
        for (int x = 0; x < tile_width; x++)
        {
            edge_bottom_row[x] = bm_bottom_row[x] & 0x00FFFFFF;
        }
    }

    glBindTexture(GL_TEXTURE_2D, tile->texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tile_width, tile_height, GL_RGBA, GL_UNSIGNED_BYTE, orig_ptr);

    delete[] orig_ptr;
}

/*
    ATI extensions, found at:
    https://registry.khronos.org/OpenGL/extensions/ATI/ATI_meminfo.txt
    NVIDIA extensions, found at:
    https://registry.khronos.org/OpenGL/extensions/NVX/NVX_gpu_memory_info.txt
*/

#define VBO_FREE_MEMORY_ATI          0x87FB
#define TEXTURE_FREE_MEMORY_ATI      0x87FC
#define RENDERBUFFER_FREE_MEMORY_ATI 0x87FD

#define GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX         0x9047
#define GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX   0x9048
#define GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX 0x9049
#define GPU_MEMORY_INFO_EVICTION_COUNT_NVX           0x904A
#define GPU_MEMORY_INFO_EVICTED_MEMORY_NVX           0x904B

uint64_t OGLGraphicsDriver::GetAvailableTextureMemory()
{
    GLint mem[4]{}; // ATI requires array of 4 ints
    const char *exts = (const char *)glGetString(GL_EXTENSIONS);
    if (strstr(exts, "GL_NVX_gpu_memory_info") != nullptr)
        glGetIntegerv(GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &mem[0]);
    else if (strstr(exts, "GL_ATI_meminfo") != nullptr)
        glGetIntegerv(TEXTURE_FREE_MEMORY_ATI, &mem[0]);
    return static_cast<uint64_t>(mem[0]) * 1024u; // retrieved mem is in KB
}

void OGLGraphicsDriver::AdjustSizeToNearestSupportedByCard(int *width, int *height)
{
    int allocated_width = *width, allocated_height = *height;

    // NOTE: we might consider texture atlases in the future, for greater optimization
    if (!_glCapsNonPowerOfTwo)
    {
        int pow2;
        for (pow2 = 2; pow2 < allocated_width; pow2 <<= 1)
            ;
        allocated_width = pow2;
        for (pow2 = 2; pow2 < allocated_height; pow2 <<= 1)
            ;
        allocated_height = pow2;
    }

    *width = allocated_width;
    *height = allocated_height;
}

IDriverDependantBitmap *OGLGraphicsDriver::CreateRenderTargetDDB(int width, int height, int color_depth, int txflags)
{
    if (color_depth != GetCompatibleBitmapFormat(color_depth))
        throw Ali3DException("CreateDDB: bitmap color depth not supported");

    txflags |= kTxFlags_RenderTarget;
    auto txdata =
        std::shared_ptr<OGLTexture>(reinterpret_cast<OGLTexture *>(CreateTexture(width, height, color_depth, txflags)));
    GLuint fbo = 0u;
    glGenFramebuffersEXT(1, &fbo);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
    // FIXME: this ugly accessing internal texture members
    unsigned int tex = txdata->_tiles[0].texture;
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex, 0);
    GLenum status = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
    if (status != GL_FRAMEBUFFER_COMPLETE_EXT)
    {
        throw Ali3DException(String::FromFormat("CreateRenderTargetDDB: failed to create a framebuffer: %x", status));
    }
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, _screenFramebuffer);

    OGLBitmap *ddb = new OGLBitmap(width, height, color_depth, txflags);
    ddb->SetTexture(txdata, fbo, kTxHint_PremulAlpha);
    return ddb;
}

Texture *OGLGraphicsDriver::CreateTexture(int width, int height, int color_depth, int txflags)
{
    assert(width > 0);
    assert(height > 0);
    int allocated_width = width;
    int allocated_height = height;
    AdjustSizeToNearestSupportedByCard(&allocated_width, &allocated_height);
    const bool as_render_target = (txflags & kTxFlags_RenderTarget) != 0;

    // Calculate how many textures will be necessary to
    // store this image
    int max_texture_width = 512;
    int max_texture_height = 512;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_width);
    max_texture_height = max_texture_width;

    int tiles_across = 1, tiles_down = 1;
    if (as_render_target)
    {
        // For render target - just limit the size by the max texture size
        allocated_width = std::min(allocated_width, max_texture_width);
        allocated_height = std::min(allocated_height, max_texture_height);
    }
    else
    {
        tiles_across = (allocated_width + max_texture_width - 1) / max_texture_width;
        tiles_down = (allocated_height + max_texture_height - 1) / max_texture_height;
        assert(tiles_across > 0);
        assert(tiles_down > 0);
        tiles_across = std::max(1, tiles_across);
        tiles_down = std::max(1, tiles_down);
    }

    int tile_width = width / tiles_across;
    int last_tile_extra_width = width % tiles_across;
    int tile_height = height / tiles_down;
    int last_tile_extra_height = height % tiles_down;
    int tile_allocated_width = tile_width;
    int tile_allocated_height = tile_height;

    AdjustSizeToNearestSupportedByCard(&tile_allocated_width, &tile_allocated_height);

    auto *txdata = new OGLTexture(GraphicResolution(width, height, color_depth), as_render_target);
    int num_tiles = tiles_across * tiles_down;
    txdata->_tiles.resize(num_tiles);
    OGLCUSTOMVERTEX *vertices = nullptr;

    if ((!as_render_target) && (num_tiles == 1) && (allocated_width == width) && (allocated_height == height))
    {
        // use default whole-image vertices
    }
    else
    {
        // The texture is not the same as the bitmap, so create some custom vertices
        // so that only the relevant portion of the texture is rendered
        txdata->_vertex = vertices = new OGLCUSTOMVERTEX[num_tiles * 4];
    }

    for (int x = 0; x < tiles_across; x++)
    {
        for (int y = 0; y < tiles_down; y++)
        {
            OGLTextureTile *this_tile = &txdata->_tiles[y * tiles_across + x];
            int this_allocated_width = tile_allocated_width;
            int this_allocated_height = tile_allocated_height;
            this_tile->x = x * tile_width;
            this_tile->y = y * tile_height;
            this_tile->width = tile_width;
            this_tile->height = tile_height;
            if (x == tiles_across - 1)
            {
                this_tile->width += last_tile_extra_width;
                this_allocated_width = this_tile->width;
                AdjustSizeToNearestSupportedByCard(&this_allocated_width, &this_allocated_height);
            }
            if (y == tiles_down - 1)
            {
                this_tile->height += last_tile_extra_height;
                this_allocated_height = this_tile->height;
                AdjustSizeToNearestSupportedByCard(&this_allocated_width, &this_allocated_height);
            }
            this_tile->allocWidth = this_allocated_width;
            this_tile->allocHeight = this_allocated_height;

            // Render targets has to be inverted compared to the default vertices,
            // in order to make their contents appear correct on screen (double invertion).
            // Also they don't need an extra u/v offset, like done for regular textures.
            if (as_render_target)
            {
                for (int i = 0; i < 4; ++i)
                    vertices[i] = defaultVertices[i];
                vertices[0].position.y = -1.f;
                vertices[1].position.y = -1.f;
                vertices[1].tu = (float)this_tile->width / (float)this_allocated_width;
                vertices[2].position.y = 0.f;
                vertices[2].tv = (float)this_tile->height / (float)this_allocated_height;
                vertices[3].position.y = 0.f;
                vertices[3].tu = (float)this_tile->width / (float)this_allocated_width;
                vertices[3].tv = (float)this_tile->height / (float)this_allocated_height;
            }
            else if (vertices != nullptr)
            {
                const int tex_off_x = (this_allocated_width - this_tile->width) > 1 ? 1 : 0;
                const int tex_off_y = (this_allocated_height - this_tile->height) > 1 ? 1 : 0;
                for (int vidx = 0; vidx < 4; vidx++)
                {
                    int i = (y * tiles_across + x) * 4 + vidx;
                    vertices[i] = defaultVertices[vidx];
                    if (vertices[i].tu > 0.0)
                    {
                        vertices[i].tu = (float)(tex_off_x + this_tile->width) / (float)this_allocated_width;
                    }
                    else
                    {
                        vertices[i].tu = (float)(tex_off_x) / (float)this_allocated_width;
                    }
                    if (vertices[i].tv > 0.0)
                    {
                        vertices[i].tv = (float)(tex_off_y + this_tile->height) / (float)this_allocated_height;
                    }
                    else
                    {
                        vertices[i].tv = (float)(tex_off_y) / (float)this_allocated_height;
                    }
                }
            }

            glGenTextures(1, &this_tile->texture);
            glBindTexture(GL_TEXTURE_2D, this_tile->texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            // NOTE: pay attention that the texture format depends on the **display mode**'s format,
            // rather than source bitmap's color depth!
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, this_allocated_width, this_allocated_height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, nullptr);
        }
    }

    return txdata;
}

IGraphicShader *OGLGraphicsDriver::CreateShaderProgram(const String &name, const char *fragment_shader_src,
                                                       const ShaderDefinition * /*def*/)
{
    OGLShader::ProgramData prg;
    if (!CreateShaderProgram(prg, name, default_vertex_shader_src, fragment_shader_src))
        return nullptr;

    AssignBaseShaderArgs(prg);

    OGLShader *shader = new OGLShader(name, std::move(prg));
    _customShaders.push_back(shader);
    return shader;
}

IGraphicShader *OGLGraphicsDriver::CreateShaderProgram(const String &name, const std::vector<uint8_t> &compiled_data,
                                                       const ShaderDefinition * /*def*/)
{
    // TODO: can/should we support using precompiled shaders with OpenGL?
    return nullptr;
}

void OGLGraphicsDriver::DeleteShaderProgram(IGraphicShader *shader)
{
    assert(shader);
    if (shader)
    {
        _customShaders.erase(std::find(_customShaders.begin(), _customShaders.end(), shader));
        delete (OGLShader *)shader;
    }
}

IShaderInstance *OGLGraphicsDriver::CreateShaderInstance(IGraphicShader *shader, const String &name)
{
    assert(shader);
    if (!shader)
        return nullptr;

    return new OGLShaderInstance((OGLShader *)shader, name);
}

void OGLGraphicsDriver::DeleteShaderInstance(IShaderInstance *shader_inst)
{
    assert(shader_inst);
    if (shader_inst)
        delete (OGLShaderInstance *)shader_inst;
}

bool OGLGraphicsDriver::SetVsyncImpl(bool enabled, bool &vsync_res)
{
    if (SDL_GL_SetSwapInterval(enabled) != 0)
    {
        Debug::Printf(kDbgMsg_Warn, "OpenGL: SetVsync (%d) failed: %s", enabled, SDL_GetError());
        return false;
    }
    vsync_res = SDL_GL_GetSwapInterval() != 0;
    return true;
}

OGLGraphicsFactory *OGLGraphicsFactory::_factory = nullptr;

OGLGraphicsFactory::~OGLGraphicsFactory()
{
    _factory = nullptr;
}

/* static */ OGLGraphicsFactory *OGLGraphicsFactory::GetFactory()
{
    if (!_factory)
        _factory = new OGLGraphicsFactory();
    return _factory;
}

OGLGraphicsDriver *OGLGraphicsFactory::EnsureDriverCreated()
{
    if (!_driver)
        _driver = new OGLGraphicsDriver();
    return _driver;
}

void OGLGraphicsDriver::RenderSoftwareGamma()
{
    if (_gamma == 100)
        return;

    // Above 100 the frame is lightened (adds its own color times the gray), below 100 darkened (multiplies by the gray)
    const int color = abs(_gamma - (_gamma > 100 ? 100 : 0)) * 255 / 100;
    OGLBitmap *gamma_ddb = static_cast<OGLBitmap *>(MakeFx(color, color, color));
    gamma_ddb->SetStretch(_srcRect.GetWidth(), _srcRect.GetHeight(), false);

    const BlendOpState blend(GL_FUNC_ADD, GL_DST_COLOR, _gamma > 100 ? GL_ONE : GL_ZERO);
    RenderTexture(gamma_ddb, 0, 0, glmex::identity(), SpriteColorTransform(), _srcRect.GetSize(), &blend);
}

} // namespace OGL
} // namespace Engine
} // namespace AGS

#endif // AGS_HAS_OPENGL
