#!/usr/bin/env python3
"""
Runs locally what the CI would otherwise discover after a push (docs/refactor/PLAN.md, 2.8).

    python Script/prepush.py                  # every stage but the on-demand ones
    python Script/prepush.py --auto           # the stages that the changed files need: before a push
    python Script/prepush.py --auto --quick   # of those, the ones for a step of the work (see --quick below)
    python Script/prepush.py --auto --dry-run # which those are, and why, without running them
    python Script/prepush.py --rerun-failed   # the stages that did not pass in the last run, after a fix
    python Script/prepush.py --only format,build
    python Script/prepush.py --skip msbuild   # the long one
    python Script/prepush.py --only sanitizers
    python Script/prepush.py --only fuzz --fuzz-seconds 1800
    python Script/prepush.py --list

Stages, in the order they run. The first five read the sources and build nothing: all of them run, and
if one fails the stages that build do not start (they are reported as STOPPED; --keep-going runs them
anyway). Among the stages that build, a failed one does not stop the later ones; the summary lists all.
  format   clang-format 19.1.7 --dry-run -Werror over every tracked C/C++ file, as format.yml does
  helpers  the lines that differ from the upstream branch (Script/check_helpers.py, STYLE.md "Shared
           helpers"): a new function named like one of Common/util, and a comment that cites a member
           the Editor's class does not have; no build needed
  layers   the direction of the #include lines between the rings of the engine (Script/check_layers.py,
           PLAN.md 5.3) against the baseline of known violations, which may only shrink, and no extern
           declaration in a source file of the engine (PLAN.md 5.1); no build needed
  buildlists  the source lists of the .vcxproj against the CMake targets of the build stage's tree
           (Script/check_build_lists.py, PLAN.md 3.2c), as the CI's Windows job does; configures the tree
  tidy     clang-tidy 19.1 on the lines that differ from the upstream branch (Script/tidy_diff.py, 2.4):
           naming and size rules for new code only; the compile_commands.json of the configured tree is
           the input, so it runs before the build (it is the stage that fails most: PLAN.md 2.9f)
  build    CMake + Ninja (MSVC) Release build with tools and tests, then ctest
  headers  the header_check target with MSVC (the CI's Windows job)
  libcxx   the headers again with clang + libc++ from emsdk, POSIX target, no transitive includes:
           the stand-in for the CI's clang job (Script/header_check_libcxx.py)
  emscripten  the engine built with emcc from emsdk, as Emscripten/build.sh does (the CI's Emscripten job):
           Clang and libc++ compile and link the OpenGL ES 2 renderer and the non-Windows branches that
           MSVC never sees; then the sources with Linux-only branches (acpllnx.cpp, library_posix.h, ...)
           are syntax-checked by the same compiler told that it is Linux. Not covered: macOS, iOS,
           Android and FreeBSD code
  linux    the CI's "Linux (GCC)" job (Script/linux_jobs.sh gcc): GCC build with warnings as errors,
           header check and ctest. On Windows it runs in a WSL 2 distro, on a copy of the working tree
  editorcore  the CI's "Editor (.NET, Linux)" job (Script/linux_jobs.sh editor): the editors' C library
           (Editor/Native), the tests of the editor's model and core, which load it, then those of the
           Avalonia front end, built for net10.0 and run on Linux,
           where a path, a line end and an open file are not Windows'. In the WSL 2 distro as `linux`; needs
           the .NET 10 SDK there
  avalonia the Avalonia front end (Editor/AGS.Editor.Avalonia, in no solution) and its headless tests,
           which `dotnet build` builds and `dotnet test` runs, for net10.0: on Windows into
           .tidy/prepush/msb as `msbuild`, elsewhere in place. Needs the .NET 10 SDK
  msbuild  the solutions the CI builds (Compiler.Lib, Tests, Engine, Tools, Compiler.App, Editor.Full;
           x64 Release) with their test runners, into .tidy/prepush/msb so that the PDBs of the
           regular Solutions/.build are not overwritten; after the editor's solution, `dotnet build` for
           what MSBuild.exe does not build (EDITOR_DOTNET_BUILDS; needs the .NET 10 SDK), then the
           editor's NUnit tests

--auto (PLAN.md 2.9) runs only the stages that the changed files need: the paths that differ between
the base revision and the working tree (the unpushed commits, the uncommitted and the untracked files;
--base names another revision, which the `tidy` and `helpers` stages then diff against too) are
matched against AUTO_RULES below. A change to the editor's C# code
needs `msbuild` alone (with `editorcore` and `avalonia` when it is the model's, the core's or their
tests'; the Avalonia front end's needs `avalonia` and `editorcore`, not `msbuild`), one to
the tools everything but `emscripten`, one to Common or Engine every stage but `editorcore`; a path no rule knows needs every stage. It prints the choice with a path that caused it, and
the changed files that no stage verifies (workflows, packaging, most scripts). Without --auto nothing
is left out: use that after a repository-wide change, or when the rules may not fit. The `msbuild`
stage builds the solutions that the changed paths need (MSBUILD_RULES): the editor's solution compiles
no file of the engine, and the engine's none of the editor.

--quick (PLAN.md 2.9f) is for a step of the work, not for a push: it leaves out the stages that compile
the same code a second time with another compiler, build system or operating system (`libcxx`,
`emscripten`, `linux`, `editorcore`, `msbuild`: QUICK_LEAVES_OUT), which found 10 failures of their own in 378 runs and 14 hours (2026-11-04
to 22). Two cases keep such a stage: a path that no quick stage builds (the editor's code keeps
`msbuild`, which runs the same tests on Windows, and not `editorcore`; Emscripten/ keeps `emscripten`;
`avalonia` does not count, it runs the front end's tests alone), and a Common, Engine or Plugins file with code that MSVC
does not compile (a platform directory other than windows, a file with a platform #if), which keeps
`emscripten`: its Clang compiles the non-Windows branches and syntax-checks the Linux ones, without
WSL. The summary names what was left out; a push still needs the run without --quick.

--rerun-failed runs the stages that did not pass in the last run (failed, not run, stopped), with that
run's base and solutions: for the run after a fix, which need not repeat what passed. A fix that could
break a stage that had passed needs a whole run; the one before the push is one.

On demand, with --only (analysis.yml; PLAN.md 1.5b):
  sanitizers  the ASan + UBSan build of tools, engine and tests, the unit tests and the auto-test game
           (Script/linux_jobs.sh sanitizers); fails on any finding, leaks included
  coverage    the clang coverage build and the same runs; prints the table per directory
  fuzz        the save reader's fuzz target (Engine/test/save_fuzz.cpp: libFuzzer, ASan, UBSan) for
           --fuzz-seconds (default 1800) with --fuzz-jobs processes (default 1), from the seeds that
           engine_full_test writes and the corpus that earlier runs grew (Script/linux_jobs.sh fuzz);
           fails on a finding, which it names

Needs: Visual Studio 2022 with the C++ workload, Python, and for the optional parts clang-format
(--clang-format, $AGS_CLANG_FORMAT, .compare/cfenv or PATH; the version is checked), clang-tidy
(--clang-tidy, $CLANG_TIDY, .compare/cfenv or PATH; pip install clang-tidy==19.1.0), emsdk ($EMSDK or
--emsdk) and C:\\Lib (Windows\\setup_ags_build_deps.bat). A stage whose tool is missing is reported
as NOT RUN and makes the exit code non-zero: "not verified" is not "passed". Build trees live in
the git-ignored .tidy/prepush. Stages that do not apply to the platform are skipped silently.

The Linux stages need a WSL 2 distro (--wsl-distro, $AGS_WSL_DISTRO, default Ubuntu-24.04, the CI's
ubuntu-latest) with what Script/linux_jobs.sh lists (`editorcore`: the .NET 10 SDK, on PATH or in
~/.dotnet). The working tree, uncommitted and untracked
files included, goes there as a commit under refs/prepush/worktree (no branch or index changes),
checked out in ~/ags-draconian; the build trees are in ~/build. On Linux the stages run in place,
with the build trees in .tidy/prepush/linux.

Exit code 0 only if every selected stage passed.
"""
import argparse
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
sys.path.insert(0, os.path.dirname(__file__))
import tidy_diff  # noqa: E402

