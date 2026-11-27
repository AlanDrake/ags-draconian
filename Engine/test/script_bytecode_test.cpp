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
// Hand-assembled bytecode for the script VM: the checks that protect the
// engine from broken or malicious scripts, which the compiler never emits.
// Loading (RuntimeScript::Create) refuses bad fixups, and marks an opcode beyond
// the instruction table and an instruction that the code ends in; running
// (ScriptExecutor) stops at those, at stack overflow and underflow, unknown
// instructions, a bad start address, an unbalanced stack, invalid object
// handles and bad call targets.
//
//=============================================================================
#include <memory>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "script/cc_common.h"
#include "script/cc_internal.h"
#include "script/runtimescript.h"
#include "script/script_runtime.h"
#include "script/scriptexecutor.h"
#include "script/systemimports.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

struct Fixup
{
    int32_t CodeIndex;
    uint8_t Type;
};

// A script with one exported function "f" (no declared arguments) starting at func_start
std::unique_ptr<ccScript> Assemble(const std::vector<int32_t> &code, const std::vector<Fixup> &fixups = {},
                                   const std::vector<uint8_t> &globaldata = {}, int32_t func_start = 0)
{
    auto script = std::make_unique<ccScript>();
    script->scriptname = "bytecode";
    script->code = code;
    for (const auto &fixup : fixups)
    {
        script->fixups.push_back(fixup.CodeIndex);
        script->fixuptypes.push_back(fixup.Type);
    }
    script->globaldata = globaldata;
    script->exports.push_back("f");
    script->export_addr.push_back((EXPORT_FUNCTION << 24) | func_start);
    script->sectionNames.push_back("bytecode");
    script->sectionOffsets.push_back(0);
    return script;
}

bool Contains(const String &text, const char *part)
{
    return std::string(text.GetCStr()).find(part) != std::string::npos;
}

} // namespace

// Fixture for running hand-assembled scripts. The engine globals it touches, all restored in TearDown:
// - scriptExecutor: the engine's executor, replaced by a fresh one for each test
// - the script error state (cc_get_error), cleared before and after each test
// - RuntimeScript's link slots: each created script takes one until it is destroyed
class ScriptBytecode : public ::testing::Test
{
protected:
    void SetUp() override
    {
        cc_clear_error();
        scriptExecutor = std::make_unique<ScriptExecutor>();
        scriptExecutor->SetExecTimeout(60000u, 0u, 0u);
    }

    void TearDown() override
    {
        _scripts.clear();
        scriptExecutor.reset();
        cc_clear_error();
    }

    const RuntimeScript *Create(const ccScript &compiled)
    {
        std::unique_ptr<RuntimeScript> script = RuntimeScript::Create(&compiled);
        if (!script)
            return nullptr;
        _scripts.push_back(std::move(script));
        return _scripts.back().get();
    }

    ScriptExecError Run(const std::vector<int32_t> &code, const std::vector<Fixup> &fixups = {},
                        const std::vector<uint8_t> &globaldata = {})
    {
        const RuntimeScript *script = Create(*Assemble(code, fixups, globaldata));
        if (!script)
        {
            ADD_FAILURE() << "RuntimeScript::Create: " << cc_get_error().ErrorString.GetCStr();
            return kScExecErr_Generic;
        }
        return scriptExecutor->Run(&_thread, script, "f", nullptr, 0);
    }

    // Runs code that must fail, and returns the error text
    String RunFails(const std::vector<int32_t> &code, const std::vector<Fixup> &fixups = {},
                    const std::vector<uint8_t> &globaldata = {})
    {
        EXPECT_EQ(kScExecErr_Generic, Run(code, fixups, globaldata));
        EXPECT_TRUE(cc_has_error());
        EXPECT_FALSE(scriptExecutor->IsRunning());
        return cc_get_error().ErrorString;
    }

    ScriptThread _thread{"Test"};
    std::vector<std::unique_ptr<RuntimeScript>> _scripts;
};

