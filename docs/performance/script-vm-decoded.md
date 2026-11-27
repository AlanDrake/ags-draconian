# Script VM: bytecode decoded at load (PLAN.md 5.15)

Written 2026-11-27 on `ags4draconianr21` after `c16b77b11`. The question behind it is in
[script-vm-stack-walk.md](script-vm-stack-walk.md): the stack walk of `SCMD_LOADSPOFFS` was 1–3% of VM time, and
the larger cost was paid by every instruction.

## What a game, a plugin and the debugger see

- **Nothing on disk changes** (C3): the compiler, the bytecode of a game file and its fixups are as they were.
- **Decoding happens in the loaded copy only.** `RuntimeScript` already held the code as one `intptr_t` per cell and
  wrote addresses into it at load. It now also writes its own instructions (`DecodedScriptCommand`,
  `runtimescript.h`) over compiled ones, **in the same cells and with as many arguments**. So no position in the
  code moves: jumps, exports, `SCMD_THISBASE`, the line numbers of a call stack and the debugger's scopes (script
  TOC) keep their numbers.
- **Plugins** reach scripts by function name only (`IAGSEngine::CallGameScriptFunction`): the plugin API has no
  access to bytecode, so plugins see no change.
- **The debugger** reads `ScriptExecutor::GetPC`, `GetCurrentStack` and the TOC (`debug/memory_inspect.cpp`). The
  stack keeps its layout (one `RuntimeScriptValue` per entry), so locals are found as before.
- `RuntimeScript::GetCode()` returns the decoded code. Its users walk it with `CellsOf`, which knows the decoded
  instructions; the execution log of a debug build (`DumpInstruction`) prints their names (`movl.global`,
  `local.read4`, ...).

## The decoded form

| Decoded | Compiled | Decided at load |
|---|---|---|
| `kScmd_LitToRegGlobal`, `..String`, `..Import`, `..Stack` | `SCMD_LITTOREG` with a fixup | the fixup's type; a string's address. A plain `SCMD_LITTOREG` is now a number, no fixup test |
| `kScmd_LoadSpEntry` | `SCMD_LOADSPOFFS` | the stack entry, counted from the top, and the bytes into it: no walk |
| `kScmd_LocalRead` | `SCMD_LOADSPOFFS` + `SCMD_MEMREAD` | both as one instruction. It lies over the first; the second keeps its cells, where a jump may still lead |
| `kScmd_CallStatic`, `..Method`, `..Plugin` | `SCMD_NUMFUNCARGS` + `SCMD_LITTOREG` of an import + `SCMD_CALLEXT`, and the `SCMD_SUBREALSTACK` after it | the function's address and how it is called; the count (5.16, [script-vm-engine-calls.md](script-vm-engine-calls.md)) |
| `kScmd_CallObjMethod` | `SCMD_CALLOBJ` + `kScmd_CallMethod` | the same, with the object's instruction |
| `kScmd_Invalid` | an unknown code, or an instruction the code ends in | running it is a script error |

`SCMD_WRITELIT`, the other instruction with a fixup, is rare and still resolves its fixup when it runs.

**Following the stack** (`RuntimeScript::DecodeStackOffsets`). A function runs from the position that its
`SCMD_THISBASE` names to the next function's. Its code is followed from the start, through both ways of every
conditional jump, keeping the list of entry sizes the function has pushed:

- `PUSHREG`: 4 bytes. `POPREG` takes one off.
- `ADD SP, n`: one entry of n bytes, which is what the executor makes of it.
- `SUB SP, n`: whole entries adding up to n bytes.
- Calls leave the stack as they found it. For `SCMD_CALLAS` this is true once the `SCMD_SUBREALSTACK` that follows
  it has run.

Below the function's own entries lie the return address and the parameters, 4 bytes each. A function is left as
compiled (its `SCMD_LOADSPOFFS` walk when they run, as before) when:

- two paths reach an instruction with different stacks;
- a register other than through `ADD`/`SUB` touches the stack pointer;
- a jump leaves the function;
- `RET` is reached with entries still on the stack.

The engine then logs it at info level. No function of the two games measured was left as compiled.

**The checks once at load.** `CheckCode` reads the code from its start, instruction by instruction. An unknown
opcode, or an instruction cut off by the end of the code, becomes `kScmd_Invalid`. Before, only debug builds
checked this, at every instruction; release builds read out of bounds. The two bytecode tests that were skipped in
release builds now run.

