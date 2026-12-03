# AGS Draconian code style

For all first-party code. It formalises the style the newer upstream code (`Common/util`,
`Common/game`, `Engine/game`, `Compiler/script`) already follows. **[enforced]** rules are checked by
CI; the rest in review.

## Scope

**Third-party code is never reformatted, renamed or linted**, so it can be updated by dropping in
a new version. Each directory below has a `.clang-format` with `DisableFormat: true` and is
`generated_code` in `.editorconfig`:

| Directory | Contents |
|---|---|
| `libsrc/` | allegro (trimmed 4.x), freetype, glm, miniz, mojoAL, sdl_ttf, stb, tinyxml2 |
| `Common/libsrc/`, `Common/libinclude/` | aastr, googletest, ogg/theora/vorbis headers |
| `Engine/libsrc/` | apeg, glad, ogg, theora, vorbis |
| `Editor/scintilla/`, `Editor/AGS.Controls/ScintillaNET/` | Scintilla and its .NET wrapper |
| `Plugins/agslua/` | Lua plugin with bundled Lua/zlib (removal candidate, PLAN.md 7.2) |

A new vendored library gets the same stub, an entry in the `.editorconfig` third-party section and
in `THIRD_PARTY` in `Script/refactor_metrics.py`.

## Tools

| Tool | Version | Config | Used for |
|---|---|---|---|
| clang-format | 19.1.7 (`pip install clang-format==19.1.7`) | `/.clang-format` | C/C++ layout, whole files **[enforced]** (`verify.yml`) |
| clang-tidy | 19.1.0 (`pip install clang-tidy==19.1.0`) | `/.clang-tidy` | C/C++ naming and bug-prone patterns, changed lines (CI gate: PLAN.md 2.4) |
| dotnet format / IDE analyzers | .NET SDK 8+ | `/.editorconfig` | C# layout and naming (suggestions until PLAN.md 6.2) |
| `Script/check_helpers.py` | Python 3.8+ | `KNOWN` in the script | new functions named like a shared helper, comments citing a missing Editor member, changed lines (`prepush.py` stage `helpers`; "Shared helpers" below) |
| `Script/check_layers.py` | Python 3.8+ | `RINGS` in the script, `Script/check_layers_baseline.txt` | the include direction between the engine's rings (`Engine/README.md`): a new include against the rules fails, the baseline only shrinks (`prepush.py` stage `layers`, `verify.yml`) |
| `Script/refactor_metrics.py` | Python 3.8+ | — | progress tracking, `BASELINE.md` |

Use the pinned versions: other clang-format versions format differently, and old system installs
(clang-format 7) don't understand the config.

```sh
# CI's format check (whole files); clang-format -i to fix
git ls-files '*.c' '*.cc' '*.cpp' '*.cxx' '*.h' '*.hpp' '*.inl' | xargs clang-format --dry-run -Werror
# clang-tidy on changed lines, as the CI gate does (needs build/compile_commands.json)
python Script/tidy_diff.py --build build
```

A changed line is one whose code is new: a line that only moved or was copied from a file the change
also touches (a function moved to another file, a renamed file) is not checked again, and a function
that one of those files already had under that name is not checked for size or name (`tidy_diff.py`
docstring).

## C++

**C++17** for all first-party targets. No compiler extensions or platform intrinsics outside
`Engine/platform/*` and `Common/platform/*`.

### Layout **[enforced by clang-format]**

- 4 spaces, no tabs, 120 columns; Allman braces for functions, classes, namespaces and control
  statements.
- Every `if`/`for`/`while` body on its own line. Braces optional for one statement, required if any
  branch of the same `if`/`else` chain has them (a review rule: no clang-tidy setting of
  `readability-braces-around-statements` matches it, so the check is off; the gate's
  `readability-misleading-indentation` catches a second statement indented as if it were in the body).
- Namespace contents not indented; access specifiers at the class's level.
- `Bitmap *bmp`, `const String &name`; short inline members may stay on one line.

