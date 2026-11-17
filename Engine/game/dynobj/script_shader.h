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
#pragma once

#include <queue>
#include <unordered_set>

#include "script/dynobj/cc_ags_dynamic_object.h"
#include "util/string.h"
#include "util/string_types.h"

class ScriptShaderInstance;

class ScriptShaderProgram final : public AGSCCDynamicObject
{
    using String = AGS::Common::String;

public:
    const static uint32_t NullShaderID = 0u;
    const static uint32_t SecondaryTextureCount = 4u;
    static const char *TypeID;

    // Gets next free index for the script shader, from the current game's registry (Game::ShaderRegistry)
    static uint32_t GetFreeIndex();
    // Generates a shader name from the filepath, unique among the names in the current game's registry
    // TODO: move this elsewhere?
    static String MakeName(const String &filepath);
    // Empties the current game's registry: the indexes start again from the first; called where the managed pool is
    // emptied (unload_game, ClearForRestore, EndGame), as the shaders and their instances go with it
    static void ResetFreeIndexes();

    ScriptShaderProgram() = default;
    ScriptShaderProgram(const String &filename);

    const String &GetName() const { return _name; }
    const String &GetFilename() const { return _filename; }
    uint32_t GetID() const { return _id; }
    int GetDefaultInstanceHandle() const { return _defaultInstanceHandle; }
    ScriptShaderInstance *GetDefaultInstance() const;

    void SetDefaultShaderInstance(ScriptShaderInstance *shader_inst);
    uint32_t GetFreeInstanceIndex();
    void ReleaseInstanceIndex(uint32_t shinst_id);

    uint32_t GetConstantCount() const { return _constantTable.size(); }
    const String GetConstantName(uint32_t index);
    // Register a constant name, allocate data index;
    // if such constant is already known, then returns existing index
    uint32_t SetConstant(const String &name);

    const char *GetType() override;
    int Dispose(void *address, bool force) override;

    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;

private:
    size_t CalcSerializeSize(const void *address) override;
    void Serialize(const void *address, AGS::Common::Stream *out) override;

    String _name;
    String _filename;
    uint32_t _id = NullShaderID;
    int _defaultInstanceHandle = 0;
    mutable ScriptShaderInstance *_defaultInstance = nullptr;

    // The constants table in a driver-agnostic form: maps a constant
    // name to the index in ScriptShaderInstance data array.
    // Has no direct correspondence to how gfx driver stores these.
    // ScriptShaderProgram caches these, and uses for serialization,
    // and when resolving shader instances after restoring a save.
    std::unordered_map<String, uint32_t> _constantTable;
};

class ScriptShaderInstance final : public AGSCCDynamicObject
{
    using String = AGS::Common::String;

public:
    const static uint32_t NullInstanceID = 0u;
    static const char *TypeID;

    ScriptShaderInstance() = default;
    ScriptShaderInstance(ScriptShaderProgram *sc_shader);

    const String &GetName() const { return _name; }
    uint32_t GetID() const { return _id; }
    ScriptShaderProgram *GetScriptShader() const;

    // Constants data array, in a generic form.
    // Has no direct correspondence to how gfx driver stores these.
    // ScriptShaderInstance caches these, and uses for serialization,
    // and when resolving shader instances after restoring a save.
    struct Constant
    {
        uint32_t Size = 0u; // size of the constant, in floats
        float Val[4] = {0.f};
    };

    uint32_t GetConstantCount() const { return _constData.size(); }
    Constant GetConstant(uint32_t index) const { return index < _constData.size() ? _constData[index] : Constant(); }
    void SetConstantData(uint32_t index, float value[4], uint32_t size);
    void SetTexture(uint32_t index, int sprite);
    int GetTexture(uint32_t index) const { return index < _textures.size() ? _textures[index] : 0; }

    const char *GetType() override;
    int Dispose(void *address, bool force) override;

    void Unserialize(int index, AGS::Common::Stream *in, size_t data_sz) override;

private:
    size_t CalcSerializeSize(const void *address) override;
    void Serialize(const void *address, AGS::Common::Stream *out) override;

    String _name;
    uint32_t _id = NullInstanceID;
    int _shaderHandle = 0; // script shader handle
    mutable ScriptShaderProgram *_scriptShader = nullptr;
    std::vector<Constant> _constData;
    std::vector<int> _textures;
};

// The logical indexes and the names that a game's script shaders and their instances take (Game::ShaderRegistry). The
// graphics driver's tables of shaders (game/render/draw.cpp) are indexed by them.
// TODO: some helper class over free index counting (see also: overlays and managed pool)
// This also may be desired if we let create Shader entries in the editor and load them from the game data.
struct ScriptShaderRegistry
{
    // The index the next shader takes when none is free, and the indexes of the disposed shaders, taken again first
    uint32_t NextShaderIndex = ScriptShaderProgram::NullShaderID + 1u;
    std::queue<uint32_t> FreeShaderIndexes;
    // The names of the shaders, which MakeName keeps unique
    std::unordered_set<AGS::Common::String> RegisteredNames;
    // The same for the instances. NOTE: the instances of all the shaders share one numbering, to let the engine keep
    // all shader instances in a single list
    uint32_t NextInstanceIndex = ScriptShaderInstance::NullInstanceID + 1u;
    std::queue<uint32_t> FreeInstanceIndexes;
};
