# Script VM: calls into the engine (PLAN.md 5.16)

Written 2026-11-27 on `ags4draconianr21` at `96b01af93`, after [script-vm-decoded.md](script-vm-decoded.md). Step 1
of the task: what a call costs between the script and the engine function's body, and its share of a game's script
time. Then one change that was tried and rejected, and what it showed about the loop's generated code. Then
step 2, the call as one instruction decided at link, which the user kept.

## What a call is

The script pushes each argument (`SCMD_PUSHREAL`), gives the count (`SCMD_NUMFUNCARGS`), loads the import
(`kScmd_LitToRegImport`), sets the object of a method (`SCMD_CALLOBJ`), calls (`SCMD_CALLEXT`) and drops the
arguments (`SCMD_SUBREALSTACK`). Here these are the *preparing instructions* and the *path*: the path is
`SCMD_CALLEXT` from its first statement to the bound function's entry, and from its return to the end of the
instruction (the `DirectPtr` loop, the type tests, the binder's wrapper, the 32-byte result).

## Result

| | Auto-test game | A private AGS 4 game, 53 rooms |
|---|---|---|
| Instructions | 19.3M | 355M |
| Calls into the engine | 534k | 7.6M |
| of them methods | 93% (82% have 2 arguments) | 73% (0 to 2 arguments) |
| Calls that are not split (variadic wrappers) | 1.2% | 0.5% |
| Script time (VM and path, without the engine functions' bodies) | 200–210 ms | 4119 ms |
| The path alone, measured | 24–31 ns per call, 6.8–8.0% | 30 ns per call, 5.7% |
| The whole call, at the benchmark's cost per call | 70 ns per call, 18–19% | 57 ns per call, 10.6% |
| Upper bound (the preparing instructions timed in the game) | 24–33% | not run |

MSVC, the i7-4790K of the earlier documents. **The shares are low estimates**, for two reasons:

- A game's calls are priced at the benchmark's cost, where everything is in the cache: the path measured in the
  games is 2 to 3 times the benchmark's.
- The script time comes from the timing build, whose VM is slower than the real one (below): 9.1–10.4 ns per
  instruction in the auto-test game, where the timing build of 5.15 had 8.5–8.8.

A likely range is 20–25% for the auto-test game and 11–14% for the private game. Script time itself was 4.1 s of
about 530 s of play in the private game.

### What one call costs

The benchmark's cases call a bound function with a trivial body (`int` arguments, an `int` result) 300 000 times
in a loop; a control case runs the same loop without the call (0 to 2 instructions per iteration apart). The cost
of a call is the difference, in the build without instrumentation. Median of 7 runs, ns per call:

| Case | i7-4790K, MSVC | i7-9750H, MSVC | i7-9750H, GCC 13 in WSL2 |
|---|---|---|---|
| static function, 0 arguments | 26.7 | 17.5 | 6.6 |
| static function, 1 | 63.1 | 30.7 | 12.9 |
| static function, 3 | 83.9 | 38.3 | 20.0 |
| static function, 6 | 122.3 | 69.2 | 29.3 |
| method, 0 | 44.4 | 25.7 | 11.3 |
| method, 2 | 74.8 | 45.3 | 25.7 |
| plugin function, 1 | 67.9 | 34.8 | 15.4 |
| plugin function, 3 | 91.3 | 46.1 | 24.0 |

On the i7-4790K that is about 37 ns and 15 ns per argument for a static function, 44 + 15 for a method, 56 + 12
for a plugin function. The path is 3–16 ns of it in the benchmark; the rest is the preparing instructions. The
spread between runs was 2–39% per case (a difference of two times).

Two gaps stand out:

- **The i7-4790K pays 1.5 to 2.2 times what the i7-9750H pays, with MSVC.** Most of that is the `switch`'s
  indirect jump, which the first machine mispredicts (D11): the rejected change below took it out of a call and
  the call cost 30–43% less there, and no less on the second machine.
- **MSVC's call costs 1.8 to 2.7 times GCC's on the same processor** (the i7-9750H), where a loop without calls
  is only 13% apart (2.78 against 2.46 ns per instruction). Not explained: it is not the `switch` there, so it is
  in MSVC's code for these instructions or for the path.

## How it was measured

Helpers, git-ignored, in `.compare/helpers/516/` (the harness of 5.15 extended) and `.compare/laptop/` (the second
machine); MSVC 14.44 x64 Release with whole-program optimisation, GCC 13 with LTO.

- **The benchmark** (`ScriptVM.Bench515`, 20 cases of 5.15 and 13 new ones: `ext-*`, `ctl-*`), in the build without
  instrumentation, 7 runs; where two builds are compared, their runs alternate.
- **The timing build** (`AGS_VMTIME`) stops the VM's clock for the whole of `SCMD_CALLEXT` and splits the call:
  clock reads at its start, at the bound function's entry (a hook in `script_binder.h` and around the plugin
  call), at its return and at the end. Calls are counted by kind and number of arguments. A second mode
  (`AGS_VMTIME_MODE=body`) reads the clock only around the body, which gives the script's whole time with half the
  reads: the two modes agreed within 5%.
- **The games** as in 5.15: the auto-test game 3 times per mode on the Software driver (2414 of 2414 every run),
  the private game once per mode (53 of 53 rooms).

What did not work, and why the result is an estimate:

- **Timing the preparing instructions in the game.** A clock read at each of them added about 15 ns per
  instruction, not the 6 ns one read costs alone. Those numbers are kept as the upper bound only.
- **The timing build's VM is not the real one.** Between two script instructions the build without
  instrumentation executes 8 machine instructions before the first compare; the timing build executes about 18
  (a counter in memory, a table lookup that classifies the instruction, the code pointer reloaded from the stack).
  A timing build for this loop should count per call, not per instruction.
- **Game timings on the second machine were not usable.** Its benchmark was faster than the first machine's (4.9
  against 6.3 ns per instruction in the timing build) and its game slower (14.0 against 9.2). Not explained: the
  runs were started as a scheduled task (below-normal priority by default), and the processor may slow down
  between frames. Only its benchmark numbers are used here.

