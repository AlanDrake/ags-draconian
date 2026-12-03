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
// Shader script API.
//
//=============================================================================
#include "game/render/shader_script.h"

#include "debug/debug_log.h"
#include "game/dynobj/script_shader.h"
#include "game/render/draw.h"
#include "gfx/graphics_driver.h"
#include "platform/base/engine_services.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/ini_util.h"
#include "util/path_helper.h"
#include "util/string_utils.h"

using namespace AGS::Common;
using namespace AGS::Engine;

void LoadShaderDefinition(const String &filename, ShaderDefinition &def)
{
    auto stream = ResolveScriptPathAndOpen(filename, kFile_Open, kStream_Read);
    if (!stream)
        return;

    ConfigTree tree;
    IniUtil::Read(std::move(stream), tree);
    def.CompileTarget = CfgReadString(tree, "compiler", "target");
    def.EntryPoint = CfgReadString(tree, "compiler", "entry");
    if (tree.count("constants") > 0)
    {
        const auto &constant_map = tree.at("constants");
        for (const auto &c : constant_map)
            def.Constants[c.first] = StrUtil::StringToInt(c.second);
    }
}

IGraphicShader *TryCreateShaderPrecompiled(const String &name, const String &filename, const String &def_filename)
{
    auto stream = ResolveScriptPathAndOpen(filename, kFile_Open, kStream_Read);
    if (!stream)
        return nullptr;

    std::vector<uint8_t> data(stream->GetLength());
    stream->Read(data.data(), data.size());
    if (data.size() == 0)
        return nullptr;

    ShaderDefinition def;
    if (!def_filename.IsEmpty())
        LoadShaderDefinition(def_filename, def);

    return EngineServices::Current().GfxDriver->CreateShaderProgram(name, data, &def);
}

IGraphicShader *TryCreateShaderFromSource(const String &name, const String &filename, const String &def_filename)
{
    auto stream = ResolveScriptPathAndOpen(filename, kFile_Open, kStream_Read);
    if (!stream)
        return nullptr;

    String shader_src = String::FromStream(stream.get());
    if (shader_src.IsEmpty())
        return nullptr;

    ShaderDefinition def;
    if (!def_filename.IsEmpty())
        LoadShaderDefinition(def_filename, def);

    return EngineServices::Current().GfxDriver->CreateShaderProgram(name, shader_src.GetCStr(), &def);
}

IGraphicShader *CreateShaderProgram(const String &name, const String &filename)
{
    EngineServices &services = EngineServices::Current();
    // The software renderer has no shaders
    if (!services.GfxDriver->HasAcceleratedTransform())
    {
        return nullptr;
    }

    const String precompiled_ext = services.GfxDriver->GetShaderPrecompiledExtension();
    const String source_ext = services.GfxDriver->GetShaderSourceExtension();
    const String definition_ext = services.GfxDriver->GetShaderDefinitionExtension();

    const String file_ext = Path::GetFileExtension(filename);
    const String def_filename = definition_ext.IsEmpty() ? "" : Path::ReplaceExtension(filename, definition_ext);
    if (file_ext == precompiled_ext)
    {
        return TryCreateShaderPrecompiled(name, filename, def_filename);
    }
    else if (file_ext == source_ext)
    {
        return TryCreateShaderFromSource(name, filename, def_filename);
    }
    else
    {
        IGraphicShader *shader = nullptr;
        if (!precompiled_ext.IsEmpty())
            shader = TryCreateShaderPrecompiled(name, Path::ReplaceExtension(filename, precompiled_ext), def_filename);
        if (!shader && !source_ext.IsEmpty())
            shader = TryCreateShaderFromSource(name, Path::ReplaceExtension(filename, source_ext), def_filename);
        return shader;
    }
}

ScriptShaderProgram *CreateScriptShaderProgram(const char *filename)
{
    ScriptShaderProgram *sc_shader = new ScriptShaderProgram(filename);
    IGraphicShader *shader = CreateShaderProgram(sc_shader->GetName(), filename);
    ccRegisterManagedObject(sc_shader, sc_shader);
    add_custom_shader(shader, sc_shader->GetID()); // NOTE: we allow to register a nullptr at the index
    return sc_shader;
}

