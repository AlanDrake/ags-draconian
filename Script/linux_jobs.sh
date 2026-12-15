#!/bin/bash
# The Linux jobs of the workflows, run on a Linux machine or in a WSL distro (the stages linux,
# editorcore, sanitizers and coverage of Script/prepush.py; docs/refactor/PLAN.md, 1.5b):
#
#   Script/linux_jobs.sh gcc          verify.yml "Linux (GCC)": build with warnings as errors, header
#                                     check, ctest (clang-tidy is prepush's tidy stage; the auto-test
#                                     game, which the workflow runs too, is left to it and to the
#                                     sanitizers job below: it would add two minutes to every run)
#   Script/linux_jobs.sh editor       ci.yml "Editor (.NET, Linux)": the editors' C library
#                                     ags_editor_native (Editor/Native, CMake, Release), then the tests of
#                                     the editor's model and core (Editor/AGS.Editor.Core.Tests), which
#                                     load it, then those of the Avalonia front end
#                                     (Editor/AGS.Editor.Avalonia.Tests), built for net10.0; exit code 3
#                                     without a .NET 10 SDK
#   Script/linux_jobs.sh sanitizers   analysis.yml "Sanitizers (ASan, UBSan)": unit tests and the
#                                     auto-test game; exit code 1 if there is any finding
#   Script/linux_jobs.sh coverage     analysis.yml "Coverage": the same runs, a table per directory
#   Script/linux_jobs.sh fuzz [seconds [jobs]]
#                                     the save reader's fuzz target (Engine/test/save_fuzz.cpp; no
#                                     workflow runs it): Clang, libFuzzer, ASan and UBSan, for 1800 s
#                                     and 1 job by default; exit code 1 if there is any finding
#
# Keep the commands in step with the workflows. Needs the packages their "Set up ..." steps install
# (clang and llvm for coverage) and, for the jobs that run the game, tap.py (on PATH or in ~/venv).
# The editor job needs the .NET 10 SDK (dotnet on PATH or in ~/.dotnet) and what the CMake build of the
# GCC job needs.
#
# AGS_JOBS_WORK   build trees, logs and reports (default: ~/build)
# AGS_AUTO_TEST   a checkout of the auto-test project (default: cloned into the work directory at
#                 the tag analysis.yml names)
set -uo pipefail

SRC=$(cd "$(dirname "$0")/.." && pwd)
WORK=${AGS_JOBS_WORK:-$HOME/build}
JOBS=$(nproc)
SAN_FLAGS="-fsanitize=address,undefined -fsanitize-recover=address -fno-omit-frame-pointer -g"
COV_FLAGS="-fprofile-instr-generate -fcoverage-mapping"
# Clang's "undefined" has one check that GCC's (the sanitizers job) has not: a float past int's range converted to int.
# It is left out, so that both jobs check the same; a save's or a script's float can be such a number (LOG.md 5.13).
FUZZ_FLAGS="-fsanitize=address,undefined,fuzzer-no-link -fno-sanitize=float-cast-overflow -fno-omit-frame-pointer -g"
TOOLS="agsbuild agscc agf2dta agf2dlgasc agfexport agspak crmbuild crmpak po2tra spriteimport spritepak"
TESTS="common_test engine_test engine_full_test compiler_test tools_test"

if [ -d "$HOME/venv/bin" ]; then
    PATH="$HOME/venv/bin:$PATH"
fi
# Like a CI runner: no display and no sound server. WSLg offers both, the game window would open on
# the Windows desktop, and SDL finds Wayland through XDG_RUNTIME_DIR even without WAYLAND_DISPLAY.
unset DISPLAY WAYLAND_DISPLAY XDG_RUNTIME_DIR PULSE_SERVER

# step <name> <command...>: runs the command, reports its result and time, returns its status
step() {
    local name="$1" start=$SECONDS result=0
    shift
    echo "=== $name"
    "$@" || result=$?
    if [ $result -eq 0 ]; then
        echo "=== $name: ok ($((SECONDS - start)) s)"
    else
        echo "=== $name: FAILED ($((SECONDS - start)) s)"
    fi
    return $result
}

workflow_value() {
    sed -n "s/^ *$1: *//p" "$SRC/.github/workflows/analysis.yml" | head -n 1
}