## Tried and rejected: the call's instructions in the compare chain

The five instructions (`SCMD_PUSHREAL`, `SCMD_NUMFUNCARGS`, `SCMD_CALLEXT`, `SCMD_CALLOBJ`, `SCMD_SUBREALSTACK`)
were moved, unchanged, from the `switch` to the end of the compare chain, so that a call would not pay the
`switch`'s indirect jump two to nine times. Benchmark, 7 alternated runs:

| | i7-4790K, MSVC | i7-9750H, MSVC | i7-9750H, GCC |
|---|---|---|---|
| A call (8 cases) | −30% to −43% | −18% to +27% | no difference |
| The cases of 5.15 but `call-engine` (loops, arrays, structs, branches, ...) | +15% to +25%; calls between scripts −1% | +8% to +32% | no difference |
| ns per instruction, `loop-locals-0` | 3.17 → 3.80 | 2.78 → 3.39 | 2.46 → 2.48 |

So the indirect jump is what a call pays on the i7-4790K (11 to 37 ns of a call, by its number of arguments), and
not on the other machine. But **every instruction became about 0.6 ns slower with MSVC on both machines**, which
costs a game far more than its calls gain. Rejected.

**The dispatch benchmark of 5.15 on both machines** (`.compare/helpers/515/disp_bench.cpp`, one MSVC program, a
`switch` in a loop over repeating patterns of 2 to 22 instruction kinds), ns per dispatch:

| | Repeating patterns | Random order |
|---|---|---|
| i7-4790K, Windows 10, hypervisor running | 4.5–6.9 | 6.7 |
| i7-9750H, Windows 10, hypervisor running | 1.2–1.5 | 6.7 |

The second machine predicts the `switch`'s indirect jump, the first does not, and both run Windows 10 with the
hypervisor on (WSL2). So the hypervisor alone is not the cause; whether it is the cause on the older processor
is not tested (the same program with `bcdedit /set hypervisorlaunchtype off` would tell).

**The cause of the slowdown is in the generated code.** With the five bodies in the chain, MSVC allocated the loop's registers
differently. What runs between two script instructions, in the build without instrumentation:

| Before (8 instructions) | After (11) |
|---|---|
| `test` the abort flag, `je` to the loop's head | `test`, `jne` out |
| | `mov` the code pointer **from the stack** |
| | `jmp` to the loop's head |
| `lea` the image base | `lea` the image base |
| | `mov` a 64-bit constant |
| `mov` `_pc`, `movsxd`, `mov` the opcode, `and`, `cmp` | the same five |

**A change in `ScriptExecutor::Run`'s loop is checked there before it is timed:**
`.compare/helpers/516/back_edge.py <exe>` finds the loop in a linked program and prints this sequence (a minute,
no symbols needed). 8 instructions is the state of 5.15.

## Step 2: the call as one instruction, decided at link

Done 2026-11-27, on the same tree. The result with MSVC: a call 16–51% cheaper in the benchmark on the
i7-4790K and 13–35% on the second machine, the auto-test game's script time 3–5% lower on both; on the
i7-4790K every other instruction 1–5% slower in this build. With GCC a call without a plugin 1–4 ns cheaper
and every other instruction 1.5–2% slower.

### What changes

The compilers write the call of an import as these instructions, one after another, after the arguments:

| Compiled | Loaded, before | Loaded, step 2 |
|---|---|---|
| `SCMD_CALLOBJ mar` (a method) | the same | **`kScmd_CallObjMethod`** |
| `SCMD_NUMFUNCARGS n` | the same | (`kScmd_CallMethod`, in its cells) |
| `SCMD_LITTOREG ax, <import>` | `kScmd_LitToRegImport` | (in its cells) |
| `SCMD_CALLEXT ax` | the same | (in its cells) |
| `SCMD_SUBREALSTACK n`, if n > 0 | the same | (in its cells, stepped over) |

A method's call is one instruction where it was five; a function without an object (`kScmd_CallStatic`) or of a
plugin (`kScmd_CallPlugin`) one where it was three or four. The pushes of the arguments (`SCMD_PUSHREAL`) are as
they were.

- **Decided when the imports are resolved** (`RuntimeScript::DecodeEngineCall`): whether the import is a function
  of the engine without an object, with one, or of a plugin, which is the instruction; its address, written into
  the cell where the count stood; the count, into the instruction's own cell above the code, where `SCMD_CALLAS`
  keeps its script. No lookup in the import table and no test of the function's kind is left in a call.
- **The other instructions keep their cells**, as with `kScmd_LocalRead`: a jump into the middle of a call runs
  the rest as compiled. No position in the code moves.
- **A call that is not written this way stays compiled:** another register than `ax`, a count that is not the one
  taken off, a method whose `SCMD_CALLOBJ` does not stand right before (it becomes `kScmd_CallMethod` and takes
  the object of the `SCMD_CALLOBJ` that ran), more than 511 arguments. In the two games every call was decoded.
- **A plugin's function is still called through `CallPluginFunction`** with `intptr_t` arguments (C4); the
  binder and its wrappers are not touched (no change of compile time or code size there).
- **One difference in behaviour:** the function's address is the import's at link. A function registered again
  under the same name *after* a script was linked is called by that script's compiled calls and not by its
  decoded ones. The engine registers its functions before any script is linked, and plugins do at their start;
  a build with `DEBUG_CC_EXEC` compares the two at every call, and both games ran with it without a difference.
- The error of a decoded call that would read more arguments than were pushed comes before the call (the
  compiled `SCMD_CALLEXT` read them and `SCMD_SUBREALSTACK` reported it after).

### The loop's code, again

The call's code is a function of its own, `ScriptExecutor::CallDecoded`, never inlined (`NOINLINE`,
`Common/platform/types.h`), and it takes the instruction's position, not its cells. Both are what the loop's
generated code asked for (MSVC, whole-program optimisation; `back_edge.py`):

| The decoded call's code | Machine instructions between two script instructions |
|---|---|
| HEAD (no decoded call) | 8 |
| in the `switch`, as `SCMD_CALLEXT` is | 12: the code pointer reloaded from the stack, a second jump, a constant |
| a function, given the instruction's cells | 11: the same reload, and a pointer to the cells kept for every instruction |
| a function, given the position | 8, the same eight |

Only the last was timed. GCC's loop has the same instructions at its head in both builds.

