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
#include "game/dynobj/script_shader.h"

#include "game/game_context.h"
#include "game/render/draw.h"
#include "gfx/graphics_driver.h"
#include "script/dynobj/dynobj_manager.h"
#include "util/path.h"
#include "util/stl_utils.h"
#include "util/stream.h"
#include "util/string_utils.h"

using namespace AGS::Common;
using namespace AGS::Engine;

// TODO: I do not like having IGraphicsDriver dependency in here (EngineServices::GfxDriver, game/render/draw.h),
// consider another way to order shader instance deletion?

const char *ScriptShaderProgram::TypeID = "ShaderProgram";
const char *ScriptShaderInstance::TypeID = "ShaderInstance";

ScriptShaderProgram::ScriptShaderProgram(const String &filename) : _filename(filename)
{
    _name = MakeName(filename);
    _id = GetFreeIndex();
}

/*static */ uint32_t ScriptShaderProgram::GetFreeIndex()
{
    ScriptShaderRegistry &registry = Game::Current().ShaderRegistry;
    if (!registry.FreeShaderIndexes.empty())
    {
        uint32_t index = registry.FreeShaderIndexes.front();
        registry.FreeShaderIndexes.pop();
        return index;
    }
    else
    {
        return registry.NextShaderIndex++;
    }
}

/*static*/ String ScriptShaderProgram::MakeName(const String &filepath)
{
    const std::unordered_set<String> &registered_names = Game::Current().ShaderRegistry.RegisteredNames;
    String name_base = Path::GetFilenameNoExt(filepath);
    String result = name_base;
    if (registered_names.count(name_base) > 0)
    {
        for (uint32_t i = 0; i < UINT32_MAX; ++i)
        {
            String try_name = String::FromFormat("%s#%u", name_base.GetCStr(), i);
            if (registered_names.count(try_name) == 0)
            {
                result = try_name;
                break;
            }
        }
    }
    return result;
}

/*static */ void ScriptShaderProgram::ResetFreeIndexes()
{
    Game::Current().ShaderRegistry = ScriptShaderRegistry();
}

ScriptShaderInstance *ScriptShaderProgram::GetDefaultInstance() const
{
    if (!_defaultInstance)
        _defaultInstance = static_cast<ScriptShaderInstance *>(ccGetObjectAddressFromHandle(_defaultInstanceHandle));
    return _defaultInstance;
}

void ScriptShaderProgram::SetDefaultShaderInstance(ScriptShaderInstance *shader_inst)
{
    _defaultInstance = shader_inst;
    _defaultInstanceHandle = ccReplaceObjectHandle(_defaultInstanceHandle, ccGetObjectHandleFromAddress(shader_inst));
}

uint32_t ScriptShaderProgram::GetFreeInstanceIndex()
{
    ScriptShaderRegistry &registry = Game::Current().ShaderRegistry;
    if (!registry.FreeInstanceIndexes.empty())
    {
        uint32_t index = registry.FreeInstanceIndexes.front();
        registry.FreeInstanceIndexes.pop();
        return index;
    }
    else
    {
        return registry.NextInstanceIndex++;
    }
}

void ScriptShaderProgram::ReleaseInstanceIndex(uint32_t shinst_id)
{
    Game::Current().ShaderRegistry.FreeInstanceIndexes.push(shinst_id);
}

const String ScriptShaderProgram::GetConstantName(uint32_t index)
{
    for (const auto &c : _constantTable)
        if (c.second == index)
            return c.first;
    return {};
}

uint32_t ScriptShaderProgram::SetConstant(const String &name)
{
    auto it_found = _constantTable.find(name);
    if (it_found != _constantTable.end())
        return it_found->second;

    uint32_t const_index = _constantTable.size();
    _constantTable[name] = const_index;
    return const_index;
}

const char *ScriptShaderProgram::GetType()
{
    return TypeID;
}

int ScriptShaderProgram::Dispose(void *address, bool force)
{
    if (_defaultInstanceHandle > 0)
        ccReleaseObjectReference(_defaultInstanceHandle);

    ScriptShaderRegistry &registry = Game::Current().ShaderRegistry;
    registry.FreeShaderIndexes.push(_id);
    registry.RegisteredNames.erase(_name);
    // NOTE: we probably should not delete actual shader program here,
    // as loaded & compiled shaders may be reused later.
    delete this;
    return 1;
}

void ScriptShaderProgram::Unserialize(int index, Stream *in, size_t data_sz)
{
    // Header
    in->ReadInt32(); // header size
    in->ReadInt32(); // version
    in->ReadInt32(); // reserved
    _name = StrUtil::ReadString(in);
    _filename = StrUtil::ReadString(in);
    _id = in->ReadInt32();
    _defaultInstanceHandle = in->ReadInt32();
    // Constants table
    uint32_t const_count = in->ReadInt32();
    for (uint32_t i = 0; i < const_count; ++i)
    {
        String name = StrUtil::ReadString(in);
        uint32_t index = in->ReadInt32();
        _constantTable[name] = index;
    }

    ccRegisterUnserializedObject(index, this, this);

    // Adjust free indexes
    ScriptShaderRegistry &registry = Game::Current().ShaderRegistry;
    if (_id < registry.NextShaderIndex)
    {
        StlUtil::EraseFromQueue(registry.FreeShaderIndexes, _id);
    }
    else if (_id >= registry.NextShaderIndex)
    {
        registry.NextShaderIndex = _id + 1u;
        for (uint32_t i = _id + 1u; i < registry.NextShaderIndex; ++i)
            registry.FreeShaderIndexes.push(i);
    }
}