TEST_F(ScriptBytecode, ReturnsTheValueOfAx)
{
    ASSERT_EQ(kScExecErr_None, Run({SCMD_LITTOREG, SREG_AX, 42, SCMD_RET}));
    EXPECT_EQ(42, scriptExecutor->GetReturnValue());
}

TEST_F(ScriptBytecode, JumpsAndConditions)
{
    // ax = 3; bx = 0; loop: bx += 10; ax -= 1; if (ax != 0) goto loop; ax = bx
    const std::vector<int32_t> code = {
        SCMD_LITTOREG, SREG_AX, 3,       // 0
        SCMD_LITTOREG, SREG_BX, 0,       // 3
        SCMD_ADD,      SREG_BX, 10,      // 6: loop
        SCMD_SUB,      SREG_AX, 1,       // 9
        SCMD_JNZ,      -8,               // 12: back to 6 (pc after the op is 14)
        SCMD_REGTOREG, SREG_BX, SREG_AX, // 14
        SCMD_RET,                        // 17
    };
    ASSERT_EQ(kScExecErr_None, Run(code)) << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ(30, scriptExecutor->GetReturnValue());
}

TEST_F(ScriptBytecode, StackOverflowIsAnError)
{
    // push ax forever
    const String err = RunFails({SCMD_PUSHREG, SREG_AX, SCMD_JMP, -4});
    EXPECT_TRUE(Contains(err, "stack overflow")) << err.GetCStr();
}

TEST_F(ScriptBytecode, StackDataOverflowIsAnError)
{
    // a local variable larger than the whole stack
    const String err = RunFails({SCMD_ADD, SREG_SP, 8192, SCMD_RET});
    EXPECT_TRUE(Contains(err, "stack overflow, attempted to grow from 4 by 8192 bytes")) << err.GetCStr();
}

TEST_F(ScriptBytecode, StackUnderflowIsAnError)
{
    // pop the return address, then return
    const String err = RunFails({SCMD_POPREG, SREG_BX, SCMD_RET});
    EXPECT_TRUE(Contains(err, "stack underflow")) << err.GetCStr();
}

TEST_F(ScriptBytecode, UnbalancedStackIsAnError)
{
    // push a zero, which the return takes for the return address: the real one is left on the stack
    const String err = RunFails({SCMD_LITTOREG, SREG_AX, 0, SCMD_PUSHREG, SREG_AX, SCMD_RET});
    EXPECT_TRUE(Contains(err, "stack is not unwinded after function call, 4 bytes remain")) << err.GetCStr();
}

TEST_F(ScriptBytecode, OpcodeZeroIsAnError)
{
    const String err = RunFails({SCMD_LITTOREG, SREG_AX, 1, 0, SCMD_RET});
    EXPECT_TRUE(Contains(err, "instruction 0 is not implemented")) << err.GetCStr();
}

TEST_F(ScriptBytecode, OpcodeBeyondTheTableIsAnError)
{
    // the first code that is no instruction of a compiled script: a loaded script's own instructions start there
    const String err = RunFails({CC_NUM_SCCMDS, 0, 0, 0, SCMD_RET});
    EXPECT_TRUE(Contains(err, "invalid instruction found in code stream")) << err.GetCStr();
    const String err_far = RunFails({100000, 0, 0, 0, SCMD_RET});
    EXPECT_TRUE(Contains(err_far, "invalid instruction found in code stream")) << err_far.GetCStr();
}

TEST_F(ScriptBytecode, CodeEndingInsideAnInstructionIsAnError)
{
    const String err = RunFails({SCMD_LITTOREG, SREG_AX});
    EXPECT_TRUE(Contains(err, "the code ends inside an instruction")) << err.GetCStr();
}