CLANG_FORMAT_VERSION = '19.1.7'
WORK = os.path.join(REPO, '.tidy', 'prepush')
BUILD = os.path.join(WORK, 'build')
EMS = os.path.join(WORK, 'ems')
# The targets marked ags_warning_free() fail on a warning (PLAN.md 1.5), as in the CI
WERROR = '-DAGS_WARNINGS_AS_ERRORS=ON'
# No precompiled header (PLAN.md 2.10b): a missing #include must fail here, and clang-tidy and the libc++
# check read the compile database, which would carry the precompiled header's flags
NO_PCH = '-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON'
MSB = os.path.join(WORK, 'msb')
CHECK_BUILD_LISTS = os.path.join(REPO, 'Script', 'check_build_lists.py')
SOURCE_GLOBS = ['*.c', '*.cc', '*.cpp', '*.cxx', '*.h', '*.hpp', '*.inl']
SOLUTIONS = ['Compiler.Lib', 'Tests', 'Engine', 'Tools', 'AGS.Editor.Full']  # Tools.sln builds agscc too
# The test programs that a solution builds, run after it
TEST_RUNNERS = {'Compiler.Lib': ['Compiler.Lib.Test.exe'],
                'Tests': ['Common.Lib.Test.exe', 'Engine.App.Test.exe', 'Engine.Full.Test.exe', 'Tools.Test.exe',
                          'EditorNative.Test.exe']}
# What `dotnet build` builds after AGS.Editor.Full, into the same folders: (project, framework). Visual Studio
# 2022's MSBuild.exe cannot build for net10.0 (Editor/Directory.Build.props, AgsLibraryFrameworks)
EDITOR_DOTNET_BUILDS = [('Editor/AGS.Editor.Core.Tests/AGS.Editor.Core.Tests.csproj', 'net10.0')]
# The editor's NUnit assemblies under .test/x64/Release: the editor's tests, and those of the model and the core
# (Editor/AGS.Editor.Core.Tests) for .NET Framework, built by AGS.Editor.Full, and for .NET
EDITOR_TESTS = ['AGS.Editor.Tests.dll', 'AGS.Editor.Core.Tests.dll', os.path.join('net10.0', 'AGS.Editor.Core.Tests.dll')]
# The avalonia stage: the project of the front end's tests, whose build builds the program; on Windows the
# tests are in .test/x64/Release/Avalonia/net10.0
AVALONIA_TESTS = 'Editor/AGS.Editor.Avalonia.Tests/AGS.Editor.Avalonia.Tests.csproj'
# --auto: (pattern of a repository path, the solutions of the msbuild stage that a change there needs). The first
# pattern found decides; a path with none needs every solution. From what each solution compiles: Tests and
# Engine are Common.Lib, Engine.App and the test projects; the editor's is Common.Lib and the editor's own
# projects, no file of the engine (NativeDLL.vcxproj), and its tests start the tools. The Avalonia front end is
# in no solution: AUTO_RULES gives its paths to `avalonia`, never to `msbuild`.
MSBUILD_RULES = [
    (r'^Editor/AGS\.Editor/Resources/agsdefns\.sh$', SOLUTIONS),
    (r'\.(vcxproj|sln|props|targets)$', SOLUTIONS),
    (r'^Engine/', ['Tests', 'Engine']),
    (r'^Editor/Native/', ['Tests', 'AGS.Editor.Full']),
    (r'^Editor/', ['Tools', 'AGS.Editor.Full']),
]
STAGES = ['format', 'helpers', 'layers', 'buildlists', 'tidy', 'build', 'headers', 'libcxx', 'emscripten', 'linux', 'editorcore',
          'avalonia', 'msbuild']
