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
// The script VM (ScriptExecutor) running scripts compiled in memory by the
// script compiler (Compiler/script): results, calls between functions and
// scripts, calls into the engine, and the run-time errors a game script can
// cause (division by zero, array bounds, null pointers, runaway recursion and
// loops); a script's global data set back to its compiled values.
//
//=============================================================================
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "gtest/gtest.h"
#include "script/cc_common.h"
#include "script/cc_reflect.h"
#include "script/cs_compiler.h"
#include "script/dynobj/managed_object_pool.h"
#include "script/runtimescript.h"
#include "script/script_runtime.h"
#include "script/scriptexecutor.h"
#include "script/systemimports.h"

using namespace AGS::Common;
using namespace AGS::Engine;

namespace
{

// The options the game build uses (Compiler/compiler.cpp), minus the debug-only script TOC
const uint64_t kCompileOptions = SCOPT_EXPORTALL | SCOPT_LINENUMBERS | SCOPT_UTF8 | SCOPT_RTTI | SCOPT_RTTIOPS;

// Engine functions that the test scripts import
int ImportCalls = 0;

RuntimeScriptValue TestTwice(const RuntimeScriptValue *params, int32_t param_count)
{
    ++ImportCalls;
    return RuntimeScriptValue().SetInt32(param_count > 0 ? params[0].IValue * 2 : 0);
}

RuntimeScriptValue TestAbort(const RuntimeScriptValue *, int32_t)
{
    ++ImportCalls;
    scriptExecutor->Abort();
    return RuntimeScriptValue().SetInt32(0);
}

// What the engine does on every game update (for example in Wait)
RuntimeScriptValue TestUpdate(const RuntimeScriptValue *, int32_t)
{
    ++ImportCalls;
    ccNotifyScriptStillAlive();
    return RuntimeScriptValue().SetInt32(0);
}

// Runs another script function on a second thread while the first one waits, like
// repeatedly_execute_always during a blocking call
const RuntimeScript *NestedScript = nullptr;
ScriptThread *NestedThread = nullptr;

RuntimeScriptValue TestRunNested(const RuntimeScriptValue *params, int32_t param_count)
{
    ++ImportCalls;
    const ScriptExecError err = scriptExecutor->Run(NestedThread, NestedScript, "Nested", params, param_count);
    return RuntimeScriptValue().SetInt32(err == kScExecErr_None ? scriptExecutor->GetReturnValue() : -1000);
}

// Records the pool handle of a managed object passed by the script
std::vector<int> KeptHandles;

RuntimeScriptValue TestKeepHandle(const RuntimeScriptValue *params, int32_t param_count)
{
    ++ImportCalls;
    if (param_count > 0)
        KeptHandles.push_back(pool.AddressToHandle(params[0].Ptr));
    return RuntimeScriptValue().SetInt32(0);
}

const char *const kTestImports[] = {"TestTwice^1", "TestAbort^0", "TestUpdate^0", "TestRunNested^1",
                                    "TestKeepHandle^1"};

} // namespace

// Fixture for the script VM. The engine globals it touches, all restored in TearDown:
// - scriptExecutor: the engine's executor; error call stacks are taken from it (cc_get_callstack)
// - simp: the test imports above and the exports of the loaded scripts are registered, then removed
// - ccCompOptions: SCOPT_AUTOIMPORT is on while scripts are linked, as at game start
// - the script error state (cc_get_error), cleared before and after each test
// - pool: the managed objects that scripts create; scripts release them, garbage collection runs
//   when the pool decides (after 1024 new objects, at the end of a run); what is left is removed in TearDown
// - RuntimeScript's link slots: each loaded script takes one until the test ends
// Not restored: RuntimeScript's joint RTTI (no reset exists; types only accumulate).
class ScriptVM : public ::testing::Test
{
protected:
    void SetUp() override
    {
        cc_clear_error();
        ImportCalls = 0;
        scriptExecutor = std::make_unique<ScriptExecutor>();
        // no system polling during long loops; "hung script" after 10000 loops without an update
        scriptExecutor->SetExecTimeout(60000u, 0u, 10000u);
        ccAddExternalStaticFunction("TestTwice^1", TestTwice);
        ccAddExternalStaticFunction("TestAbort^0", TestAbort);
        ccAddExternalStaticFunction("TestUpdate^0", TestUpdate);
        ccAddExternalStaticFunction("TestRunNested^1", TestRunNested);
        ccAddExternalStaticFunction("TestKeepHandle^1", TestKeepHandle);
        KeptHandles.clear();
        NestedThread = &_nestedThread;
    }

    void TearDown() override
    {
        for (auto &script : _scripts)
            script->UnRegisterExports(simp);
        _scripts.clear();
        _compiled.clear();
        for (const char *name : kTestImports)
            ccRemoveExternalSymbol(name);
        NestedScript = nullptr;
        NestedThread = nullptr;
        scriptExecutor.reset();
        // what the scripts left alive (a run that ends with an error, a test that keeps its objects)
        pool.Reset();
        cc_clear_error();
    }

