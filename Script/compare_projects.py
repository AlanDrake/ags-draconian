#!/usr/bin/env python3
"""
Project-save parity harness (docs/refactor/PLAN.md, task 6.6): two editors each open, upgrade and save
a copy of the same game project (`AGSEditor.exe /resave`), and the two saved project folders are
compared file by file, byte for byte. It is the proof that a change to the editor's project load, save
and upgrade code (PLAN.md 6.3) changes nothing that a user's project gets.

    python Script/compare_projects.py --editor <AGSEditor.exe> [--reference <AGSEditor.exe>] [options]
                                      <project>...

A <project> is a project directory (holding Game.agf), or <git checkout>@<revision>:<subdirectory>,
taken with `git archive` from that repository's history without a checkout, so that projects of older
format versions can be upgraded: e.g. E:/ags-test-games@ags4-draconian:ags4/auto-test.

For each project: one copy of the input (Script/compare_builds.py's copy_project: Compiled/, _Debug/,
_obj/, .git and *.lock are left out, and room<n>.crm beside a Rooms/<n>/data.xml, all build products
or editor state; the files left out are listed), then one copy of it per editor (file times preserved,
the same in both copies). Each editor runs `/resave` on its copy with a timeout; a run that exceeds it
is killed and reported as "timed out: a dialog is probably waiting". Then:
  - per project, from the --editor side: the format version before and after (Game.agf's Version,
    VersionIndex, EditorVersion) and what the save did to the input: the files changed, added and
    removed, and the files rewritten with the same bytes (a new modification time);
  - with --reference, the table of the two saved folders: identical, different, only in one.
Left out of the comparison, and listed when found: _OpenInEditor.lock (the editor's lock file, deleted
when the editor closes: one left behind means the editor did not close normally). Nothing else is
ignored.

Without --reference only the summary is printed (a smoke run of the upgrade). Exit code 0 when every
project's two saved folders are identical and both runs exited with 0 (without --reference: when every
run exited with 0).

Options:
  --editor PATH      the editor under test
  --reference PATH   the reference editor: built from the tag pre-6.8-1 (before PLAN.md 6.8: pre-6.3), from
                     Solutions/AGS.Editor.Full.sln, configuration Release, platform x64, e.g.
                     `msbuild Solutions/AGS.Editor.Full.sln /p:Configuration=Release /p:Platform=x64
                     /p:AgsSolutionsDir=<dir>\\` in a worktree of that commit; AGSEditor.exe is then in
                     <dir>/.build/x64/Release/. Both editors must have the same version
                     (AGS.Types.Version), which every saved Game.agf holds, and the same engine files
                     beside them (acwin.exe, linux/, web/, android/): the reference, reading a project,
                     drops from Settings.BuildTargets every target whose files its folder lacks, so a
                     folder without acwin.exe saves <BuildTargets /> where the input says Windows. An
                     editor from 6.8 slice 2 on keeps the targets, so it differs from the reference in
                     <BuildTargets> where the reference's folder lacks a target of the input
  --work-dir DIR     where the copies and logs go (default: .compare/projects); each project gets a
                     folder <n>-<name> with input/, reference/, editor/ and the editors' logs
  --timeout SEC      per editor run (default: 600)
  --all-rows         print the identical rows of the comparison too

The editors run one after the other, each with its window on the desktop (Windows only). A batch run
leaves the editor's recent games list as it is (since 6.6), so the copies do not show up in it.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare_builds  # noqa: E402  (copy_project, run, status, hash_file, compare_outputs)

REPO = compare_builds.REPO
LEFT_OUT = {'_OpenInEditor.lock': 'the editor\'s lock file: one left behind means the editor did not close normally'}


def parse_project(spec):
    """Returns (git checkout, revision, subdirectory), or (directory, None, None)."""
    if os.path.isdir(spec):
        return os.path.abspath(spec), None, None
    at = spec.rfind('@')
    colon = spec.find(':', at + 1)
    if at < 0 or colon < 0:
        sys.exit(f'{spec}: neither a directory nor <git checkout>@<revision>:<subdirectory>')
    return os.path.abspath(spec[:at]), spec[at + 1:colon], spec[colon + 1:].strip('/')


def take_project(spec, dest):
    """Puts the project of spec under dest; returns its directory."""
    repo, rev, sub = parse_project(spec)
    if rev is None:
        return repo
    if os.path.isdir(dest):
        compare_builds.remove_tree(dest)
    os.makedirs(dest)
    # A commit, not a tree, so that every file gets the commit's time
    res = subprocess.run(['git', '-C', repo, 'archive', '--format=tar', rev, '--', sub], capture_output=True)
    if res.returncode != 0:
        sys.exit(f'{spec}: git archive failed: {res.stderr.decode(errors="replace").strip()}')
    tar_path = dest + '.tar'
    with open(tar_path, 'wb') as f:
        f.write(res.stdout)
    with tarfile.open(tar_path) as tar:
        if hasattr(tarfile, 'data_filter'):
            tar.extractall(dest, filter='data')
        else:
            tar.extractall(dest)
    os.remove(tar_path)
    return os.path.join(dest, *sub.split('/'))


def list_tree(root):
    """{relative path with '/': (path, size)} of every file under root."""
    files = {}
    for dirpath, _, names in os.walk(root):
        for n in names:
            full = os.path.join(dirpath, n)
            files[os.path.relpath(full, root).replace(os.sep, '/')] = (full, os.path.getsize(full))
    return files


def format_version(project):
    """Game.agf's format: 'Version[/VersionIndex] (editor EditorVersion)'."""
    path = os.path.join(project, 'Game.agf')
    if not os.path.isfile(path):
        return 'no Game.agf'
    with open(path, 'rb') as f:
        head = f.read(4096).decode('utf-8', 'replace')
    m = re.search(r'<AGSEditorDocument\b([^>]*)>', head)
    if not m:
        return 'no AGSEditorDocument element'
    attrs = dict(re.findall(r'(\w+)="([^"]*)"', m.group(1)))
    index = f'/{attrs["VersionIndex"]}' if 'VersionIndex' in attrs else ''
    return f'{attrs.get("Version", "?")}{index} (editor {attrs.get("EditorVersion", "?")})'