**A safety net in debug builds.** With `DEBUG_CC_EXEC` on (also `CL=-DDEBUG_CC_EXEC=1` in a release build), every
decoded stack access walks the stack as the compiled instruction would. A difference is a script error that names
both answers. Both games ran with it, to the end, without one.

## The executor

- **No argument values.** An instruction reads its arguments in place (`ScriptOperation::Cells`). Before, each one
  built up to three 32-byte `RuntimeScriptValue`s.
- **The program counter is a local.** Each instruction adds its own size, a constant, so the next instruction's
  address does not wait for a load. `_pc` is still written at every instruction, for errors, called functions and
  the debugger.
- **Reads and writes of script variables** (a local value, or a global in the global data) skip `ReadValue` and
  `WriteValue` and their two type switches. Everything else still goes through them.
- `PushValueToStack` copies the value without the switch: the stack's tail is never a block of data.
- **The 14 most executed instructions** (by the counts of both games) are told apart by compares before the
  `switch`. On the machine measured (i7-4790K, Windows 10 with Hyper-V on), the `switch`'s one indirect jump was
  mispredicted at almost every instruction. A small dispatch benchmark (`.compare/helpers/515/disp_bench.cpp`,
  4 to 22 instruction kinds in a repeating pattern) gave these ns per instruction:

  | Build | `switch` | compares |
  |---|---|---|
  | MSVC and clang-cl, on Windows | 4.4–6.9 | 1.1–2.9 |
  | GCC and Clang, in the WSL2 Linux VM on the same machine | 0.6–1.7 | 0.7–1.0 |

  Random order cost about 6.5 ns with both forms. The cause on Windows is not established. Players' machines
  without Hyper-V may predict the `switch` as Linux does here, and the compares lose nothing there. Kept by the
  user's decision (2026-11-27).

## Found on the way

- **Assigning to a `short` or `char` parameter broke the stack** (`RuntimeScriptValue::WriteByte`/`WriteInt16`).
  A parameter is a whole 4-byte stack cell, but the assignment made its entry 1 or 2 bytes long. The parameters
  after it were read from the wrong entries, and the caller took one entry too many off its stack.
  Test: `ScriptVM.AssigningToANarrowParameterKeepsTheStack`.
- `kScValStaticArray` and `CCStaticObjectArray` are deleted: no value of that kind was made any more (open item of
  3.5). `CCStaticArray`, the formal manager of the handle arrays, stays.

## Not done

- **Calls into the engine.** Their VM side, the instructions that push the arguments and load the import, got the
  general speed-up. The call itself did not change: each argument is converted to a plain pointer, the function is
  called with an array of 32-byte values, and the binder unpacks them. About 12–18% of executed instructions
  prepare such calls. This is PLAN.md 5.16: first measured (the timing build here stops its clock around the
  call, so these numbers hold none of it), then designed with the user if it is worth it. The measurement is in
  [script-vm-engine-calls.md](script-vm-engine-calls.md).
- Reads of `char` and `short` variables, and of fields of managed objects, still go through the generic paths.

## Measurements

### How

The setup was the user's i7-4790K, Windows 10, MSVC 14.44 x64 Release with whole-program optimisation (CMake and
Ninja), on a quiet machine, on 2026-11-27. "Old" is `c16b77b11`, "new" is the tree described above. The helpers are
git-ignored, in `.compare/helpers/515/`: `time_runs.sh`, `vm_bench.inc` and `vm-instrument.patch`.

- **The benchmark** (`ScriptVM.Bench515`) has 20 cases. The first nine are the loops of the earlier document; the
  rest are calls, arrays, structs, managed objects, floats, strings and branches. The plain build ran 7 times;
  each run times 5 calls per case, and the table gives the median over the runs of the best call. ns per
  instruction is the time of a call over its instructions, counted by the counting build. Both VMs execute the
  same instructions: the new one counts `kScmd_LocalRead` as two.
- **The games** ran with a timing build (`AGS_VMTIME`). It counts instructions and adds up the processor's time
  stamp counter while the loop runs bytecode. The clock stops around calls into the engine and plugins, nested
  runs, the line hook and the event polling, so the time is the VM's own. The auto-test game ran 3 times on the
  Software driver; the private game ran once, every room for 10 s, one room at a time.

### Games

| Run | Instructions | Old, ns per instruction | New, ns per instruction | Change |
|---|---|---|---|---|
| Auto-test game, 3 runs | 19.28M | 15.88–16.35 | 8.47–8.77 | −47% |
| A private AGS 4 game, 53 rooms | 356M | 16.81 | 9.39 | −44% |