    // Compiles a script and links it with the test imports and the previously loaded scripts.
    // Each script gets a section name of its own, as the game build's preprocessor gives one to
    // every script: the joint RTTI, which outlives the tests, tells types apart by section and name.
    const RuntimeScript *Load(const std::string &source, const std::string &name = "test")
    {
        static int loaded_count = 0;
        const std::string section = name + std::to_string(++loaded_count);
        AGS::MessageHandler mh;
        std::unique_ptr<ccScript> compiled(
            ccCompileText("\"__NEWSCRIPTSTART_" + section + "\"\n" + source, section, kCompileOptions, mh));
        if (!compiled)
        {
            ADD_FAILURE() << "compile error: " << mh.GetError().Message;
            return nullptr;
        }
        std::unique_ptr<RuntimeScript> script = RuntimeScript::Create(compiled.get());
        if (!script)
        {
            ADD_FAILURE() << "RuntimeScript::Create: " << cc_get_error().ErrorString.GetCStr();
            return nullptr;
        }
        const int was_autoimport = ccGetOption(SCOPT_AUTOIMPORT);
        ccSetOption(SCOPT_AUTOIMPORT, 1);
        script->RegisterExports(simp);
        ccSetOption(SCOPT_AUTOIMPORT, was_autoimport);
        if (!script->ResolveImports(simp))
        {
            ADD_FAILURE() << "ResolveImports: " << cc_get_error().ErrorString.GetCStr();
            script->UnRegisterExports(simp);
            return nullptr;
        }
        _scripts.push_back(std::move(script));
        _compiled.push_back(std::move(compiled));
        return _scripts.back().get();
    }

    // The compiled script that a loaded one was created from
    const ccScript &CompiledOf(const RuntimeScript *script) const
    {
        for (size_t i = 0; i < _scripts.size(); ++i)
        {
            if (_scripts[i].get() == script)
                return *_compiled[i];
        }
        throw std::logic_error("not a loaded script");
    }

    ScriptExecError Run(const RuntimeScript *script, const char *func, const std::vector<int> &args = {})
    {
        std::vector<RuntimeScriptValue> params;
        for (int arg : args)
            params.push_back(RuntimeScriptValue().SetInt32(arg));
        return scriptExecutor->Run(&_thread, script, func, params.data(), params.size());
    }

    // Runs a function that must succeed, and returns its result
    int Call(const RuntimeScript *script, const char *func, const std::vector<int> &args = {})
    {
        const ScriptExecError err = Run(script, func, args);
        EXPECT_EQ(kScExecErr_None, err) << func << ": " << cc_get_error().ErrorString.GetCStr();
        return scriptExecutor->GetReturnValue();
    }

    // Runs a function that must fail with a script error, and returns the error text
    std::string CallFails(const RuntimeScript *script, const char *func, const std::vector<int> &args = {})
    {
        const ScriptExecError err = Run(script, func, args);
        EXPECT_EQ(kScExecErr_Generic, err) << func;
        EXPECT_TRUE(cc_has_error()) << func;
        return cc_get_error().ErrorString.GetCStr();
    }

    ScriptThread _thread{"Test"};
    ScriptThread _nestedThread{"Nested"};
    std::vector<std::unique_ptr<RuntimeScript>> _scripts;
    // The compiled scripts, by the index of the loaded ones (_scripts)
    std::vector<std::unique_ptr<ccScript>> _compiled;
};

TEST_F(ScriptVM, RunsFunctionWithArguments)
{
    const auto *script = Load("int Add(int a, int b) { return a + b; }");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(5, Call(script, "Add", {2, 3}));
    EXPECT_EQ(-7, Call(script, "Add", {-10, 3}));
    // more arguments than declared are allowed: the first ones are used
    EXPECT_EQ(3, Call(script, "Add", {1, 2, 100}));
}

