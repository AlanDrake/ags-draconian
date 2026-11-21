#!/usr/bin/env python3
"""Builds the restore flow test game (docs/refactor/PLAN.md, task 5.11 steps 2 and 3) with this tree's tools.

    python make_fixture.py --ags-dir "C:/Program Files/Adventure Game Studio 4.0"
        --editor <this tree's AGSEditor.exe> --build-dir <CMake build with the tools> [--keep <work dir>]

Steps: unpack the release's own Sierra-style template with agspak; open it once with this tree's
editor (`AGSEditor.exe /compile`), which upgrades the project to the format the tools read
(Game.agf 4.0.0.34; the tools read no older one, Tools/data/agfreader.cpp) and saves it; give its room
a flat background (the fixture stays small) and add restore_flow.asc to the global script, called from
game_start, repeatedly_execute, on_event and validate_restored_save; give region 1 the whole room and a "walks
onto" event in the room script that calls the global script's rf_count_region_walk (imported in GlobalScript.ash);
build it with this tree's agsbuild. The game
package goes to game.ags next to this script. Engine/test/restore_flow.cmake runs it; the game makes
its own saves. Windows only (the release and the editor are Windows programs).
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(REPO, 'Script'))
import compare_builds  # noqa: E402  (collect_tools: the tools and the script API header in one folder)

AGF_VERSION = re.compile(r'<AGSEditorDocument Version="([^"]+)"')
TOOLS_FORMAT = '4.0.0.34'


def agf_version(proj):
    with open(os.path.join(proj, 'Game.agf'), encoding='utf-8-sig') as f:
        m = AGF_VERSION.search(f.read(4096))
    return m.group(1) if m else None


def upgrade_project(editor, proj, timeout):
    """Opens the project in the editor and builds it, which saves it in the editor's format."""
    cmd = [editor, '/compile', os.path.abspath(os.path.join(proj, 'Game.agf'))]
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired as e:  # subprocess.run has killed the editor
        sys.exit(f'the editor did not finish in {timeout}s (did it open its window?): {e.stdout or ""}')
    version = agf_version(proj)
    if version != TOOLS_FORMAT:
        sys.exit(f'the editor left Game.agf at format {version}, the tools read {TOOLS_FORMAT}; editor exit '
                 f'{r.returncode}:\n{r.stdout}\n{r.stderr}')
    print(r.stdout.strip())
    # Its build products are not used: agsbuild builds the patched project from scratch
    for name in ('Compiled', '_obj'):
        shutil.rmtree(os.path.join(proj, name), ignore_errors=True)


def find_function(src, signature):
    """Returns the match of 'function <signature> {' in the script, or None."""
    return re.search(r'function\s+' + signature + r'\s*\{', src)


def patch_room(proj, nl):
    """Region 1 covers the room, and its "walks onto" event calls the global script's rf_count_region_walk."""
    room_dir = os.path.join(proj, 'Rooms', '1')
    mask = os.path.join(room_dir, 'regions.png')
    im = Image.open(mask)
    whole = Image.new('P', im.size, 1)
    if im.mode == 'P':
        whole.putpalette(im.getpalette())
    whole.save(mask)

    data = os.path.join(room_dir, 'data.xml')
    xml = open(data, encoding='utf-8-sig').read()
    regions = xml.index('<Regions>')
    first = xml.index('<RoomRegion>', regions)
    second = xml.index('<RoomRegion>', first + 1)
    end = xml.index('</RoomRegion>', second)
    block = xml[second:end]
    if '<OnWalksOnto />' not in block:
        sys.exit("the template room's region 1 has no empty OnWalksOnto")
    block = block.replace('<OnWalksOnto />', '<OnWalksOnto>region1_WalksOnto</OnWalksOnto>')
    open(data, 'w', encoding='utf-8', newline='').write(xml[:second] + block + xml[end:])

    script = os.path.join(room_dir, 'room1.asc')
    src = open(script, encoding='utf-8-sig').read().rstrip()
    src += nl + nl + 'function region1_WalksOnto(Region *theRegion)' + nl + '{' + nl + \
        '  rf_count_region_walk();' + nl + '}' + nl
    open(script, 'w', encoding='utf-8', newline='').write(src)

    header = os.path.join(proj, 'GlobalScript.ash')
    src = open(header, encoding='utf-8-sig').read().rstrip()
    src += nl + 'import function rf_count_region_walk();' + nl
    open(header, 'w', encoding='utf-8', newline='').write(src)


