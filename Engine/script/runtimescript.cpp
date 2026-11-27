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
#include "script/runtimescript.h"

#include <algorithm>
#include <cassert>
#include <unordered_map>
#include <utility>

#include "debug/out.h"
#include "script/cc_common.h"
#include "script/dynobj/cc_ags_dynamic_object.h"
#include "script/script_runtime.h"
#include "util/memory_compat.h"

namespace AGS
{
namespace Engine
{

using namespace AGS::Common;

// FIXME: move to some "script helpers" module
static int DetermineScriptLine(const std::vector<intptr_t> &code, const int32_t at_pc)
{
    if (at_pc < 0)
        return 0;

    int line = -1;
    for (uint32_t pc = 0; (pc <= static_cast<uint32_t>(at_pc)) && (pc < code.size()); ++pc)
    {
        const int op = code[pc] & INSTANCE_ID_REMOVEMASK;
        if (op < 0 || op >= kScmd_Count)
            return -1;
        if (pc + sccmd_info[op].ArgCount >= code.size())
            return -1;
        if (op == SCMD_LINENUM)
            line = code[pc + 1];
        pc += sccmd_info[op].ArgCount;
    }
    return line;
}

static void cc_error_fixups(const RuntimeScript *scri, const int32_t pc, AGS_FORMAT_STRING_ARG const char *fmt, ...)
    AGS_FORMAT_STRING(3);
static void cc_error_fixups(const RuntimeScript *scri, const int32_t pc, AGS_FORMAT_STRING_ARG const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const String displbuf = String::FromFormatV(fmt, ap);
    va_end(ap);
    if (pc == INT32_MAX)
    {
        cc_error("in script %s: %s", scri->GetScriptName().GetCStr(), displbuf.GetCStr());
    }
    else
    {
        const int line = DetermineScriptLine(scri->GetCode(), pc);
        cc_error("in script %s around line %d: %s", scri->GetScriptName().GetCStr(), line, displbuf.GetCStr());
    }
}


const String RuntimeScript::_noname = "";
RuntimeScript *RuntimeScript::_linkedScripts[RuntimeScript::MaxLinkedScripts] = {nullptr};

std::unique_ptr<JointRTTI> RuntimeScript::_jointRtti;
std::unique_ptr<RTTIHelper> RuntimeScript::_rttiHelper;

/* static */ std::unique_ptr<RuntimeScript> RuntimeScript::Create(const ccScript *script)
{
    if (!script)
        return nullptr;

    auto run_script = std::make_unique<RuntimeScript>();
    if (!run_script->CreateImpl(script))
        return nullptr;

    // Find a linking slot for the new script
    for (int i = 0; i < MaxLinkedScripts; i++)
    {
        if (_linkedScripts[i] == nullptr)
        {
            run_script->_linkIndex = i;
            _linkedScripts[i] = run_script.get();
            break;
        }
    }

    if (run_script->_linkIndex < 0)
    {
        cc_error("Too many linked scripts");
        return nullptr;
    }

    // Join RTTI
    if (!RuntimeScript::_jointRtti)
        RuntimeScript::_jointRtti.reset(new JointRTTI());
    if (!RuntimeScript::_rttiHelper)
        RuntimeScript::_rttiHelper.reset(new RTTIHelper());
    if (run_script->GetRTTI() && !run_script->GetRTTI()->IsEmpty())
    {
        JoinRTTI(*run_script->GetRTTI(), run_script->_locidLocal2Global, run_script->_typeidLocal2Global);
    }

    return run_script;
}

/* static */ RuntimeScript *RuntimeScript::GetLinkedScript(int linkid)
{
    return _linkedScripts[linkid];
}

/* static */ void RuntimeScript::JoinRTTI(const RTTI &rtti, std::unordered_map<uint32_t, uint32_t> &loc_l2g,
                                          std::unordered_map<uint32_t, uint32_t> &type_l2g)
{
    _jointRtti->Join(rtti, loc_l2g, type_l2g);
    // TODO: optimize by updating only newly joint types
    _rttiHelper->Generate(_jointRtti->AsConstRTTI());
}

/* static */ void RuntimeScript::AddGlobalTypeAliases(const String &location)
{
    _jointRtti->AddGlobalTypeLookupAliasesForLocation(location);
}

RuntimeScript::~RuntimeScript()
{
    if ((_linkIndex >= 0) && (_linkedScripts[_linkIndex] == this))
        _linkedScripts[_linkIndex] = nullptr;
}

const String &RuntimeScript::GetScriptName() const
{
    if (!_scriptname.IsEmpty())
        return _scriptname;
    // In a regular script sections contain an optional list of headers in an order
    // they were included, and the script body's own name as the last element.
    if (_sectionNames.size() > 0)
        return _sectionNames.back();
    return _noname;
}

const String &RuntimeScript::GetSectionName(int32_t offset) const
{
    size_t sect_idx = 0;
    for (; sect_idx < _sectionOffsets.size(); ++sect_idx)
    {
        if (_sectionOffsets[sect_idx] < offset)
            continue;
        break;
    }

    // if no sections in script, return unknown
    if (sect_idx == 0)
        return _noname;

    return _sectionNames[sect_idx - 1];
}

const String &RuntimeScript::GetSectionOrScriptName(int32_t offset) const
{
    const auto &s = GetSectionName(offset);
    return s.IsEmpty() ? GetScriptName() : s;
}

RuntimeScriptValue RuntimeScript::GetSymbolAddress(const String &symname) const
{
    uint32_t exp_index = _exportLookup.GetIndexOfAny(symname);
    return (exp_index < UINT32_MAX) ? _resolvedExports[exp_index].Value : RuntimeScriptValue();
}

bool RuntimeScript::FindExportedFunction(const String &fn_name, int32_t &start_at, int32_t &num_args) const
{
    const uint32_t exp_index = _exportLookup.GetIndexOfAny(fn_name);
    if (exp_index == UINT32_MAX)
        return false;

    if (_resolvedExports[exp_index].Type != EXPORT_FUNCTION)
        return false; // not a function

    start_at = _resolvedExports[exp_index].Offset;
    const String &exp_name = _exports[exp_index];
    assert(exp_name.GetLength() >= fn_name.GetLength());
    if (exp_name.GetLength() <= fn_name.GetLength())
    {
        num_args = -1; // unknown, registered without args info
    }
    else
    {
        num_args = atoi(&exp_name[fn_name.GetLength() + 1]);
    }
    return true;
}

void RuntimeScript::CopyGlobalData(const std::vector<uint8_t> &data)
{
    const size_t copy_sz = std::min(data.size(), _globaldata.size());
    std::copy(data.begin(), data.begin() + copy_sz, _globaldata.begin());
}

void RuntimeScript::ResetGlobalData(const ccScript &script)
{
    // the storage is kept: the global variables' values (CreateGlobalVars) point into it
    assert(script.globaldata.size() == _globaldata.size());
    CopyGlobalData(script.globaldata);
}

bool RuntimeScript::CreateImpl(const ccScript *script)
{
    // Copy loaded script data over
    _scriptname = script->scriptname;
    _globaldata = script->globaldata;
    // Read code into array of intptr_t, necessary for being able to
    // store direct memory addresses at runtime
    _code.resize(script->code.size());
    for (size_t i = 0; i < script->code.size(); ++i)
        _code[i] = script->code[i];
    _fixups = script->fixups;
    _fixupTypes = script->fixuptypes;
    _fixupValues.resize(script->fixups.size());
    _codeFixups.resize(script->code.size());
    _strings = script->strings;
    for (const auto &i : script->imports)
        _imports.emplace_back(i);
    for (const auto &e : script->exports)
        _exports.emplace_back(e);
    _exportAddr = script->export_addr;
    for (const auto &sn : script->sectionNames)
        _sectionNames.emplace_back(sn);
    _sectionOffsets = script->sectionOffsets;
    // Auxiliary script data
    if (script->rtti)
    {
        _rtti = std::make_unique<RTTI>(*script->rtti);
    }
    if (script->sctoc)
    {
        _toc = std::make_unique<ScriptTOC>(*script->sctoc);
        _toc->RebindRTTI(_rtti.get());
    }

    // Generate runtime data
    CheckCode();
    if (!CreateGlobalVars())
        return false;
    if (!CreateRuntimeCodeFixups())
        return false;
    if (!ResolveExports())
        return false;
    // before the imports are resolved (ResolveImports): no instruction has a script's number in its cell yet
    DecodeStackOffsets();

    // Generate lookup tables for script TOC (if available)
    if (_toc)
    {
        const auto &glvars = _toc->GetGlobalVariables();
        for (size_t i = 0; i < glvars.size(); ++i)
        {
            _globalVarLookup.insert(std::make_pair(String(glvars[i].name), static_cast<uint32_t>(i)));
        }
    }

    return true;
}

void RuntimeScript::RegisterExports(SystemImports &simp)
{
    // Do not register exports if SCOPT_AUTOIMPORT is not set
    if (ccGetOption(SCOPT_AUTOIMPORT) == 0)
        return;

    for (size_t i = 0; i < _exports.size(); i++)
    {
        String name = _exports[i];
        ccAddExternalScriptSymbol(name, _resolvedExports[i].Value, this);
    }
}

void RuntimeScript::UnRegisterExports(SystemImports &simp)
{
    simp.RemoveScriptExports(this);
}

bool RuntimeScript::ResolveImports(const SystemImports &simp)
{
    // Script keeps the information of what imports are used as an array of names.
    // When an import is referenced in the code, it's addressed by its index in this
    // array. Different scripts have differing arrays of imports; indexes
    // into 'imports[]' are NOT unique and relative to the respective script only.
    // To allow real-time import use, the sequence of imports in 'imports[]'
    // and 'resolved_imports[]' should not be modified.

    const size_t numimports = _imports.size();
    if (numimports == 0)
    {
        // [PGB] AFAICS there's nothing wrong with not having any imports, and
        // it doesn't lead to trouble. However, if it turns out that we do need
        // to return 'false' here, we should also report why with a 'Debug::Printf()' call.
        return true;
    }

    auto &resolved_imports = _resolvedImports;
    resolved_imports.resize(numimports);
    size_t errors = 0, last_err_idx = 0;
    for (size_t import_idx = 0; import_idx < _imports.size(); ++import_idx)
    {
        if (_imports[import_idx].IsEmpty())
        {
            resolved_imports[import_idx] = UINT32_MAX;
            continue;
        }

        resolved_imports[import_idx] = simp.GetIndexOfAny(_imports[import_idx]);
        if (resolved_imports[import_idx] == UINT32_MAX)
        {
            Debug::Printf(kDbgMsg_Error, "unresolved import '%s' in '%s'", _imports[import_idx].GetCStr(),
                          GetScriptName().GetCStr());
            errors++;
            last_err_idx = import_idx;
        }
    }

    if (errors > 0)
    {
        cc_error("in %s: %zu unresolved imports (last: %s)", GetScriptName().GetCStr(), errors,
                 _imports[last_err_idx].GetCStr());
        return false;
    }

    ResolveImportFixups();
    return true;
}

bool RuntimeScript::ResolveImportFixups()
{
    const auto &resolved_imports = _resolvedImports;
    for (size_t fixup_idx = 0; fixup_idx < _fixups.size(); ++fixup_idx)
    {
        if (_fixupTypes[fixup_idx] != FIXUP_IMPORT)
            continue;

        uint32_t const fixup = _fixups[fixup_idx];
        int32_t const fixupValue = _fixupValues[fixup_idx];
        uint32_t const import_index = resolved_imports[fixupValue];
        ScriptImport const *import = simp.GetByIndex(import_index);
        if (!import)
        {
            cc_error("cannot resolve import, key = %d", import_index);
            cc_error_fixups(this, fixup, "cannot resolve import (bytecode pos %d, key %d)", fixup, import_index);
            return false;
        }
        _code[fixup] = import_index;
        const bool is_load = IsLitToRegArgument(fixup);
        if (is_load)
            _code[fixup - 2] = kScmd_LitToRegImport;
        // If the call is to another script function, then CALLEXT must be replaced with CALLAS
        if ((import->ScriptID >= 0) && (fixup + 1 < _code.size()) &&
            ((_code[fixup + 1] & INSTANCE_ID_REMOVEMASK) == SCMD_CALLEXT))
            _code[fixup + 1] = SCMD_CALLAS | (import->ScriptID << INSTANCE_ID_SHIFT);
        else if (is_load)
            DecodeEngineCall(fixup - 2, import->Value);
    }
    return true;
}

void RuntimeScript::DecodeEngineCall(const size_t load, const RuntimeScriptValue &function)
{
    DecodedScriptCommand call = kScmd_Invalid;
    switch (function.Type)
    {
    case kScValStaticFunction: call = kScmd_CallStatic; break;
    case kScValObjectFunction: call = kScmd_CallMethod; break;
    case kScValPluginFunction: call = kScmd_CallPlugin; break;
    default: return; // a variable, or a function of a script
    }

    // The compilers call an import with these instructions, one after another:
    //     SCMD_NUMFUNCARGS n; SCMD_LITTOREG ax, <import>; SCMD_CALLEXT ax; SCMD_SUBREALSTACK n (if n > 0)
    // A call that differs in anything runs as compiled: what the decoded instruction does must be what these do.
    const size_t count_cells = CellsOf(SCMD_NUMFUNCARGS);
    const size_t call_at = load + CellsOf(kScmd_LitToRegImport);
    const size_t after = call_at + CellsOf(SCMD_CALLEXT);
    if (load < count_cells || after > _checkedCodeSize)
        return;
    const size_t count_at = load - count_cells;
    if (!_instructionStarts[count_at] || _code[count_at] != SCMD_NUMFUNCARGS)
        return;
    // one register gets the function's address and then the call's result: nothing is left of the address
    if (_code[load + 1] != SREG_AX || _code[call_at] != SCMD_CALLEXT || _code[call_at + 1] != SREG_AX)
        return;
    const intptr_t arg_count = _code[count_at + 1];
    if (arg_count < 0 || arg_count > kMaxCallArgCount || function.Ptr == nullptr)
        return;
    // the arguments are taken off right after the call, as many as it has
    if (arg_count > 0 && (after + CellsOf(SCMD_SUBREALSTACK) > _checkedCodeSize || _code[after] != SCMD_SUBREALSTACK ||
                          _code[after + 1] != arg_count))
        return;

    _code[count_at] = CallInstruction(call, static_cast<int32_t>(arg_count));
    _code[count_at + 1] = reinterpret_cast<intptr_t>(function.Ptr);
    // with the instruction that gives the method its object, if it stands right before
    const size_t object_cells = CellsOf(SCMD_CALLOBJ);
    if (call == kScmd_CallMethod && count_at >= object_cells && _instructionStarts[count_at - object_cells] &&
        _code[count_at - object_cells] == SCMD_CALLOBJ)
        _code[count_at - object_cells] = CallInstruction(kScmd_CallObjMethod, static_cast<int32_t>(arg_count));
}

// TODO: it is possible to deduce global var's size at start with
// certain accuracy after all global vars are registered. Each
// global var's size would be limited by closest next var's ScAddress
// and globaldatasize.
bool RuntimeScript::CreateGlobalVars()
{
    ScriptVariable glvar;
    uint8_t *globaldata = _globaldata.data();

    // Step One: deduce global variables from fixups
    for (size_t i = 0; i < _fixupTypes.size(); ++i)
    {
        switch (_fixupTypes[i])
        {
        case FIXUP_GLOBALDATA:
            // GLOBALDATA fixup takes relative address of global data element from code array;
            // this is the address of actual data
            if (!CheckFixupInCode(i))
            {
                return false;
            }
            glvar.ScAddress = (int32_t)_code[_fixups[i]];
            glvar.RValue.SetData(globaldata + glvar.ScAddress, 0);
            break;
        case FIXUP_DATADATA:
        {
            // DATADATA fixup takes relative address of global data element from fixups array;
            // this is the address of element, which stores address of actual data
            glvar.ScAddress = _fixups[i];
            const int32_t data_addr = BBOp::Int32FromLE(*(int32_t *)&globaldata[glvar.ScAddress]);
            if (glvar.ScAddress - data_addr != 200 /* size of old AGS string */)
            {
                // CHECKME: probably replace with mere warning in the log?
                cc_error("unexpected old-style string's alignment");
                return false;
            }
            // TODO: register this explicitly as a string instead (can do this later)
            glvar.RValue.SetScriptObject(globaldata + data_addr, &GlobalStaticManager);
        }
        break;
        default:
            // other fixups are of no use here
            continue;
        }

        AddGlobalVar(glvar);
    }

    // Step Two: deduce global variables from exports
    for (size_t i = 0; i < _exports.size(); ++i)
    {
        const int32_t etype = (_exportAddr[i] >> 24L) & 0x000ff;
        const int32_t eaddr = (_exportAddr[i] & 0x00ffffff);
        if (etype == EXPORT_DATA)
        {
            // NOTE: old-style strings could not be exported in AGS,
            // no need to worry about these here
            glvar.ScAddress = eaddr;
            glvar.RValue.SetData(globaldata + glvar.ScAddress, 0);
            AddGlobalVar(glvar);
        }
    }

    return true;
}

bool RuntimeScript::AddGlobalVar(const ScriptVariable &glvar)
{
    // NOTE:
    // We suppress the error here, because unfortunately at least one existing
    // game ("Metal Dead", built with AGS 3.21.1115) fails to pass this check.
    // It has been found that this may be caused by a global variable of zero
    // size (an instance of empty struct) placed in the end of the script.
    // TODO: invent some workaround?
    // TODO: enable the error back in AGS 4, as this is not a normal behavior.
    const int32_t globaldatasize = static_cast<int32_t>(_globaldata.size());
    if (glvar.ScAddress < 0 || glvar.ScAddress >= globaldatasize)
    {
        /* return false; */
        Debug::Printf(kDbgMsg_Warn, "WARNING: global variable refers to data beyond allocated buffer (%d, %d)",
                      glvar.ScAddress, globaldatasize);
    }
    _globalvars.insert(std::make_pair(glvar.ScAddress, glvar));
    return true;
}

ScriptVariable *RuntimeScript::FindGlobalVar(const int32_t var_addr)
{
    // NOTE: see comment for AddGlobalVar()
    const int32_t globaldatasize = static_cast<int32_t>(_globaldata.size());
    if (var_addr < 0 || var_addr >= globaldatasize)
    {
        /*
        return nullptr;
        */
        Debug::Printf(kDbgMsg_Warn, "WARNING: looking up for global variable beyond allocated buffer (%d, %d)",
                      var_addr, globaldatasize);
    }
    const auto it = _globalvars.find(var_addr);
    return it != _globalvars.end() ? &it->second : nullptr;
}

bool RuntimeScript::CheckFixupInCode(size_t fixup_idx) const
{
    const int32_t fixup = _fixups[fixup_idx];
    if (fixup < 0 || static_cast<size_t>(fixup) >= _code.size())
    {
        cc_error_fixups(this, INT32_MAX, "bad fixup at %zu (fixup type %d, bytecode pos %d, bytecode range is 0..%d)",
                        fixup_idx, _fixupTypes[fixup_idx], fixup, static_cast<int32_t>(_code.size()));
        return false;
    }
    return true;
}

bool RuntimeScript::CreateRuntimeCodeFixups()
{
    for (size_t i = 0; i < _fixups.size(); ++i)
    {
        if (_fixupTypes[i] == FIXUP_NOFIXUP || _fixupTypes[i] == FIXUP_DATADATA)
        {
            continue;
        }

        if (!CheckFixupInCode(i))
        {
            return false;
        }

        const int32_t fixup = _fixups[i];
        const int32_t fixup_value = static_cast<int32_t>(_code[fixup]);
        const uint8_t fixup_type = _fixupTypes[i];
        _fixupValues[i] = fixup_value;   // save original code value for this fixup
        _codeFixups[fixup] = fixup_type; // save fixup type for the code cell

        switch (fixup_type)
        {
        case FIXUP_GLOBALDATA:
        {
            ScriptVariable *gl_var = FindGlobalVar(fixup_value);
            if (!gl_var)
            {
                cc_error_fixups(this, fixup, "cannot resolve global variable (bytecode pos %d, key %d)", fixup,
                                fixup_value);
                return false;
            }
            _code[fixup] = (intptr_t)gl_var;
        }
        break;
        case FIXUP_FUNCTION:
        case FIXUP_STRING:
        case FIXUP_STACK:
        case FIXUP_IMPORT: break; // do nothing yet
        default:
            cc_error_fixups(this, INT32_MAX, "unknown fixup type: %d (fixup num %zu)", fixup_type, i);
            return false;
        }

        // The instruction that loads this value becomes the one that knows which kind it is; an import's is
        // decided when the imports are resolved (ResolveImportFixups). SCMD_WRITELIT, the other instruction with
        // a fixup, is rare and asks the fixup's type when it runs (_codeFixups).
        if (!IsLitToRegArgument(fixup))
            continue;
        switch (fixup_type)
        {
        case FIXUP_GLOBALDATA: _code[fixup - 2] = kScmd_LitToRegGlobal; break;
        case FIXUP_STRING:
            _code[fixup - 2] = kScmd_LitToRegString;
            _code[fixup] = reinterpret_cast<intptr_t>(_strings.data() + fixup_value);
            break;
        case FIXUP_STACK: _code[fixup - 2] = kScmd_LitToRegStack; break;
        default: break; // a function's address is a number
        }
    }
    return true;
}

bool RuntimeScript::IsLitToRegArgument(const int32_t pos) const
{
    return pos >= 2 && _instructionStarts[pos - 2] && _code[pos - 2] == SCMD_LITTOREG;
}

void RuntimeScript::CheckCode()
{
    // The compiled script's code is one instruction after another from its start. What stands where an
    // instruction should be, and is none, becomes kScmd_Invalid; nothing can be said about what follows it (how
    // many arguments does it have?), so the rest stays as it is. No script of the compilers has one.
    const size_t code_size = _code.size();
    _instructionStarts.assign(code_size, false);
    size_t pc = 0;
    while (pc < code_size)
    {
        _instructionStarts[pc] = true;
        const intptr_t op = _code[pc];
        // zero stays: running it reports "instruction 0 is not implemented", as any unknown one would
        if (op <= 0 || op >= CC_NUM_SCCMDS)
        {
            if (op != 0)
                _code[pc] = kScmd_Invalid;
            break;
        }
        const size_t cells = CellsOf(static_cast<int32_t>(op));
        if (pc + cells > code_size)
        {
            _code[pc] = kScmd_Invalid;
            break;
        }
        pc += cells;
    }
    _checkedCodeSize = pc;
}

namespace
{

// The stack of a function at one place in its code, as DecodeStackOffsets follows it: the entries the function
// has pushed since it was entered, newest first, as a chain. The chains are shared, so two places have the same
// stack exactly when they have the same link.
struct StackShapes
{
    struct Link
    {
        int32_t Below; // the link of the entries under this one
        int32_t Size;  // the entry's size in bytes, as the compiled code counts it
    };
    // The function has pushed nothing
    static constexpr int32_t kEmpty = 0;

