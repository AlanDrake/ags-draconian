# Script VM: the stack walk of `SCMD_LOADSPOFFS` (upstream issue #869)

Measured 2026-11-16 on `ags4draconianr21` at `f8bd17c05`, MSVC 14.44 x64 Release (CMake + Ninja), Windows 10.
GCC was not measured.

## The question

Upstream issue [#869](https://github.com/adventuregamestudio/ags/issues/869) (open since 2019, "SCMD_LOADSPOFFS
inefficient code") says the opcode that loads the address of a local variable became much slower than in the old
VM. The old VM did `MAR = SP - offset`. The current one walks the stack.

## Why it walks

The old VM's stack was a byte buffer. To run on 64-bit, the current VM's stack is an array of
`RuntimeScriptValue` (32 bytes on x64), one entry per pushed value. Each entry has a `Size` field:

- a pushed int, float or pointer is one entry with `Size` 4, although a pointer takes 8 bytes;
- a local array or struct (`SCMD_ADD SP, n`) is one entry of type `kScValData` that points into a separate byte
  buffer (`_stackdata`), with `Size` n.

The compiler still emits byte offsets from SP (`Compiler/script/cs_parser.cpp`, `ScT::kLocal` in the code that
loads a variable's address), for every access to a local variable or a parameter. Bytes no longer map linearly
to memory, so `ScriptExecutor::GetStackPtrOffsetRw` (`Engine/script/scriptexecutor.cpp`) walks back from SP and
adds up `Size` until it reaches the offset. The result is a `kScValStackPtr` value pointing at the entry, plus an
offset inside a `kScValData` entry. `SCMD_SUB` on a stack pointer other than SP uses the same function. The forward
walk `GetStackPtrOffsetFw` (for `FIXUP_STACK`) has the same shape.

The walk grows by one step for every scalar local or pushed temporary between SP and the variable. An array or
struct is one step whatever its size. A parameter's walk goes over every local, the return address and the
parameters before it.

## Generated code (MSVC Release)

HEAD's `scriptexecutor.cpp` was compiled with the build's flags minus `/GL`, and the assembly listing read:

- the walk is inlined into `ScriptExecutor::Run` as a five-instruction loop per entry;
- `CC_ERROR_IF_RETVAL` and `ASSERT_CC_ERROR` compile to nothing under `NDEBUG`;
- the result is built in a stack temporary with four narrow stores, then copied into MAR with two 16-byte loads (a
  likely store-forwarding stall on x86; not measured on its own);
- the `SCMD_MEMREAD`/`SCMD_MEMWRITE` that follows is an out-of-line call to `RuntimeScriptValue::ReadValue`/
  `WriteValue`, which switches on the value's type and then on the entry's type. The old VM did one load.

## How much walking there is

These are counts from an instrumented build (the patch below). They are counts, not timings, so they do not
depend on machine load.

| Workload | VM instructions | `LOADSPOFFS` share | Entries walked per call |
|---|---|---|---|
| Benchmark loop (below), 0 / 4 / 16 / 64 extra `int` locals | 22 per iteration | 23% | 2.2 / 6.2 / 18.2 / 66.2 |
| The same loop with one `int[N]` array instead | 22 per iteration | 23% | 3.2 for every N |
| Auto-test game, Software driver (2414 of 2414 ok) | 19.3M | 15.7% | 4.4 on average, 16 at most |
| A private AGS 4 game, every room idle for 10 s (`ci/corpus/run.py`, every room passes) | 223M | 10.9% | 2.4 on average, 19 at most |

Distribution in the private game: 51% of calls walk 1 entry, 68% walk 2 or fewer, and 99% walk 8 or fewer. No walk
in either game ended on a `kScValData` entry: the AGS 4 scripts measured hardly use local arrays or structs.

## Timings

The timing build has the counters compiled out. There were 7 runs of the benchmark in a row, with CPU load at 5–6%
and nothing else running. The spread between runs was 4.5% at worst.

The benchmark compiles small scripts in memory and runs `Loop(2000000)`:
`int sum = 0; int i = 0; <extra locals> while (i < n) { sum += i; i++; }`. `Param` does the same with a parameter
read every iteration. `Global` is the same loop on two global variables.

| Row (median ns per iteration) | extra 0 | 1 | 4 | 16 | 64 |
|---|---|---|---|---|---|
| Loop, `int` locals | 254.7 | 255.1 | 258.8 | 279.3 | 403.3 |
| Loop, one `int[N]` | — | 254.6 | 254.2 | 254.3 | 256.3 |
| Param, `int` locals | 254.0 | 255.5 | 258.3 | 273.0 | 356.2 |
| Param, one `int[N]` | — | 254.9 | 255.5 | 254.7 | 255.7 |
| Global | 289.6 | | | | |

What they show:

- **One walked entry costs 0.3–0.5 ns.** Fitting extra 0 to 16 gives 0.32 ns per entry for Loop and 0.39 ns for
  Param. Including extra 64 gives 0.47 and 0.54 ns: long walks cost more per step. From extra 0 to extra 64, Loop
  gains 149 ns for 320 more steps.
- **One VM instruction costs about 11.5 ns** (Loop, 22 instructions per iteration). Global costs 13.2 ns.
- **Share of VM time spent walking**, at 0.3–0.5 ns per step times the instruction mix and walk lengths above:

  | Game | Share of VM time |
  |---|---|
  | The private game | about 1% |
  | The auto-test game | about 3% |

  The share of frame time is lower again: the engine's own work comes on top of the VM.
- **Locals beat globals.** Accessing a global costs more than a local plus its walk, although the global loop has
  1 `LOADSPOFFS` per iteration and the local loop has 5. A global access is `SCMD_LITTOREG` with a
  `kFx_GlobalData` fixup applied at run time (`FixupArgument`), then a `kScValGlobalVar` read or write that again
  switches twice on type. Not broken down further.

## Conclusion

The walk is real, and it is O(entries). But AGS 4 scripts keep it short, at 2–4 entries. Making `LOADSPOFFS` O(1)
would gain about 1–3% of VM time. The cost that dominates is paid by every instruction in `ScriptExecutor::Run`:

- each instruction builds up to three 32-byte `RuntimeScriptValue` arguments (`SetInt32`) while it is decoded;
- run-time fixups are applied to arguments (`FixupArgument`);
- memory access goes through out-of-line `ReadValue`/`WriteValue` calls with two type switches.

## Ways to remove the walk (none tried)

1. **Rewrite offsets at load time.** Rewrite `LOADSPOFFS` byte offsets into entry offsets when the script is
   loaded: the stack's shape at each instruction can be derived from the bytecode. Old games benefit, and nothing
   changes in the compiler or the bytecode.
2. **A new opcode.** The compiler emits an entry offset in a new opcode, and the old one stays for old games. It
   adds to the bytecode, so check it against the frozen script ABI (C3).
3. **A byte-to-entry map.** A map kept up to date on every push makes the lookup O(1), but makes pushing an array
   or struct cost more.

None of them touches the per-instruction costs above. Those are where a larger gain would be.

## Reproducing

`script-vm-stack-walk.patch` (next to this file) applies to `f8bd17c05`. It adds:

- counters in `scriptexecutor.cpp`, compiled out with `/DAGS_SPOFFS_NOSTATS`: instructions executed, walks, entries
  walked, and a histogram of walk lengths. They are written to `$AGS_SPOFFS_STATS.<pid>` every 65536 walks and at
  exit, so a process that is killed still leaves its numbers;
- the gtest `ScriptVM.Issue869Walk` in `Engine/test/script_vm_test.cpp` (`engine_full_test`). It prints counts, and
  times as well when `AGS_SPOFFS_TIME` is set.

Steps:

1. Apply the patch to a separate worktree.
2. Build it twice with CMake + Ninja, Release, `-DAGS_TESTS=ON -DAGS_BUILD_TOOLS=ON`:
   - once as it is, for the counts;
   - once with the environment variable `CL=/DAGS_SPOFFS_NOSTATS`, in a build directory of its own, for the
     timings.
3. Run `engine_full_test --gtest_filter=ScriptVM.Issue869Walk`. In the timing build, set `AGS_SPOFFS_TIME=1` and
   run it several times.
4. For games, run the counting build's `ags.exe` with `AGS_SPOFFS_STATS=<prefix>`, through
   `Script/agsbuild_autotest.sh` or `ci/corpus/run.py`, then sum the `<prefix>.*` files.