def patch_project(proj):
    bg = os.path.join(proj, 'Rooms', '1', 'background0.png')
    im = Image.open(bg)
    flat = Image.new(im.mode, im.size, im.getpixel((0, 0)))
    if im.mode == 'P':
        flat.putpalette(im.getpalette())
    flat.save(bg)

    gs = os.path.join(proj, 'GlobalScript.asc')
    src = open(gs, encoding='utf-8-sig').read()
    block = open(os.path.join(HERE, 'restore_flow.asc'), encoding='utf-8').read()
    nl = '\r\n' if '\r\n' in src else '\n'
    block = block.replace('\r\n', '\n').replace('\n', nl)

    # The script goes before the first of game_start and repeatedly_execute, which call it
    starts = [m for m in (find_function(src, r'game_start\(\s*\)'), find_function(src, r'repeatedly_execute\(\)')) if m]
    if not find_function(src, r'repeatedly_execute\(\)'):
        sys.exit("the template's GlobalScript.asc has no repeatedly_execute")
    first = min(m.start() for m in starts)
    src = src[:first] + block + src[first:]
    m = find_function(src, r'repeatedly_execute\(\)')
    src = src[:m.end()] + nl + '  rf_tick();' + src[m.end():]

    # The other callbacks: a call at the start of the template's own, else a new function
    hooks = [(r'game_start\(\s*\)', 'game_start()', 'rf_game_start();'),
             (r'on_event\(\s*EventType\s+(\w+)\s*,\s*int\s+(\w+)\s*\)', 'on_event(EventType event, int data)',
              'rf_on_event({0}, {1});'),
             (r'validate_restored_save\(\s*RestoredSaveInfo\s*\*\s*(\w+)\s*\)',
              'validate_restored_save(RestoredSaveInfo *info)', 'rf_validate({0});')]
    for pattern, signature, call in hooks:
        m = find_function(src, pattern)
        if m:
            src = src[:m.end()] + nl + '  ' + call.format(*m.groups()) + src[m.end():]
        else:
            names = re.findall(r'\w+(?=[,)])', signature)
            src = src.rstrip() + nl + nl + 'function ' + signature + nl + '{' + nl + '  ' + \
                call.format(*names) + nl + '}' + nl
    open(gs, 'w', encoding='utf-8', newline='').write(src)
    patch_room(proj, nl)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--ags-dir', required=True, help='the installed AGS 4.0 release (its Sierra-style template)')
    ap.add_argument('--editor', required=True, help="this tree's AGSEditor.exe, to upgrade the template's project")
    ap.add_argument('--build-dir', required=True, help='CMake build of this tree with the tools (agsbuild, agspak...)')
    ap.add_argument('--keep', help='work directory to keep (default: a temporary one)')
    ap.add_argument('--timeout', type=int, default=300, help='seconds for the editor and for agsbuild')
    args = ap.parse_args()

    work = os.path.abspath(args.keep or tempfile.mkdtemp(prefix='ags-restore-flow-'))
    proj = os.path.join(work, 'project')
    out = os.path.join(work, 'out')
    sys_dir = os.path.join(work, 'sys')
    for d in (proj, out, sys_dir):
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
    compare_builds.collect_tools(os.path.abspath(args.build_dir), sys_dir)
    exe = compare_builds.EXE

    template = os.path.join(args.ags_dir, 'Templates', 'Sierra-style.agt')
    subprocess.run([os.path.join(sys_dir, 'agspak' + exe), '-e', template, proj], check=True,
                   stdout=subprocess.DEVNULL)
    upgrade_project(os.path.abspath(args.editor), proj, args.timeout)
    patch_project(proj)

    log = os.path.join(work, 'agsbuild.log')
    code, _ = compare_builds.run([os.path.join(sys_dir, 'agsbuild' + exe), os.path.join(proj, 'Game.agf'), out,
                                  '--sys-dir', sys_dir, '--strict', '--rebuild'], log, args.timeout)
    pkgs = [f for f in os.listdir(out) if f.lower().endswith('.ags')]
    if code != 0 or len(pkgs) != 1:
        with open(log, encoding='utf-8', errors='replace') as f:
            print(''.join(f.readlines()[-40:]))
        sys.exit(f'agsbuild did not build the game (exit {code}); log: {log}')

    game = os.path.join(out, pkgs[0])
    shutil.copyfile(game, os.path.join(HERE, 'game.ags'))
    print(f'wrote {os.path.join(HERE, "game.ags")}: {os.path.getsize(game)} bytes')
    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == '__main__':
    main()