    std::vector<Link> Links{{-1, 0}};
    std::unordered_map<uint64_t, int32_t> Lookup;

    int32_t Push(const int32_t shape, const int32_t size)
    {
        const uint64_t key = (static_cast<uint64_t>(shape) << 32) | static_cast<uint32_t>(size);
        const auto found = Lookup.find(key);
        if (found != Lookup.end())
            return found->second;
        const int32_t link = static_cast<int32_t>(Links.size());
        Links.push_back({shape, size});
        Lookup.emplace(key, link);
        return link;
    }

    // Gives "shape" the stack after the instruction at "cells", as the executor changes it. Returns false for an
    // instruction whose change is not followed: one that takes off what the function did not push or not as it
    // was pushed, and any other that has the stack pointer for a register.
    bool Apply(const intptr_t *cells, int32_t &shape)
    {
        const int32_t op = static_cast<int32_t>(cells[0]);
        const ScriptCommandInfo &info = sccmd_info[op];
        const bool on_sp = info.ArgCount > 0 && cells[1] == SREG_SP;
        const int32_t arg2 = info.ArgCount > 1 ? static_cast<int32_t>(cells[2]) : 0;
        if (op == SCMD_PUSHREG && !on_sp)
        {
            shape = Push(shape, sizeof(int32_t));
            return true;
        }
        if (op == SCMD_POPREG && !on_sp)
        {
            // one entry, which the executor takes for a value of four bytes
            if (shape == kEmpty || Links[shape].Size != sizeof(int32_t))
                return false;
            shape = Links[shape].Below;
            return true;
        }
        if (op == SCMD_ADD && on_sp)
        {
            // one more entry, of that many bytes, whether it is a value written there before or data
            if (arg2 <= 0)
                return false;
            shape = Push(shape, arg2);
            return true;
        }
        if (op == SCMD_SUB && on_sp)
        {
            // whole entries, that many bytes of them
            int32_t left = arg2;
            for (; left > 0 && shape != kEmpty; shape = Links[shape].Below)
                left -= Links[shape].Size;
            return left == 0;
        }
        // A call leaves the stack as it found it (SCMD_CALL: the called function takes the return address off;
        // SCMD_CALLAS: SCMD_SUBREALSTACK, which follows it, takes the arguments off)
        for (int i = 0; i < info.ArgCount; ++i)
        {
            if (info.ArgIsReg[i] && cells[1 + i] == SREG_SP)
                return false;
        }
        return true;
    }