TEST_F(ScriptVM, IntegerArithmeticAndBitOperations)
{
    const auto *script = Load(R"(
int Arith(int a, int b)
{
    return (a * b) - (a / b) + (a % b);
}
int Bits(int a, int b)
{
    return ((a & b) | (a ^ b)) + (a << 2) + (a >> 1);
}
int Logic(int a, int b)
{
    int r = 0;
    if (a > b && b >= 0) r += 1;
    if (a < b || b == 0) r += 10;
    if (!(a != b)) r += 100;
    if (a <= b) r += 1000;
    return r;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(17 * 5 - 17 / 5 + 17 % 5, Call(script, "Arith", {17, 5}));
    EXPECT_EQ(-17 * 5 - (-17 / 5) + (-17 % 5), Call(script, "Arith", {-17, 5}));
    EXPECT_EQ(((12 & 10) | (12 ^ 10)) + (12 << 2) + (12 >> 1), Call(script, "Bits", {12, 10}));
    EXPECT_EQ(1, Call(script, "Logic", {5, 3}));
    EXPECT_EQ(11, Call(script, "Logic", {5, 0}));
    EXPECT_EQ(1100, Call(script, "Logic", {4, 4}));
    EXPECT_EQ(1010, Call(script, "Logic", {-1, 2}));
}

TEST_F(ScriptVM, IntegerOverflowWraps)
{
    const auto *script = Load("int Mul(int a, int b) { return a * b; } int Inc(int a) { return a + 1; }");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(INT32_MIN, Call(script, "Inc", {INT32_MAX}));
    EXPECT_EQ(static_cast<int>(0x10000u * 0x8000u), Call(script, "Mul", {0x10000, 0x8000}));
}

TEST_F(ScriptVM, FloatArithmetic)
{
    const auto *script = Load(R"(
int FloatChecks()
{
    float a = 1.5;
    float b = a * 4.0;
    int r = 0;
    if (b == 6.0) r += 1;
    if (b / 4.0 == a) r += 10;
    if (a - 2.0 < 0.0) r += 100;
    if (b >= 6.0 && b <= 6.0) r += 1000;
    return r;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(1111, Call(script, "FloatChecks"));
}

TEST_F(ScriptVM, LoopsAndLocalArrays)
{
    const auto *script = Load(R"(
int SumTo(int n)
{
    int s = 0;
    for (int i = 1; i <= n; i++)
        s += i;
    return s;
}
int WhileDown(int n)
{
    int steps = 0;
    while (n > 1)
    {
        if (n % 2 == 0) n = n / 2; else n = 3 * n + 1;
        steps++;
    }
    return steps;
}
int LocalArray()
{
    int a[10];
    for (int i = 0; i < 10; i++)
        a[i] = i * i;
    int s = 0;
    for (int i = 0; i < 10; i++)
        s += a[i];
    return s;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(5050, Call(script, "SumTo", {100}));
    EXPECT_EQ(0, Call(script, "SumTo", {0}));
    EXPECT_EQ(111, Call(script, "WhileDown", {27}));
    EXPECT_EQ(285, Call(script, "LocalArray"));
}

// A parameter of type short or char is a whole stack cell, which the caller pushed and takes off after the call.
// Assigning to it wrote a value of two bytes or one and made the entry that small: the parameters after it were
// read from the wrong entries, and the caller took one entry too many off its stack.
TEST_F(ScriptVM, AssigningToANarrowParameterKeepsTheStack)
{
    const auto *script = Load(R"(
int Narrow(int a, short b, char c, int d)
{
    b = b + 1;
    c = c + 1;
    return a * 1000 + b * 100 + c * 10 + d;
}
int Caller(int n)
{
    int keep = 7;
    int result = Narrow(1, 2, 3, n);
    return result * 10 + keep;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(1344, Call(script, "Narrow", {1, 2, 3, 4}));
    EXPECT_EQ(13447, Call(script, "Caller", {4}));
}

TEST_F(ScriptVM, RecursiveCalls)
{
    const auto *script = Load(R"(
int Fib(int n)
{
    if (n < 2)
        return n;
    return Fib(n - 1) + Fib(n - 2);
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(610, Call(script, "Fib", {15}));
}

TEST_F(ScriptVM, GlobalVariablesKeepTheirValuesBetweenRuns)
{
    const auto *script = Load(R"(
int counter;
int table[3];
void Bump(int by)
{
    counter += by;
    table[by % 3] += 1;
}
int GetCounter() { return counter; }
int GetTable(int i) { return table[i]; }
)");
    ASSERT_NE(nullptr, script);
    Call(script, "Bump", {4});
    Call(script, "Bump", {5});
    Call(script, "Bump", {7});
    EXPECT_EQ(16, Call(script, "GetCounter"));
    EXPECT_EQ(0, Call(script, "GetTable", {0}));
    EXPECT_EQ(2, Call(script, "GetTable", {1}));
    EXPECT_EQ(1, Call(script, "GetTable", {2}));
    // the global data is the script's own memory, little-endian
    const auto &data = script->GetGlobalData();
    ASSERT_GE(data.size(), 4u);
    EXPECT_EQ(16, data[0] | (data[1] << 8) | (data[2] << 16) | (data[3] << 24));
}

// ResetGlobalData gives the global variables the values that the compiled script starts with, in the memory they had:
// the code reads them there; CopyGlobalData writes other values the same way
TEST_F(ScriptVM, GlobalDataResetsToTheCompiledValues)
{
    const auto *script = Load(R"(
int counter = 7;
int table[2];
void Bump(int by)
{
    counter += by;
    table[1] = by;
}
int GetCounter() { return counter; }
int GetTable(int i) { return table[i]; }
)");
    ASSERT_NE(nullptr, script);
    RuntimeScript *instance = _scripts.back().get();
    const uint8_t *memory = script->GetGlobalData().data();
    Call(script, "Bump", {5});
    ASSERT_EQ(12, Call(script, "GetCounter"));

    instance->ResetGlobalData(CompiledOf(script));
    EXPECT_EQ(memory, script->GetGlobalData().data());
    EXPECT_EQ(CompiledOf(script).globaldata, script->GetGlobalData());
    EXPECT_EQ(7, Call(script, "GetCounter"));
    EXPECT_EQ(0, Call(script, "GetTable", {1}));

    std::vector<uint8_t> other = script->GetGlobalData();
    other[0] = 42; // counter, little-endian
    instance->CopyGlobalData(other);
    EXPECT_EQ(42, Call(script, "GetCounter"));
}

TEST_F(ScriptVM, DynamicArraysAndManagedStructs)
{
    const auto *script = Load(R"(
managed struct Node
{
    int Value;
    Node *Next;
};
int Squares(int n)
{
    int a[] = new int[n];
    for (int i = 0; i < n; i++)
        a[i] = i * i;
    return a[n - 1] + a[1];
}
int ListSum(int n)
{
    Node *head;
    for (int i = 1; i <= n; i++)
    {
        Node *node = new Node;
        node.Value = i;
        node.Next = head;
        head = node;
    }
    int s = 0;
    for (Node *it = head; it != null; it = it.Next)
        s += it.Value;
    return s;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(81 + 1, Call(script, "Squares", {10}));
    EXPECT_EQ(55, Call(script, "ListSum", {10}));
}

TEST_F(ScriptVM, CallsEngineFunctions)
{
    const auto *script = Load(R"(
import int TestTwice(int x);
int TwicePlusOne(int v)
{
    return TestTwice(v) + 1;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(43, Call(script, "TwicePlusOne", {21}));
    EXPECT_EQ(1, ImportCalls);
}

TEST_F(ScriptVM, CallsFunctionsOfAnotherScript)
{
    const auto *lib = Load("int Triple(int x) { return x * 3; }", "lib");
    ASSERT_NE(nullptr, lib);
    const auto *user = Load(R"(
import int Triple(int x);
int UseTriple(int v)
{
    return Triple(v) + Triple(1);
}
)",
                            "user");
    ASSERT_NE(nullptr, user);
    EXPECT_EQ(33, Call(user, "UseTriple", {10}));
}

// Joining adds new locations, which grows the joint string table, and then looks the next ones
// up among the existing locations: their names must not be read through pointers into the
// table's old buffer (a sanitizer reports it as a use after free)
TEST(JointRTTI, FindsExistingLocationAfterTheStringTableGrew)
{
    AGS::JointRTTI joint;
    std::unordered_map<uint32_t, uint32_t> loc_l2g, type_l2g;
    AGS::RTTIBuilder first;
    first.AddLocation("shared", 0u, 0u);
    first.AddLocation("only_in_first", 1u, 0u);
    joint.Join(first.Finalize(), loc_l2g, type_l2g);
    ASSERT_EQ(2u, joint.GetLocations().size());

    loc_l2g.clear();
    AGS::RTTIBuilder second;
    const uint32_t new_locs = 8u;
    for (uint32_t i = 0; i < new_locs; ++i)
    {
        second.AddLocation("a_new_location_with_a_long_name_" + std::to_string(i) + std::string(64u, 'x'), i, 0u);
    }
    second.AddLocation("shared", new_locs, 0u);
    second.AddLocation("only_in_first", new_locs + 1u, 0u);
    joint.Join(second.Finalize(), loc_l2g, type_l2g);

    EXPECT_EQ(2u + new_locs, joint.GetLocations().size());
    EXPECT_EQ(0u, loc_l2g[new_locs]);
    EXPECT_EQ(1u, loc_l2g[new_locs + 1u]);
}

TEST_F(ScriptVM, UnresolvedImportIsRefusedAtLink)
{
    AGS::MessageHandler mh;
    std::unique_ptr<ccScript> compiled(ccCompileText(
        "import int NoSuchFunction(int x); int F() { return NoSuchFunction(1); }", "t", kCompileOptions, mh));
    ASSERT_TRUE(compiled) << mh.GetError().Message;
    std::unique_ptr<RuntimeScript> script = RuntimeScript::Create(compiled.get());
    ASSERT_TRUE(script);
    EXPECT_FALSE(script->ResolveImports(simp));
    EXPECT_NE(std::string::npos, std::string(cc_get_error().ErrorString.GetCStr()).find("NoSuchFunction"));
}

TEST_F(ScriptVM, UnknownFunctionAndMissingArguments)
{
    const auto *script = Load("int Add(int a, int b) { return a + b; }");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(kScExecErr_FuncNotFound, Run(script, "Sub", {1, 2}));
    EXPECT_EQ(kScExecErr_InvalidArgNum, Run(script, "Add", {1}));
    EXPECT_FALSE(scriptExecutor->IsRunning());
    // the executor is usable after a refused call
    EXPECT_EQ(3, Call(script, "Add", {1, 2}));
}

TEST_F(ScriptVM, IntegerDivisionByZeroIsAnError)
{
    const auto *script = Load(R"(
int Div(int a, int b)
{
    return a / b;
}
int Mod(int a, int b)
{
    return a % b;
}
)");
    ASSERT_NE(nullptr, script);
    std::string err = CallFails(script, "Div", {1, 0});
    EXPECT_NE(std::string::npos, err.find("Integer divide by zero")) << err;
    EXPECT_NE(std::string::npos, err.find("line 4")) << err;
    EXPECT_TRUE(cc_get_error().IsUserError);
    err = CallFails(script, "Mod", {1, 0});
    EXPECT_NE(std::string::npos, err.find("Integer divide by zero")) << err;
    EXPECT_NE(std::string::npos, err.find("line 8")) << err;
    // a failed run leaves the executor ready for the next one
    EXPECT_FALSE(scriptExecutor->IsRunning());
    EXPECT_EQ(3, Call(script, "Div", {7, 2}));
}

TEST_F(ScriptVM, FloatDivisionByZeroIsAnError)
{
    const auto *script = Load("float FDiv(float a, float b) { return a / b; } int F() { FDiv(1.0, 0.0); return 0; }");
    ASSERT_NE(nullptr, script);
    const std::string err = CallFails(script, "F");
    EXPECT_NE(std::string::npos, err.find("Floating point divide by zero")) << err;
}

TEST_F(ScriptVM, ArrayIndexOutOfBoundsIsAnError)
{
    const auto *script = Load(R"(
int table[4];
int Static(int i)
{
    return table[i];
}
int Dynamic(int n, int i)
{
    int a[] = new int[n];
    return a[i];
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(0, Call(script, "Static", {3}));
    std::string err = CallFails(script, "Static", {4});
    EXPECT_NE(std::string::npos, err.find("Array index out of bounds (index: 4, bounds: 0..3)")) << err;
    err = CallFails(script, "Static", {-1});
    EXPECT_NE(std::string::npos, err.find("Array index out of bounds (index: -1, bounds: 0..3)")) << err;

    EXPECT_EQ(0, Call(script, "Dynamic", {3, 2}));
    err = CallFails(script, "Dynamic", {3, 3});
    EXPECT_NE(std::string::npos, err.find("Array index out of bounds (index: 3, bounds: 0..2)")) << err;
    err = CallFails(script, "Dynamic", {3, -1});
    EXPECT_NE(std::string::npos, err.find("Array index out of bounds")) << err;
    err = CallFails(script, "Dynamic", {-1, 0});
    EXPECT_NE(std::string::npos, err.find("Invalid size for dynamic array")) << err;
}

TEST_F(ScriptVM, NullPointerIsAnError)
{
    const auto *script = Load(R"(
managed struct Node
{
    int Value;
};
int ReadNull()
{
    Node *node;
    return node.Value;
}
int NullArray()
{
    int a[];
    return a[0];
}
)");
    ASSERT_NE(nullptr, script);
    std::string err = CallFails(script, "ReadNull");
    EXPECT_NE(std::string::npos, err.find("Null pointer referenced")) << err;
    EXPECT_NE(std::string::npos, err.find("line 9")) << err;
    err = CallFails(script, "NullArray");
    EXPECT_NE(std::string::npos, err.find("Null pointer referenced")) << err;
}

TEST_F(ScriptVM, RunawayRecursionIsAnError)
{
    const auto *script = Load("int Down(int n) { return Down(n + 1); }");
    ASSERT_NE(nullptr, script);
    const std::string err = CallFails(script, "Down", {0});
    EXPECT_NE(std::string::npos, err.find("call stack overflow")) << err;
    EXPECT_FALSE(scriptExecutor->IsRunning());
}

TEST_F(ScriptVM, HungLoopIsAborted)
{
    const auto *script = Load(R"(
int Spin()
{
    int i = 0;
    while (i >= 0)
    {
        i = 1;
    }
    return i;
}
)");
    ASSERT_NE(nullptr, script);
    const std::string err = CallFails(script, "Spin");
    EXPECT_NE(std::string::npos, err.find("Script appears to be hung (a while loop ran 10001 times)")) << err;
}

TEST_F(ScriptVM, LoopCheckCountsIterationsWithinOneRun)
{
    // the limit is 10000 iterations of loops without an engine update in between,
    // counted from the start of each run
    const auto *script = Load(R"(
int Count(int n)
{
    int i = 0;
    while (i < n)
        i++;
    return i;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(9999, Call(script, "Count", {9999}));
    const std::string err = CallFails(script, "Count", {20000});
    EXPECT_NE(std::string::npos, err.find("Script appears to be hung")) << err;
}

TEST_F(ScriptVM, AbortStopsTheScript)
{
    const auto *script = Load(R"(
import int TestAbort();
import int TestTwice(int x);
int counter;
int AbortMidway()
{
    counter = 1;
    TestAbort();
    counter = 2;
    TestTwice(1);
    return 5;
}
int GetCounter() { return counter; }
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(kScExecErr_Aborted, Run(script, "AbortMidway"));
    EXPECT_EQ(1, ImportCalls); // TestTwice was not called
    EXPECT_FALSE(scriptExecutor->IsRunning());
    EXPECT_EQ(1, Call(script, "GetCounter"));
}

TEST_F(ScriptVM, ErrorReportsTheCallStack)
{
    const auto *script = Load(R"(
int Inner(int b)
{
    return 10 / b;
}
int Outer(int b)
{
    return Inner(b) + 1;
}
)",
                              "callstack");
    ASSERT_NE(nullptr, script);
    CallFails(script, "Outer", {0});
    const std::string stack = cc_get_error().CallStack.GetCStr();
    EXPECT_NE(std::string::npos, stack.find("line 4")) << stack;
    EXPECT_NE(std::string::npos, stack.find("line 8")) << stack;
    EXPECT_EQ(4, cc_get_error().Line);
}

TEST_F(ScriptVM, EngineUpdatesResetTheLoopCheck)
{
    const auto *script = Load(R"(
import int TestUpdate();
int CountWithUpdates(int n)
{
    int i = 0;
    while (i < n)
    {
        i++;
        if (i % 1000 == 0)
            TestUpdate();
    }
    return i;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(30000, Call(script, "CountWithUpdates", {30000}));
    EXPECT_EQ(30, ImportCalls);
}

TEST_F(ScriptVM, Strings)
{
    const auto *script = Load(R"(
internalstring autoptr builtin managed struct String
{
};
int Compare(int which)
{
    String a = "abc";
    String b = "abc";
    String c = "abd";
    String none;
    if (which == 0) return a == b;
    if (which == 1) return a != c;
    if (which == 2) return a == c;
    return a == none;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(1, Call(script, "Compare", {0}));
    EXPECT_EQ(1, Call(script, "Compare", {1}));
    EXPECT_EQ(0, Call(script, "Compare", {2}));
    const std::string err = CallFails(script, "Compare", {3});
    EXPECT_NE(std::string::npos, err.find("Null pointer referenced")) << err;
}

TEST_F(ScriptVM, NestedRunOnAnotherThread)
{
    const auto *script = Load(R"(
import int TestRunNested(int x);
int depth;
int Nested(int x)
{
    depth += 1;
    return x * 10;
}
int Outer(int x)
{
    int local = x + 1;
    int nested = TestRunNested(x);
    return local + nested + depth;
}
)");
    ASSERT_NE(nullptr, script);
    NestedScript = script;
    // the outer function's locals survive the nested run on the other thread
    EXPECT_EQ(5 + 40 + 1, Call(script, "Outer", {4}));
    EXPECT_FALSE(_thread.IsBusy());
    EXPECT_FALSE(_nestedThread.IsBusy());
    EXPECT_FALSE(scriptExecutor->IsRunning());
}

TEST_F(ScriptVM, ReferenceCycleIsCollected)
{
    const auto *script = Load(R"(
managed struct Node
{
    Node *Other;
};
import void TestKeepHandle(Node *n);
void MakeCycle()
{
    Node *a = new Node;
    Node *b = new Node;
    a.Other = b;
    b.Other = a;
    TestKeepHandle(a);
    TestKeepHandle(b);
}
void MakeGarbage(int n)
{
    for (int i = 0; i < n; i++)
    {
        Node *temp = new Node;
    }
}
)");
    ASSERT_NE(nullptr, script);
    Call(script, "MakeCycle");
    ASSERT_EQ(2u, KeptHandles.size());
    // the two nodes hold each other: no reference count drops to zero
    EXPECT_NE(nullptr, pool.HandleToAddress(KeptHandles[0]));
    EXPECT_NE(nullptr, pool.HandleToAddress(KeptHandles[1]));
    // enough new objects for the pool to run the garbage collection after the run
    Call(script, "MakeGarbage", {1100});
    EXPECT_EQ(nullptr, pool.HandleToAddress(KeptHandles[0]));
    EXPECT_EQ(nullptr, pool.HandleToAddress(KeptHandles[1]));
}

namespace
{

// How many instructions with this code the loaded script has
int CountInstructions(const RuntimeScript *script, const int32_t code_of)
{
    const auto &code = script->GetCode();
    int count = 0;
    for (size_t pc = 0; pc < code.size(); pc += CellsOf(static_cast<int32_t>(code[pc] & INSTANCE_ID_REMOVEMASK)))
    {
        if ((code[pc] & INSTANCE_ID_REMOVEMASK) == code_of)
            count++;
    }
    return count;
}

} // namespace

// Where a local variable or a parameter lies on the stack is worked out when the script is loaded
// (RuntimeScript::DecodeStackOffsets): no instruction is left that walks the stack to find it, in any of the
// forms the compiler gives a function, and the functions compute what they should. In a debug build the executor
// also walks the stack at every decoded instruction and compares (DEBUG_CC_EXEC).
TEST_F(ScriptVM, LocalVariablesAreFoundAtLoad)
{
    const auto *script = Load(R"(
struct Point
{
    int X;
    short Y;
    char Tag;
};
managed struct Box
{
    int Value;
};
int Params(int a, short b, char c, int d)
{
    a = a + 1;
    d = d + 1;
    return a * 1000 + b * 100 + c * 10 + d;
}
int Scalars(int n)
{
    int a;
    short b = 7;
    char c;
    char d = 3;
    float f = 1.5;
    int e = n;
    a = 2;
    c = 4;
    if (f > 1.0)
        e += 1;
    return a * 10000 + b * 1000 + c * 100 + d * 10 + e;
}
int Blocks(int n)
{
    int total = 0;
    for (int i = 0; i < n; i++)
    {
        int twice = i * 2;
        if (twice == 4)
            continue;
        {
            short inner = 1;
            int more[3];
            more[2] = twice;
            total += more[2] + inner;
        }
        if (i == 6)
            break;
    }
    int after = 100;
    do
    {
        int step = 1;
        after -= step;
    } while (after > 97);
    return total * 1000 + after;
}
int Switch(int n)
{
    int result = 0;
    int pad = 5;
    switch (n)
    {
    case 1:
        result = 10;
        break;
    case 2:
    {
        int local = 20;
        result = local;
    }
    case 3:
        result += 1;
        break;
    default:
        result = pad;
    }
    return result;
}
int Structs(int n)
{
    int before = 1;
    Point p;
    int values[4];
    Point q;
    int after = 2;
    p.X = n;
    p.Y = 3;
    p.Tag = 4;
    q.X = p.X + 1;
    values[1] = 5;
    values[3] = values[1] + q.X;
    return before * 100000 + p.X * 10000 + p.Y * 1000 + p.Tag * 100 + values[3] * 10 + after;
}
int Pointers(int n)
{
    int first = 1;
    Box *box = new Box;
    int numbers[] = new int[3];
    int last = 2;
    box.Value = n;
    numbers[2] = box.Value * 2;
    Box *other = box;
    return first * 1000 + other.Value * 100 + numbers[2] * 10 + last;
}
int Add3(int a, int b, int c)
{
    return a + b * 2 + c * 3;
}
int Calls(int n)
{
    int x = 1;
    int y = Add3(x, Add3(n, x, 2), (n > 2) ? 3 : 4);
    int z = (x == 1 && y > 0 || n == 9) ? Add3(y, x, n) : 0;
    return y * 100 + z;
}
int Recurse(int n)
{
    int here = n;
    if (n == 0)
        return 0;
    int below = Recurse(n - 1);
    return here + below;
}
)");
    ASSERT_NE(nullptr, script);
    EXPECT_EQ(0, CountInstructions(script, SCMD_LOADSPOFFS));
    // alone, and with the read that follows it
    EXPECT_GT(CountInstructions(script, kScmd_LoadSpEntry), 30);
    EXPECT_GT(CountInstructions(script, kScmd_LocalRead), 30);

    EXPECT_EQ(2 * 1000 + 2 * 100 + 3 * 10 + 5, Call(script, "Params", {1, 2, 3, 4}));
    EXPECT_EQ(2 * 10000 + 7 * 1000 + 4 * 100 + 3 * 10 + 6, Call(script, "Scalars", {5}));
    // i = 0, 1, 3, 4, 5, 6 add twice + 1
    EXPECT_EQ((1 + 3 + 7 + 9 + 11 + 13) * 1000 + 97, Call(script, "Blocks", {10}));
    EXPECT_EQ(10, Call(script, "Switch", {1}));
    EXPECT_EQ(21, Call(script, "Switch", {2}));
    EXPECT_EQ(1, Call(script, "Switch", {3}));
    EXPECT_EQ(5, Call(script, "Switch", {4}));
    EXPECT_EQ(1 * 100000 + 6 * 10000 + 3 * 1000 + 4 * 100 + 12 * 10 + 2, Call(script, "Structs", {6}));
    EXPECT_EQ(1 * 1000 + 4 * 100 + 8 * 10 + 2, Call(script, "Pointers", {4}));
    // y = 1 + (5 + 2 + 6) * 2 + 3 * 3 = 36, z = 36 + 2 + 15 = 53
    EXPECT_EQ(36 * 100 + 53, Call(script, "Calls", {5}));
    EXPECT_EQ(15, Call(script, "Recurse", {5}));
}

namespace
{

// Functions for EngineCallsAreDecodedAtLink: of the engine without an object, with one, and of a plugin
struct TestCounter
{
    int32_t Value;
};

RuntimeScriptValue TestSeven(const RuntimeScriptValue *, int32_t param_count)
{
    ++ImportCalls;
    return RuntimeScriptValue().SetInt32(param_count == 0 ? 7 : -1);
}

RuntimeScriptValue TestDigits(const RuntimeScriptValue *params, int32_t param_count)
{
    ++ImportCalls;
    if (param_count != 3)
        return RuntimeScriptValue().SetInt32(-1);
    return RuntimeScriptValue().SetInt32(params[0].IValue + params[1].IValue * 10 + params[2].IValue * 100);
}

RuntimeScriptValue TestCounterGet(void *self, const RuntimeScriptValue *, int32_t param_count)
{
    ++ImportCalls;
    return RuntimeScriptValue().SetInt32(param_count == 0 ? static_cast<TestCounter *>(self)->Value : -1);
}

RuntimeScriptValue TestCounterAdd(void *self, const RuntimeScriptValue *params, int32_t param_count)
{
    ++ImportCalls;
    if (param_count != 2)
        return RuntimeScriptValue().SetInt32(-1);
    TestCounter *counter = static_cast<TestCounter *>(self);
    counter->Value += params[0].IValue * params[1].IValue;
    return RuntimeScriptValue().SetInt32(counter->Value);
}

intptr_t TestPluginAdd(intptr_t a, intptr_t b)
{
    ++ImportCalls;
    return a + b;
}

const char *const kTestCallImports[] = {"TestSeven^0", "TestDigits^3", "TestCounter::Get^0", "TestCounter::Add^2",
                                        "TestPluginAdd^2"};

} // namespace

// A call of a function of the engine or of a plugin is one instruction once the script is linked
// (RuntimeScript::DecodeEngineCall): the count of its arguments, the load of the import, the call and the object
// of a method are not instructions of their own any more, and the calls give what they gave. The instruction that
// takes the arguments off stays in the code after each call that has some; the executor steps over it.
TEST_F(ScriptVM, EngineCallsAreDecodedAtLink)
{
    ccAddExternalStaticFunction("TestSeven^0", TestSeven);
    ccAddExternalStaticFunction("TestDigits^3", TestDigits);
    ccAddExternalObjectFunction("TestCounter::Get^0", TestCounterGet);
    ccAddExternalObjectFunction("TestCounter::Add^2", TestCounterAdd);
    ccAddExternalPluginFunction("TestPluginAdd^2", reinterpret_cast<void *>(&TestPluginAdd));
    const auto *lib = Load("int Triple(int x) { return x * 3; }", "lib");
    const auto *script = Load(R"(
import int TestTwice(int x);
import int TestSeven();
import int TestDigits(int a, int b, int c);
import int TestPluginAdd(int a, int b);
import int Triple(int x);
struct TestCounter
{
    int Value;
    import int Get();
    import int Add(int a, int b);
};
TestCounter counter;
int Statics(int v)
{
    return TestSeven() + TestDigits(v, TestTwice(v), TestSeven());
}
int Methods(int v)
{
    counter.Value = v;
    counter.Add(2, 3);
    int before = counter.Get();
    int after = counter.Add(TestTwice(1), counter.Get());
    return before * 1000 + after;
}
int Plugin(int v)
{
    return TestPluginAdd(v, 5);
}
int Mixed(int v)
{
    return Triple(TestTwice(v)) + TestTwice(Triple(v));
}
)");
    for (const char *name : kTestCallImports)
        ccRemoveExternalSymbol(name);
    ASSERT_NE(nullptr, lib);
    ASSERT_NE(nullptr, script);

    EXPECT_EQ(0, CountInstructions(script, SCMD_CALLEXT));
    EXPECT_EQ(0, CountInstructions(script, SCMD_CALLOBJ));
    EXPECT_EQ(0, CountInstructions(script, kScmd_CallMethod)); // each with the instruction of its object
    EXPECT_EQ(4, CountInstructions(script, kScmd_CallObjMethod));
    EXPECT_EQ(7, CountInstructions(script, kScmd_CallStatic));
    EXPECT_EQ(1, CountInstructions(script, kScmd_CallPlugin));
    // the calls of the other script's function are as they were: the count, the load, the call
    EXPECT_EQ(2, CountInstructions(script, SCMD_CALLAS));
    EXPECT_EQ(2, CountInstructions(script, SCMD_NUMFUNCARGS));
    EXPECT_EQ(2, CountInstructions(script, kScmd_LitToRegImport));

    // 7 + (4 + 8 * 10 + 7 * 100)
    EXPECT_EQ(7 + 784, Call(script, "Statics", {4}));
    EXPECT_EQ(4, ImportCalls);
    // 5 + 2 * 3 = 11, then 11 + 2 * 11 = 33
    EXPECT_EQ(11 * 1000 + 33, Call(script, "Methods", {5}));
    EXPECT_EQ(4 + 5, ImportCalls);
    EXPECT_EQ(9, Call(script, "Plugin", {4}));
    EXPECT_EQ(4 + 5 + 1, ImportCalls);
    EXPECT_EQ(2 * 3 * 5 + 3 * 5 * 2, Call(script, "Mixed", {5}));
    EXPECT_EQ(4 + 5 + 1 + 2, ImportCalls);
}