TEST_F(ScriptBytecode, StartBeyondTheCodeIsAnError)
{
    const RuntimeScript *script = Create(*Assemble({SCMD_RET}, {}, {}, 5));
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(kScExecErr_Generic, scriptExecutor->Run(&_thread, script, "f", nullptr, 0));
    EXPECT_TRUE(Contains(cc_get_error().ErrorString, "specified code offset is not valid"))
        << cc_get_error().ErrorString.GetCStr();
}

TEST_F(ScriptBytecode, ZeroMemoryAwayFromTheStackTailIsAnError)
{
    // MAR holds a plain number, not the stack tail
    const String err = RunFails({SCMD_LITTOREG, SREG_MAR, 0, SCMD_ZEROMEMORY, 4, SCMD_RET});
    EXPECT_TRUE(Contains(err, "stack tail address expected on SCMD_ZEROMEMORY")) << err.GetCStr();
}

TEST_F(ScriptBytecode, InvalidObjectHandleIsAnError)
{
    // a global variable holds a handle that no managed object has
    const std::vector<uint8_t> globals = {0x39, 0x30, 0, 0}; // 12345
    const String err =
        RunFails({SCMD_LITTOREG, SREG_MAR, 0, SCMD_MEMREADPTR, SREG_AX, SCMD_RET}, {{2, FIXUP_GLOBALDATA}}, globals);
    EXPECT_TRUE(Contains(err, "invalid handle 12345")) << err.GetCStr();
}

TEST_F(ScriptBytecode, CallingANumberIsAnError)
{
    const String err = RunFails({SCMD_LITTOREG, SREG_BX, 5, SCMD_CALLEXT, SREG_BX, SCMD_RET});
    EXPECT_TRUE(Contains(err, "invalid pointer type for function call")) << err.GetCStr();
}

TEST_F(ScriptBytecode, ExternalCallStackUnderflowIsAnError)
{
    const String err = RunFails({SCMD_SUBREALSTACK, 1, SCMD_RET});
    EXPECT_TRUE(Contains(err, "function callstack underflow")) << err.GetCStr();
}

TEST_F(ScriptBytecode, FixupOutsideTheCodeIsRefused)
{
    const auto compiled = Assemble({SCMD_LITTOREG, SREG_AX, 0, SCMD_RET}, {{100, FIXUP_GLOBALDATA}}, {0, 0, 0, 0});
    EXPECT_EQ(nullptr, Create(*compiled));
    EXPECT_TRUE(Contains(cc_get_error().ErrorString, "bad fixup at 0 (fixup type 1, bytecode pos 100"))
        << cc_get_error().ErrorString.GetCStr();
}

TEST_F(ScriptBytecode, FixupBeforeTheCodeIsRefused)
{
    const auto compiled = Assemble({SCMD_LITTOREG, SREG_AX, 0, SCMD_RET}, {{-1, FIXUP_GLOBALDATA}}, {0, 0, 0, 0});
    EXPECT_EQ(nullptr, Create(*compiled));
    EXPECT_TRUE(Contains(cc_get_error().ErrorString, "bad fixup at 0 (fixup type 1, bytecode pos -1"))
        << cc_get_error().ErrorString.GetCStr();
}

TEST_F(ScriptBytecode, UnknownFixupTypeIsRefused)
{
    const auto compiled = Assemble({SCMD_LITTOREG, SREG_AX, 0, SCMD_RET}, {{2, 42}});
    EXPECT_EQ(nullptr, Create(*compiled));
    EXPECT_TRUE(Contains(cc_get_error().ErrorString, "unknown fixup type: 42")) << cc_get_error().ErrorString.GetCStr();
}

TEST_F(ScriptBytecode, StringFixupPointsIntoTheStrings)
{
    // ax = "abc" (a literal); compare the first byte
    auto compiled = Assemble({SCMD_LITTOREG, SREG_MAR, 1, SCMD_MEMREADB, SREG_AX, SCMD_RET}, {{2, FIXUP_STRING}});
    compiled->strings = {'x', 'a', 'b', 'c', 0};
    const RuntimeScript *script = Create(*compiled);
    ASSERT_NE(nullptr, script);
    ASSERT_EQ(kScExecErr_None, scriptExecutor->Run(&_thread, script, "f", nullptr, 0))
        << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ('a', scriptExecutor->GetReturnValue());
}