```cpp
namespace AGS
{
namespace Engine
{

class Viewport
{
public:
    int GetWidth() const { return _width; }
    void SetSize(int width, int height);

private:
    int _width = 0;
    int _height = 0;
};

} // namespace Engine
} // namespace AGS
```

### Naming (clang-tidy)

| Entity | Style | Example |
|---|---|---|
| Namespaces, classes, structs, enums, type aliases | `CamelCase` | `AGS::Common`, `SpriteCache` |
| Interfaces (pure abstract) | `I` + `CamelCase` | `IStreamBase`, `IGraphicsDriver` |
| Functions and methods | `CamelCase` | `LoadRoom()`, `GetCStr()` |
| Script API implementations | `Type_Member` | `Character_AddInventory()` |
| Parameters, locals | `snake_case` | `max_chars`, `room_index` |
| Private/protected data members | `_camelCase` | `_bufHead`, `_spriteCount` |
| Public data members (structs, PODs) | `CamelCase` | `Capacity`, `Version` |
| Unscoped enum values | `k` + `Type_Value` or `kValue` | `kStream_Read`, `kSeekBegin` |
| Scoped (`enum class`) values | `CamelCase` | `RenderMode::Hardware` |
| `constexpr`/global constants | `k` + `CamelCase` | `kMaxViewports` |
| Macros | `UPPER_CASE`, `AGS_` prefix for new ones | `AGS_PLATFORM_OS_WINDOWS` |
| Files | `snake_case.cpp/.h`, after the main class | `sprite_cache.cpp` |

- **No abbreviations except well-known ones** (`id`, `idx`, `num`, `pos`, `src`, `dst`, `bmp`, `gfx`,
  `cfg`, `str`, `x`/`y`/`w`/`h`). `chaa`, `objj`, `butt`, `guio`, `sds`, `tqs`, `eres`, `scam`,
  `texx`, `widd`, `iit`, `vii`, `charid`, `objid`, `invi`, `newval`, `newwid`, `newhit` are on the `refactor_metrics.py` watchlist and banned in new code
  **[enforced]**: `tidy_diff.py` flags a new variable or parameter so named.
- **One concept, one name:** a `Character*` is `ch` (or `character`) everywhere, not `chaa`,
  `chap`, `chin`, `chinfo`, `char1` or `chi`. Name the concept, not the struct: `ch` stayed right when
  `CharacterInfo` became the definition `CharacterDef` and the engine's character a `Character` (PLAN.md
  5.1a). A definition beside its live object is `def` (`explicit Character(const CharacterDef &def)`); the
  word is not reserved, since `def` is also a default value in older code.
- **Reserved names** mean exactly one thing in first-party code, so a reader never has to check
  **[enforced]** (`tidy_diff.py` flags a variable or parameter so named with another explicit type;
  `auto` is not checked): `ch` = a character (`Character`, its definition `CharacterDef`, the plugin API's
  `AGSCharacter`), `btn` = `GUIButton`. A text character or byte is `c`, a
  playing sound (`SoundClip`, not the `AudioClip` asset) `playback`: `voice` is speech voice-over
  and `channel` a `ScriptAudioChannel`. An index is `<thing>_id` (`char_id`, `obj_id`, `btn_id`,
  `gui_id`, `item_id`), never `charid`, `objn` or the bare name of the thing. Where a file has the
  script handle and the engine's record of one thing, the handle takes the short name
  (`ScriptObject *obj`, `RoomObject &room_obj`). Words are spelled out and separated: `new_value`,
  `new_width`, not `newval`, `newwid`. A name is added here once the code uses it for nothing else.
