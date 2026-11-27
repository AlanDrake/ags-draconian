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
#include <memory>
#include <unordered_map>
#include <vector>

#include "platform/platform.h"
#include "script/cc_internal.h" // FIXME: should not be included into this header
#include "script/cc_reflecthelper.h"
#include "script/cc_script.h"
#include "script/runtimescriptvalue.h"
#include "script/systemimports.h"
#include "util/string.h"

namespace AGS
{
namespace Engine
{

// Script executor debugging flag:
// enables mistake checks, but slows things down!
#ifndef DEBUG_CC_EXEC
#define DEBUG_CC_EXEC (AGS_PLATFORM_DEBUG)
#endif

// We use 10 bits to hold instance IDs ORed with op-code
#define INSTANCE_ID_SHIFT      22LL
#define INSTANCE_ID_MASK       0x00000000000003FFLL
#define INSTANCE_ID_REMOVEMASK 0x00000000003FFFFFLL

enum ScriptOpArgIsReg
{
    kScOpNoArgIsReg = 0,
    kScOpArg1IsReg = 0x0001,
    kScOpArg2IsReg = 0x0002,
    kScOpArg3IsReg = 0x0004,
    kScOpOneArgIsReg = kScOpArg1IsReg,
    kScOpTwoArgsAreReg = kScOpArg1IsReg | kScOpArg2IsReg,
    kScOpTreeArgsAreReg = kScOpArg1IsReg | kScOpArg2IsReg | kScOpArg3IsReg
};

struct ScriptCommandInfo
{
    // The most cells an instruction has after its own. A compiled one has three at most; a decoded one that
    // lies over several compiled instructions has theirs (kScmd_CallObjMethod).
    static constexpr int kMaxArgs = 8;

    constexpr ScriptCommandInfo(const int32_t code, const char *cmdname, const int arg_count,
                                const ScriptOpArgIsReg arg_is_reg)
        : Code(code),
          CmdName(cmdname),
          ArgCount(arg_count),
          ArgIsReg{(arg_is_reg & kScOpArg1IsReg) != 0, (arg_is_reg & kScOpArg2IsReg) != 0,
                   (arg_is_reg & kScOpArg3IsReg) != 0}
    {
    }