Every run passed in both VMs: the auto-test game 2414 of 2414, the private game 53 of 53 rooms.

### Benchmark

| Case | Instructions per call | Old, ns per instruction | New, ns per instruction | Old ÷ new |
|---|---|---|---|---|
| loop-locals-0 | 11.0M | 11.59 | 3.14 | 3.7 |
| loop-locals-16 | 11.0M | 12.81 | 3.14 | 4.1 |
| loop-locals-64 | 11.0M | 18.38 | 3.13 | 5.9 |
| loop-array-64 | 11.0M | 11.91 | 3.13 | 3.8 |
| param-16 | 11.0M | 12.54 | 3.14 | 4.0 |
| global | 11.0M | 13.94 | 3.99 | 3.5 |
| call-script | 7.8M | 12.24 | 4.09 | 3.0 |
| call-other-script | 8.0M | 16.37 | 8.21 | 2.0 |
| call-engine | 9.0M | 11.96 | 4.52 | 2.6 |
| local-array | 11.1M | 11.69 | 3.89 | 3.0 |
| global-array | 11.1M | 12.15 | 3.73 | 3.3 |
| struct-fields | 8.2M | 13.01 | 3.64 | 3.6 |
| managed | 7.05M | 12.41 | 4.97 | 2.5 |
| dynarray | 10.65M | 12.16 | 4.29 | 2.8 |
| float-math | 9.8M | 11.89 | 3.56 | 3.3 |
| strings | 10.5M | 12.83 | 5.24 | 2.4 |
| branches | 14.6M | 12.15 | 3.70 | 3.3 |

The cost of a local no longer grows with the locals declared before it: 64 more locals cost nothing, where the old
VM paid 59% more. The spread between runs was 1.5–10% for the old VM. For the new one it was 1.6–26%, from single
slow runs: the best of 5 calls kept the median stable.

The games gain less than the benchmark loops for two reasons:

- their instruction mix spends more in instructions left as they were: calls into the engine, managed objects,
  `MEMREADPTR` and its null check;
- the auto-test game executes many short functions.

Calls between scripts (`call-other-script`) gain least: each one is still a nested `Run`.

### GCC

The WSL2 Ubuntu 24.04 VM on the same machine ran GCC 13 Release builds (`-O3`, LTO, the project's defaults) of the
benchmark, in four trees:

- **old:** `c16b77b11`;
- **new:** the tree described here;
- **s5:** a snapshot without the compares before the `switch`;
- **s6:** the same snapshot with them.

Each tree ran the benchmark 5 times, one after another; the table gives the median of the best call, in ms
(`.compare/helpers/515/gcc_bench.sh`). The games were not run with GCC.

| Case | Old | New | Old ÷ new | s5 (`switch`) | s6 (compares) |
|---|---|---|---|---|---|
| loop-locals-0 | 83.1 | 29.0 | 2.9 | 28.8 | 30.5 |
| loop-locals-64 | 170.9 | 30.5 | 5.6 | 29.2 | 29.1 |
| param-16 | 95.9 | 29.8 | 3.2 | 29.0 | 29.2 |
| global | 79.2 | 30.0 | 2.6 | 29.6 | 30.2 |
| call-script | 54.9 | 21.3 | 2.6 | 19.9 | 21.1 |
| call-other-script | 75.1 | 34.2 | 2.2 | 32.1 | 33.0 |
| call-engine | 64.0 | 23.6 | 2.7 | 24.2 | 23.3 |
| local-array | 79.1 | 32.9 | 2.4 | 32.4 | 31.9 |
| struct-fields | 62.0 | 24.6 | 2.5 | 24.9 | 24.1 |
| managed | 48.8 | 19.3 | 2.5 | 19.4 | 19.8 |
| float-math | 69.2 | 25.3 | 2.7 | 26.0 | 25.4 |
| strings | 78.2 | 39.1 | 2.0 | 39.6 | 38.5 |
| branches | 105.1 | 46.2 | 2.3 | 47.8 | 48.3 |

In ns per instruction, the loop over locals went from 7.55 to 2.64 with GCC; MSVC's figures were 11.59 and 3.14.
The old VM's GCC build was faster than its MSVC build because its `switch` was predicted; the new VM's two builds
are close.

**The compares before the `switch` cost nothing measurable with GCC:** s6 differs from s5 by −2% to +6%, the size
of the noise between runs. With MSVC on this machine they are what took the loop from about 73 to 35 ms in the
exploration build (no whole-program optimisation, so not a number to compare with the tables).
