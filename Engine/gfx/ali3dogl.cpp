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
#include <stack>

#include <SDL.h>

#include "debug/out.h"
#include "device/sys_events.h"
#include "gfx/ali3dexception.h"
#include "gfx/ali3dogl.h"
#include "gfx/gfx_def.h"
#include "gfx/gfxfilter_aaogl.h"
#include "gfx/gfxfilter_ogl.h"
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

bool is_redrawing = false; // used to avoid reapplying gamma correction

// Converts rectangle in top->down coordinates into OpenGL's native bottom->up coordinates
Rect TopDownRect(const Rect &rect, int surface_height)
{
    return RectWH(rect.Left, surface_height - 1 - rect.Bottom, rect.GetWidth(), rect.GetHeight());
}


OGLTexture::~OGLTexture()
{
    if (_tiles)
    {
        for (size_t i = 0; i < _numTiles; ++i)
            glDeleteTextures(1, &(_tiles[i].texture));
        delete[] _tiles;
    }
    if (_vertex)
    {
        delete[] _vertex;
    }
}

size_t OGLTexture::GetMemSize() const
{
    // FIXME: a proper size in video memory, check OpenGL docs
    size_t sz = 0u;
    for (size_t i = 0; i < _numTiles; ++i)
        sz += _tiles[i].allocWidth * _tiles[i].allocHeight * 4;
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
    _gamma = 100;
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

bool OGLGraphicsDriver::SupportsGammaControl()
{
    return true;
}

void OGLGraphicsDriver::SetGamma(int new_gamma)
{
    _gamma = new_gamma;
}

void OGLGraphicsDriver::SetGraphicsFilter(POGLFilter filter)
{
    _filter = filter;
    OnSetFilter();
}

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
// this has to be redone because it's too confusing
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
// textID - texture index (usually 0),
// tintHSV - tint color in HSV,
// tintAmnTrsLum - tint parameters: amount, translucence (alpha), luminance.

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
// textID - texture index (usually 0),
// light - light level,
// alpha - color alpha value.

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

// blend hack 1: darken to simulate transparency as a replacement to glTexEnvi for blend mode workarounds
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


// blend hack 2: lighten  to simulate transparency as a replacement to glTexEnvi for blend mode workarounds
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
    // NOTE: that linker will also repeat warnings from the vertext and fragment shaders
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
    if (error_log.size() > 0)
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
    int txfilter = GL_NEAREST, txclamp = GL_CLAMP;
    if (_filter)
        _filter->GetFilteringForStandardSprite(txfilter, txclamp);
    _screenBackbuffer = BackbufferState(_screenFramebuffer, Size(_mode.Width, _mode.Height), _srcRect.GetSize(),
                                        viewport, projection, _scaling, txfilter, txclamp);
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

int OGLGraphicsDriver::GetDisplayDepthForNativeDepth(int /*native_color_depth*/) const
{
    // TODO: check for device caps to know which depth is supported?
    return 32;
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

PGfxFilter OGLGraphicsDriver::GetGraphicsFilter() const
{
    return _filter;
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
        RenderTexture(_nativeSurface, 0, 0, backbuffer.Projection, glmex::identity(), SpriteColorTransform(), surf_sz);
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

    // If we are rendering sprites at the screen resolution, and requested native res,
    // re-render last frame to the native surface
    // Also force re-render last frame if we require batch filtering
    if ((at_native_res && !_doRenderToTexture) || (batch_skip_filter != 0))
    {
        bool old_render_res = _doRenderToTexture;
        _doRenderToTexture = at_native_res;
        RedrawLastFrame(batch_skip_filter);
        RenderImpl(true);
        _doRenderToTexture = old_render_res;
    }

    if (at_native_res)
    {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, _nativeSurface->GetFbo());
    }
    else
    {
        // CHECKME: is this condition still relevant?
#if !AGS_OPENGL_ES2
        glReadBuffer(GL_FRONT);
#endif
    }

    // Retrieve the backbuffer pixels
    // NOTE: this is currently hardcoded to read from a 32-bit display mode
    const int bpp = 32 / 8;
    const int buf_sz = copy_from.GetWidth() * copy_from.GetHeight() * bpp;
    std::vector<uint8_t> buffer(buf_sz);
    glReadPixels(copy_from.Left, copy_from.Top, copy_from.GetWidth(), copy_from.GetHeight(), GL_RGBA, GL_UNSIGNED_BYTE,
                 buffer.data());

    // Now convert from OGL RGBA to Allegro RGBA pixel format
    uint8_t *src_ptr = buffer.data();
    for (int y = destination->GetHeight() - 1; y >= 0; y--)
    {
        unsigned int *dst_ptr = reinterpret_cast<unsigned int *>(&destination->GetScanLineForWriting(y)[0]);
        for (int dx = 0, sx = 0; dx < destination->GetWidth(); ++dx, sx = dx * bpp)
        {
            dst_ptr[dx] = makeacol32(src_ptr[sx + 0], src_ptr[sx + 1], src_ptr[sx + 2], src_ptr[sx + 3]);
        }
        src_ptr += copy_from.GetWidth() * bpp;
    }

    return true;
}

void OGLGraphicsDriver::Render()
{
    Render(0, 0, kFlip_None);
}

void OGLGraphicsDriver::Render(int /*xoff*/, int /*yoff*/, GraphicFlip /*flip*/)
{
    RenderAndPresent(true);
}

void OGLGraphicsDriver::RenderToBackBuffer()
{
    RenderImpl(true);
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
    is_redrawing = false;
}

void OGLGraphicsDriver::RenderSprite(const OGLDrawListEntry *entry, const glm::mat4 &projection,
                                     const glm::mat4 &global_matrix, const SpriteColorTransform &color,
                                     const Size &rend_sz)
{
    RenderTexture(entry->ddb, entry->x, entry->y, projection, global_matrix, color, rend_sz);
}

void OGLGraphicsDriver::RenderTexture(OGLBitmap *bitmap, int draw_x, int draw_y, const glm::mat4 &projection,
                                      const glm::mat4 &global_matrix, const SpriteColorTransform &color,
                                      const Size &rend_sz)
{
    const int alpha = (color.Alpha * bitmap->GetAlpha()) / 255;
    const int invalpha = 255 - alpha;

    const OGLShader::ProgramData *program = nullptr;

    int tint_r, tint_g, tint_b, tint_sat, light_lev;
    bitmap->GetTint(tint_r, tint_g, tint_b, tint_sat);
    light_lev = bitmap->GetLightLevel();
    const bool do_tint = tint_sat > 0 && _tintShader->GetData().Program > 0;
    const bool do_light = tint_sat == 0 && light_lev != 0 && _lightShader->GetData().Program > 0;
    if (bitmap->GetShader())
    {
        // Use custom shader
        OGLShaderInstance *shader_inst = (OGLShaderInstance *)bitmap->GetShader();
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

        float rgb[3];
        float sat_trs_lum[3]; // saturation / transparency / luminance
        rgb_to_hsv(tint_r, tint_g, tint_b, &rgb[0], &rgb[1], &rgb[2]);
        rgb[0] /= 360.0; // In HSV, Hue is 0-360

        sat_trs_lum[0] = (float)tint_sat / 255.0;

        if (light_lev > 0)
            sat_trs_lum[2] = (float)light_lev / 255.0;
        else
            sat_trs_lum[2] = 1.0f;

        glUseProgram(program->Program);
        glUniform3f(program->TintHSV, rgb[0], rgb[1], rgb[2]);
        glUniform1f(program->TintAmount, sat_trs_lum[0]);
        glUniform1f(program->TintLuminance, sat_trs_lum[2]);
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
        const OGLShader *shader;
        switch (bitmap->GetBlendMode())
        {
        case kBlend_Darken:
        case kBlend_Multiply:
        case kBlend_Burn: // burn is imperfect due to blend mode, darker than normal even when trasparent
            // hack for blendmodes: fade to white to make it transparent
            shader = _lightenByAlphaShader.get();
            break;
        case kBlend_Lighten:
        case kBlend_Screen:
        case kBlend_Exclusion:
        case kBlend_Dodge:
            // hack for blendmodes: fade to black to make it transparent
            shader = _darkenbyAlphaShader.get();
            break;
        default:
            // Use default processing
            shader = _transparencyShader.get();
            break;
        }

        program = &shader->GetData();
        glUseProgram(program->Program);
    }

    glUniform1i(program->Texture[0], 0);
    glUniform2f(program->TextureDim[0], bitmap->GetWidth(), bitmap->GetHeight());
    glUniform1f(program->Alpha, alpha / 255.0f);

    // The whole sprite's quad, placed by its origin
    float quad_x, quad_y, width, height;
    bitmap->GetQuad(draw_x, draw_y, quad_x, quad_y, width, height);
    float x_proportion = width / (float)bitmap->GetWidth();
    float y_proportion = height / (float)bitmap->GetHeight();

    const auto *txdata = bitmap->GetTexture();
    for (size_t ti = 0; ti < txdata->_numTiles; ++ti)
    {
        width = txdata->_tiles[ti].width * x_proportion;
        height = txdata->_tiles[ti].height * y_proportion;
        float x_offset, y_offset;
        if ((bitmap->GetFlip() & kFlip_Horizontal) != 0)
            x_offset = (bitmap->GetWidth() - (txdata->_tiles[ti].x + txdata->_tiles[ti].width)) * x_proportion;
        else
            x_offset = txdata->_tiles[ti].x * x_proportion;
        if ((bitmap->GetFlip() & kFlip_Vertical) != 0)
            y_offset = (bitmap->GetHeight() - (txdata->_tiles[ti].y + txdata->_tiles[ti].height)) * y_proportion;
        else
            y_offset = txdata->_tiles[ti].y * y_proportion;
        float this_x = quad_x + x_offset;
        float this_y = quad_y + y_offset;

        //Setup translation and scaling matrices
        float scaled_width = width;
        float scaled_height = height;
        if ((bitmap->GetFlip() & kFlip_Horizontal) != 0)
        {
            // The usual transform changes 0..1 into 0..width
            // So first negate it (which changes 0..w into -w..0)
            scaled_width = -scaled_width;
            // and now shift it over to make it 0..w again
            this_x += width;
        }
        if ((bitmap->GetFlip() & kFlip_Vertical) != 0)
        {
            scaled_height = -scaled_height;
            this_y += height;
        }
        // Center inside a rendering rect
        // FIXME: this should be a part of a projection matrix, afaik
        this_x = (-(rend_sz.Width / 2.0f)) + this_x;
        this_y = (rend_sz.Height / 2.0f) - this_y; // inverse axis

        // Setup rotation and pivot
        float rot_z = bitmap->GetRotation();
        const Pointf &pivot = bitmap->GetPivot();
        float pivot_x = -(scaled_width * pivot.X), pivot_y = (scaled_height * pivot.Y);

        //
        // IMPORTANT: in OpenGL order of transformation is REVERSE to the order of commands!
        //
        glm::mat4 transform = projection;
        // Origin is at the middle of the surface
        transform = glmex::translate(transform, rend_sz.Width / 2.0f, rend_sz.Height / 2.0f);

        // Global batch transform
        transform = transform * global_matrix;
        // Self sprite transform (first scale, then rotate and then translate, reversed)
        transform = glmex::transform2d(transform, this_x, this_y, scaled_width, scaled_height, rot_z, pivot_x, pivot_y);

        glUniformMatrix4fv(program->MVPMatrix, 1, GL_FALSE, glm::value_ptr(transform));

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, txdata->_tiles[ti].texture);

        if ((_smoothScaling) && bitmap->GetUseResampler() && (bitmap->GetSizeToRender() != bitmap->GetSize()))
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
        switch (bitmap->GetBlendMode())
        {
        case kBlend_Normal:
            // blend mode is always NORMAL at this point
            // SetBlendOpRGB(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); // ALPHA
            break;
        case kBlend_Add: SetBlendOpRGB(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE); break; // ADD (transparency = strength)
#ifdef GL_MIN
        case kBlend_Darken: SetBlendOpRGB(GL_MIN, GL_ONE, GL_ONE); break; // DARKEN
#endif
#ifdef GL_MAX
        case kBlend_Lighten: SetBlendOpRGB(GL_MAX, GL_ONE, GL_ONE); break; // LIGHTEN
#endif
        case kBlend_Multiply: SetBlendOpRGB(GL_FUNC_ADD, GL_ZERO, GL_SRC_COLOR); break;        // MULTIPLY
        case kBlend_Screen: SetBlendOpRGB(GL_FUNC_ADD, GL_ONE, GL_ONE_MINUS_SRC_COLOR); break; // SCREEN
        case kBlend_Subtract:
            SetBlendOpRGB(GL_FUNC_REVERSE_SUBTRACT, GL_SRC_ALPHA, GL_ONE);
            break; // SUBTRACT (transparency = strength)
        case kBlend_Exclusion:
            SetBlendOpRGB(GL_FUNC_ADD, GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_SRC_COLOR);
            break; // EXCLUSION
        // APPROXIMATIONS (need pixel shaders)
        case kBlend_Burn:
            SetBlendOpRGB(GL_FUNC_SUBTRACT, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR);
            break; // LINEAR BURN (approximation)
        case kBlend_Dodge:
            SetBlendOpRGB(GL_FUNC_ADD, GL_DST_COLOR, GL_ONE);
            break; // fake color dodge (half strength of the real thing)
        // IMPORTANT: please note that we are rendering onto a surface that has a premultiplied alpha,
        // that's why Copy blend modes are somewhat different from the math you'd normally expect;
        // i.e. we do not use GL_ONE, GL_ZERO to copy RGB, but GL_SRC_ALPHA, GL_ZERO.
        case kBlend_Copy: SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ZERO, GL_FUNC_ADD, GL_ONE, GL_ZERO); break;
        case kBlend_CopyRGB:
            SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_DST_ALPHA, GL_ZERO, GL_FUNC_ADD, GL_ZERO, GL_ONE);
            break;
        case kBlend_CopyAlpha:
            // FIXME: this does not really work whenever destination has non-opaque alpha,
            // because destination surface colors are alpha-premultiplied!
            SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_ZERO, GL_SRC_ALPHA, GL_FUNC_ADD, GL_ONE, GL_ZERO);
            break;
        default: break;
        }

        // WORKAROUNDS - BEGIN
        /*
    // 2025-03-25@AVD: Reimplemented as _darkenbyAlphaShader and _darkenbyAlphaShader to match D3D output.
    // Currently, OGL always uses a shader here, which can't be mixed with glTexEnvi this way.

    // allow transparency with blending modes
    // darken/lighten the base sprite so a higher transparency value makes it trasparent
    switch (bmpToDraw->GetBlendMode())
    {
    case kBlend_Darken:
    case kBlend_Multiply:
    case kBlend_Burn: // burn is imperfect due to blend mode, darker than normal even when trasparent
        // fade to white
#if !AGS_OPENGL_ES2 // glTexEnvi and glColor4f are not available on OpenGL ES2, need to rewrite the code here
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_ADD);
        glColor4f(invalpha / 255.f, invalpha / 255.f, invalpha / 255.f, invalpha / 255.f);
#endif // !AGS_OPENGL_ES2
        break;
    case kBlend_Lighten:
    case kBlend_Screen:
    case kBlend_Exclusion:
    case kBlend_Dodge:
#if !AGS_OPENGL_ES2
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor4f(alpha / 255.f, alpha / 255f, alpha / 255.f, alpha / 255.f);
#endif // !AGS_OPENGL_ES2
        break;
    default:
        break;
    }
    */

        // workaround: extra render pass for the blend modes that cannot be achieved with one
        switch (bitmap->GetBlendMode())
        {
        case kBlend_Dodge:
            // since the dodge is only half strength we can get a closer approx by drawing it twice
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            break;
        default: break;
        }
        // BLENDMODES WORKAROUNDS - END

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        // Restore default blending mode, using render target's settings
        // FIXME: set everything prior to a texture drawing instead?
        SetBlendOpRGBAlpha(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, _rtBlendAlpha.Op, _rtBlendAlpha.Src,
                           _rtBlendAlpha.Dst);
    }
    glUseProgram(0);
}