    // What ScriptExecutor::GetStackPtrOffsetRw finds "offset" bytes from the top of the stack "shape", as the
    // argument of kScmd_LoadSpEntry. Under the function's own entries lie the return address and the parameters,
    // each a pushed value of four bytes. Returns false for a place inside one of these, and for one that the
    // argument cannot hold: such an instruction is left as compiled.
    bool FindEntry(const int32_t shape, const int32_t offset, intptr_t &arg) const
    {
        if (offset < 0)
            return false;
        int32_t entries = 0;
        int32_t total = 0;
        for (int32_t link = shape; total < offset && link != kEmpty; link = Links[link].Below)
        {
            total += Links[link].Size;
            entries++;
        }
        if (total < offset)
        {
            const int32_t under = offset - total;
            if (under % sizeof(int32_t) != 0)
                return false;
            entries += under / sizeof(int32_t);
            total = offset;
        }
        if (entries > kMaxStackEntryArg || total - offset > kMaxStackOffsetArg)
            return false;
        arg = StackEntryArg(entries, total - offset);
        return true;
    }
};

// Follows the stack through the function in code[begin, end): which entries it holds at each instruction that
// can be reached from the function's start. The compilers keep that the same on every path to an instruction,
// and it is what an offset from the stack pointer counts over. Adds the position and the decoded argument of
// each SCMD_LOADSPOFFS to "found". Returns false when the stack cannot be followed (two paths that differ, a
// register other than by ADD and SUB that changes the stack pointer, a jump out of the function): then nothing of
// the function is decoded, and its instructions walk the stack when they run, as they always did.
bool FollowStack(const std::vector<intptr_t> &code, const size_t begin, const size_t end, StackShapes &shapes,
                 std::vector<int32_t> &shape_at, std::vector<std::pair<size_t, intptr_t>> &found)
{
    // shape_at, by position in the function: the stack at an instruction that was reached
    constexpr int32_t kNotReached = -1;
    constexpr int32_t kNoInstruction = -2; // an argument's cell
    shape_at.assign(end - begin, kNoInstruction);
    for (size_t pc = begin; pc < end; pc += CellsOf(static_cast<int32_t>(code[pc])))
        shape_at[pc - begin] = kNotReached;

    // The places to follow the stack from, with the stack there: the function's start, then each jump's target
    std::vector<std::pair<size_t, int32_t>> starts{{begin, StackShapes::kEmpty}};
    const auto jump = [&](const size_t from, const int32_t distance, const int32_t shape)
    {
        const int64_t target = static_cast<int64_t>(from) + distance;
        if (target < static_cast<int64_t>(begin) || target >= static_cast<int64_t>(end))
            return false;
        starts.emplace_back(static_cast<size_t>(target), shape);
        return true;
    };

    while (!starts.empty())
    {
        size_t pc = starts.back().first;
        int32_t shape = starts.back().second;
        starts.pop_back();
        for (;;)
        {
            if (pc >= end || shape_at[pc - begin] == kNoInstruction)
                return false; // the code runs out of the function, or into an argument
            if (shape_at[pc - begin] != kNotReached)
            {
                if (shape_at[pc - begin] != shape)
                    return false; // two ways here, two stacks
                break;
            }
            shape_at[pc - begin] = shape;

            const int32_t op = static_cast<int32_t>(code[pc]);
            const size_t next = pc + CellsOf(op);
            const int32_t arg1 = sccmd_info[op].ArgCount > 0 ? static_cast<int32_t>(code[pc + 1]) : 0;
            intptr_t entry_arg = 0;
            if (op == SCMD_LOADSPOFFS && shapes.FindEntry(shape, arg1, entry_arg))
                found.emplace_back(pc, entry_arg);
            if (!shapes.Apply(&code[pc], shape))
                return false;
            if (op == SCMD_THISBASE && arg1 != static_cast<int32_t>(begin))
                return false; // another function's
            if ((op == SCMD_JZ || op == SCMD_JNZ || op == SCMD_JMP) && !jump(next, arg1, shape))
                return false;
            if (op == SCMD_RET && shape != StackShapes::kEmpty)
                return false; // the return address must be on top
            if (op == SCMD_JMP || op == SCMD_RET)
                break;
            pc = next;
        }
    }
    return true;
}

} // namespace

void RuntimeScript::DecodeStackOffsets()
{
    // A function starts where its SCMD_THISBASE says: at that instruction or at the line number before it,
    // which the compiler writes first. It ends where the next one starts.
    std::vector<size_t> functions;
    size_t line_numbers_from = 0; // where the line numbers before the instruction at pc begin
    for (size_t pc = 0; pc < _checkedCodeSize; pc += CellsOf(static_cast<int32_t>(_code[pc])))
    {
        if (_code[pc] == SCMD_LINENUM)
            continue;
        if (_code[pc] == SCMD_THISBASE)
        {
            const size_t start = static_cast<size_t>(_code[pc + 1]);
            if (start >= line_numbers_from && start <= pc && (pc - start) % CellsOf(SCMD_LINENUM) == 0)
                functions.push_back(start);
        }
        line_numbers_from = pc + CellsOf(static_cast<int32_t>(_code[pc]));
    }
    functions.push_back(_checkedCodeSize);

    StackShapes shapes;
    std::vector<int32_t> shape_at;
    std::vector<std::pair<size_t, intptr_t>> found;
    size_t not_followed = 0;
    for (size_t i = 0; i + 1 < functions.size(); ++i)
    {
        found.clear();
        if (!FollowStack(_code, functions[i], functions[i + 1], shapes, shape_at, found))
        {
            not_followed++;
            continue;
        }
        for (const auto &[pc, arg] : found)
        {
#if (DEBUG_CC_EXEC)
            _compiledStackOffsets[static_cast<int32_t>(pc)] = static_cast<int32_t>(_code[pc + 1]);
#endif
            // with the read of the variable that follows it, if one does
            const size_t next = pc + CellsOf(kScmd_LoadSpEntry);
            const bool is_read = next < _checkedCodeSize && _code[next] == SCMD_MEMREAD;
            _code[pc] = is_read ? kScmd_LocalRead : kScmd_LoadSpEntry;
            _code[pc + 1] = arg;
        }
    }
    if (not_followed > 0)
    {
        Debug::Printf(kDbgMsg_Info, "Script %s: the stack of %zu of %zu functions is found as the code runs",
                      GetScriptName().GetCStr(), not_followed, functions.size() - 1);
    }
}

bool RuntimeScript::ResolveExports()
{
    // Find the real addresses of the exports
    for (size_t i = 0; i < _exports.size(); i++)
    {
        const int32_t etype = (_exportAddr[i] >> 24L) & 0x000ff;
        const int32_t eaddr = (_exportAddr[i] & 0x00ffffff);
        ResolvedExport res_exp;
        res_exp.Type = etype;
        res_exp.Offset = eaddr;
        if (etype == EXPORT_FUNCTION)
        {
            // NOTE: unfortunately, there seems to be no way to know if
            // that's an extender function that expects object pointer
            res_exp.Value.SetCodePtr(_code.data() + static_cast<uintptr_t>(eaddr));
        }
        else if (etype == EXPORT_DATA)
        {
            ScriptVariable *gl_var = FindGlobalVar(eaddr);
            if (gl_var)
            {
                res_exp.Value.SetGlobalVar(&gl_var->RValue);
            }
            else
            {
                cc_error("cannot resolve global variable, key = %d", eaddr);
                return false;
            }
        }
        else
        {
            cc_error("internal export fixup error");
            return false;
        }

        _resolvedExports.push_back(res_exp);
        _exportLookup.Add(_exports[i], i);
    }

    return true;
}

} // namespace Engine
} // namespace AGS