TEST_F(ScriptBytecode, DestroyedScriptFreesItsLinkSlot)
{
    // no script outlives a test, so every link slot is free, the first one too
    ASSERT_EQ(nullptr, RuntimeScript::GetLinkedScript(0));
    const auto compiled = Assemble({SCMD_RET});
    std::unique_ptr<RuntimeScript> first = RuntimeScript::Create(compiled.get());
    ASSERT_TRUE(first);
    const int slot = first->GetLinkIndex();
    EXPECT_EQ(0, slot);
    EXPECT_EQ(first.get(), RuntimeScript::GetLinkedScript(slot));
    first.reset();
    EXPECT_EQ(nullptr, RuntimeScript::GetLinkedScript(slot));
    // the next script takes the lowest free slot, which is the same one
    std::unique_ptr<RuntimeScript> second = RuntimeScript::Create(compiled.get());
    ASSERT_TRUE(second);
    EXPECT_EQ(slot, second->GetLinkIndex());
}

TEST_F(ScriptBytecode, EveryLinkSlotIsAddressable)
{
    // the instance id in a CALLAS instruction has 10 bits, so 1024 scripts can be linked at once
    const auto compiled = Assemble({SCMD_RET});
    std::vector<std::unique_ptr<RuntimeScript>> scripts;
    for (int i = 0; i < 300; ++i)
    {
        scripts.push_back(RuntimeScript::Create(compiled.get()));
        ASSERT_TRUE(scripts.back());
        ASSERT_EQ(scripts.back().get(), RuntimeScript::GetLinkedScript(scripts.back()->GetLinkIndex())) << i;
    }
    EXPECT_EQ(299, scripts.back()->GetLinkIndex());
}

// Where a local variable lies on the stack is decoded when the script is loaded: SCMD_LOADSPOFFS becomes
// kScmd_LoadSpEntry, and kScmd_LocalRead when SCMD_MEMREAD follows it. The second instruction of such a pair
// keeps its cells, so a jump to it runs it alone, with whatever MAR holds.
TEST_F(ScriptBytecode, JumpIntoADecodedPairRunsItsSecondInstruction)
{
    for (const int32_t falls_through : {0, 1})
    {
        const std::vector<int32_t> code = {
            SCMD_THISBASE,   0,                      // 0
            SCMD_LITTOREG,   SREG_AX, 7,             // 2
            SCMD_PUSHREG,    SREG_AX,                // 5: the first local variable = 7
            SCMD_LITTOREG,   SREG_AX, 9,             // 7
            SCMD_PUSHREG,    SREG_AX,                // 10: the second = 9
            SCMD_LOADSPOFFS, 8,                      // 12: MAR = the first
            SCMD_LITTOREG,   SREG_AX, falls_through, // 14
            SCMD_JZ,         2,                      // 17: to 21 when ax is 0
            SCMD_LOADSPOFFS, 4,                      // 19: MAR = the second
            SCMD_MEMREAD,    SREG_AX,                // 21
            SCMD_SUB,        SREG_SP, 8,             // 23
            SCMD_RET,                                // 26
        };
        const RuntimeScript *script = Create(*Assemble(code));
        ASSERT_NE(nullptr, script);
        EXPECT_EQ(kScmd_LoadSpEntry, script->GetCode()[12]);
        EXPECT_EQ(kScmd_LocalRead, script->GetCode()[19]);
        EXPECT_EQ(SCMD_MEMREAD, script->GetCode()[21]);
        ASSERT_EQ(kScExecErr_None, scriptExecutor->Run(&_thread, script, "f", nullptr, 0))
            << cc_get_error().ErrorString.GetCStr();
        EXPECT_EQ(falls_through ? 9 : 7, scriptExecutor->GetReturnValue());
    }
}