### Measured

HEAD against the change, the runs of the two builds alternated. First the second machine (i7-9750H, Windows 10;
the builds copied to it, GCC built in its WSL2), then, on the user's word, a short set on the i7-4790K.

**One call, benchmark, the second machine** (the cases and the method of step 1; median of 7 runs), ns per
call:

| Case | MSVC before | MSVC after | | GCC before | GCC after |
|---|---|---|---|---|---|
| static function, 0 arguments | 16.7 | 14.1 | −15% | 7.1 | 4.6 |
| static function, 1 | 30.8 | 25.0 | −19% | 14.0 | 11.3 |
| static function, 3 | 38.6 | 32.1 | −17% | 20.6 | 18.6 |
| static function, 6 | 69.2 | 60.3 | −13% | 31.3 | 29.4 |
| method, 0 | 25.0 | 18.8 | −25% | 12.4 | 10.4 |
| method, 2 | 44.4 | 28.9 | −35% | 26.3 | 23.0 |
| plugin function, 1 | 34.6 | 26.4 | −24% | 16.7 | 17.2 |
| plugin function, 3 | 46.4 | 36.9 | −20% | 24.1 | 25.5 |

- **MSVC, the 19 cases of 5.15 other than `call-engine`:** −2.5% to +1.5%, the spread between runs;
  `call-engine` −8.6%.
- **GCC, the same cases: 1.5–2% slower** (the loop over locals 27.0 → 27.4–27.5 ms, 2.45 → 2.49 ns per
  instruction; `global` +3.4%), in two series of 7 runs, the second with the order of the builds swapped. The
  two listings of `Run` have the same instructions at the loop's head; where they were compared further they
  differ in the new case, in stack offsets and in the order the handlers are placed in. A plugin's call is
  0.5–1.5 ns dearer with GCC. **This is a cost of the change with GCC.**

**The i7-4790K** (MSVC; the same two programs; the benchmark 7 times, the auto-test game 5 times per engine,
ten minutes in all), ns per call:

| Case | Before | After | |
|---|---|---|---|
| static function, 0 arguments | 26.5 | 14.8 | −44% |
| static function, 1 | 62.4 | 35.1 | −44% |
| static function, 3 | 84.9 | 56.2 | −34% |
| static function, 6 | 122.9 | 103.3 | −16% |
| method, 0 | 44.6 | 22.0 | −51% |
| method, 2 | 74.9 | 41.7 | −44% |
| plugin function, 1 | 69.0 | 42.5 | −39% |
| plugin function, 3 | 95.8 | 63.1 | −34% |

- A call is 20–33 ns cheaper, about twice the second machine's gain: the instructions that went were the ones
  that paid the mispredicted `switch`. "Before" is step 1's table again, within 1 ns but for the plugin's
  function with 3 arguments (4.5 ns more).
- **Every other case is slower here, by 1–5%** (the loop over locals 35.3 → 36.9 ms, 3.21 → 3.35 ns per
  instruction, the ranges of the 7 runs apart; `global` +4.8%; four cases within ±1%). The back edge is the same
  eight instructions in both programs, and the second machine ran the same two programs without this
  difference: it is where the loop's code lies (its head is at another address modulo 64), not what it is.
  **A cost of this build on this machine**, of the size a later change of `Run` may give back or add to.
- **The auto-test game's script time: every pair of runs in favour, by 1.5 to 28.5 ms;** the means 353.7 →
  336.2 ms (−4.9%), the medians 349.7 → 339.4 (−2.9%). 534k calls at 20–33 ns less and 17M instructions at
  0.1 ns more give about that. The private game was not run here; by the same sum it gains about as much.

**The games on the second machine** (MSVC). Script time here is the time inside `ScriptExecutor::Run` without the engine functions'
bodies; it is more than the VM time of the earlier tables, since it holds what each run of a script function costs
around the loop (the function found by its name, the thread), a thunk and two clock reads per call.