auto_test_source() {
    if [ -n "${AGS_AUTO_TEST:-}" ]; then
        return 0
    fi
    local tag
    tag=$(workflow_value AUTO_TEST_TAG)
    AGS_AUTO_TEST="$WORK/auto-test-source"
    if [ ! -d "$AGS_AUTO_TEST/.git" ]; then
        git clone -q --no-checkout "https://github.com/$(workflow_value AUTO_TEST_REPO)" "$AGS_AUTO_TEST" || return 1
    fi
    git -C "$AGS_AUTO_TEST" rev-parse -q --verify "refs/tags/$tag" > /dev/null \
        || git -C "$AGS_AUTO_TEST" fetch -q origin "refs/tags/$tag:refs/tags/$tag" || return 1
    git -C "$AGS_AUTO_TEST" checkout -q -f --detach "$tag"
}

auto_test() {
    "$SRC/Script/agsbuild_autotest.sh" "$1" "$AGS_AUTO_TEST/ags4/auto-test" "$2"
}

job_gcc() {
    local build="$WORK/gcc"
    step configure cmake -S "$SRC" -B "$build" -DAGS_BUILD_TOOLS=1 -DAGS_TESTS=1 -DAGS_HEADER_CHECK=1 \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DAGS_WARNINGS_AS_ERRORS=ON -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON -DCMAKE_BUILD_TYPE=Release \
        || return 1
    # -k: a warning that became an error should not hide the next ones
    step build cmake --build "$build" --parallel "$JOBS" -- -k || return 1
    step "header check" cmake --build "$build" --target header_check --parallel "$JOBS" -- -k || return 1
    step "unit tests" ctest --test-dir "$build" --output-on-failure
}

job_editor() {
    if ! command -v dotnet > /dev/null && [ -x "$HOME/.dotnet/dotnet" ]; then
        export DOTNET_ROOT="$HOME/.dotnet"
        PATH="$DOTNET_ROOT:$PATH"
    fi
    if ! command -v dotnet > /dev/null; then
        echo "no .NET SDK: dotnet is neither on PATH nor in ~/.dotnet" >&2
        exit 3
    fi
    if ! dotnet --list-sdks | grep -q '^10\.'; then
        echo "no .NET 10 SDK: dotnet has $(dotnet --list-sdks | cut -d' ' -f1 | tr '\n' ' ')" >&2
        exit 3
    fi
    export DOTNET_CLI_TELEMETRY_OPTOUT=1
    local native="$WORK/editor-native"
    step "configure ags_editor_native" cmake -S "$SRC" -B "$native" -DCMAKE_BUILD_TYPE=Release \
        -DAGS_BUILD_ENGINE=OFF -DAGS_BUILD_EDITOR_NATIVE=ON || return 1
    step "build ags_editor_native" cmake --build "$native" --target ags_editor_native --parallel "$JOBS" || return 1
    # The core's tests copy the library beside them from AgsEditorNativeDir (AGS.Editor.Core.Tests.csproj)
    step "editor core tests" dotnet test "$SRC/Editor/AGS.Editor.Core.Tests/AGS.Editor.Core.Tests.csproj" \
        -c Release -f net10.0 --nologo "-p:AgsEditorNativeDir=$native/Editor/Native/" || return 1
    step "avalonia tests" dotnet test "$SRC/Editor/AGS.Editor.Avalonia.Tests/AGS.Editor.Avalonia.Tests.csproj" \
        -c Release -f net10.0 --nologo
}

sanitizers_unit_tests() {
    # UBSan reports to stderr whatever log_path says, and ctest shows the output of failed tests only:
    # -V keeps all of it, in a file next to the sanitizer logs for the summary to read
    (cd "$1" && ctest -V -j 4 > "$2/ctest-output.txt" 2>&1) || {
        grep -E "^[0-9]+/[0-9]+ Test|tests failed|\*\*\*Failed" "$2/ctest-output.txt" | grep -v Passed | tail -n 60
        return 1
    }
    tail -n 3 "$2/ctest-output.txt"
}

sanitizers_auto_test() {
    auto_test "$1" "$WORK/san-autotest" 2>&1 | tee "$2/autotest-output.txt" | tail -n 12
}