void OGLGraphicsDriver::PostRenderCleanup()
{
    // Reset textures in all stages which we use in shaders, etc
    for (uint32_t i = 0; i < 4; ++i)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    glActiveTexture(0);
    glUseProgram(0);
}

void OGLGraphicsDriver::RenderAndPresent(bool clear_draw_lists)
{
    RenderImpl(clear_draw_lists);
    SDL_GL_SwapWindow(_sdlWindow);
}

void OGLGraphicsDriver::RenderImpl(bool clear_draw_lists)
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
        RenderTexture(_nativeSurface, 0, 0, _screenBackbuffer.Projection, glmex::identity(), SpriteColorTransform(),
                      _srcRect.GetSize());
        glFinish();
    }
}

void OGLGraphicsDriver::RenderToSurface(BackbufferState *state, bool clear_draw_lists)
{
    SetBackbufferState(state, true);
    // Save Projection
    _stageMatrixes.Projection = _currentBackbuffer->Projection;
    UpdateGlobalShaderArgValues();
    RenderSpriteBatches();
    RenderSoftwareGamma();
    glFinish();
    PostRenderCleanup();

    if (clear_draw_lists)
    {
        BackupDrawLists();
        ClearDrawLists();
    }
    ResetFxPool();
}

void OGLGraphicsDriver::SetBackbufferState(BackbufferState *state, bool clear)
{
    _currentBackbuffer = state;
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

void OGLGraphicsDriver::SetScissor(const Rect &clip, bool render_on_texture, const Size &surface_size)
{
    // Adjust a clipping rect to either whole screen, or a target texture
    Rect scissor;
    if (!clip.IsEmpty())
    {
        scissor = render_on_texture ? clip : _currentBackbuffer->Scaling.ScaleRange(clip);
        int surface_h = render_on_texture ? surface_size.Height : _currentBackbuffer->SurfSize.Height;
        scissor = TopDownRect(scissor, surface_h);
    }
    else
    {
        scissor = render_on_texture ? RectWH(surface_size) : _currentBackbuffer->Viewport;
    }
    glScissor(scissor.Left, scissor.Top, scissor.GetWidth(), scissor.GetHeight());
}

void OGLGraphicsDriver::SetRenderTarget(const OGLSpriteBatch *batch, Size &surface_sz, Size &rend_sz,
                                        glm::mat4 &projection, bool clear)
{
    if (batch && batch->RenderTarget)
    {
        // Assign an arbitrary render target, and setup render params
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, batch->Fbo);
        surface_sz = Size(batch->RenderTarget->GetWidth(), batch->RenderTarget->GetHeight());
        rend_sz = surface_sz;
        projection = glm::ortho(0.0f, (float)surface_sz.Width, 0.0f, (float)surface_sz.Height, 0.0f, 1.0f);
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
        surface_sz = _currentBackbuffer->SurfSize;
        rend_sz = _currentBackbuffer->RendSize;
        projection = _currentBackbuffer->Projection;
        const Rect &viewport = _currentBackbuffer->Viewport;
        glViewport(viewport.Left, viewport.Top, viewport.GetWidth(), viewport.GetHeight());
        glScissor(viewport.Left, viewport.Top, viewport.GetWidth(), viewport.GetHeight());
        // Return back to default alpha merging rules
        SetBlendOpUniform(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        _rtBlendAlpha = BlendOpState(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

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

void OGLGraphicsDriver::RenderSpriteBatches()
{
    assert(_currentBackbuffer);
    // Close unended batches, and issue a warning
    assert(_actSpriteBatch == UINT32_MAX);
    while (_actSpriteBatch != UINT32_MAX)
        EndSpriteBatch();

    if (_spriteBatchDesc.size() == 0)
    {
        return; // no batches - no render
    }

    // TODO: following algorithm is repeated for both Direct3D and OpenGL renderer
    // classes. The problem is that some data has different types and contents
    // specific to the renderer. But there has to be a good way to make a shared
    // algorithm in a base class.

    // Render all the sprite batches with necessary transformations;
    // some of them may be rendered to a separate texture instead.
    // For these we save their IDs in a stack (rt_parents).
    // The top of the stack lets us know which batch's RT we are using.
    std::stack<unsigned> rt_parents;
    unsigned int back_buffer = _currentBackbuffer->Fbo;
    unsigned cur_rt = back_buffer; // current render target
    Size surface_sz = _currentBackbuffer->SurfSize;
    Size rend_sz = _currentBackbuffer->RendSize;
    glm::mat4 use_projection = _currentBackbuffer->Projection;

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
            if (((rt_parent.Fbo > 0u) && (cur_rt != rt_parent.Fbo)) ||
                ((rt_parent.Fbo == 0u) && (cur_rt != back_buffer)))
            {
                cur_rt = (rt_parent.Fbo > 0u) ? rt_parent.Fbo : back_buffer;
                SetRenderTarget(&rt_parent, surface_sz, rend_sz, use_projection, new_batch);
            }
        }

        // Render immediate batch sprites, if any, update cur_spr iterator;
        // we know that the batch has sprites, if next sprite in list belongs to it ("node" ref)
        if ((cur_spr < _spriteList.size()) && (cur_bat == _spriteList[cur_spr].node))
        {
            // Now set clip (scissor), and render sprites
            SetScissor(batch.Viewport, (cur_rt != back_buffer), surface_sz);
            _stageMatrixes.World = batch.Matrix;
            _rendSpriteBatch = batch.ID;
            cur_spr = RenderSpriteBatch(batch, cur_spr, use_projection, rend_sz);
            // at this point cur_spr iterator is updated past the last sprite in a sequence;
            // this may be the end of batch, but also may be the a begginning of a sub-batch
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

    SetRenderTarget(nullptr, surface_sz, rend_sz, use_projection, false);
    _rendSpriteBatch = UINT32_MAX;
    _stageMatrixes.World = _spriteBatches[0].Matrix;
    glDisable(GL_SCISSOR_TEST);
}

size_t OGLGraphicsDriver::RenderSpriteBatch(const OGLSpriteBatch &batch, size_t from, const glm::mat4 &projection,
                                            const Size &surface_size)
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
            if (auto *ddb = DoSpriteEvtCallback(e.x, 0, sx, sy))
            {
                auto stage_entry = OGLDrawListEntry((OGLBitmap *)ddb, batch.ID, sx, sy);
                RenderSprite(&stage_entry, projection, batch.Matrix, batch.Color, surface_size);
            }
            break;
        default: RenderSprite(&e, projection, batch.Matrix, batch.Color, surface_size); break;
        }
    }
    return from;
}

void OGLGraphicsDriver::InitSpriteBatch(size_t index, const SpriteBatchDesc &desc)
{
    // Render target size, depends on whether this batch will render to a
    // intermediate texture, or the final surface of _srcRect size.
    const Size rt_size =
        desc.RenderTarget ? Size(desc.RenderTarget->GetWidth(), desc.RenderTarget->GetHeight()) : _srcRect.GetSize();

    // Create transformation matrix for this batch
    // NOTE: in OpenGL order of transformation is REVERSE to the order of commands!
    // Apply node flip: this is implemented as a negative scaling.
    // TODO: find out if possible to merge with normal scale
    float flip_sx = 1.f, flip_sy = 1.f;
    switch (desc.Flip)
    {
    case kFlip_Vertical: flip_sx = -flip_sx; break;
    case kFlip_Horizontal: flip_sy = -flip_sy; break;
    case kFlip_Both:
        flip_sx = -flip_sx;
        flip_sy = -flip_sy;
        break;
    default: break;
    }
    glm::mat4 mflip = glmex::scale(flip_sx, flip_sy);
    glm::mat4 model = mflip;

    // Translate scaled node into Top-Left screen coordinates
    const float scaled_offx = rt_size.Width * ((1.f - desc.Transform.ScaleX) * 0.5f);
    const float scaled_offy = rt_size.Height * ((1.f - desc.Transform.ScaleY) * 0.5f);
    model = glmex::translate(model, -scaled_offx, -(-scaled_offy));
    // Inverse transformation, because it should affect the textures drawn within this batch,
    // and these should be transitioned opposite to the scene's transition.
    const float pivot_x = -rt_size.Width * 0.5f + desc.SizeRef.Width * desc.Transform.Pivot.X;
    const float pivot_y = -rt_size.Height * 0.5f + desc.SizeRef.Height * desc.Transform.Pivot.Y;
    const glm::mat4 msrt = glmex::make_inv_transform2d(
        (float)desc.Transform.X, (float)-desc.Transform.Y, desc.Transform.ScaleX, desc.Transform.ScaleY,
        Math::DegreesToRadians(desc.Transform.Rotate), pivot_x, -pivot_y);
    model = model * msrt;

    // Also create separate viewport transformation matrix:
    // it will use a slightly different set of transforms,
    // because the viewport's coordinates origin is different from sprites.
    glm::mat4 mat_viewport =
        glmex::make_transform2d((float)desc.Transform.X, (float)desc.Transform.Y, desc.Transform.ScaleX,
                                desc.Transform.ScaleY, // CHECKME: rotation args here
                                Math::DegreesToRadians(desc.Transform.Rotate), pivot_x, -pivot_y);
    glm::mat4 vp_flip_off =
        glmex::translate(rt_size.Width * ((1.f - flip_sx) * 0.5f), rt_size.Height * ((1.f - flip_sy) * 0.5f));
    mat_viewport = mflip * mat_viewport;
    mat_viewport = vp_flip_off * mat_viewport;

    // Apply parent batch's settings, if preset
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

    // Assign the new spritebatch
    if (_spriteBatches.size() <= index)
        _spriteBatches.resize(index + 1);
    _spriteBatches[index] =
        OGLSpriteBatch(index, (OGLBitmap *)desc.RenderTarget, viewport, model, mat_viewport, desc.Transform.Color);

    // Preset stage screen for plugin raw drawing
    SetStageScreen(index, viewport.GetSize());
}

void OGLGraphicsDriver::ResetAllBatches()
{
    _spriteBatches.clear();
    _spriteList.clear();
}

void OGLGraphicsDriver::ClearDrawBackups()
{
    _backupBatchDescs.clear();
    _backupBatchRange.clear();
    _backupBatches.clear();
    _backupSpriteList.clear();
}

void OGLGraphicsDriver::BackupDrawLists()
{
    _backupBatchDescs = _spriteBatchDesc;
    _backupBatchRange = _spriteBatchRange;
    _backupBatches = _spriteBatches;
    _backupSpriteList = _spriteList;
}

void OGLGraphicsDriver::RestoreDrawLists()
{
    _spriteBatchDesc = _backupBatchDescs;
    _spriteBatchRange = _backupBatchRange;
    _spriteBatches = _backupBatches;
    _spriteList = _backupSpriteList;
    _actSpriteBatch = UINT32_MAX;
}

void OGLGraphicsDriver::FilterSpriteBatches(uint32_t skip_filter)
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

void OGLGraphicsDriver::RedrawLastFrame(uint32_t skip_filter)
{
    is_redrawing = true;
    RestoreDrawLists();
    FilterSpriteBatches(skip_filter);
}

void OGLGraphicsDriver::DrawSprite(int ox, int oy, int /*ltx*/, int /*lty*/, IDriverDependantBitmap *ddb)
{
    assert(_actSpriteBatch != UINT32_MAX);
    _spriteList.push_back(OGLDrawListEntry((OGLBitmap *)ddb, _actSpriteBatch, ox, oy));
}

void OGLGraphicsDriver::AddRenderEvent(int evt, int param)
{
    assert(_actSpriteBatch != UINT32_MAX);
    _spriteList.push_back(OGLDrawListEntry(nullptr, _actSpriteBatch, evt, param));
}

void OGLGraphicsDriver::DestroyDDB(IDriverDependantBitmap *ddb)
{
    // Remove from render targets
    // FIXME: this ugly accessing internal texture members
    if (((OGLBitmap *)ddb)->GetTexture()->RenderTarget)
    {
        // Remove deleted DDB from batches backup
        for (auto &backup_rt : _backupBatches)
        {
            if (backup_rt.RenderTarget == ddb)
            {
                backup_rt.RenderTarget = nullptr;
                backup_rt.Fbo = 0u;
                backup_rt.Skip = true;
            }
        }
    }
    // Remove deleted DDB from backups
    for (auto &backup_spr : _backupSpriteList)
    {
        if (backup_spr.ddb == ddb)
            backup_spr.skip = true;
    }
    delete (OGLBitmap *)ddb;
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

    const bool use_linear_filtering = _filter->UseLinearFiltering() || (_smoothScaling && !opaque);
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
                unsigned int *edge_left_col = (unsigned int *)(orig_ptr + y * pitch + (tile_x - 1) * sizeof(int));
                unsigned int *bm_left_col = (unsigned int *)(orig_ptr + y * pitch + (tile_x) * sizeof(int));
                *edge_left_col = *bm_left_col & 0x00FFFFFF;
            }
        }
        for (int y = 0; y < tile_height; y++)
        {
            unsigned int *edge_right_col =
                (unsigned int *)(orig_ptr + y * pitch + (tile_x + tile->width) * sizeof(int));
            unsigned int *bm_right_col = edge_right_col - 1;
            *edge_right_col = *bm_right_col & 0x00FFFFFF;
        }
    }
    if (tile->height < tile_height)
    {
        if (tile_y > 0)
        {
            unsigned int *edge_top_row = (unsigned int *)(orig_ptr + pitch * (tile_y - 1));
            unsigned int *bm_top_row = (unsigned int *)(orig_ptr + pitch * (tile_y));
            for (int x = 0; x < tile_width; x++)
            {
                edge_top_row[x] = bm_top_row[x] & 0x00FFFFFF;
            }
        }
        unsigned int *edge_bottom_row = (unsigned int *)(orig_ptr + pitch * (tile_y + tile->height));
        unsigned int *bm_bottom_row = (unsigned int *)(orig_ptr + pitch * (tile_y + tile->height - 1));
        for (int x = 0; x < tile_width; x++)
        {
            edge_bottom_row[x] = bm_bottom_row[x] & 0x00FFFFFF;
        }
    }

    glBindTexture(GL_TEXTURE_2D, tile->texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tile_width, tile_height, GL_RGBA, GL_UNSIGNED_BYTE, orig_ptr);

    delete[] orig_ptr;
}