// A function whose stack cannot be followed when it is loaded (here the stack pointer is copied to a register)
// keeps its instructions, which walk the stack when they run
TEST_F(ScriptBytecode, FunctionWithAStackNotFollowedKeepsItsInstructions)
{
    const std::vector<int32_t> code = {
        SCMD_THISBASE,   0,                // 0
        SCMD_LITTOREG,   SREG_AX, 5,       // 2
        SCMD_PUSHREG,    SREG_AX,          // 5: a local variable = 5
        SCMD_REGTOREG,   SREG_SP, SREG_BX, // 7
        SCMD_LOADSPOFFS, 4,                // 10
        SCMD_MEMREAD,    SREG_AX,          // 12
        SCMD_SUB,        SREG_SP, 4,       // 14
        SCMD_RET,                          // 17
    };
    const RuntimeScript *script = Create(*Assemble(code));
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(SCMD_LOADSPOFFS, script->GetCode()[10]);
    ASSERT_EQ(kScExecErr_None, scriptExecutor->Run(&_thread, script, "f", nullptr, 0))
        << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ(5, scriptExecutor->GetReturnValue());
}

// A function that reads a parameter nobody passed: the entry would lie before the stack of this run
TEST_F(ScriptBytecode, DecodedOffsetBeforeTheStackIsAnError)
{
    // offset 8: over the return address, to the first parameter
    const String err = RunFails({SCMD_THISBASE, 0, SCMD_LOADSPOFFS, 8, SCMD_MEMREAD, SREG_AX, SCMD_RET});
    EXPECT_TRUE(Contains(err, "accessing address before stack's head")) << err.GetCStr();
}

namespace
{

// The imports of the hand-assembled calls: a function of the engine without an object and one with
int BytecodeImportCalls = 0;

RuntimeScriptValue BytecodeTwice(const RuntimeScriptValue *params, int32_t param_count)
{
    ++BytecodeImportCalls;
    return RuntimeScriptValue().SetInt32(param_count > 0 ? params[0].IValue * 2 : -1);
}

RuntimeScriptValue BytecodeRead(void *self, const RuntimeScriptValue *, int32_t)
{
    ++BytecodeImportCalls;
    return RuntimeScriptValue().SetInt32(*static_cast<const int32_t *>(self));
}

// Their indexes in a script's list of imports (ScriptBytecodeCalls::Link)
constexpr int32_t kImportTwice = 0;
constexpr int32_t kImportRead = 1;

} // namespace

// Fixture for hand-assembled calls of imports: the two functions above are in the import table (simp) for the
// length of a test, and a script is linked with them.
class ScriptBytecodeCalls : public ScriptBytecode
{
protected:
    void SetUp() override
    {
        ScriptBytecode::SetUp();
        BytecodeImportCalls = 0;
        ccAddExternalStaticFunction("BytecodeTwice^1", BytecodeTwice);
        ccAddExternalObjectFunction("BytecodeData::Read^0", BytecodeRead);
    }

    void TearDown() override
    {
        ccRemoveExternalSymbol("BytecodeTwice^1");
        ccRemoveExternalSymbol("BytecodeData::Read^0");
        ScriptBytecode::TearDown();
    }

    // The code as a linked script, whose imports are kImportTwice and kImportRead and whose global data is one
    // int of the value 31
    const RuntimeScript *Link(const std::vector<int32_t> &code, const std::vector<Fixup> &fixups)
    {
        const auto compiled = Assemble(code, fixups, {31, 0, 0, 0});
        compiled->imports = {"BytecodeTwice^1", "BytecodeData::Read^0"};
        std::unique_ptr<RuntimeScript> script = RuntimeScript::Create(compiled.get());
        if (!script || !script->ResolveImports(simp))
        {
            ADD_FAILURE() << "the script was not linked: " << cc_get_error().ErrorString.GetCStr();
            return nullptr;
        }
        _scripts.push_back(std::move(script));
        return _scripts.back().get();
    }