def take_left_out(files, side):
    """Removes the files of LEFT_OUT from a side's listing and prints the ones found."""
    for name, reason in LEFT_OUT.items():
        if files.pop(name, None):
            print(f'  left out of the comparison: {side}/{name} ({reason})')
    return files


def run_editor(editor, project, log_path, timeout, side):
    code, seconds = compare_builds.run([os.path.abspath(editor), '/resave', os.path.join(project, 'Game.agf')],
                                       log_path, timeout)
    what = 'timed out: a dialog is probably waiting (killed)' if code is None else compare_builds.status(code)
    print(f'{side}: {what} in {seconds:.0f}s  (log: {log_path})')
    return code, seconds


def print_log(log_path, limit=40):
    lines = open(log_path, encoding='utf-8', errors='replace').read().splitlines() if os.path.isfile(log_path) else []
    lines = [ln for ln in lines if ln.strip()]
    for ln in lines[:limit]:
        print(f'    {ln[:200]}')
    if len(lines) > limit:
        print(f'    ... {len(lines) - limit} more lines in the log')


def print_upgrade(input_files, saved_files):
    """Prints what the save did to the input: changed, added, removed, rewritten with the same bytes."""
    rows, counts = [], {'changed': 0, 'added': 0, 'removed': 0, 'rewritten, same bytes': 0, 'unchanged': 0}
    for n in sorted(set(input_files) | set(saved_files)):
        i, s = input_files.get(n), saved_files.get(n)
        if i and s:
            same = i[1] == s[1] and compare_builds.hash_file(i[0]) == compare_builds.hash_file(s[0])
            if not same:
                change = 'changed'
            elif os.stat(i[0]).st_mtime_ns != os.stat(s[0]).st_mtime_ns:
                change = 'rewritten, same bytes'
            else:
                change = 'unchanged'
        else:
            change = 'added' if s else 'removed'
        counts[change] += 1
        if change != 'unchanged':
            rows.append(f'| {n} | {change} | {i[1] if i else ""} | {s[1] if s else ""} |')
    print('  what the save did to the input (editor side): ' + ', '.join(f'{v} {k}' for k, v in counts.items()))
    if rows:
        print('\n| file | change | input bytes | saved bytes |\n|---|---|---:|---:|')
        print('\n'.join(rows))
        print()