# The stages that read the sources and build nothing. They run first, and a failure there stops the run
# before the stages that build (--keep-going): of 252 runs, 41 failed in tidy alone and built everything.
CHECKS = ['format', 'helpers', 'layers', 'buildlists', 'tidy']
# --quick leaves these out: another compiler, build system or operating system for code that a quick stage has
# compiled (`editorcore`: the tests that `msbuild` runs on Windows)
QUICK_LEAVES_OUT = ['libcxx', 'emscripten', 'linux', 'editorcore', 'msbuild']
# Run only when named in --only: long, and a report more than a gate (analysis.yml is on demand too)
ON_DEMAND = ['sanitizers', 'coverage', 'fuzz']
# --auto: (pattern of a repository path, the stages a change there needs, what no stage verifies or None).
# The first pattern found in a path decides. Added to what the rule says: `format` for a C or C++ file,
# `tidy` and `helpers` for one that clang-tidy checks (tidy_diff.is_checked). The stage lists rest on what each build
# reads: the Emscripten build reads Common, Engine, Plugins and the libraries, nothing under Compiler or
# Tools (`ninja -t deps`); MSBuild reads no CMake file; only MSBuild builds the editor, but for the Avalonia front
# end, which `dotnet build` builds (`avalonia`, and `editorcore` on Linux) with the model, the core and a file of
# their tests; the tests of the compiler and the tools read the script API header; the tests of the editor's model
# and core, which `editorcore` runs on Linux, read the sample project of Tools/test/data and
# Tools/data/agf_elements.txt, the front end's the sample project.
SOURCE_EXTENSIONS = tuple(g[1:] for g in SOURCE_GLOBS)
COMPILED = ['layers', 'build', 'headers', 'libcxx', 'emscripten', 'linux', 'msbuild']
CMAKE_BUILDS = ['build', 'headers', 'libcxx', 'emscripten', 'linux']
NOT_IN_THE_WEB_BUILD = ['build', 'headers', 'libcxx', 'linux', 'msbuild']
AUTO_RULES = [
    (r'^docs/|\.md$|^\.git-blame-ignore-revs$|^\.github/ISSUE_TEMPLATE/|^(License|Copyright|Changes)\.txt$', [], None),
    (r'^\.github/', [], 'workflows: actionlint, and a probe branch for the jobs only CI runs'),
    (r'(^|/)CMakeLists\.txt$|^CMake/|\.cmake$', CMAKE_BUILDS + ['buildlists'], None),
    (r'\.vcxproj$', ['buildlists', 'msbuild'], None),
    (r'\.vcxproj\.filters$', [], None),  # the IDE's tree of folders: no build reads it
    (r'(^|/)(libsrc|libinclude)/', ['build', 'emscripten', 'linux', 'msbuild'], None),
    (r'^Editor/AGS\.Editor/Resources/agsdefns\.sh$', NOT_IN_THE_WEB_BUILD, None),
    (r'^Editor/AGS\.Editor\.Avalonia(\.Tests)?/', ['editorcore', 'avalonia'], None),
    # The editors' C library: CMake builds it with the tools (its tests run in `build` and `linux`), MSBuild in the
    # editor's solution and in Tests.sln; the tests of its C# wrapper, in the core's, load it (`msbuild` on Windows,
    # `editorcore` on Linux)
    (r'^Editor/Native/', NOT_IN_THE_WEB_BUILD + ['editorcore'], None),
    (r'^Editor/(AGS\.Types|AGS\.Editor\.Core|AGS\.Editor\.Core\.Tests)/|^Editor/Directory\.Build\.props$'
     r'|^Solutions/AGS\.OutputPaths\.props$', ['editorcore', 'avalonia', 'msbuild'], None),
    (r'^(Editor|Solutions)/', ['msbuild'], None),
    (r'^(Common|Engine|Plugins)/', COMPILED, None),
    (r'^Tools/test/data/', NOT_IN_THE_WEB_BUILD + ['editorcore', 'avalonia'], None),
    (r'^Tools/data/agf_elements\.txt$', NOT_IN_THE_WEB_BUILD + ['editorcore'], None),
    (r'^(Compiler|Tools)/', NOT_IN_THE_WEB_BUILD, None),
    (r'^Emscripten/', ['emscripten'], None),
    (r'^Script/linux_jobs\.sh$', ['linux', 'editorcore'], None),
    (r'^Script/(tidy_diff|refactor_metrics)\.py$', ['tidy'], None),
    (r'^Script/header_check_libcxx\.py$', ['libcxx'], None),
    (r'^Script/check_build_lists\.py$', ['buildlists'], None),
    (r'^Script/check_helpers\.py$', ['helpers'], None),
    (r'^Script/check_layers(_baseline)?\.(py|txt)$', ['layers'], None),
    (r'^Script/', [], 'scripts: no stage runs this one'),
    (r'^ci/', [], 'CI support files: the on-demand stages, or a CI run'),
    (r'^(Android|iOS|OSX|Windows|debian)/', [], 'platform packaging: a full CI run (ci.yml, macos.yml)'),
    (r'^\.clang-format$', ['format'], None),
    (r'^\.clang-tidy$', ['tidy'], None),
    (r'^\.(gitignore|editorconfig)$', [], None),
]
# --quick: a Common, Engine or Plugins file with code that MSVC does not compile, by its directory or by a
# platform condition in its text. The `build` stage proves little about such a file, so `emscripten` stays.
NOT_WINDOWS_PATH = re.compile(r'(^|/)platform/(?!windows/|base/)[^/]+/|_(posix|unix)\.')
NEW_SIDE = re.compile(r'@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@')
PLATFORM_BRANCH = re.compile(r'AGS_PLATFORM_(OS|IS)_|AGS_PLATFORM_(MOBILE|DESKTOP)|AGS_OPENGL_ES2|AGS_HAS_OPENGL|GL_ES'
                             r'|__linux__|__APPLE__|__ANDROID__|__EMSCRIPTEN__|_WIN32|_MSC_VER|__GNUC__|__clang__')
# What the last run chose and how each stage ended, for --rerun-failed
LAST_RUN = os.path.join(WORK, 'last_run.json')
# The Linux stages on Windows: the distro, the clone in its home directory, the snapshot of the working tree
WSL_DISTRO = 'Ubuntu-24.04'
WSL_CLONE = 'ags-draconian'
WSL_REF = 'refs/prepush/worktree'
# Script/linux_jobs.sh editor: its exit code without a .NET SDK
NO_DOTNET_SDK = 3
# The row of Script/coverage_summary.py with the number for the whole tree
COVERAGE_TOTAL = '| **Total** |'
# The emscripten stage's syntax check of the Linux branches: what marks a file as having one (platform.h
# only defines the macros), a compile statement of build.ninja, and the header that needs desktop OpenGL
LINUX_BRANCH = re.compile(r'AGS_PLATFORM_OS_LINUX|AGS_PLATFORM_IS_XDG_UNIX|__linux__')
LINUX_SKIP = 'Common/platform/platform.h'
COMPILE_BLOCK = re.compile(r'^build (\S+): CXX_COMPILER__(?:engine|common)_\S+ (\S+)[^\n]*\n((?:  [^\n]*\n)+)', re.M)
VARIABLE = re.compile(r'^  (\w+) = (.*)$', re.M)
DESKTOP_GL_HEADER = 'ogl_headers.h'

args = None
_msvc = None
_wsl = None
# The solutions the msbuild stage builds: every one, unless --auto or --rerun-failed found that fewer are needed
_solutions = SOLUTIONS


class NotRun(Exception):
    """A stage cannot run here (missing tool): reported, and fails the script."""


def log_path(stage):
    os.makedirs(WORK, exist_ok=True)
    return os.path.join(WORK, stage + '.log')


def run(stage, cmd, env=None, cwd=None, shell=False):
    """Runs a command with its output in .tidy/prepush/<stage>.log (appended); raises on failure."""
    with open(log_path(stage), 'a', encoding='utf-8', errors='replace') as log:
        log.write('$ %s\n' % (cmd if isinstance(cmd, str) else ' '.join(cmd)))
        log.flush()
        r = subprocess.run(cmd, env=env, cwd=cwd or REPO, stdout=log, stderr=subprocess.STDOUT, shell=shell)
    if r.returncode != 0:
        raise subprocess.CalledProcessError(r.returncode, cmd if isinstance(cmd, str) else cmd[0])


def msvc():
    global _msvc
    if _msvc is None:
        if os.name != 'nt':
            raise NotRun('the MSVC stages need Windows')
        import compare_objects as co
        try:
            env = co.msvc_env()
        except SystemExit as e:
            raise NotRun(str(e))
        env.pop('CFLAGS', None)
        env.pop('CXXFLAGS', None)
        _msvc = (env, co.tool)
    return _msvc


def find_clang_format():
    cands = [args.clang_format, os.environ.get('AGS_CLANG_FORMAT')]
    for sub in ('Scripts/clang-format.exe', 'bin/clang-format'):
        cands.append(os.path.join(REPO, '.compare', 'cfenv', sub))
    cands.append(shutil.which('clang-format'))
    for c in cands:
        if not c or not os.path.isfile(c):
            continue
        out = subprocess.run([c, '--version'], capture_output=True, text=True).stdout
        if CLANG_FORMAT_VERSION in out:
            return c
    raise NotRun('clang-format %s not found: pip install clang-format==%s into a venv and pass '
                 '--clang-format or set AGS_CLANG_FORMAT' % (CLANG_FORMAT_VERSION, CLANG_FORMAT_VERSION))