// Recreates a shader from existing ScriptShaderProgram object.
// This is used to reconnect shaders after restoring a save.
static bool RecreateScriptShaderProgram(ScriptShaderProgram *sc_shader)
{
    IGraphicShader *shader = CreateShaderProgram(sc_shader->GetName(), sc_shader->GetFilename());
    if (shader)
    {
        shader->ResetConstants();
    }
    add_custom_shader(shader, sc_shader->GetID()); // NOTE: we allow to register a nullptr at the index
    return shader != nullptr;
}

ScriptShaderInstance *ShaderProgram_CreateInstance(ScriptShaderProgram *sc_shader);

ScriptShaderProgram *ShaderProgram_CreateFromFile(const char *filename)
{
    ScriptShaderProgram *shader_prg = CreateScriptShaderProgram(filename);
    if (!shader_prg)
        return nullptr;

    // Create and add default shader instance
    ScriptShaderInstance *scshader_inst = ShaderProgram_CreateInstance(shader_prg);
    if (scshader_inst)
        shader_prg->SetDefaultShaderInstance(scshader_inst);
    return shader_prg;
}

ScriptShaderInstance *ShaderProgram_CreateInstance(ScriptShaderProgram *sc_shader)
{
    ScriptShaderInstance *sc_shinst = new ScriptShaderInstance(sc_shader);

    IShaderInstance *shinst = nullptr;
    IGraphicShader *shader = get_custom_shader(sc_shader->GetID());
    if (shader)
        shinst = EngineServices::Current().GfxDriver->CreateShaderInstance(shader, sc_shinst->GetName());

    ccRegisterManagedObject(sc_shinst, sc_shinst);
    add_shader_instance(shinst, sc_shinst->GetID()); // NOTE: we allow to register a nullptr at the index
    return sc_shinst;
}

static void SetShaderConstant(IShaderInstance *shader_inst, const char *name, uint32_t size, float x, float y, float z,
                              float w);
static void SetShaderTexture(IShaderInstance *shader_inst, uint32_t index, int sprite);

// Recreates a shader instance from existing ScriptShaderInstance object.
// This is used to reconnect shaders after restoring a save.
static bool RecreateShaderInstance(ScriptShaderInstance *sc_shinst)
{
    ScriptShaderProgram *sc_shader = sc_shinst->GetScriptShader();
    IShaderInstance *shinst = nullptr;
    if (sc_shader)
    {
        IGraphicShader *shader = get_custom_shader(sc_shader->GetID());
        if (shader)
            shinst = EngineServices::Current().GfxDriver->CreateShaderInstance(shader, sc_shinst->GetName());
    }

    add_shader_instance(shinst, sc_shinst->GetID()); // NOTE: we allow to register a nullptr at the index
    if (!shinst)
        return false;

    // Restore constant data
    uint32_t const_count = sc_shader->GetConstantCount();
    for (uint32_t i = 0; i < const_count; ++i)
    {
        const String name = sc_shader->GetConstantName(i);
        const auto c = sc_shinst->GetConstant(i);
        SetShaderConstant(shinst, name.GetCStr(), c.Size, c.Val[0], c.Val[1], c.Val[2], c.Val[3]);
    }
    // Restore secondary textures
    for (uint32_t i = 1; i < ScriptShaderProgram::SecondaryTextureCount; ++i)
    {
        SetShaderTexture(shinst, i, sc_shinst->GetTexture(i));
    }

    return true;
}

// A callback that resolves a ScriptShaderProgram after restoring a save.
// Used in a call to ccTraverseManagedObjects.
static void ResolveShader(int handle, IScriptObject *obj)
{
    RecreateScriptShaderProgram(static_cast<ScriptShaderProgram *>(obj));
}

// A callback that resolves a ScriptShaderInstance after restoring a save.
// Used in a call to ccTraverseManagedObjects.
static void ResolveShaderInstance(int handle, IScriptObject *obj)
{
    RecreateShaderInstance(static_cast<ScriptShaderInstance *>(obj));
}

void RestoreShaders()
{
    ccTraverseManagedObjects(ScriptShaderProgram::TypeID, ResolveShader);
    ccTraverseManagedObjects(ScriptShaderInstance::TypeID, ResolveShaderInstance);
}

// A callback that gives a shader instance its extra textures again.
// Used in a call to ccTraverseManagedObjects.
static void ResolveShaderTextures(int /*handle*/, IScriptObject *obj)
{
    ScriptShaderInstance *sc_shinst = static_cast<ScriptShaderInstance *>(obj);
    IShaderInstance *shader_inst = get_shader_instance(sc_shinst->GetID());
    if (!shader_inst || !shader_inst->GetShader())
        return;
    for (uint32_t i = 1; i < ScriptShaderProgram::SecondaryTextureCount; ++i)
        SetShaderTexture(shader_inst, i, sc_shinst->GetTexture(i));
}