def compare_project(spec, work, args):
    """Runs both editors on copies of one project and prints the comparison; returns (ok, summary)."""
    os.makedirs(work, exist_ok=True)
    source = take_project(spec, os.path.join(work, 'archive'))
    input_dir = os.path.join(work, 'input')
    compare_builds.copy_project(source, input_dir)
    left_out = sorted(set(list_tree(source)) - set(list_tree(input_dir)))
    if left_out:
        tops = sorted({n.split('/')[0] if '/' in n else n for n in left_out})
        print(f'  left out of the copies (copy_project): {len(left_out)} files: {", ".join(tops)}')
    input_files = list_tree(input_dir)
    before = format_version(input_dir)

    sides = [('editor', args.editor)] + ([('reference', args.reference)] if args.reference else [])
    codes, times, saved = {}, {}, {}
    for side, editor in sides:
        project = os.path.join(work, side)
        compare_builds.copy_project(input_dir, project)
        log_path = os.path.join(work, side + '.log')
        codes[side], times[side] = run_editor(editor, project, log_path, args.timeout, side)
        if side == 'editor':
            print_log(log_path)
        saved[side] = take_left_out(list_tree(project), side)

    print(f'  format: {before} -> {format_version(os.path.join(work, "editor"))}')
    print_upgrade(input_files, saved['editor'])
    run_ok = all(code == 0 for code in codes.values())
    timing = ', '.join(f'{side} {times[side]:.0f}s' for side, _ in sides)
    if not args.reference:
        return run_ok, f'{"run ok" if run_ok else "run failed"}; {timing}'

    names, counts, summary = compare_builds.compare_outputs('', saved['reference'], '', saved['editor'],
                                                            args.all_rows, labels=('reference', 'editor'))
    ok = run_ok and bool(names) and counts['identical'] == len(names)
    if not run_ok:
        summary += '; ' + ', '.join(f'{side} {compare_builds.status(codes[side]) if codes[side] is not None else "timed out"}'
                                    for side, _ in sides)
    print('RESULT:', 'IDENTICAL' if ok else 'DIFFERENT')
    return ok, f'{summary}; {timing}'


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('projects', nargs='+', metavar='project',
                    help='a project directory, or <git checkout>@<revision>:<subdirectory>')
    ap.add_argument('--editor', required=True, help='the AGSEditor.exe under test')
    ap.add_argument('--reference', help='the reference AGSEditor.exe')
    ap.add_argument('--work-dir', default=os.path.join(REPO, '.compare', 'projects'))
    ap.add_argument('--timeout', type=int, default=600)
    ap.add_argument('--all-rows', action='store_true')
    args = ap.parse_args()
    sys.stdout.reconfigure(errors='replace')  # paths outside the console's code page

    for exe in [args.editor] + ([args.reference] if args.reference else []):
        if not os.path.isfile(exe):
            sys.exit(f'No editor at {exe}')
    work_root = os.path.abspath(args.work_dir)
    results = []
    for n, spec in enumerate(args.projects, 1):
        path, rev, sub = parse_project(spec)
        name = os.path.basename(os.path.normpath(sub or path)) + (f'@{rev}' if rev else '')
        name = re.sub(r'[^A-Za-z0-9@._-]+', '_', name)
        print(f'\n== {spec}')
        results.append((spec,) + compare_project(spec, os.path.join(work_root, f'{n}-{name}'), args))
    print('\n| project | result | files |\n|---|---|---|')
    for spec, ok, summary in results:
        word = ('identical' if ok else 'DIFFERENT') if args.reference else ('ok' if ok else 'FAILED')
        print(f'| {spec} | {word} | {summary} |')
    return 0 if all(ok for _, ok, _ in results) else 1


if __name__ == '__main__':
    sys.exit(main())