- Booleans are predicates (`is_visible`, `HasAlpha()`, `_needsRedraw`); functions are verbs, types
  nouns; ambiguous units go in the name (`delay_ms`, `volume_percent`, `speed_fps`). A boolean field takes
  a prefix that says so where the sense allows it (the user, 2026-11-16): `Is` for a state (`IsEnabled`,
  `IsPaletteShared`), `Has` and `Needs` where they fit (`HasSpeechVoice`). An instruction to act
  starts with its verb, which says it already (`ShowPlayerCharacter`, `ProcessIdleThisTime`,
  `KeepScreenDuringInstantTransition`); `Do` is for the rare name that cannot be turned to start with one. This is the engine's convention for its own fields, whatever type holds the flag (a
  region's `IsEnabled` is a `char` that takes a save's byte, a room state's `IsVisited` an `int`); a flag
  that only ever holds 0 or 1 becomes a `bool` when that changes nothing a game or a save can see. The
  script's names are another matter and do not follow (`Region.Enabled`, `game.disable_antialiasing`).
  **A boolean is named for the positive sense** (the user, 2026-11-16): `IsEnabled`, `ShowPlayerCharacter`,
  never `IsDisabled` or `IsPlayerCharacterOff`. A flag that a file, a save or the script holds with the
  negative sense is turned round where it is read from and written to that side, which keeps its old
  polarity (`game.disable_antialiasing` reads `!IsAntialiasingEnabled`); the turn is a behaviour-neutral
  change of its own, with a test, not part of a rename.
- **A field is named for what it does, not for what an older interface calls it** (the user, 2026-11-16): a
  view frame's `speed` is added to the animation's delay, so the field is `Delay`. Where the script's name
  differs, it goes in the trailing comment (`// script: Speed`), as for `Zoom` and `TintLevel`.
- **No new mutable globals.** The existing ones (`game`, `play`, `thisroom`, `croom`, `objs`, ...)
  move into context objects in PLAN.md phase 5; don't mass-rename them before that.

### Headers and includes

- `#pragma once`, not include guards (`__AGS_CN_UTIL__STRING_H` is a reserved identifier).
- **Every header compiles on its own** (include what you use, forward-declare where enough)
  **[enforced]**: `-DAGS_HEADER_CHECK=1` and the `header_check` target (`CMake/HeaderCheck.cmake`).
- Include order **[enforced]** (`SortIncludes: CaseSensitive`, `IncludeBlocks: Regroup`): own
  header; `platform/windows/windows.h` if needed (before any other Windows header); C/C++ standard
  headers; other system and third-party headers (`<SDL.h>`, `<shlwapi.h>`); AGS headers (`"..."`).
  A blank line between groups, each sorted; a `#if` splits a group, so conditional includes stay.
- **No `using namespace` in headers**; in `.cpp` files only after all includes.
- No `extern` declarations in `.cpp` files: a global belongs in its owning module's header, declared
  once, and the `.cpp` that defines it includes that header so the compiler compares the two types.
  **[enforced]** in `Engine/`: `Script/check_layers.py` (an `extern` in a source file hides a dependency
  from the ring rules).
- **An include can change code.** `TRUE` is 1 in `<windows.h>` and -1 in Allegro, each defined only if
  the other was not included first; adding an include that brings Allegro into a file with Windows
  calls turned `SetRenderState(..., TRUE)` into `-1` in the Direct3D drivers [5.1 step 1]. Such a file
  includes `platform/windows/windows.h` ahead of the AGS headers, and a commit that only adds includes
  is still checked with `compare_objects.py`.

### Memory, strings and types

- Ownership is `std::unique_ptr` / `std::shared_ptr`; no new raw `new`/`delete`, `new[]`/`delete[]`,
  `malloc`/`free`. Raw pointers and references are non-owning.
- `AGS::Common::String` (`std::string` where there are no engine dependencies), formatted with
  `String::FromFormat`; no new `char buf[N]` + `sprintf`/`strcpy`/`strcat`.
- `nullptr`, never `NULL` or `0`; `override` on every override, `final` where not meant to be
  extended; `enum class` unless the values are `|`-combined flags.
- `auto` when the type is obvious from the right-hand side or an iterator; no C-style casts.
- Fixed-width integers (`int32_t`, `uint8_t`) for anything serialized (game data, saves, the
  script ABI); plain `int` / `size_t` elsewhere.