    ScriptExecError RunLinked(const RuntimeScript *script)
    {
        return scriptExecutor->Run(&_thread, script, "f", nullptr, 0);
    }
};

// The call of an engine function is one instruction once the script is linked; the instructions it stands for
// keep their cells, so a jump to the second of them runs the rest of the call as compiled.
TEST_F(ScriptBytecodeCalls, JumpIntoADecodedCallRunsItsInstructions)
{
    for (const int32_t falls_through : {0, 1})
    {
        const std::vector<int32_t> code = {
            SCMD_LITTOREG,     SREG_AX, 21,            // 0
            SCMD_PUSHREAL,     SREG_AX,                // 3: the argument
            SCMD_LITTOREG,     SREG_AX, falls_through, // 5
            SCMD_JZ,           2,                      // 8: to 12 when ax is 0
            SCMD_NUMFUNCARGS,  1,                      // 10
            SCMD_LITTOREG,     SREG_AX, kImportTwice,  // 12
            SCMD_CALLEXT,      SREG_AX,                // 15
            SCMD_SUBREALSTACK, 1,                      // 17
            SCMD_RET,                                  // 19
        };
        const RuntimeScript *script = Link(code, {{14, FIXUP_IMPORT}});
        ASSERT_NE(nullptr, script);
        EXPECT_EQ(CallInstruction(kScmd_CallStatic, 1), script->GetCode()[10]);
        EXPECT_EQ(reinterpret_cast<intptr_t>(&BytecodeTwice), script->GetCode()[11]);
        EXPECT_EQ(kScmd_LitToRegImport, script->GetCode()[12]);
        EXPECT_EQ(SCMD_CALLEXT, script->GetCode()[15]);
        EXPECT_EQ(SCMD_SUBREALSTACK, script->GetCode()[17]);
        BytecodeImportCalls = 0;
        ASSERT_EQ(kScExecErr_None, RunLinked(script)) << cc_get_error().ErrorString.GetCStr();
        EXPECT_EQ(42, scriptExecutor->GetReturnValue());
        EXPECT_EQ(1, BytecodeImportCalls);
    }
}

// A call that is not written as the compilers write it keeps its instructions, and runs as before
TEST_F(ScriptBytecodeCalls, CallUnlikeTheCompilersStaysCompiled)
{
    // the function's address in another register than ax
    const std::vector<int32_t> other_register = {
        SCMD_LITTOREG,     SREG_AX, 21,           // 0
        SCMD_PUSHREAL,     SREG_AX,               // 3
        SCMD_NUMFUNCARGS,  1,                     // 5
        SCMD_LITTOREG,     SREG_BX, kImportTwice, // 7
        SCMD_CALLEXT,      SREG_BX,               // 10
        SCMD_SUBREALSTACK, 1,                     // 12
        SCMD_RET,                                 // 14
    };
    // more arguments taken off than the call has
    const std::vector<int32_t> other_drop = {
        SCMD_LITTOREG,     SREG_AX, 5,            // 0
        SCMD_PUSHREAL,     SREG_AX,               // 3
        SCMD_LITTOREG,     SREG_AX, 21,           // 5
        SCMD_PUSHREAL,     SREG_AX,               // 8
        SCMD_NUMFUNCARGS,  1,                     // 10
        SCMD_LITTOREG,     SREG_AX, kImportTwice, // 12
        SCMD_CALLEXT,      SREG_AX,               // 15
        SCMD_SUBREALSTACK, 2,                     // 17
        SCMD_RET,                                 // 19
    };
    // the argument left where it is
    const std::vector<int32_t> no_drop = {
        SCMD_LITTOREG,    SREG_AX, 21,           // 0
        SCMD_PUSHREAL,    SREG_AX,               // 3
        SCMD_NUMFUNCARGS, 1,                     // 5
        SCMD_LITTOREG,    SREG_AX, kImportTwice, // 7
        SCMD_CALLEXT,     SREG_AX,               // 10
        SCMD_RET,                                // 12
    };
    const struct
    {
        const std::vector<int32_t> &Code;
        int32_t CountAt;
    } cases[] = {{other_register, 5}, {other_drop, 10}, {no_drop, 5}};
    for (const auto &c : cases)
    {
        const RuntimeScript *script = Link(c.Code, {{c.CountAt + 4, FIXUP_IMPORT}});
        ASSERT_NE(nullptr, script);
        EXPECT_EQ(SCMD_NUMFUNCARGS, script->GetCode()[c.CountAt]);
        EXPECT_EQ(1, script->GetCode()[c.CountAt + 1]);
        ASSERT_EQ(kScExecErr_None, RunLinked(script)) << cc_get_error().ErrorString.GetCStr();
        EXPECT_EQ(42, scriptExecutor->GetReturnValue());
    }
    EXPECT_EQ(3, BytecodeImportCalls);
}