sanitizers_findings() {
    local result=0
    python3 "$SRC/Script/sanitizer_summary.py" "$1" --repo "$SRC" > "$1/findings.md" || result=$?
    cat "$1/findings.md"
    return $result
}

job_sanitizers() {
    local build="$WORK/san" logs="$WORK/san-logs" result=0
    rm -rf "$logs"
    mkdir -p "$logs"
    step "auto-test project" auto_test_source || return 1
    # RelWithDebInfo: optimized, so the game runs in reasonable time, with the line numbers the reports
    # need. The sanitizer run-time must not report while CMake probes the compiler.
    step configure env ASAN_OPTIONS=detect_leaks=0 cmake -S "$SRC" -B "$build" -DAGS_BUILD_TOOLS=1 \
        -DAGS_TESTS=1 -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON "-DCMAKE_C_FLAGS=$SAN_FLAGS" \
        "-DCMAKE_CXX_FLAGS=$SAN_FLAGS" "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined" || return 1
    step build cmake --build "$build" --parallel "$JOBS" || return 1

    export ASAN_OPTIONS="halt_on_error=0:detect_leaks=1:log_path=$logs/san"
    # The suppressions list the reports whose cause is in third-party code, each with its reason
    export UBSAN_OPTIONS="print_stacktrace=1:log_path=$logs/san:suppressions=$SRC/ci/sanitizers/ubsan.supp"
    # A leak is a finding in the log like the others, not an exit code that hides the next ones
    export LSAN_OPTIONS="exitcode=0:suppressions=$SRC/ci/sanitizers/lsan.supp"
    step "unit tests" sanitizers_unit_tests "$build" "$logs" || result=1
    step "auto-test game" sanitizers_auto_test "$build" "$logs" || result=1
    step findings sanitizers_findings "$logs" || result=1
    return $result
}