- A definition or state struct (`XDef`, `XState`; PLAN.md 5.1a) is an **aggregate**: public data members with
  initializers, no constructor written out, no virtual function. Each data member has one row in the struct's
  field table, which is in its source file (`util/field_table.h`: `Field<&CharacterState::Z>("Z")`, with
  `FieldRole::Derived` for a field computed from others, `OpaqueField` for a cache or a pointer), and the
  struct declares `static AGS::Common::FieldTable<X> Fields();`, which returns the table with its name
  (`return {"X", kXFields};`). The `static_assert(FieldsCoverStruct(...))`
  under the table fails the build for a field without a row **[enforced]**. A row says what the field is and
  nothing else: its default is the member initializer, and what happens when it changes stays in functions
  (RUNTIME-SPLIT.md 6). Every `XDef` and `XState` has its table but `RoomDef` and `GameDef`.
- **A table's name and a row's name are a part of the save format** (PLAN.md 5.12): a save holds a struct as a
  record of its `Saved` rows under those names, so both stay when the C++ type or member is renamed, and no two
  tables have the same name. A change of what a save holds (a `Saved` row added, dropped or renamed, a role
  that changed, a block's layout) takes `kSaveRev_Current` up by one (`Engine/game/save/savegame.h`) and the
  snapshot `Engine/test/data/save_schema.txt` is written again (`SaveSchema.MatchesTheSnapshot` says how)
  **[enforced]** by that test; a meaning that changes under an unchanged name and type is the case no test
  sees: it also needs a step in `UpgradeRestoredGame`.

### Shared helpers

Before writing a function that works on text, bytes, paths or files in general (nothing in it is about
the task at hand), look for it: `grep -rn "<the word>" Common/util Common/data/data_helpers.h`. Four
reviews of upstream PR #3190 asked for the same thing: a private `UnescapeText` next to
`StrUtil::Unescape`, `EscapeText` and `EscapeUnescapedQuotes` that belonged in `StrUtil`, a second
`WriteTRA` next to the first.

- The shared function is used. Where it falls short it is **extended** (a parameter, a case), with a
  test in `Common/test`, not copied with one line changed.
- A new function that is general goes into the shared header from the start, with its test. A
  file-local `static` helper is for what only that file can need.
- The same holds for a second reader or writer of a format: one function, two callers. If the input
  differs, convert the input.
- `Script/check_helpers.py` (prepush stage `helpers`) reports a new function named like a shared one
  and lists the candidates; a function that moved from a file the change touches is not new. It
  reads names only, so it reminds, it does not prove. An accepted finding goes into its `KNOWN`
  table with the reason. `--all` lists the whole tree.

| For | Look in |
|---|---|
| escape and unescape, quotes, key=value, split keeping quoted parts, wildcards, number parsing, enum names, length-prefixed and C strings in streams | `util/string_utils.h` (`StrUtil`) |
| trim, split, replace, compare without case, starts and ends with, sections | `util/string.h` (`String`), `util/string_compat.h` |
| UTF-8 decode, encode, step, lower and upper case, white space; count, skip, compare and find as the script's strings read text (`...Lenient`) | `util/utf8.h` (`Utf8`), `StrUtil::ConvertUtf8To*` |
| join, parent, file name, extension, compare and fix up paths | `util/path.h` (`Path`) |
| exists, delete, copy, open, temporary files, list and create directories | `util/file.h` (`File`), `util/directory.h` (`Directory`) |
| read or write a text file by lines, a buffer as a stream | `util/textstreamreader.h`, `textstreamwriter.h`, `memorystream.h` |
| base64, LZW, deflate | `util/compress.h`, `util/deflatestream.h` |
| byte order, bit flags, clamp, rounding | `util/bbop.h`, `util/math.h` |
| text encryption of game data, macro tokens, script API level names | `data/data_helpers.h` |
| INI files, command line options | `util/ini_util.h`, `util/cmdlineopts.h` |

### Functions and control flow

- New and rewritten functions stay under **4 levels of nesting and 7 parameters**
  (`readability-function-size`); early returns over nested `if` pyramids; no new `goto`.
- **A function's length is not limited** (the user, 2026-11-22). A long function that reads from top to bottom
  stays whole: its order of events is on the page. A piece becomes a function of its own when it is used in
  more than one place, when it needs a test of its own, or when that ends state shared across a long stretch;
  never to reach a line count, and not as a helper called once that the reader has to look up. A long stretch is
  made readable in place: a comment per section, a scoped block for the locals of one section, early returns.
- **No new `quit()` in library-level code** (`Common/`, engine subsystems): return `HError` /
  `HGameFileError`, or log and recover. Only the top-level engine loop decides to abort.
- A script API function is a plain function, `Type_Member` (or better a member of the engine object), in the
  domain file under `Engine/game/`, declared in its header. One row of the table in
  `Engine/game/script_api/<type>_api.cpp` binds it: `ScMethod<&Character_AddInventory>("Character::AddInventory^2")`
  when its first parameter is the object the script calls it on, `ScStatic<&Random>("Random")` when there is
  none. The binder (`script/script_binder.h`) makes the wrapper the VM calls from the function's signature, so
  there is no wrapper to write. Where the script expects something the signature does not say, the row says so
  with a tag (`ScVoidResult`, `ScBoolArg<1>`; the list is in `script_binder.h`). A function whose last parameter
  is a formatted text is bound with `ScMethodFormat` or `ScStaticFormat` and a C variadic `ScPl_*` function for
  plugins. An `Sc_*` function is written by hand only for what no row can say (`Sc_System_Log`).

### Portability

MSVC is the local compiler; each rule is a CI break it let through (LOG.md task in brackets).

- Include what you use, C library names too (`size_t`, `time_t`, `assert`): libstdc++ and libc++ have
  fewer transitive includes [2.6, 2.8].
- No `std::filesystem` (macOS 10.9 target); use `Directory`, `File`, `Path` [1.3].
- A target using `std::thread` links `Threads::Threads` (glibc before 2.34) [3.2].
- No reference to an in-class `static const` without a definition (`EXPECT_EQ(String::NoIndex, x)`):
  GCC and Clang fail to link; write `EXPECT_TRUE(x == String::NoIndex)` [7.1o].
- A type trait that requires an enum (`std::underlying_type`) is asked of enums only (`if constexpr
  (std::is_enum_v<T>)`), never in a SFINAE test of any type: GCC 8 fails on `int` instead of discarding the
  specialization [push of 5.13].
- No comparison of two different functions' addresses in a constant expression (a `constexpr` table deduplicated by
  function pointer): GCC before 12 rejects it; make the result `const` [push of 5.13]. GCC 8 and 11 are reproduced
  locally with the builder image and an `ubuntu:22.04` container in WSL's Docker (LOG.md "The push of 5.1a step 5
  and 5.13").