// A method is called with the object that SCMD_CALLOBJ gave; the two are one instruction where they stand
// together. A function without an object refuses one, and a method refuses to run without: the errors of the
// compiled instructions.
TEST_F(ScriptBytecodeCalls, DecodedCallChecksItsObject)
{
    const std::vector<int32_t> method = {
        SCMD_LITTOREG,    SREG_MAR, 0,           // 0: the global variable
        SCMD_CALLOBJ,     SREG_MAR,              // 3
        SCMD_NUMFUNCARGS, 0,                     // 5
        SCMD_LITTOREG,    SREG_AX,  kImportRead, // 7
        SCMD_CALLEXT,     SREG_AX,               // 10
        SCMD_RET,                                // 12
    };
    const RuntimeScript *script = Link(method, {{2, FIXUP_GLOBALDATA}, {9, FIXUP_IMPORT}});
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(CallInstruction(kScmd_CallObjMethod, 0), script->GetCode()[3]);
    EXPECT_EQ(CallInstruction(kScmd_CallMethod, 0), script->GetCode()[5]);
    ASSERT_EQ(kScExecErr_None, RunLinked(script)) << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ(31, scriptExecutor->GetReturnValue());

    // the same call of a function that takes no object
    std::vector<int32_t> static_with_object = method;
    static_with_object[9] = kImportTwice;
    script = Link(static_with_object, {{2, FIXUP_GLOBALDATA}, {9, FIXUP_IMPORT}});
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(SCMD_CALLOBJ, script->GetCode()[3]);
    EXPECT_EQ(CallInstruction(kScmd_CallStatic, 0), script->GetCode()[5]);
    EXPECT_EQ(kScExecErr_Generic, RunLinked(script));
    EXPECT_TRUE(Contains(cc_get_error().ErrorString, "invalid pointer type for object function call"))
        << cc_get_error().ErrorString.GetCStr();
    cc_clear_error();

    // the method without the instruction that gives its object
    const std::vector<int32_t> method_alone = {
        SCMD_NUMFUNCARGS, 0,                    // 0
        SCMD_LITTOREG,    SREG_AX, kImportRead, // 2
        SCMD_CALLEXT,     SREG_AX,              // 5
        SCMD_RET,                               // 7
    };
    script = Link(method_alone, {{4, FIXUP_IMPORT}});
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(CallInstruction(kScmd_CallMethod, 0), script->GetCode()[0]);
    EXPECT_EQ(kScExecErr_Generic, RunLinked(script));
    EXPECT_TRUE(Contains(cc_get_error().ErrorString, "unexpected object function pointer"))
        << cc_get_error().ErrorString.GetCStr();
    EXPECT_EQ(1, BytecodeImportCalls);
}