coverage_report() {
    local build="$1" profiles="$2" version profdata cov objects="" name path
    # The tools of the clang that compiled the code: a newer or older llvm-cov cannot read its profiles
    version=$(clang -dumpversion | cut -d. -f1)
    profdata=$(command -v "llvm-profdata-$version" || command -v llvm-profdata)
    cov=$(command -v "llvm-cov-$version" || command -v llvm-cov)
    "$profdata" merge -sparse "$profiles"/*.profraw -o "$WORK/coverage.profdata" || return 1
    for name in ags $TOOLS $TESTS; do
        path=$(find "$build" -type f -name "$name" -perm -u+x -not -path '*/_deps/*' | head -n 1)
        if [ -n "$path" ]; then
            objects="$objects -object $path"
        fi
    done
    # the first binary is given without -object
    # shellcheck disable=SC2086
    "$cov" export -summary-only -instr-profile "$WORK/coverage.profdata" ${objects#" -object "} \
        > "$WORK/coverage.json" || return 1
    python3 "$SRC/Script/coverage_summary.py" "$WORK/coverage.json" --repo "$SRC" > "$WORK/coverage.md" || return 1
    cat "$WORK/coverage.md"
}

job_coverage() {
    local build="$WORK/cov" profiles="$WORK/cov-profiles"
    export CC=clang CXX=clang++
    # %m: one file per binary, merged in place by every process that runs it
    export LLVM_PROFILE_FILE="$profiles/%m.profraw"
    rm -rf "$profiles"
    step "auto-test project" auto_test_source || return 1
    step configure cmake -S "$SRC" -B "$build" -DAGS_BUILD_TOOLS=1 -DAGS_TESTS=1 -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON "-DCMAKE_C_FLAGS=$COV_FLAGS" "-DCMAKE_CXX_FLAGS=$COV_FLAGS" \
        "-DCMAKE_EXE_LINKER_FLAGS=-fprofile-instr-generate" || return 1
    step build cmake --build "$build" --parallel "$JOBS" || return 1
    step "unit tests" ctest --test-dir "$build" --output-on-failure -j 4 || return 1
    step "auto-test game" auto_test "$build" "$WORK/cov-autotest" || return 1
    step coverage coverage_report "$build" "$profiles"
}

fuzz_run() {
    local fuzzer="$1" seconds="$2" jobs="$3" corpus="$4" seeds="$5" findings="$6"
    # Fork mode, also with one job: a finding is saved and the run goes on to the next one. The new inputs go
    # to the first directory, the corpus, which the next run starts from.
    "$fuzzer" -fork="$jobs" -ignore_crashes=1 -ignore_ooms=1 -ignore_timeouts=1 -max_total_time="$seconds" \
        -timeout=25 -rss_limit_mb=2560 -print_final_stats=1 -artifact_prefix="$findings/" "$corpus" "$seeds" \
        > "$findings/fuzz-output.txt" 2>&1
    grep -E "^#[0-9]+.*(DONE|INITED)|^stat::|cov:" "$findings/fuzz-output.txt" | tail -n 4
}

fuzz_findings() {
    local fuzzer="$1" findings="$2" count=0 input
    for input in "$findings"/crash-* "$findings"/oom-* "$findings"/timeout-* "$findings"/leak-*; do
        [ -f "$input" ] || continue
        case "$input" in *.txt) continue ;; esac
        count=$((count + 1))
        # each one again on its own, for its report alone
        "$fuzzer" -rss_limit_mb=2560 -timeout=25 "$input" > "$input.txt" 2>&1
        echo "--- $(basename "$input") ($(stat -c %s "$input") bytes)"
        grep -E "^SUMMARY|ERROR: |==[0-9]+== *(ERROR|WARNING)|runtime error" "$input.txt" | head -n 3
        grep -E "^ *#[0-9]+ .* in " "$input.txt" | grep -v -E "libFuzzer|fuzzer::|__asan|__ubsan|__sanitizer" \
            | head -n 6
    done
    if [ $count -gt 0 ]; then
        echo "fuzz findings: $count, in $findings"
        return 1
    fi
    echo "fuzz: no finding ($(find "$3" -type f | wc -l) inputs in the corpus)"
}

job_fuzz() {
    local seconds="${1:-1800}" jobs="${2:-1}" build="$WORK/fuzz" seeds="$WORK/fuzz-seeds"
    local corpus="$WORK/fuzz-corpus" findings="$WORK/fuzz-findings" fuzzer full_test
    export CC=clang CXX=clang++
    rm -rf "$seeds" "$findings"
    mkdir -p "$seeds" "$corpus" "$findings"
    # RelWithDebInfo: optimized, with the line numbers the reports need, and without the asserts that a debug build
    # stops at on invalid input (STYLE.md "Tests"). Every object has the fuzzer's coverage instrumentation; only
    # save_fuzz links libFuzzer.
    step configure env ASAN_OPTIONS=detect_leaks=0 cmake -S "$SRC" -B "$build" -DAGS_TESTS=1 -DAGS_FUZZ=1 \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON "-DCMAKE_C_FLAGS=$FUZZ_FLAGS" \
        "-DCMAKE_CXX_FLAGS=$FUZZ_FLAGS" "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined" || return 1
    step build cmake --build "$build" --parallel "$JOBS" --target engine_full_test save_fuzz || return 1
    full_test=$(find "$build" -type f -name engine_full_test -perm -u+x | head -n 1)
    fuzzer=$(find "$build" -type f -name save_fuzz -perm -u+x | head -n 1)
    step seeds env ASAN_OPTIONS=detect_leaks=0 AGS_FUZZ_SEEDS="$seeds" "$full_test" \
        --gtest_filter=RoomSaveBlocks.WritesTheFuzzSeedsWhenAsked || return 1
    ls -l "$seeds"

    export ASAN_OPTIONS="detect_leaks=1"
    export UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1:suppressions=$SRC/ci/sanitizers/ubsan.supp"
    export LSAN_OPTIONS="suppressions=$SRC/ci/sanitizers/lsan.supp"
    step "fuzz for $seconds s, $jobs job(s)" fuzz_run "$fuzzer" "$seconds" "$jobs" "$corpus" "$seeds" "$findings"
    step findings fuzz_findings "$fuzzer" "$findings" "$corpus"
}

mkdir -p "$WORK"
case "${1:-}" in
    gcc) job_gcc ;;
    editor) job_editor ;;
    sanitizers) job_sanitizers ;;
    coverage) job_coverage ;;
    fuzz) job_fuzz "${2:-1800}" "${3:-1}" ;;
    *)
        echo "usage: $0 gcc|editor|sanitizers|coverage|fuzz [seconds [jobs]]" >&2
        exit 2
        ;;
esac