- No fixed-function GL (`glColor4f`) in code built as GLES2 (`ogl_graphics_driver.cpp`) outside a desktop `#if` [0.4].
- Repo-wide edits reach code Windows does not compile (`platform/` other than `windows`, `*_posix.*`,
  `#if` branches) [2.5]: run `prepush.py`'s `emscripten` stage; check macOS, iOS, Android and FreeBSD
  code by hand.

### Performance

A change that is not meant to make something faster must not make it slower in the builds given to
users: MSVC Release (`/O2`), GCC and Clang Release (`-O3`, LTO). Debug builds are used internally only
and do not count (2026-11-06). A fix for a sanitizer report, a warning or a lint finding is such a
change. What the first case taught is marked [1.5b-3] (LOG.md).

- **Hot paths:** the script VM (`Engine/script/`) and what it calls per instruction; the loops over
  pixels (`Common/gfx/`, `Engine/gfx/`, `Engine/game/render/draw*`); `Common/util/` (memory, streams, `String`,
  the decompressors); the sprite cache; audio decoding and mixing (`Engine/media/audio/`). The commit
  message of a change there says what it costs in the Release builds and how that was measured.
- **Measure the objects that use the code, not the code on its own.** `compare_objects.py` names the
  objects whose code changed (it builds MinSizeRel, which nobody runs: it shows where to look, not the
  cost); compare their disassembly built as Release, or benchmark before and after. The
  `Memory::Read/Write` helpers compiled to the same code on their own with GCC `-O3` and to a different
  `ScriptExecutor::Run` once inlined [1.5b-3].
- **A cost is the user's decision:** report the numbers (which build, ns or percent, which path) and
  stop there.