void RestoreShaderTextures()
{
    ccTraverseManagedObjects(ScriptShaderInstance::TypeID, ResolveShaderTextures);
}

ScriptShaderInstance *ShaderProgram_GetDefault(ScriptShaderProgram *shader_prg)
{
    return static_cast<ScriptShaderInstance *>(shader_prg->GetDefaultInstance());
}

static void SetShaderConstant(IShaderInstance *shader_inst, const char *name, uint32_t size, float x, float y, float z,
                              float w)
{
    const uint32_t const_index = shader_inst->GetShader()->GetConstantByName(name);
    if (const_index != UINT32_MAX)
    {
        // Pass new values to the graphics shader instance
        switch (size)
        {
        case 1: shader_inst->SetShaderConstantF(const_index, x); break;
        case 2: shader_inst->SetShaderConstantF2(const_index, x, y); break;
        case 3: shader_inst->SetShaderConstantF3(const_index, x, y, z); break;
        case 4: shader_inst->SetShaderConstantF4(const_index, x, y, z, w); break;
        default: assert(false); break;
        }
    }
}

static void SetShaderTexture(IShaderInstance *shader_inst, uint32_t index, int sprite)
{
    std::shared_ptr<Texture> tex = sprite > 0 ? texturecache_precache(sprite) : nullptr;
    shader_inst->SetShaderSampler(index, tex);
}

void ShaderInstance_SetConstantFX(ScriptShaderInstance *sc_shinst, const char *name, uint32_t size, float x = 0.f,
                                  float y = 0.f, float z = 0.f, float w = 0.f)
{
    // Cache the constant and data in the script object;
    // do this regardless of whether such constant exists in the real shader or not.
    const uint32_t sc_index = sc_shinst->GetScriptShader()->SetConstant(name);
    float sc_val[4] = {x, y, z, w};
    sc_shinst->SetConstantData(sc_index, sc_val, size);

    // Now try getting the actual shader instance and apply the constant to it,
    // if the real shader has such a constant
    IShaderInstance *shader_inst = get_shader_instance(sc_shinst->GetID());
    if (!shader_inst || !shader_inst->GetShader())
        return;

    SetShaderConstant(shader_inst, name, size, x, y, z, w);
}

void ShaderInstance_SetConstantF(ScriptShaderInstance *sc_shinst, const char *name, float value)
{
    ShaderInstance_SetConstantFX(sc_shinst, name, 1, value);
}

void ShaderInstance_SetConstantF2(ScriptShaderInstance *sc_shinst, const char *name, float x, float y)
{
    ShaderInstance_SetConstantFX(sc_shinst, name, 2, x, y);
}

void ShaderInstance_SetConstantF3(ScriptShaderInstance *sc_shinst, const char *name, float x, float y, float z)
{
    ShaderInstance_SetConstantFX(sc_shinst, name, 3, x, y, z);
}

void ShaderInstance_SetConstantF4(ScriptShaderInstance *sc_shinst, const char *name, float x, float y, float z, float w)
{
    ShaderInstance_SetConstantFX(sc_shinst, name, 4, x, y, z, w);
}

void ShaderInstance_SetTexture(ScriptShaderInstance *sc_shinst, int index, int sprite)
{
    if (index < 1 || index >= ScriptShaderProgram::SecondaryTextureCount)
    {
        debug_script_warn("ShaderInstance.SetTexture: unsupported texture index %d, valid range is 1..3", index);
        return;
    }

    // Cache the texture in the script object;
    // do this regardless of whether such sampler is supported in the real shader or not.
    sc_shinst->SetTexture(index, sprite);

    // Now try getting the actual shader instance and apply the texture to it
    IShaderInstance *shader_inst = get_shader_instance(sc_shinst->GetID());
    if (!shader_inst || !shader_inst->GetShader())
        return;

    SetShaderTexture(shader_inst, index, sprite);
}

ScriptShaderProgram *ShaderInstance_GetShader(ScriptShaderInstance *sc_shinst)
{
    return static_cast<ScriptShaderProgram *>(sc_shinst->GetScriptShader());
}