size_t ScriptShaderProgram::CalcSerializeSize(const void *address)
{
    const uint32_t header_sz = _name.GetLength() + _filename.GetLength() + sizeof(uint32_t) * 2 + sizeof(uint32_t) * 5;
    size_t constant_table_sz = sizeof(uint32_t);
    for (const auto &c : _constantTable)
    {
        constant_table_sz += c.first.GetLength() + sizeof(uint32_t) + sizeof(uint32_t);
    }
    return header_sz + constant_table_sz + sizeof(uint32_t); // default instance handle
}

void ScriptShaderProgram::Serialize(const void *address, Stream *out)
{
    // Header
    const uint32_t header_sz = _name.GetLength() + _filename.GetLength() + sizeof(uint32_t) * 2 + sizeof(uint32_t) * 5;
    out->WriteInt32(header_sz); // header size
    out->WriteInt32(0);         // version
    out->WriteInt32(0);         // reserved
    StrUtil::WriteString(_name, out);
    StrUtil::WriteString(_filename, out);
    out->WriteInt32(_id);
    out->WriteInt32(_defaultInstanceHandle);
    // Constants table
    out->WriteInt32(_constantTable.size());
    for (const auto &c : _constantTable)
    {
        StrUtil::WriteString(c.first, out); // constant name
        out->WriteInt32(c.second);          // constant location
    }
}

ScriptShaderInstance::ScriptShaderInstance(ScriptShaderProgram *sc_shader) : _scriptShader(sc_shader)
{
    _id = sc_shader->GetFreeInstanceIndex();
    _name = String::FromFormat("%s.%u", sc_shader->GetName().GetCStr(), _id);

    _shaderHandle = ccAssignObjectHandle(sc_shader);
}

ScriptShaderProgram *ScriptShaderInstance::GetScriptShader() const
{
    if (!_scriptShader)
        _scriptShader = static_cast<ScriptShaderProgram *>(ccGetObjectAddressFromHandle(_shaderHandle));
    return _scriptShader;
}

void ScriptShaderInstance::SetConstantData(uint32_t index, float value[4], uint32_t size)
{
    if (_constData.size() <= index)
        _constData.resize(index + 1);
    _constData[index].Size = size;
    _constData[index].Val[0] = value[0];
    _constData[index].Val[1] = value[1];
    _constData[index].Val[2] = value[2];
    _constData[index].Val[3] = value[3];
}

void ScriptShaderInstance::SetTexture(uint32_t index, int sprite)
{
    if (_textures.size() <= index)
        _textures.resize(index + 1);
    _textures[index] = sprite;
}

const char *ScriptShaderInstance::GetType()
{
    return TypeID;
}

int ScriptShaderInstance::Dispose(void *address, bool force)
{
    if (_scriptShader)
        _scriptShader->ReleaseInstanceIndex(_id);
    if (_shaderHandle > 0)
        ccReleaseObjectReference(_shaderHandle);

    delete_shader_instance(_id);
    delete this;
    return 1;
}

void ScriptShaderInstance::Unserialize(int index, Stream *in, size_t data_sz)
{
    // Header
    in->ReadInt32(); // header size
    in->ReadInt32(); // version
    in->ReadInt32(); // reserved
    _name = StrUtil::ReadString(in);
    _id = in->ReadInt32();
    _shaderHandle = in->ReadInt32();
    // Constant data
    size_t constant_count = in->ReadInt32();
    _constData.resize(constant_count);
    for (auto &c : _constData)
    {
        c.Size = in->ReadInt32();
        in->Read(c.Val, sizeof(float) * 4);
    }
    // Textures
    size_t texture_count = in->ReadInt32();
    _textures.resize(texture_count);
    for (auto &t : _textures)
    {
        t = in->ReadInt32();
    }

    ccRegisterUnserializedObject(index, this, this);

    // Adjust free indexes
    ScriptShaderRegistry &registry = Game::Current().ShaderRegistry;
    if (_id < registry.NextInstanceIndex)
    {
        StlUtil::EraseFromQueue(registry.FreeInstanceIndexes, _id);
    }
    else if (_id >= registry.NextInstanceIndex)
    {
        registry.NextInstanceIndex = _id + 1u;
        for (uint32_t i = _id + 1u; i < registry.NextInstanceIndex; ++i)
            registry.FreeInstanceIndexes.push(i);
    }
}

size_t ScriptShaderInstance::CalcSerializeSize(const void *address)
{
    const uint32_t header_sz = _name.GetLength() + sizeof(uint32_t) + sizeof(uint32_t) * 5;
    const size_t constant_table_sz = sizeof(uint32_t) + _constData.size() * sizeof(uint32_t) + sizeof(float) * 4;
    const size_t texture_table_sz = sizeof(uint32_t) + _textures.size() * sizeof(uint32_t);
    return header_sz + constant_table_sz + texture_table_sz + sizeof(uint32_t); // shader handle
}

void ScriptShaderInstance::Serialize(const void *address, Stream *out)
{
    // Header
    const uint32_t header_sz = _name.GetLength() + sizeof(uint32_t) + sizeof(uint32_t) * 5;
    out->WriteInt32(header_sz); // header size
    out->WriteInt32(0);         // version
    out->WriteInt32(0);         // reserved
    StrUtil::WriteString(_name, out);
    out->WriteInt32(_id);
    out->WriteInt32(_shaderHandle);
    // Constant data
    out->WriteInt32(_constData.size());
    for (const auto &c : _constData)
    {
        out->WriteInt32(c.Size);
        out->Write(c.Val, sizeof(float) * 4);
    }
    // Secondary textures (samplers)
    out->WriteInt32(_textures.size());
    for (const auto &t : _textures)
    {
        out->WriteInt32(t);
    }
}