def tracked_files(*paths):
    """`git ls-files` of paths, without the files deleted in the working tree and not yet staged."""
    names = subprocess.run(['git', 'ls-files', *paths], cwd=REPO, capture_output=True, text=True,
                           check=True).stdout.split()
    return [n for n in names if os.path.isfile(os.path.join(REPO, n))]


def stage_format():
    exe = find_clang_format()
    files = tracked_files(*SOURCE_GLOBS)
    # Whole files, as CI does: git-clang-format checks changed lines only and misses alignment groups
    for i in range(0, len(files), 200):
        run('format', [exe, '--dry-run', '-Werror', *files[i:i + 200]])
    return '%d files' % len(files)


def base_args():
    """--base for the stages that diff (tidy, helpers): the one given to --auto, else their own default."""
    return ['--base', args.base] if args.base else []


def stage_helpers():
    try:
        run('helpers', [sys.executable, os.path.join(REPO, 'Script', 'check_helpers.py')] + base_args())
    except subprocess.CalledProcessError as e:
        e.note = '%s, see %s' % (last_match('helpers', 'check_helpers: '), os.path.relpath(log_path('helpers'), REPO))
        raise
    return last_match('helpers', 'check_helpers: ')


def stage_layers():
    try:
        run('layers', [sys.executable, os.path.join(REPO, 'Script', 'check_layers.py')])
    except subprocess.CalledProcessError as e:
        e.note = '%s, see %s' % (last_match('layers', 'check_layers: '), os.path.relpath(log_path('layers'), REPO))
        raise
    return last_match('layers', 'check_layers: ')


def is_configured(build_dir):
    """True if the tree was configured with the options of this script (WERROR was added later, 1.5; NO_PCH, 2.10b)."""
    try:
        with open(os.path.join(build_dir, 'CMakeCache.txt'), encoding='utf-8', errors='replace') as f:
            cache = f.read()
        no_pch = any(line.startswith('CMAKE_DISABLE_PRECOMPILE_HEADERS:') and line.strip().endswith('=ON')
                     for line in cache.splitlines())
        return (WERROR[2:].replace('=', ':BOOL=') in cache and no_pch
                and os.path.isfile(os.path.join(build_dir, 'build.ninja')))
    except OSError:
        return False