| | Auto-test game | The private game, 53 rooms |
|---|---|---|
| Instructions, before → after | 19.28M → 17.24M (−10.6%) | 347.3M → 320.7M (−7.7%) |
| Calls into the engine | 534k, the same | 7.5M both |
| Script time, the machine's fast state (6 pairs of runs) | 338.8 → 324.3 ms, **−4.3%**; every pair, by 9.9 to 25.3 ms | |
| Script time, its slow state (5 pairs) | 635.5 → 628.4 ms, −1.1%; pairs from −33.6 to +6.0 ms | |
| Script time, one run each | | 4341 → 4212 ms, **−3.0%** |
| Result | 2414 of 2414, every run | 53 of 53 rooms, both |

In the fast state that is 14.6 ms of a run, 27 ns per call: more than the benchmark's 6–15 ns per call on the same
machine, as step 1 found for the path (a game's call costs more than the benchmark's).

**How the games had to be timed.** Two ways gave wrong answers first, and are why the numbers above come from a
third:

- **A clock in the loop biases the comparison.** The timing build of 5.15 (a count per instruction, clock reads
  in the call's case) made the loop of *both* engines 14 machine instructions long, and in the changed engine the
  timing hook itself kept a pointer to the instruction's cells, which put one more step before every opcode's
  load. With those builds the auto-test game's script time came out +0.7% and +2.4% for the change. Not valid.
- **A clock around the whole run, stopped in the binder's wrappers,** counted the bodies of the functions that
  are registered without the binder (about a hundred; `System.Log` writes to the console) as script time: 2.5 s
  where the script takes 0.2 s.
- **Used:** `AGS_VMOUTER` (`.compare/helpers/516/vm_instrument.h`, `instrument_outer.py`). No hook in the loop
  and none in a wrapper: the clock starts at the public `Run` and every function of the engine is registered
  through a thunk that stops it. `back_edge.py` gives 8 for both engines, the build without instrumentation's.
  The instruction counts come from the first kind of build.
- **The second machine has two states:** the same engine takes about 1.9 times as long in the second (179 against
  270 ms with the first builds, 335 against 630 with the last), and the machine goes from one to the other
  within a set of runs, after some minutes of load, and back after a pause. The priority class is not the cause
  (High and Below normal gave both). Not explained (a laptop that throttles is the guess). Runs are compared
  in pairs within one state; the 14.0 ns per instruction of step 1 fits the slow state.

### What it says

- The change gains 3–5% of the auto-test game's script time on both machines (the second in its fast state),
  and 3% for the private game in one run on the second. Step 1 put a call at 11–25% of a game's script time, at the i7-4790K's prices; what
  this change takes away of a call is the smaller part there too.
- What is left of a call is the arguments (each a value computed into `ax` and an `SCMD_PUSHREAL`), the object's
  load, and the path, which the benchmark puts at 3–16 ns.
- A change of `Run` moves the loop's code, and that alone was worth 1–5% of every instruction on the i7-4790K
  and 1.5–2% with GCC, with the same instructions in the loop. `back_edge.py` does not see it; only the
  benchmark on that machine does.

### Verified

`ctest -R "Script|restore_flow"` (126 of 126, with four new tests: the calls of a compiled script are decoded
and give what they gave; a jump into a decoded call; a call unlike the compilers' stays compiled; the errors of
a method without an object and of a function with one); `prepush.py --auto`, every stage it selects (the GCC
build and its 1474 tests in WSL, libc++, `emscripten`, the solutions);
the auto-test game and the private game with a `DEBUG_CC_EXEC` build (no difference between a decoded call's
function and the import table's). Not run: the sanitizers, the fuzz target.

## Open

- **The 1–5% on every other instruction on the i7-4790K** (and GCC's 1.5–2%) come from where the code lies:
  whether a form of the change exists that leaves the loop where it was is not looked into. The private game
  was not timed on the i7-4790K.
- **The second machine's two states** (above) are not explained. Until they are, a set of game runs there is
  short, alternated and read pair by pair; the private game ran once per engine, its state unknown.
- No game was timed with GCC.
- GCC's calls cost about half of MSVC's on the same processor: not looked into (the generated code of the five
  instructions and of a wrapper, MSVC against GCC, would show it).
- The arguments' pushes were not touched. A literal or a local variable pushed as one instruction would take
  one more dispatch from an argument (0.8–0.9% of the private game's instructions each): not tried.