void OGLGraphicsDriver::UpdateDDBFromBitmap(IDriverDependantBitmap *ddb, const Bitmap *bitmap)
{
    OGLBitmap *target = (OGLBitmap *)ddb;
    UpdateTexture(target->GetTexture(), bitmap, target->IsOpaque());
}

void OGLGraphicsDriver::UpdateTexture(Texture *txdata, const Bitmap *bitmap, bool opaque)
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

    auto *ogl_data = reinterpret_cast<OGLTexture *>(txdata);
    for (size_t i = 0; i < ogl_data->_numTiles; ++i)
    {
        UpdateTextureRegion(&ogl_data->_tiles[i], bitmap, opaque);
    }

    if (use_palette)
        unselect_palette();
}

int OGLGraphicsDriver::GetCompatibleBitmapFormat(int color_depth)
{
    if (color_depth == 8)
        return 8;
    if (color_depth > 8 && color_depth <= 16)
        return 16;
    return 32;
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

IDriverDependantBitmap *OGLGraphicsDriver::CreateDDB()
{
    return new OGLBitmap();
}

IDriverDependantBitmap *OGLGraphicsDriver::CreateDDB(int width, int height, int color_depth, int txflags)
{
    if (color_depth != GetCompatibleBitmapFormat(color_depth))
        throw Ali3DException("CreateDDB: bitmap color depth not supported");
    OGLBitmap *ddb = new OGLBitmap(width, height, color_depth, txflags);
    ddb->SetTexture(std::shared_ptr<OGLTexture>(
        reinterpret_cast<OGLTexture *>(CreateTexture(width, height, color_depth, txflags))));
    return ddb;
}

IDriverDependantBitmap *OGLGraphicsDriver::CreateDDB(std::shared_ptr<Texture> txdata, int txflags)
{
    auto *ddb = reinterpret_cast<OGLBitmap *>(
        CreateDDB(txdata->Res.Width, txdata->Res.Height, txdata->Res.ColorDepth, txflags));
    if (ddb)
        ddb->SetTexture(std::static_pointer_cast<OGLTexture>(txdata));
    return ddb;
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

std::shared_ptr<Texture> OGLGraphicsDriver::GetTexture(IDriverDependantBitmap *ddb)
{
    return std::static_pointer_cast<Texture>((reinterpret_cast<OGLBitmap *>(ddb))->GetSharedTexture());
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
    OGLTextureTile *tiles = new OGLTextureTile[num_tiles];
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
            OGLTextureTile *this_tile = &tiles[y * tiles_across + x];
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

    txdata->_numTiles = num_tiles;
    txdata->_tiles = tiles;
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

void OGLGraphicsDriver::SetScreenFade(int red, int green, int blue)
{
    assert(_actSpriteBatch != UINT32_MAX);
    OGLBitmap *ddb = static_cast<OGLBitmap *>(MakeFx(red, green, blue));
    ddb->SetStretch(_spriteBatches[_actSpriteBatch].Viewport.GetWidth(),
                    _spriteBatches[_actSpriteBatch].Viewport.GetHeight(), false);
    ddb->SetAlpha(255);
    _spriteList.push_back(OGLDrawListEntry(ddb, _actSpriteBatch, 0, 0));
}

void OGLGraphicsDriver::SetScreenTint(int red, int green, int blue)
{
    assert(_actSpriteBatch != UINT32_MAX);
    if (red == 0 && green == 0 && blue == 0)
        return;
    OGLBitmap *ddb = static_cast<OGLBitmap *>(MakeFx(red, green, blue));
    ddb->SetStretch(_spriteBatches[_actSpriteBatch].Viewport.GetWidth(),
                    _spriteBatches[_actSpriteBatch].Viewport.GetHeight(), false);
    ddb->SetAlpha(128);
    _spriteList.push_back(OGLDrawListEntry(ddb, _actSpriteBatch, 0, 0));
}

void OGLGraphicsDriver::SetScreenShader(IShaderInstance *shinst)
{
    // TODO: expand this to not depend on whether we use a native-resolution surface or not;
    // ideally this setup has to be done outside of gfx driver
    if (_nativeSurface)
        _nativeSurface->SetShader(shinst);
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

size_t OGLGraphicsFactory::GetFilterCount() const
{
    return 2;
}

const GfxFilterInfo *OGLGraphicsFactory::GetFilterInfo(size_t index) const
{
    switch (index)
    {
    case 0: return &OGLGfxFilter::FilterInfo;
    case 1: return &AAOGLGfxFilter::FilterInfo;
    default: return nullptr;
    }
}

String OGLGraphicsFactory::GetDefaultFilterID() const
{
    return OGLGfxFilter::FilterInfo.Id;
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

OGLGfxFilter *OGLGraphicsFactory::CreateFilter(const String &id)
{
    if (OGLGfxFilter::FilterInfo.Id.CompareNoCase(id) == 0)
        return new OGLGfxFilter();
    else if (AAOGLGfxFilter::FilterInfo.Id.CompareNoCase(id) == 0)
        return new AAOGLGfxFilter();
    return nullptr;
}

void OGLGraphicsDriver::RenderSoftwareGamma()
{
    // Soft Gamma
    if (_gamma != 100 && !is_redrawing)
    {
        const Rect &viewport_rect = _currentBackbuffer->Viewport;
        const Size &surface_sz = _currentBackbuffer->SurfSize;

        const int color = abs(_gamma - (_gamma > 100 ? 100 : 0)) * 255 / 100;

        OGLBitmap *gamma_ddb = static_cast<OGLBitmap *>(MakeFx(color, color, color));

        const OGLShader::ProgramData *program = &_tintShader->GetData();

        glm::mat4 transform = _currentBackbuffer->Projection;
        transform = glmex::translate(transform, viewport_rect.GetWidth() / 2.0f, viewport_rect.GetHeight() / 2.0f);
        transform = transform * glmex::identity();
        transform = glmex::transform2d(transform, -surface_sz.Width / 2, surface_sz.Height / 2,
                                       viewport_rect.GetWidth(), viewport_rect.GetHeight(), 0, 0, 0);

        glUniformMatrix4fv(program->MVPMatrix, 1, GL_FALSE, glm::value_ptr(transform));

        glDisable(GL_BLEND);
#if !AGS_OPENGL_ES2 // glColor4f is not available on OpenGL ES2
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
#endif

        glBindTexture(GL_TEXTURE_2D, gamma_ddb->GetTexture()->_tiles->texture);
        glEnable(GL_BLEND);

        if (_gamma > 100)
        {
            SetBlendOpUniform(GL_FUNC_ADD, GL_DST_COLOR, GL_ONE);
        }
        else
        {
            SetBlendOpUniform(GL_FUNC_ADD, GL_DST_COLOR, GL_ZERO);
        }

        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        SetBlendOpUniform(GL_FUNC_ADD, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glUseProgram(0);
    }

    // Soft Gamma - End
}

} // namespace OGL
} // namespace Engine
} // namespace AGS

#endif // AGS_OPENGL_DRIVER