def cmake_configure():
    env, tool = msvc()
    cmake = tool('cmake', env)
    if not is_configured(BUILD):
        run('build', [cmake, '-S', REPO, '-B', BUILD, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DAGS_BUILD_TOOLS=1',
                      '-DAGS_TESTS=1', '-DAGS_HEADER_CHECK=1', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', WERROR, NO_PCH],
            env=env)
    return env, cmake


def stage_buildlists():
    env, cmake = cmake_configure()
    # The File API answers a query at the next configure: once by hand, then whenever ninja regenerates
    has_reply = glob.glob(os.path.join(BUILD, '.cmake', 'api', 'v1', 'reply', 'index-*.json'))
    run('buildlists', [sys.executable, CHECK_BUILD_LISTS, '--build', BUILD, '--query'])
    if has_reply:
        run('buildlists', [tool_of('ninja', env), '-C', BUILD, 'build.ninja'], env=env)
    else:
        run('buildlists', [cmake, BUILD], env=env)
    try:
        run('buildlists', [sys.executable, CHECK_BUILD_LISTS, '--build', BUILD])
    except subprocess.CalledProcessError as e:
        drift = last_match('buildlists', 'only in ')
        if drift:
            e.note = 'drift (%s and maybe more), see %s' % (drift, os.path.relpath(log_path('buildlists'), REPO))
        raise
    return last_match('buildlists', 'match their CMake targets')


def stage_build():
    env, cmake = cmake_configure()
    run('build', [cmake, '--build', BUILD], env=env)
    run('build', [tool_of('ctest', env), '--test-dir', BUILD, '--output-on-failure', '-j', str(os.cpu_count() or 4)],
        env=env)


def tool_of(name, env):
    return msvc()[1](name, env)


def stage_tidy():
    exe = tidy_diff.find_clang_tidy(args.clang_tidy)
    if exe is None:
        raise NotRun('clang-tidy %s not found: pip install clang-tidy==19.1.0 into a venv and pass '
                     '--clang-tidy or set CLANG_TIDY' % tidy_diff.CLANG_TIDY_VERSION)
    env, _ = cmake_configure()
    # The compile database of the build tree; the diff is the unpushed commits and the working tree (or --base)
    run('tidy', [sys.executable, os.path.join(REPO, 'Script', 'tidy_diff.py'), '--build', BUILD, '--clang-tidy', exe]
        + base_args(), env=env)
    with open(log_path('tidy'), encoding='utf-8', errors='replace') as log:
        return log.read().strip().splitlines()[-1]


def stage_headers():
    env, cmake = cmake_configure()
    run('headers', [cmake, '--build', BUILD, '--target', 'header_check', '--', '-k', '0'], env=env)


def stage_libcxx():
    cmake_configure()  # compile_commands.json is the source of the flags
    cmd = [sys.executable, os.path.join(REPO, 'Script', 'header_check_libcxx.py'), BUILD]
    if args.emsdk:
        cmd += ['--emsdk', args.emsdk]
    with open(log_path('libcxx'), 'w', encoding='utf-8') as log:
        r = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
    if r.returncode == 2:
        raise NotRun('emsdk not found: pass --emsdk or set EMSDK')
    if r.returncode != 0:
        raise subprocess.CalledProcessError(r.returncode, cmd[1])
    with open(log_path('libcxx'), encoding='utf-8') as log:
        return log.read().strip().splitlines()[-1]


def find_emsdk():
    for d in (args.emsdk, os.environ.get('EMSDK')):
        if d and os.path.isfile(os.path.join(d, 'upstream', 'emscripten', 'cmake', 'Modules', 'Platform',
                                             'Emscripten.cmake')):
            return os.path.abspath(d)
    raise NotRun('emsdk not found: pass --emsdk or set EMSDK (the CI uses 3.1.74)')


def stage_emscripten():
    emsdk = find_emsdk()
    if os.name == 'nt':
        # cmake and ninja come with Visual Studio; the build itself must not see the MSVC environment
        msvc_environ, tool = msvc()
        cmake, ninja = tool('cmake', msvc_environ), tool('ninja', msvc_environ)
    else:
        cmake, ninja = shutil.which('cmake'), shutil.which('ninja')
        if not cmake or not ninja:
            raise NotRun('cmake and ninja are needed on PATH')
    # What emsdk_env sets: emcc finds its configuration, node and python through these
    env = dict(os.environ)
    env['EMSDK'] = emsdk
    env['EM_CONFIG'] = os.path.join(emsdk, '.emscripten')
    tools = [os.path.join(emsdk, 'upstream', 'emscripten')]
    for sub in (('node', '*', 'bin'), ('node', '*'), ('python', '*')):
        tools += sorted(glob.glob(os.path.join(emsdk, *sub)))
    env['PATH'] = os.pathsep.join(tools + [env.get('PATH', '')])
    if not is_configured(EMS):
        toolchain = os.path.join(emsdk, 'upstream', 'emscripten', 'cmake', 'Modules', 'Platform', 'Emscripten.cmake')
        run('emscripten', [cmake, '-S', REPO, '-B', EMS, '-G', 'Ninja', '-DCMAKE_TOOLCHAIN_FILE=' + toolchain,
                           '-DCMAKE_MAKE_PROGRAM=' + ninja, '-DCMAKE_BUILD_TYPE=Release', '-DAGS_BUILD_TOOLS=0',
                           '-DAGS_TESTS=0', WERROR, NO_PCH], env=env)
    run('emscripten', [cmake, '--build', EMS], env=env)
    checked = linux_syntax_check(emsdk, ninja, env)
    return 'ags.wasm linked, %d files with Linux branches pass a syntax check' % checked


def linux_branch_files():
    """First-party Common and Engine files with code for Linux only, which neither MSVC nor emcc compiles."""
    result = set()
    for name in tracked_files('Common', 'Engine'):
        if 'libsrc/' in name or not name.endswith(('.h', '.cpp', '.c', '.inl')) or name == LINUX_SKIP:
            continue
        with open(os.path.join(REPO, name), encoding='utf-8', errors='replace') as f:
            if LINUX_BRANCH.search(f.read()):
                result.add(os.path.normcase(os.path.join(REPO, name)))
    return result


def linux_syntax_check(emsdk, ninja, env):
    """
    The Emscripten build leaves out the Linux branches (acpllnx.cpp, library_posix.h, the XDG paths). They are
    syntax-checked here by the same compiler told that it is Linux: emsdk's sysroot is musl, a Linux C library,
    and SDL comes from the Emscripten port. Sources that reach the desktop OpenGL headers are left out (the
    build has the OpenGL ES ones; MSVC compiles that code). macOS, iOS, Android and FreeBSD code stays unchecked.
    """
    def norm(path):
        return os.path.normcase(os.path.normpath(os.path.join(EMS, path.replace('$:', ':'))))

    linux_files = linux_branch_files()
    # {object: [dependency, ...]} as ninja recorded them in the build
    deps, current = {}, None
    out = subprocess.run([ninja, '-C', EMS, '-t', 'deps'], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        if line and not line.startswith(' '):
            current = deps.setdefault(line.split(':')[0], [])
        elif line.strip() and current is not None:
            current.append(norm(line.strip()))
    with open(os.path.join(EMS, 'build.ninja'), encoding='utf-8') as f:
        text = f.read()
    jobs = []
    for m in COMPILE_BLOCK.finditer(text):
        obj, src = m.group(1), os.path.normpath(os.path.join(EMS, m.group(2).replace('$:', ':')))
        files = set(deps.get(obj, [])) | {os.path.normcase(src)}
        if not files & linux_files or any(os.path.basename(p) == DESKTOP_GL_HEADER for p in files):
            continue
        block = dict(VARIABLE.findall(m.group(3)))
        flags = ' '.join(block.get(k, '') for k in ('DEFINES', 'INCLUDES', 'FLAGS')).replace('$:', ':').split()
        flags = [a for a in flags if not a.startswith('-W') or a.startswith(('-Werror=', '-Wno-'))]
        jobs.append((src, flags))
    if not jobs:
        raise subprocess.CalledProcessError(1, 'no source with Linux branches found in the Emscripten build')
    compiler = os.path.join(emsdk, 'upstream', 'emscripten', 'em++.bat' if os.name == 'nt' else 'em++')

    def check(job):
        src, flags = job
        r = subprocess.run([compiler, '-fsyntax-only', '-U__EMSCRIPTEN__', '-D__linux__', *flags, src], env=env,
                           capture_output=True, text=True, encoding='utf-8', errors='replace')
        return src, r.returncode, r.stdout + r.stderr

    failed = 0
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as pool, \
            open(log_path('emscripten'), 'a', encoding='utf-8', errors='replace') as log:
        for src, code, output in pool.map(check, jobs):
            log.write('$ syntax check as Linux: %s: %s\n' % (os.path.relpath(src, REPO), 'ok' if code == 0 else 'FAILED'))
            if code != 0:
                log.write(output + '\n')
                failed += 1
    if failed:
        raise subprocess.CalledProcessError(1, 'syntax check as Linux')
    return len(jobs)


def git_output(stage, *cmd, env=None):
    """The output of a git command in the repository; a failure goes to the stage's log."""
    r = subprocess.run(['git', *cmd], cwd=REPO, env=env, capture_output=True, text=True)
    if r.returncode != 0:
        with open(log_path(stage), 'a', encoding='utf-8', errors='replace') as log:
            log.write('$ git %s\n%s%s\n' % (' '.join(cmd), r.stdout, r.stderr))
        raise subprocess.CalledProcessError(r.returncode, 'git ' + cmd[0])
    return r.stdout.strip()


def worktree_snapshot(stage):
    """
    The working tree as a commit under WSL_REF: HEAD, or a child of it with the uncommitted and the
    untracked files (ignored ones excluded). Made through a copy of the index: nothing the user sees changes.
    """
    git_dir = git_output(stage, 'rev-parse', '--absolute-git-dir')
    index = os.path.join(git_dir, 'prepush-index')
    shutil.copyfile(os.path.join(git_dir, 'index'), index)
    env = dict(os.environ, GIT_INDEX_FILE=index)
    try:
        git_output(stage, 'add', '-A', env=env)
        tree = git_output(stage, 'write-tree', env=env)
    finally:
        os.remove(index)
    commit = git_output(stage, 'rev-parse', 'HEAD')
    if tree != git_output(stage, 'rev-parse', 'HEAD^{tree}'):
        commit = git_output(stage, 'commit-tree', tree, '-p', 'HEAD', '-m', 'prepush: the working tree')
    git_output(stage, 'update-ref', WSL_REF, commit)
    return commit


def wsl(stage):
    """
    The prefix of a command run in the home directory of the WSL distro, without a shell in between.
    The first call of a run copies the working tree into the distro's clone: building on the Windows
    drive through /mnt is slow, and the files there have CRLF line ends.
    """
    global _wsl
    if _wsl is not None:
        return _wsl
    distro = args.wsl_distro or os.environ.get('AGS_WSL_DISTRO') or WSL_DISTRO
    exe = shutil.which('wsl')
    if not exe or subprocess.run([exe, '-d', distro, '--exec', 'true'], capture_output=True).returncode != 0:
        raise NotRun('WSL 2 distro %s not found (wsl --install -d %s, then what Script/linux_jobs.sh needs); '
                     'pass --wsl-distro or set AGS_WSL_DISTRO for another one' % (distro, distro))
    drive, path = os.path.splitdrive(REPO)
    if len(drive) != 2:
        raise NotRun('the repository must be on a drive with a letter for WSL to read it')
    source = '/mnt/%s%s' % (drive[0].lower(), path.replace('\\', '/'))
    prefix = [exe, '-d', distro, '--cd', '~', '--exec']
    commit = worktree_snapshot(stage)
    if subprocess.run(prefix + ['test', '-d', WSL_CLONE + '/.git']).returncode != 0:
        run(stage, prefix + ['git', 'clone', '-q', '--no-checkout', source, WSL_CLONE])
    run(stage, prefix + ['git', '-C', WSL_CLONE, 'fetch', '-q', source, '+%s:%s' % (WSL_REF, WSL_REF)])
    run(stage, prefix + ['git', '-C', WSL_CLONE, '-c', 'advice.detachedHead=false', 'checkout', '-q', '-f',
                         '--detach', commit])
    _wsl = prefix
    return _wsl


def linux_job(stage, job, *job_args):
    """Runs a job of Script/linux_jobs.sh: in the WSL distro on Windows, in place on Linux."""
    script = 'Script/linux_jobs.sh'
    if os.name == 'nt':
        run(stage, wsl(stage) + ['bash', '%s/%s' % (WSL_CLONE, script), job] + list(job_args))
    elif sys.platform.startswith('linux'):
        run(stage, ['bash', os.path.join(REPO, script), job] + list(job_args),
            env=dict(os.environ, AGS_JOBS_WORK=os.path.join(WORK, 'linux')))
    else:
        raise NotRun('the Linux stages need Linux, or Windows with a WSL 2 distro')


def matching_lines(stage, pattern):
    """The lines of the stage's log that have the pattern."""
    with open(log_path(stage), encoding='utf-8', errors='replace') as log:
        return [line.strip() for line in log if pattern in line]


def last_match(stage, pattern):
    """The last line of the stage's log that has the pattern, or ''."""
    found = matching_lines(stage, pattern)
    return found[-1] if found else ''


def stage_linux():
    linux_job('linux', 'gcc')
    return last_match('linux', 'tests passed')


def stage_editorcore():
    try:
        linux_job('editorcore', 'editor')
    except subprocess.CalledProcessError as e:
        if e.returncode == NO_DOTNET_SDK:
            raise NotRun('no .NET 10 SDK where the Linux stages run (dotnet on PATH or in ~/.dotnet)')
        raise
    # The core's tests, then the front end's
    return '; '.join(matching_lines('editorcore', 'Passed!'))


def dotnet_10(not_run):
    """
    dotnet, which has a .NET 10 SDK, and an environment that gives its messages in English; else NotRun, which says
    what was not run. The stages that build the editor's net10.0 code call it.
    """
    dotnet = shutil.which('dotnet')
    if not dotnet:
        raise NotRun('dotnet not found: ' + not_run)
    sdks = subprocess.run([dotnet, '--list-sdks'], capture_output=True, text=True).stdout
    if not re.search(r'^10\.', sdks, re.M):
        raise NotRun('no .NET 10 SDK: ' + not_run)
    return dotnet, dict(os.environ, DOTNET_CLI_UI_LANGUAGE='en', VSLANG='1033')


def stage_avalonia():
    dotnet, env = dotnet_10('the Avalonia front end not built')
    project = os.path.join(REPO, *AVALONIA_TESTS.split('/'))
    if os.name == 'nt':
        # x64 as the solutions, into the msbuild stage's tree
        run('avalonia', [dotnet, 'build', project, '-c', 'Release', '-p:Platform=x64',
                         '-p:AgsSolutionsDir=' + MSB + '\\', '--nologo', '-v:minimal'], env=env)
        run('avalonia', [dotnet, 'test', os.path.join(MSB, '.test', 'x64', 'Release', 'Avalonia', 'net10.0',
                                                      'AGS.Editor.Avalonia.Tests.dll'), '--nologo'], env=env)
    else:
        run('avalonia', [dotnet, 'test', project, '-c', 'Release', '-f', 'net10.0', '--nologo'], env=env)
    return '; '.join(matching_lines('avalonia', 'Passed!'))


def stage_sanitizers():
    try:
        linux_job('sanitizers', 'sanitizers')
    except subprocess.CalledProcessError as e:
        found = last_match('sanitizers', 'distinct sanitizer findings')
        if found:
            e.note = '%s see %s' % (found, os.path.relpath(log_path('sanitizers'), REPO))
        raise
    return last_match('sanitizers', 'No sanitizer findings')


def stage_coverage():
    linux_job('coverage', 'coverage')
    return last_match('coverage', COVERAGE_TOTAL)


def stage_fuzz():
    try:
        linux_job('fuzz', 'fuzz', str(args.fuzz_seconds), str(args.fuzz_jobs))
    except subprocess.CalledProcessError as e:
        found = last_match('fuzz', 'fuzz findings:')
        if found:
            e.note = '%s see %s' % (found, os.path.relpath(log_path('fuzz'), REPO))
        raise
    return last_match('fuzz', 'fuzz: no finding')


def find_msbuild():
    vswhere = os.path.join(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)'),
                           'Microsoft Visual Studio', 'Installer', 'vswhere.exe')
    if os.path.isfile(vswhere):
        out = subprocess.run([vswhere, '-latest', '-products', '*', '-requires', 'Microsoft.Component.MSBuild',
                              '-find', r'MSBuild\**\Bin\MSBuild.exe'], capture_output=True, text=True).stdout.split('\n')
        if out and out[0].strip():
            return out[0].strip()
    raise NotRun('MSBuild not found (Visual Studio 2022)')


def remove_stale_engine_objects():
    """
    Engine.Full.Test links every object file in Engine.App's directory, and this stage builds into a
    directory it keeps between runs: the object of an engine source that was renamed or deleted since the
    last run would join the link (unresolved or doubled symbols; CI builds from nothing and never sees it).
    Deletes the objects that no source of Engine.App.vcxproj gives, and returns their names.
    """
    import check_build_lists
    sources = check_build_lists.vcxproj_sources('Solutions/Engine.App/Engine.App.vcxproj')
    stems = {os.path.splitext(os.path.basename(path))[0].lower() for path in sources}
    removed = []
    for obj in glob.glob(os.path.join(MSB, '.obj', 'x64', 'Release', 'Engine.App', '*.obj')):
        name = os.path.basename(obj)
        if os.path.splitext(name)[0].lower() not in stems:
            os.remove(obj)
            removed.append(name)
    return sorted(removed)


def stage_msbuild():
    if os.name != 'nt':
        raise NotRun('MSBuild solutions need Windows')
    if not os.path.isdir(r'C:\Lib') and not os.environ.get('AGS_SDL_LIB'):
        raise NotRun(r'dependencies missing: run Windows\setup_ags_build_deps.bat (C:\Lib) or set the AGS_*_LIB variables')
    msbuild = find_msbuild()
    out_dir = MSB + '\\'
    stale = remove_stale_engine_objects()
    if stale:
        print('   removed %d stale object(s) of Engine.App: %s' % (len(stale), ', '.join(stale)))
    for sln in _solutions:
        # /restore: the editor's SDK-style projects take their packages and their NuGet files from it
        restore = ['/restore'] if sln == 'AGS.Editor.Full' else []
        run('msbuild', [msbuild, os.path.join(REPO, 'Solutions', sln + '.sln'), '/m', '/nologo', '/v:minimal',
                        '/p:MultiProcessorCompilation=true', '/p:PlatformToolset=v143', '/p:Configuration=Release',
                        '/p:Platform=x64', '/p:AgsSolutionsDir=' + out_dir] + restore)
        for exe in TEST_RUNNERS.get(sln, []):
            path = os.path.join(MSB, '.test', 'x64', 'Release', exe)
            if not os.path.isfile(path):
                raise subprocess.CalledProcessError(1, 'missing test runner ' + exe)
            run('msbuild', [path])
    built = '%d solutions' % len(_solutions) if len(_solutions) == len(SOLUTIONS) else ', '.join(_solutions)
    if 'AGS.Editor.Full' not in _solutions:
        return built
    # The editor's NUnit tests, through the test adapter the projects reference
    dotnet, env = dotnet_10('%s built, the Editor NUnit tests not run' % built)
    for project, framework in EDITOR_DOTNET_BUILDS:
        run('msbuild', [dotnet, 'build', os.path.join(REPO, *project.split('/')), '-c', 'Release', '-f', framework,
                        '-p:Platform=x64', '-p:AgsSolutionsDir=' + out_dir, '--nologo', '-v:minimal'], env=env)
    for dll in EDITOR_TESTS:
        run('msbuild', [dotnet, 'test', os.path.join(MSB, '.test', 'x64', 'Release', dll), '--nologo'], env=env)
    return built + ', Editor NUnit'


def changed_paths(base):
    """
    The repository paths that differ between the base revision and the working tree: committed, staged,
    unstaged and untracked files, deleted ones included; a rename gives both names.
    """
    paths = tidy_diff.git('diff', '--name-only', '--no-renames', base).splitlines()
    paths += tidy_diff.git('ls-files', '--others', '--exclude-standard').splitlines()
    return sorted(set(p for p in paths if p))


def touched_lines(base):
    """
    {path: [(first, last), ...]} of the lines of the working tree's files that the diff from base touches; a
    hunk that only deletes gives the two lines around the cut. An untracked file has no entry.
    """
    result, path = {}, None
    for line in tidy_diff.git('diff', '-U0', '--no-color', '--no-ext-diff', '--no-renames', base).splitlines():
        if line.startswith('+++ '):
            path = line[6:] if line.startswith('+++ b/') else None
            continue
        m = NEW_SIDE.match(line)
        if m and path is not None:
            first, count = int(m.group(1)), int(m.group(2) or 1)
            result.setdefault(path, []).append((first, first + count - 1) if count else (first, first + 1))
    return result


def platform_lines(text):
    """The numbers of the lines inside a preprocessor block that a condition naming a platform or a compiler opens."""
    result, stack = set(), []
    for number, line in enumerate(text.splitlines(), 1):
        directive = line.lstrip()[1:].lstrip() if line.lstrip().startswith('#') else ''
        if directive.startswith('if'):  # #if, #ifdef, #ifndef
            stack.append(bool(PLATFORM_BRANCH.search(directive)))
        elif directive.startswith('elif') and stack:
            stack[-1] = stack[-1] or bool(PLATFORM_BRANCH.search(directive))
        elif directive.startswith('endif') and stack:
            stack.pop()
        if any(stack):
            result.add(number)
    return result


def has_code_msvc_skips(path, touched):
    """
    True if the change may be in code that MSVC does not compile: a file in a platform directory other than
    Windows', or touched lines (every line of an untracked file) inside a platform condition, whichever branch.
    """
    if NOT_WINDOWS_PATH.search(path):
        return True
    try:
        with open(os.path.join(REPO, path), encoding='utf-8', errors='replace') as f:
            conditional = platform_lines(f.read())
    except OSError:
        return False  # deleted
    if path not in touched:
        return bool(conditional)
    return any(not conditional.isdisjoint(range(first, last + 1)) for first, last in touched[path])


def quick_stages(path, stages, touched):
    """What --quick keeps of the stages that a rule gives a path (QUICK_LEAVES_OUT and its two exceptions)."""
    kept = [stage for stage in stages if stage not in QUICK_LEAVES_OUT]
    if not [stage for stage in kept if stage != 'avalonia']:
        # No quick stage builds this path (the editor's code, Emscripten/; `avalonia` runs the front end's tests
        # alone): its stages stay, but for the second run of the tests that `msbuild` and `avalonia` have run
        return [stage for stage in stages if stage != 'editorcore'] or stages
    if 'emscripten' in stages and path.endswith(SOURCE_EXTENSIONS) and has_code_msvc_skips(path, touched):
        kept.append('emscripten')
    return kept


def solutions_for(paths):
    """The solutions of the msbuild stage that the paths need, in the order they build (MSBUILD_RULES)."""
    found = set()
    for path in paths:
        for pattern, rule_solutions in MSBUILD_RULES:
            if re.search(pattern, path):
                found.update(rule_solutions)
                break
        else:
            return list(SOLUTIONS)
    return [sln for sln in SOLUTIONS if sln in found]


def auto_plan(paths, touched=None):
    """
    ({stage: [the paths that need it]}, [(path, what no stage verifies)], {stage: [the paths that need it and
    --quick left out]}) by AUTO_RULES. touched: touched_lines() for --quick, None for a whole run.
    """
    quick = touched is not None
    needed = {stage: [] for stage in STAGES}
    later = {stage: [] for stage in STAGES}
    uncovered = []
    for path in paths:
        stages, note = list(STAGES), None  # a path no rule knows: every stage
        for pattern, rule_stages, rule_note in AUTO_RULES:
            if re.search(pattern, path):
                stages, note = list(rule_stages), rule_note
                break
        if quick:
            kept = quick_stages(path, stages, touched)
            for stage in stages:
                if stage not in kept:
                    later[stage].append(path)
            stages = kept
        # A deleted file is neither formatted nor analysed, but what compiled it must still build
        if os.path.isfile(os.path.join(REPO, path)):
            if path.endswith(SOURCE_EXTENSIONS) and 'format' not in stages:
                stages.append('format')
            if tidy_diff.is_checked(path):
                stages += [stage for stage in ('tidy', 'helpers') if stage not in stages]
        for stage in stages:
            needed[stage].append(path)
        if note:
            uncovered.append((path, note))
    return needed, uncovered, later


def print_auto_plan(base, paths, needed, uncovered, later):
    print('prepush --auto: %d path(s) differ from %s (the unpushed commits and the working tree)' % (len(paths), base[:12]))
    for stage in STAGES:
        because = needed[stage]
        if because:
            more = ' and %d more' % (len(because) - 1) if len(because) > 1 else ''
            only = ''
            if stage == 'msbuild' and len(_solutions) < len(SOLUTIONS):
                only = '  (%s)' % ', '.join(_solutions)
            if args.quick and stage in QUICK_LEAVES_OUT:
                only += '  (--quick keeps it: nothing else builds that code)'
            print('  %-10s run   %s%s%s' % (stage, because[0], more, only))
        elif later[stage]:
            print('  %-10s later --quick leaves it for the run before a push (%d path(s))' % (stage, len(later[stage])))
        else:
            print('  %-10s skip' % stage)
    notes = {}
    for path, note in uncovered:
        notes.setdefault(note, []).append(path)
    for note, group in notes.items():
        more = ' and %d more' % (len(group) - 3) if len(group) > 3 else ''
        print('  no stage verifies %s%s (%s)' % (', '.join(group[:3]), more, note))


RUNNERS = {'format': stage_format, 'helpers': stage_helpers, 'layers': stage_layers, 'buildlists': stage_buildlists, 'build': stage_build, 'tidy': stage_tidy,
           'headers': stage_headers, 'libcxx': stage_libcxx, 'emscripten': stage_emscripten, 'linux': stage_linux,
           'editorcore': stage_editorcore, 'avalonia': stage_avalonia, 'msbuild': stage_msbuild,
           'sanitizers': stage_sanitizers, 'coverage': stage_coverage, 'fuzz': stage_fuzz}


def main():
    global args
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0], formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument('--only', help='comma-separated stages to run')
    ap.add_argument('--skip', help='comma-separated stages to leave out')
    ap.add_argument('--list', action='store_true', help='list the stages')
    ap.add_argument('--auto', action='store_true', help='run the stages that the changed files need (AUTO_RULES)')
    ap.add_argument('--base', help='with --auto: the revision to compare the working tree with\n'
                                   '(default: the merge base with the upstream branch)')
    ap.add_argument('--quick', action='store_true', help='for a step of the work, not for a push: leave out %s,\n'
                                                         'but for the code that nothing else builds' % ', '.join(QUICK_LEAVES_OUT))
    ap.add_argument('--rerun-failed', action='store_true', help='run the stages that did not pass in the last run')
    ap.add_argument('--keep-going', action='store_true', help='run the stages that build even if a check failed')
    ap.add_argument('--dry-run', action='store_true', help='print the stages that would run, and stop')
    ap.add_argument('--clang-format', help='path of clang-format %s' % CLANG_FORMAT_VERSION)
    ap.add_argument('--clang-tidy', help='path of clang-tidy %s' % tidy_diff.CLANG_TIDY_VERSION)
    ap.add_argument('--emsdk', help='emsdk directory (default: $EMSDK)')
    ap.add_argument('--wsl-distro', help='WSL distro of the Linux stages (default: $AGS_WSL_DISTRO, %s)' % WSL_DISTRO)
    ap.add_argument('--fuzz-seconds', type=int, default=1800, help='the fuzz stage: how long the fuzzer runs')
    ap.add_argument('--fuzz-jobs', type=int, default=1, help='the fuzz stage: how many fuzzer processes run')
    ap.add_argument('--clean-logs', action='store_true', help='delete the old logs first')
    args = ap.parse_args()

    if args.list:
        print('\n'.join(STAGES + ['%s (on demand: --only)' % s for s in ON_DEMAND]))
        return 0
    if args.auto and args.only:
        sys.exit('--auto chooses the stages itself: leave out --only (--skip still applies)')
    if args.base and not args.auto:
        sys.exit('--base goes with --auto')
    if args.quick and args.only:
        sys.exit('--quick chooses among the stages itself: leave out --only (--skip still applies)')
    if args.rerun_failed and (args.auto or args.only or args.quick):
        sys.exit('--rerun-failed takes its stages from the last run: leave out --auto, --quick and --only')
    global _solutions
    left_for_push = []
    if args.rerun_failed:
        try:
            with open(LAST_RUN, encoding='utf-8') as f:
                last = json.load(f)
        except (OSError, ValueError):
            sys.exit('--rerun-failed: no record of a run (%s)' % os.path.relpath(LAST_RUN, REPO))
        chosen = [s for s in STAGES + ON_DEMAND if last['stages'].get(s, 'PASS') != 'PASS']
        _solutions = [sln for sln in SOLUTIONS if sln in last['solutions']]
        args.base = last['base']
        left_for_push = last['left_for_push']
        print('prepush --rerun-failed: %s' % (', '.join('%s (%s)' % (s, last['stages'][s]) for s in chosen)
                                              or 'every stage of the last run passed'))
    elif args.auto:
        base = args.base or tidy_diff.default_base()
        paths = changed_paths(base)
        needed, uncovered, later = auto_plan(paths, touched_lines(base) if args.quick else None)
        # The solutions are those of a whole run: --quick keeps msbuild only for the paths that need it anyway
        _solutions = solutions_for(needed['msbuild'])
        print_auto_plan(base, paths, needed, uncovered, later)
        chosen = [s for s in STAGES if needed[s]]
        left_for_push = [s for s in STAGES if later[s] and not needed[s]]
    else:
        chosen = args.only.split(',') if args.only else list(STAGES)
        if args.quick:
            left_for_push = [s for s in chosen if s in QUICK_LEAVES_OUT]
            chosen = [s for s in chosen if s not in QUICK_LEAVES_OUT]
    chosen = [s for s in chosen if s not in (args.skip.split(',') if args.skip else [])]
    for s in chosen:
        if s not in RUNNERS:
            sys.exit('unknown stage %s (stages: %s)' % (s, ', '.join(STAGES + ON_DEMAND)))
    chosen.sort(key=(STAGES + ON_DEMAND).index)
    if args.dry_run:
        print('would run: ' + (', '.join(chosen) or 'no stage'))
        return 0
    if not chosen:
        print('prepush: no stage to run')
        return 0
    if args.clean_logs:
        shutil.rmtree(WORK, ignore_errors=True)
    for s in chosen:
        if os.path.isfile(log_path(s)):
            os.remove(log_path(s))

    results = []
    failed_checks = []
    for s in chosen:
        if failed_checks and s not in CHECKS and not args.keep_going:
            results.append((s, 'STOPPED', '%s failed: fix, then --rerun-failed (--keep-going runs it anyway)'
                            % ', '.join(failed_checks), 0))
            continue
        print('== %s ...' % s, flush=True)
        t0 = time.time()
        try:
            note = RUNNERS[s]() or ''
            status = 'PASS'
        except NotRun as e:
            status, note = 'NOT RUN', str(e)
        except subprocess.CalledProcessError as e:
            status, note = 'FAIL', getattr(e, 'note', None) or 'see %s' % os.path.relpath(log_path(s), REPO)
        if status == 'FAIL' and s in CHECKS:
            failed_checks.append(s)
        results.append((s, status, note, time.time() - t0))
        print('   %s (%.0fs) %s' % (status, results[-1][3], note), flush=True)

    os.makedirs(WORK, exist_ok=True)
    with open(LAST_RUN, 'w', encoding='utf-8') as f:
        json.dump({'stages': {s: status for s, status, _, _ in results}, 'solutions': _solutions, 'base': args.base,
                   'left_for_push': left_for_push}, f, indent=1)

    print('\nprepush summary:')
    for s, status, note, secs in results:
        print('  %-10s %-8s %5.0fs  %s' % (s, status, secs, note))
    left_out = [s for s in STAGES if s not in chosen and s not in left_for_push]
    if left_out:
        print('  not selected: ' + ', '.join(left_out))
    if left_for_push:
        print('  left for the run before a push (--quick): ' + ', '.join(left_for_push))
    ok = all(status == 'PASS' for _, status, _, _ in results)
    if not ok:
        print('prepush: NOT READY TO PUSH')
    elif left_for_push:
        print('prepush: the quick stages passed; a push needs the run without --quick')
    else:
        print('prepush: all selected stages passed')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