- **Optimizers differ** [1.5b-3]: MSVC does not merge a value composed from bytes into one load
  (`(b[3] << 24) | ...` is ten instructions at `/O2`, one with GCC and Clang at `-O2`); a `memcpy` of
  constant size is one load or store at `/O2` and `-O1`, but a call with MSVC at `/O1`, and a checked
  call with GCC's `_FORTIFY_SOURCE=3` (Ubuntu's default) when the size of the destination is known.
- **An integer at an address that may be misaligned** is read and written with `Memory::ReadInt32` and
  its siblings (`util/memory.h`): they go through the unaligned types of `platform/types.h`, which are
  defined behaviour and the same load or store as the cast pointer they replace [1.5b-3].
- A new allocation, `String` or container copy, virtual or `std::function` call, lock or log line
  inside a loop over pixels, script instructions, samples or bytes is a behaviour change to measure,
  not a detail of a refactoring.

### Comments

- Say **why**, or what isn't obvious; don't repeat the code. **A declaration gets a comment only when it has
  a contract its name and signature do not show** (a plain `//` block above it in the header, no Doxygen): a
  sentinel, unit or range (`0 means no image`, `in game ticks`), ownership or lifetime (`the caller frees it`,
  `valid until the next room load`), a precondition or order, a side effect a caller would not expect (`also
  marks the GUI for redraw`), what happens on failure, or why. A function without a comment is normal.
  *The test:* cover the comment and read the declaration; if the comment could have been written from the name
  and signature alone, it goes (`// Tells if the point lies within the bitmap` over `IsOnBitmap(x, y)`).
  - **Trim rather than keep or delete:** `// Get bitmap's mask color (transparent color)` becomes
    `// The transparent color`.
  - **Doubt cuts both ways:** an existing comment one is unsure of stays (it may be the only place that says a
    case exists); a new one one is unsure of is not written.
  - **No comment for symmetry:** one function of a group needing a comment does not give its neighbors one.
  - A comment that only makes up for a bad name stays, and the name is reported (4.2 renames functions).
  - Section banners stay (the user, 2026-12-02), as do field comments that give a unit, a sentinel or the
    script's name.
- **Worth a comment:** an order or invariant the code depends on, a tie to code elsewhere, something
  kept for the compatibility contract (name it: "C3, script ABI"), a hot path that was measured. The
  best one says what breaks if the line changes.
- **No commented-out code**; no changelogs, author initials or dates ("CJ: fixed for 2.61").
- **Describe the code, not the change:** no "now uses X", "moved from Y", "fixed the crash", "no longer
  needed". What a commit did goes in its message; the comment must still read true in a year.
- **Comments move with their code:** a refactoring keeps the why-comments of what it moves or
  rewrites, reworded where needed. One is deleted only when its reason is gone, not because the code
  around it changed.
- **A comment and its code disagree:** trust neither. `git log -S`, blame or a test decides which is
  right, then the other is fixed.
- `// FIXME:` = wrong or unreliable in some case (say which); `// TODO:` = works, could be better
  (say what and why). `HACK` becomes `FIXME`; a `CHECKME` is answered in PLAN.md 3.6 or becomes a
  `TODO`.
- **A stale comment is a bug:** fix or delete it in the commit that makes it stale.
- Keep the license header block at the top of every file.

### Tests

- GoogleTest, in the module's `test/` folder, as `<unit>_test.cpp`; names
  `TEST(Unit, BehaviourUnderCondition)` (`TEST(SpriteFile, ReadsCompressedLzwSprite)`).
- A bug fix comes with a test that fails without it, or the commit message says why it can't.
- A case with deliberately invalid input runs only under `NDEBUG` (`GTEST_SKIP()` otherwise): debug
  builds assert on it [1.3].
- A test's comments say what "Comments" below cannot ask of a declaration: what the file covers and leaves out
  (its header), why an expected value is right, and which bug a case guards against (the regression it pins).
  These stay even when they read like history. A comment that only names the step (`// Test Set` over the `Set`
  calls) goes when the test is edited; tests get no comment pass of their own (PLAN.md 4.5).