    const int32_t Code = 0;
    const char *CmdName = nullptr;
    const int ArgCount = 0;
    const bool ArgIsReg[kMaxArgs]{};
};

// Instructions that only a loaded script has. RuntimeScript writes them over instructions of the compiled script,
// in the same cells and with as many arguments, so that no position in the code changes (a jump, an export, a
// debugger's scope, a call stack line all keep their numbers). Each one is an instruction of the compiled script
// with something decided when the script is loaded that the compiled one finds out every time it runs: which
// fixup its argument has, where a local variable lies on the stack. What is not decoded runs as it is.
enum DecodedScriptCommand : int32_t
{
    // reg1 = the address of a global variable; arg2 is the address of its ScriptVariable
    // (SCMD_LITTOREG with FIXUP_GLOBALDATA)
    kScmd_LitToRegGlobal = CC_NUM_SCCMDS,
    // reg1 = a string literal; arg2 is its address (SCMD_LITTOREG with FIXUP_STRING)
    kScmd_LitToRegString,
    // reg1 = the value of an import; arg2 is its index in the import table (SCMD_LITTOREG with FIXUP_IMPORT)
    kScmd_LitToRegImport,
    // reg1 = the address of the stack entry arg2 bytes from the stack's start (SCMD_LITTOREG with FIXUP_STACK)
    kScmd_LitToRegStack,
    // MAR = the address of a local variable or a parameter, which SCMD_LOADSPOFFS finds by adding up the sizes
    // of the stack's entries from the top until it has its argument, a count of bytes. Here arg1 says where
    // that ends: the entry's distance from the top in entries (StackEntryOf) and the bytes into it
    // (StackOffsetOf). RuntimeScript::DecodeStackOffsets works both out.
    kScmd_LoadSpEntry,
    // MAR = the address of a local variable or a parameter, reg = the four bytes there: kScmd_LoadSpEntry and the
    // SCMD_MEMREAD that follows it, as one instruction (a quarter of what a game's scripts execute is this pair).
    // It lies over the first of the two; the second stays in its cells, where a jump may still lead. arg1 is
    // kScmd_LoadSpEntry's and arg3 is SCMD_MEMREAD's register; arg2 is the cell of SCMD_MEMREAD itself.
    kScmd_LocalRead,
    // A call of a function of the engine or of a plugin, with what the compiled script has around it, as one
    // instruction: SCMD_NUMFUNCARGS (the number of arguments), kScmd_LitToRegImport (the function), SCMD_CALLEXT
    // (the call) and, after a call with arguments, the SCMD_SUBREALSTACK that takes them off. It lies over the
    // first of them; the others keep their cells, where a jump may still lead. arg1 is the function's address,
    // which the compiled instructions look up in the import table at every call; the number of arguments, which
    // stood there, is in the instruction's own cell (CallArgCountOf), as the script of SCMD_CALLAS is. arg2 to
    // arg6 are the cells of kScmd_LitToRegImport and SCMD_CALLEXT. SCMD_SUBREALSTACK is not among them: it
    // stands after the instruction, and the executor steps over it. RuntimeScript::DecodeEngineCall says which
    // calls become one of these. The instruction says how the function is called:
    // without an object (a ScriptAPIFunction),
    kScmd_CallStatic,
    // with the object that an SCMD_CALLOBJ before it gave (a ScriptAPIObjectFunction),
    kScmd_CallMethod,
    // as a function of a plugin (ScriptExecutor::CallPluginFunction), with such an object if there is one.
    kScmd_CallPlugin,
    // SCMD_CALLOBJ and the kScmd_CallMethod right after it, as one instruction, which lies over SCMD_CALLOBJ:
    // arg1 is its register, arg2 the cell of kScmd_CallMethod, arg3 the function's address. With the count in
    // its own cell too.
    kScmd_CallObjMethod,
    // What the compiled script has where an instruction should be: a code that is none, or an instruction
    // that the code ends in. Running it is a script error.
    kScmd_Invalid,
    // The number of instructions, compiled and decoded
    kScmd_Count
};

// The instructions of the bytecode, by their code
inline constexpr ScriptCommandInfo sccmd_info[kScmd_Count] = {
    ScriptCommandInfo(0, "NULL", 0, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_ADD, "addi", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_SUB, "subi", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_REGTOREG, "mov", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_WRITELIT, "memwritelit", 2, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_RET, "ret", 0, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_LITTOREG, "movl", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMREAD, "memread4", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMWRITE, "memwrite4", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MULREG, "mul", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_DIVREG, "div", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_ADDREG, "add", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_SUBREG, "sub", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_BITAND, "and", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_BITOR, "or", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_ISEQUAL, "cmpeq", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_NOTEQUAL, "cmpne", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_GREATER, "gt", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_LESSTHAN, "lt", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_GTE, "gte", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_LTE, "lte", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_AND, "land", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_OR, "lor", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_CALL, "call", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMREADB, "memread1", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMREADW, "memread2", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMWRITEB, "memwrite1", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMWRITEW, "memwrite2", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_JZ, "jzi", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_PUSHREG, "push", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_POPREG, "pop", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_JMP, "jmpi", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_MUL, "muli", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_CALLEXT, "farcall", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_PUSHREAL, "farpush", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_SUBREALSTACK, "farsubsp", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_LINENUM, "sourceline", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_CALLAS, "callscr", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_THISBASE, "thisaddr", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_NUMFUNCARGS, "setfuncargs", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_MODREG, "mod", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_XORREG, "xor", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_NOTREG, "not", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_SHIFTLEFT, "shl", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_SHIFTRIGHT, "shr", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_CALLOBJ, "callobj", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_CHECKBOUNDS, "checkbounds", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMWRITEPTR, "memwrite.ptr", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMREADPTR, "memread.ptr", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_MEMZEROPTR, "memwrite.ptr.0", 0, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_MEMINITPTR, "meminit.ptr", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_LOADSPOFFS, "load.sp.offs", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_CHECKNULL, "checknull.ptr", 0, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_FADD, "faddi", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_FSUB, "fsubi", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_FMULREG, "fmul", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FDIVREG, "fdiv", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FADDREG, "fadd", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FSUBREG, "fsub", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FGREATER, "fgt", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FLESSTHAN, "flt", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FGTE, "fgte", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_FLTE, "flte", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_ZEROMEMORY, "zeromem", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_CREATESTRING, "newstring", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_STRINGSEQUAL, "streq", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_STRINGSNOTEQ, "strne", 2, kScOpTwoArgsAreReg),
    ScriptCommandInfo(SCMD_CHECKNULLREG, "checknull", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_LOOPCHECKOFF, "loopcheckoff", 0, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_MEMZEROPTRND, "memwrite.ptr.0.nd", 0, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_JNZ, "jnzi", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(SCMD_DYNAMICBOUNDS, "dynamicbounds", 1, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_NEWARRAY, "newarray", 3, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_NEWUSEROBJECT, "newuserobject", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_NEWUSEROBJECT2, "newuserobject2", 3, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_NEWARRAY2, "newarray2", 3, kScOpOneArgIsReg),
    ScriptCommandInfo(SCMD_DYNAMICCAST, "dynamiccast", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(kScmd_LitToRegGlobal, "movl.global", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(kScmd_LitToRegString, "movl.string", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(kScmd_LitToRegImport, "movl.import", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(kScmd_LitToRegStack, "movl.stack", 2, kScOpOneArgIsReg),
    ScriptCommandInfo(kScmd_LoadSpEntry, "load.sp.entry", 1, kScOpNoArgIsReg),
    ScriptCommandInfo(kScmd_LocalRead, "local.read4", 3, kScOpArg3IsReg),
    ScriptCommandInfo(kScmd_CallStatic, "farcall.static", 6, kScOpNoArgIsReg),
    ScriptCommandInfo(kScmd_CallMethod, "farcall.method", 6, kScOpNoArgIsReg),
    ScriptCommandInfo(kScmd_CallPlugin, "farcall.plugin", 6, kScOpNoArgIsReg),
    ScriptCommandInfo(kScmd_CallObjMethod, "callobj.farcall.method", 8, kScOpArg1IsReg),
    ScriptCommandInfo(kScmd_Invalid, "invalid", 0, kScOpNoArgIsReg),
};

// The cells an instruction takes in the code: its own and its arguments
constexpr int32_t CellsOf(int32_t code)
{
    return 1 + sccmd_info[code].ArgCount;
}

// The cell of a kScmd_Call* instruction: its code, and above it the number of arguments of the call, in the bits
// where SCMD_CALLAS has its script. A call with more arguments than kMaxCallArgCount is left as compiled (half of
// what the bits hold: a cell of 32 bits stays a positive number).
constexpr int32_t kMaxCallArgCount = INSTANCE_ID_MASK >> 1;
constexpr intptr_t CallInstruction(DecodedScriptCommand code, int32_t arg_count)
{
    return static_cast<intptr_t>(code) | (static_cast<intptr_t>(arg_count) << INSTANCE_ID_SHIFT);
}
constexpr int32_t CallArgCountOf(intptr_t cell)
{
    return static_cast<int32_t>((cell >> INSTANCE_ID_SHIFT) & INSTANCE_ID_MASK);
}

// The argument of kScmd_LoadSpEntry: an entry's distance from the top of the stack and an offset into it, in
// one cell (32 bits where a pointer has them). The stack has far fewer entries and bytes than these hold.
constexpr int32_t kMaxStackEntryArg = 0xFFFF;
constexpr int32_t kMaxStackOffsetArg = 0x7FFF;
constexpr intptr_t StackEntryArg(int32_t entries, int32_t offset)
{
    return static_cast<intptr_t>(entries) | (static_cast<intptr_t>(offset) << 16);
}
constexpr int32_t StackEntryOf(intptr_t arg)
{
    return static_cast<int32_t>(arg & 0xFFFF);
}
constexpr int32_t StackOffsetOf(intptr_t arg)
{
    return static_cast<int32_t>(arg >> 16);
}


struct ScriptVariable
{
    ScriptVariable() = default;

    // original 32-bit relative data address, written in compiled script;
    // if we are to use Map or HashMap, this could be used as Key
    int32_t ScAddress = -1;
    RuntimeScriptValue RValue;
};

struct ScriptPosition
{
    ScriptPosition() = default;
    ScriptPosition(const Common::String &section, int32_t line) : Section(section), Line(line) {}

    Common::String Section;
    int32_t Line = 0;
};


// Runtime variant of script data, fixups and imports,
// resolved after loading all the game scripts,
// and possibly shared among multiple script instance forks.
class RuntimeScript
{
    using String = AGS::Common::String;
    static const String _noname;

public:
    RuntimeScript() = default;
    ~RuntimeScript();

    // Create new RuntimeScript instance from the given loaded script data
    static std::unique_ptr<RuntimeScript> Create(const ccScript *script);
    // Gets RuntimeScript by its linking ID
    // FIXME: move this to another class that contains all linked scripts
    static RuntimeScript *GetLinkedScript(int linkid);
    // Joins custom provided RTTI into the global collection;
    // fills in maps for locid and typeid remap which may be used to know
    // which *global* ids were assigned to this particular rtti's entries.
    // Updates RTTIHelper correspondingly.
    static void JoinRTTI(const RTTI &rtti, std::unordered_map<uint32_t, uint32_t> &loc_l2g,
                         std::unordered_map<uint32_t, uint32_t> &type_l2g);
    // Add lookup aliases for all RTTI types that belong to the given namespace (location).
    // In effect this lets to find certain types by their bare name, without location spec.
    static void AddGlobalTypeAliases(const String &location);

    struct ResolvedExport
    {
        int Type = EXPORT_NONE;   // EXPORT_* value
        int Offset = 0;           // bytecode offset
        RuntimeScriptValue Value; // real pointer to data or executable code

        ResolvedExport() = default;
        ResolvedExport(int type, int offset, const RuntimeScriptValue &value) : Type(type), Offset(offset), Value(value)
        {
        }
    };

    // Get this script's name
    const String &GetScriptName() const;
    // Returns the index that this script is assigned on linking stage
    int32_t GetLinkIndex() const { return _linkIndex; }
    // Get a readonly access to the script's bytecode
    const std::vector<intptr_t> &GetCode() const { return _code; }
    // Get a readonly access to the bytecode fixups
    const std::vector<uint8_t> &GetCodeFixups() const { return _codeFixups; }
    // Get a readonly access to the global script data
    const std::vector<uint8_t> &GetGlobalData() const { return _globaldata; }
    // Get a readonly access to the script's literal strings
    const std::vector<char> &GetStrings() const { return _strings; }
    // Get a readonly access to the script's export names
    const std::vector<String> &GetExports() const { return _exports; }
    // Get a readonly access to the resolved exports
    const std::vector<ResolvedExport> &GetResolvedExports() const { return _resolvedExports; }
    // Get script section's name at a given bytecode offset
    const String &GetSectionName(int32_t offset) const;
    // Get either script section's name at a given bytecode offset,
    // or script name, if the former is not specified
    const String &GetSectionOrScriptName(int32_t offset) const;
    // Get an optional table of contents for this script
    const ScriptTOC *GetTOC() const { return _toc.get(); }
    const RTTI *GetRTTI() const { return _rtti.get(); }

    // Get the address of an exported symbol (function or variable) in the script
    RuntimeScriptValue GetSymbolAddress(const String &symname) const;
    // Searches for the function among this script's exports,
    // on success returns its starting position in bytecode, and number of arguments;
    // returns number of args as -1 if no args data found in the compiled script.
    bool FindExportedFunction(const String &fn_name, int32_t &start_at, int32_t &num_args) const;

    // Copies global data values over to this instance;
    // copies not more than the allocated size of global data
    void CopyGlobalData(const std::vector<uint8_t> &data);
    // Gives the global data the values that the compiled script starts with, as Create gives them: the script must be
    // the one this instance was created from (its data has the same size). The global variables keep their addresses.
    void ResetGlobalData(const ccScript &script);

    // Adds this script's exports to the symbol table
    void RegisterExports(SystemImports &simp);
    // Removes this script's exports from the symbol table
    void UnRegisterExports(SystemImports &simp);
    // Links this script to others, resolving import/exports
    bool ResolveImports(const SystemImports &simp);


    // TODO: move the "static" contents to a separate class that links RuntimeScripts
    // together (something like ScriptProgram?)
    static const JointRTTI *GetJointRTTI() { return _jointRtti.get(); }
    static const Engine::RTTIHelper *GetRTTIHelper() { return _rttiHelper.get(); }
#if (DEBUG_CC_EXEC)
    // The argument that the compiled script's SCMD_LOADSPOFFS had where a kScmd_LoadSpEntry is now: the executor
    // of a debug build walks the stack as the compiled instruction would, and compares
    int32_t GetCompiledStackOffset(int32_t pc) const { return _compiledStackOffsets.at(pc); }
#endif
    // Returns a dictionary that maps local script's typeid to global typeid (in joint RTTI)
    // Requires RTTI
    const std::unordered_map<uint32_t, uint32_t> &GetLocal2GlobalTypeMap() const { return _typeidLocal2Global; }
    const std::unordered_map<Common::String, uint32_t> &GetGlobalVariableLookup() const { return _globalVarLookup; }

private:
    bool CreateImpl(const ccScript *script);

    bool CreateGlobalVars();
    bool AddGlobalVar(const ScriptVariable &glvar);
    ScriptVariable *FindGlobalVar(int32_t var_addr);
    // Tests that the fixup's position is inside the code; reports an error if it is not
    bool CheckFixupInCode(size_t fixup_idx) const;
    bool CreateRuntimeCodeFixups();
    bool ResolveExports();
    // Reads the compiled code once from its start, instruction by instruction: what it has in place of an
    // instruction becomes kScmd_Invalid. Sets _checkedCodeSize.
    void CheckCode();
    // Tells if the cell at "pos" is the second argument of an SCMD_LITTOREG that the compiled script has
    bool IsLitToRegArgument(int32_t pos) const;
    // Follows the stack through every function and writes kScmd_LoadSpEntry over the SCMD_LOADSPOFFS whose
    // place it knows. A function whose stack it cannot follow keeps its instructions (none of the compilers'
    // has been seen to).
    void DecodeStackOffsets();

    // Using resolved imports array, resolve the IMPORT fixups
    // Also change CALLEXT op-codes to CALLAS when they pertain to a runtime script
    bool ResolveImportFixups();
    // Writes a kScmd_Call* instruction over the call that the kScmd_LitToRegImport at "load" belongs to, if the
    // import is a function of the engine or of a plugin and the instructions around it are the ones the
    // compilers write for its call. Any other call stays as compiled.
    void DecodeEngineCall(size_t load, const RuntimeScriptValue &function);

    // 1024 because we use 10 bits to hold instance number
    static const int32_t MaxLinkedScripts = 1024;
    static RuntimeScript *_linkedScripts[MaxLinkedScripts];

    // This script's name
    String _scriptname;
    int32_t _linkIndex = -1;
    // Script's global data (for global variables)
    std::vector<uint8_t> _globaldata;
    // Executed byte-code. Unlike ccScript's code array which is int32_t, the one
    // in RuntimeScript must be intptr_t to accomodate real pointers placed after
    // performing fixups. Some of its instructions are decoded ones (DecodedScriptCommand).
    std::vector<intptr_t> _code;
    std::vector<int32_t> _fixups;      // code array index to fixup (in ints)
    std::vector<uint8_t> _fixupTypes;  // FIXUP_* type per fixup index
    std::vector<int32_t> _fixupValues; // fixup values per fixup index
    std::vector<uint8_t> _codeFixups;  // fixup type per each code entry
    // The cells from the start of the code that are whole instructions of the compiled script, one after
    // another (CheckCode): all of it, unless the code is damaged
    size_t _checkedCodeSize = 0u;
    // Where in the code the compiled script's instructions start (CheckCode); an instruction with a fixup is
    // decoded only where one does
    std::vector<bool> _instructionStarts;
#if (DEBUG_CC_EXEC)
    // The compiled arguments of the instructions that DecodeStackOffsets decoded, by their position
    std::unordered_map<int32_t, int32_t> _compiledStackOffsets;
#endif
    // Resolved global variables
    std::unordered_map<int32_t, ScriptVariable> _globalvars;
    // Literal string data
    std::vector<char> _strings;
    // This script's import names
    std::vector<String> _imports;
    // Array of real import indexes used in script
    std::vector<uint32_t> _resolvedImports;
    // This script's export names
    std::vector<String> _exports;
    // Export addresses: high byte is type; low 24-bits are offset in bytecode
    std::vector<int32_t> _exportAddr;
    std::vector<ResolvedExport> _resolvedExports;
    ScriptSymbolsMap _exportLookup;
    // "Sections" allow the interpreter to find out which bit
    // of the code came from header files, and which from the main file
    std::vector<String> _sectionNames;
    // Section offsets (relative to bytecode)
    std::vector<int32_t> _sectionOffsets;

    // Extended information (optional)
    // RTTI, runtime type info: used for garbage collection, and debugging
    std::unique_ptr<RTTI> _rtti;
    // Script table of contents (for debugging purposes)
    std::unique_ptr<ScriptTOC> _toc;

    // RTTI tables
    static std::unique_ptr<JointRTTI> _jointRtti;
    // Helper data for quicker RTTI analyzis
    static std::unique_ptr<Engine::RTTIHelper> _rttiHelper;

    // Map local script's location id to global (program-wide)
    std::unordered_map<uint32_t, uint32_t> _locidLocal2Global;
    // Map local script's type id to global (program-wide)
    std::unordered_map<uint32_t, uint32_t> _typeidLocal2Global;
    // Global variables name-to-index lookup (in script's TOC)
    std::unordered_map<Common::String, uint32_t> _globalVarLookup;
};

typedef std::shared_ptr<RuntimeScript> PRuntimeScript;

} // namespace Engine
} // namespace AGS