## C# (Editor)

Layout and naming are in `/.editorconfig`, mirroring the existing code:

| Entity | Style | Example |
|---|---|---|
| Types, methods, properties, events, enum members | `PascalCase` | `RoomsComponent`, `LoadProject()` |
| Interfaces | `I` + `PascalCase` | `IEditorComponent` |
| Private/protected fields | `_camelCase` | `_game`, `_editorExePath` |
| Constants | `UPPER_SNAKE_CASE` | `LOCK_FILE_NAME` |
| Parameters, locals | `camelCase` | `roomNumber` |

- Allman braces, also for one-line bodies; `var` only when the type is visible on the right.
- **No empty catch:** catch specific types and log or show the error (122 catch-alls today,
  BASELINE.md).
- No new uses of the static `Factory` locator: constructor parameters (PLAN.md 6.4).
- Anything that doesn't need WinForms goes in a class that doesn't reference
  `System.Windows.Forms`, so it can be tested and shared with another UI.

## Commits

Extends `CONTRIBUTING.md` (one program per commit, prefixes like `Engine:`, 72-character title):

1. **Mechanical and behavioural changes never share a commit**: a commit is format-only,
   rename-only, move-only, delete-only, or a behaviour change.
2. Titles name the kind: `Engine: [rename] chaa -> ch in character.cpp`, `Common: [format] util/`,
   `Engine: [move] route_finder -> game/navigation/`.
3. Every format-only commit's hash goes into `.git-blame-ignore-revs`.
4. Format-only and rename-only commits are checked by **comparing object code** with
   `Script/compare_objects.py`: it builds both revisions (optimized, no debug info, no LTO) in one
   worktree and build directory under `.compare/` and compares every object file.

   ```sh
   python Script/compare_objects.py HEAD          # uncommitted changes against HEAD
   python Script/compare_objects.py HEAD~1 HEAD   # the last commit
   ```

   The result must be "mechanical change". The first run is a full build; later runs rebuild only
   what changed. Formatting, comments, renamed locals or parameters and meaning-preserving include
   reorders give **identical** objects; `*_test.cpp` objects are reported separately and tolerated
   (the test macros record `__LINE__`; asserts don't matter under `NDEBUG`); renaming a function,
   type or global, or changing a string literal, changes objects **by design**, so review such a
   commit as a code change. A `[delete]` commit of unreferenced functions must get "deletion: N
   functions removed, 0 changed, 0 added (mechanical)": the changed objects lost those functions and
   nothing else (MSVC only; data such as string literals is not compared). A `[move]` commit that
   moves or renames source files must get "move: K objects moved, code identical (mechanical)": each
   moved object is paired with its old one through `git diff -M`, or through `--map <tsv>` (old path,
   tab, new path) where git guesses wrong, and has the same code. A `[move]` commit of functions
   between files must get "move: N functions moved between objects, 0 changed, 0 added, 0 removed
   (mechanical)": the functions of the changed, added and removed objects are the same before and
   after, with the same code, and an ordinary function has exactly one copy before and after. Both
   are MSVC only and compare code, not data: the `Register*API` tables are covered by the engine
   tests `ScriptExports.*`.

   **Fields of a struct are renamed with `Script/rename_fields.py`**, never by a text replacement
   (`x`, `flags`, `view` and `name` are fields of many structs): a map file of
   `Struct::old_name<TAB>NewName` lines, the struct being the one that declares the field; the tool
   resolves every reference through libclang over the build's `compile_commands.json`, refuses a
   new name that a parameter would capture or that would hide a type, and lists what it cannot
   rewrite (a macro body, a dependent expression in a template, comments, code no unit compiles).
   The result is a `[rename]` commit with identical objects (a field's name is in no symbol). A
   rename of a **type** is proved another way, since the type is in the symbols: the commit must
   equal a whole-word replacement of its parent, shown with a script, and the commits after it are
   compared with objects again.

   ```sh
   .compare/renameenv/Scripts/python.exe Script/rename_fields.py --build .tidy/build --map fields.tsv --dry-run
   ```
5. Every commit builds and passes the tests.
