#!/usr/bin/env python3
"""
Proves that converting script bindings to the template binder (Script/convert_bindings.py, docs/refactor/PLAN.md
5.2 step 2) changed no wrapper's code and no registration: builds two revisions as Script/compare_objects.py does
(MSVC, MinSizeRel: optimised, no LTO, NDEBUG) and compares, wrapper by wrapper, the disassembly of the function the
script VM calls for each registered name.

    python Script/compare_bindings.py <base-rev> [<new-rev>] [--work-dir <dir>] [--show N] [--tables-only]
                                      [--release] [--reuse]

<new-rev> defaults to the working tree: tracked files with their uncommitted changes (git stash create), so a new
file must be added to the index first.

Pairing. The registration tables of the two revisions are read from the sources (the files of
Engine/game/script_api/): per file, the rows in order, each a script name and the function registered for scripts
(and the one for plugins). A row of the base is {"Name", API_FN_PAIR(X)} (wrapper Sc_X), {"Name", Sc_X, plugin}
or ccAddExternal*Function("Name", Sc_X); a row of the new revision is one of those or a binder row
(ScMethod<&F, tags...>("Name"[, plugin]), ScStatic, ScMethodFormat, ScStaticFormat, or a wrapper
ScMethodWrapper<&F, tags...>() passed to ccAddExternal*Function). The two lists of a file must have the same names
in the same order (a row is paired with the row at the same place), which is also the table check below. The base
wrapper is the symbol ?Sc_X@@... of the base build; the new one, for a binder row, is the instantiation of
ScriptBinderDetail::MethodCall (StaticCall, MethodFormatCall, StaticFormatCall) whose function is F (its qualified
name, read from the decorated name ??$MethodCall@$M<type>1?F@@..., ends as the row writes F) and whose tags are the
row's (read from the decorated name, and checked against dumpbin's undecorated one), found in the objects of the
engine's API files; exactly one code must answer to it (an instantiation has a copy in every object that registers
it). This is sound because the VM calls what the row registers: the name -> wrapper mapping of each revision is
read from the very rows that build its table, and the symbol is the one the row's template arguments instantiate.

Rows bound from a member (FieldGetter, FieldSetter, FlagGetter, FlagSetter; Script/bind_fields.py, PLAN.md 5.9
step 3) have the member as an offset in their decorated names, which the source does not give. They are paired by
compiling their own template arguments: for a file with such rows, a probe translation unit (in
<work-dir>/binding-probes) holds, per ScMethod or ScStatic row of the file, a constant initialised with the row's
wrapper (ScMethodWrapper<the row's template arguments>()) and one with its function (reinterpret_cast<void *>(F)),
compiled with the file's own command from the build's compile_commands.json (/GL dropped), right after the build of
each revision, so with that revision's sources; each constant's initializer (its relocation, or its dynamic
initializer's) names the symbol. The row order of the registration function is no pairing: at /O1 the compiler
hoists the load of a wrapper above earlier rows and loads one wrapper once for the rows that register it. The probe
is checked against the name pairing: every row of the probe that the name pairing resolves must give the same
wrapper, and a function of the name the row writes, in both revisions, or the tool fails.

A row whose base binds a named function and whose new revision binds an instantiation of one of those templates is
compared twice. The function plugins call: the base's named function (read from the object that defines it, which
the base build keeps in <work-dir>/binding-objects/logic) against the instantiation, identical code required. The
wrapper the VM calls: identical, or, in the MinSizeRel objects, where the base wrapper calls the function in another
object and the new one has its body inlined, "the call replaced by the inlined body", checked so: the base wrapper
calls the plugin function once and the new one does not call it, the other calls are the same, and the new wrapper's
lines that differ hold every memory displacement off the stack and every immediate of the function's body, and no
displacement off the stack that neither the body nor the base wrapper has (the base wrapper's own are its stores of
the result, through another register when the frame changes). With --release, both must be identical.

The comparison: compare_objects.py's normalised disassembly (addresses and local labels read without their
numbers, call targets and data by symbol name), identical apart from the function's own name. A difference is
printed as a diff of the two listings.

Tables (C): per file, the same names in the same order, and the same plugin function per row (API_FN_PAIR(X) and
a binder row without a plugin argument register their function; an explicit argument registers itself;
ccAddExternal*Function none; a row that becomes a member row registers the instantiation, compared by code).
--tables-only checks this from the sources without building.

--release compares the executable users get instead: MSVC Release (/O2 /GL, LTCG) of the engine target, linked
with a map file, in <work-dir>/release; each wrapper is paired as above through the map file's decorated names and
read from the executable's disassembly, from its address to the next symbol's, without the int 3 padding at the
end (absolute addresses read as symbol names; where the linker folded identical code, an address has several names).
--reuse compares the objects of the last run again, without checkout or build.

    python Script/compare_bindings.py --self-test
"""
import argparse
import bisect
import collections
import difflib
import json
import os
import re
import shlex
import subprocess
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import compare_objects as co  # noqa: E402
import convert_bindings as cb  # noqa: E402

REPO = os.path.abspath(os.path.join(SCRIPT_DIR, '..'))
API_DIR = cb.API_DIR
TAGS = ('ScVoidResult', 'ScUndefinedResult', 'ScBoolResult', 'ScResultAs', 'ScManagedBy', 'ScBoolArg', 'ScIntArg')
# a row's form -> the binder's function (in ScriptBinderDetail) that its rows instantiate as the wrapper
FORMS = {'ScMethod': 'MethodCall', 'ScStatic': 'StaticCall', 'ScMethodFormat': 'MethodFormatCall',
         'ScStaticFormat': 'StaticFormatCall'}


class Row:
    def __init__(self, name, plugin, kind, wrapper=None, entry=None, function=None, tags=(), targs=None):
        self.name = name          # the script name
        self.plugin = plugin      # the plugin function as written, None for none
        self.kind = kind          # 'raw' (an Sc_ wrapper) or 'binder'
        self.wrapper = wrapper    # raw: the Sc_ name
        self.entry = entry        # binder: MethodCall, StaticCall, MethodFormatCall, StaticFormatCall
        self.function = function  # binder: the bound function's name as written (no &)
        self.tags = tuple(tags)   # binder: normalised tags
        self.targs = targs        # binder: the template arguments as written

    def key(self):
        return self.wrapper if self.kind == 'raw' else (self.entry, self.function, self.tags)

    def label(self):
        if self.kind == 'raw':
            return self.wrapper
        return '%s<%s%s>' % (self.entry, self.function, ''.join(', ' + '%s<%s>' % t if t[1] else ', ' + t[0]
                                                             for t in self.tags))


def balanced(text, i, open_ch='<', close_ch='>'):
    """The index after the bracket that closes the one at text[i]."""
    depth = 0
    while i < len(text):
        if text[i] == open_ch:
            depth += 1
        elif text[i] == close_ch:
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise cb.Fail('unbalanced %s' % open_ch)


def normal_tag(text):
    """('ScBoolArg', '1') of a tag as written in a row or demangled by dumpbin."""
    m = re.match(r'^\s*(\w+)\s*(?:<(.*)>)?\s*$', text)
    if not m:
        raise cb.Fail('unread tag %r' % text)
    # the last name: a type (struct sc_File), an object (dumpbin writes struct CCDynamicArray globalDynamicArray)
    words = re.findall(r'\w+', m.group(2) or '')
    return m.group(1), words[-1] if words else ''


def function_of(arg):
    """The bound function's name from a template argument: &F, &N::F or static_cast<...>(&F)."""
    m = re.match(r'^static_cast<.*>\(\s*&\s*([\w:]+)\s*\)$', arg.strip(), re.S)
    if m:
        return m.group(1)
    return arg.strip().lstrip('&').strip()


def binder_rows(text):
    """[(position, Row)] of the binder rows and entry points of a text."""
    out = []
    code = cb.sb.strip_code(text)
    for m in re.finditer(r'\b(ScMethod|ScStatic|ScMethodFormat|ScStaticFormat)(Wrapper)?<', code):
        end = balanced(code, m.end() - 1)
        targs = cb.split_args(text[m.end():end - 1])
        function = function_of(targs[0])
        tags = tuple(normal_tag(t) for t in targs[1:])
        if m.group(2):
            d = re.search(r'ccAddExternal(?:Static|Object)Function\(\s*"([^"]+)"\s*,\s*$', text[:m.start()])
            if not d:
                continue  # an entry point named elsewhere (a declaration, a test)
            out.append((m.start(), Row(d.group(1), None, 'binder', entry=FORMS[m.group(1)], function=function,
                                       tags=tags, targs=targs)))
            continue
        rest = text[end:]
        a = re.match(r'\s*\(', rest)
        if not a:
            continue  # the name of a template, not a row
        close = balanced(rest, a.end() - 1, '(', ')')
        args = cb.split_args(rest[a.end():close - 1])
        name = args[0].strip()
        if not (name.startswith('"') and name.endswith('"')):
            raise cb.Fail('a row without a literal name: %s' % text[m.start():m.start() + end + close])
        plugin = args[1].strip() if len(args) > 1 else function
        out.append((m.start(), Row(name.strip('"'), plugin, 'binder', entry=FORMS[m.group(1)], function=function,
                                   tags=tags, targs=targs)))
    return out


def file_rows(text):
    """[Row] of a file in order: raw rows and binder rows."""
    found = []
    for m, name, sc, plugin, kind in cb.rows_of(text):
        found.append((m.start(), Row(name, plugin if kind == 'row' else None, 'raw', wrapper=sc)))
    found += binder_rows(text)
    return [r for _, r in sorted(found, key=lambda x: x[0])]


def tables(rev, worktree=None):
    """{API file: [Row]} of a revision (from git), or of a directory's files."""
    result = {}
    if worktree:
        for path in cb.api_files(worktree):
            result[path] = file_rows(cb.sb.read_text(os.path.join(worktree, path)))
        return result
    names = co.git('ls-tree', '--name-only', rev, API_DIR + '/').splitlines()
    for path in names:
        if path.endswith('.cpp'):
            text = co.git('show', '%s:%s' % (rev, path))
            result[path] = file_rows(text.replace('\r\n', '\n'))
    return result


def check_tables(old, new):
    """Prints the differences of names, order and plugin functions; returns (rows compared, problems)."""
    problems = []
    count = 0
    for path in sorted(set(old) | set(new)):
        a, b = old.get(path, []), new.get(path, [])
        if [r.name for r in a] != [r.name for r in b]:
            problems.append('%s: the names or their order differ' % path)
            for line in difflib.unified_diff([r.name for r in a], [r.name for r in b], lineterm='', n=0):
                problems.append('    ' + line)
            continue
        for ra, rb in zip(a, b):
            count += 1
            pa = ra.plugin and re.sub(r'\s', '', ra.plugin).lstrip('&')
            pb = rb.plugin and re.sub(r'\s', '', rb.plugin).lstrip('&')
            if becomes_member_row(ra, rb) and pa == re.sub(r'\s', '', ra.function) \
                    and pb == re.sub(r'\s', '', rb.function):
                continue  # the row's function is its plugin function in both: compared by code
            if pa != pb:
                problems.append('%s: %s: plugin function %s, was %s' % (path, ra.name, pb, pa))
    return count, problems


# ---------------------------------------------------------------------------------------------------------------
# Code
# ---------------------------------------------------------------------------------------------------------------

# An entry point's decorated name: an auto template parameter is $M<its type>, then the function's name (1?F@N@@
# for N::F) and its own encoding (Y...)
ENTRY = re.compile(r'^\?\?\$(MethodCall|StaticCall|MethodFormatCall|StaticFormatCall)@\$M.*?1\?((?:\w+@)*?\w+)'
                   r'@@Y')


def demangled_tags(label):
    """The normalised tags of an entry point's instantiation, from dumpbin's demangled name."""
    m = re.search(r'\((?:struct )?RuntimeScriptValue __cdecl ScriptBinderDetail::\w+Call<(.*)>\(', label)
    if not m:
        return ()
    targs = m.group(1)
    found = []
    for t in re.finditer(r'\b(?:struct )?(%s)\b(<[^<>]*>)?' % '|'.join(TAGS), targs):
        found.append(normal_tag(t.group(1) + (t.group(2) or '')))
    return tuple(found)


def mangled_number(text):
    """An integer of an MSVC decorated name: $00..$09 are 1..10, $0A@ is 0, $0<hex as A-P>@ the rest."""
    if re.match(r'^\d$', text):
        return int(text) + 1
    return int(''.join('%x' % (ord(c) - ord('A')) for c in text.rstrip('@')) or '0', 16)


def entry_of_symbol(symbol):
    """(entry, qualified function, tags) of an entry point's decorated name (an MSVC map file), or None."""
    m = ENTRY.match(symbol)
    if not m:
        return None
    qualified = '::'.join(reversed(m.group(2).split('@')))
    tags = []
    for t in re.finditer(r'U(ScVoidResult|ScUndefinedResult|ScBoolResult)@@'
                         r'|\?\$(ScBoolArg|ScIntArg)@\$0(\d|[A-P]+@)'
                         r'|\?\$(ScManagedBy)@\$M.*?1\?(\w+)@@'
                         r'|\?\$(ScResultAs)@[UV](\w+)@', symbol):
        if t.group(1):
            tags.append((t.group(1), ''))
        elif t.group(2):
            tags.append((t.group(2), str(mangled_number(t.group(3)))))
        elif t.group(4):
            tags.append((t.group(4), t.group(5)))
        else:
            tags.append((t.group(6), t.group(7)))
    return m.group(1), qualified, tuple(tags)


def functions_of(dumpbin, env, objects):
    """{'raw': {Sc_ name: set(code)}, 'binder': {(entry, qualified function, tags): set(code)},
    'symbols': {Sc_ name or binder key: set(symbol)}, 'code': {symbol: set(code)}} of objects."""
    raw = collections.defaultdict(set)
    binder = collections.defaultdict(set)
    symbols = collections.defaultdict(set)
    by_symbol = collections.defaultdict(set)
    for path in objects:
        for label, lines in co.disassembly_functions(dumpbin, env, path):
            symbol = label[:-1].split(' (', 1)[0]
            code = tuple(lines)
            by_symbol[symbol].add(code)
            m = re.match(r'^\?(Sc_\w+)@@', symbol)
            if m:
                raw[m.group(1)].add(code)
                symbols[m.group(1)].add(symbol)
                continue
            key = entry_of_symbol(symbol)
            if key:
                if tuple(sorted(key[2])) != tuple(sorted(demangled_tags(label))):
                    raise cb.Fail('the tags of %s read %s from the decorated name, %s from the demangled one'
                                  % (symbol, key[2], demangled_tags(label)))
                binder[key].add(code)
                symbols[key].add(symbol)
    return {'raw': raw, 'binder': binder, 'symbols': symbols, 'code': by_symbol}


def binder_key(row, funcs):
    """The key of functions_of that answers to a binder row, or None."""
    want_tags = tuple(sorted(row.tags))
    found = [k for k in funcs['binder'] if k[0] == row.entry and tuple(sorted(k[2])) == want_tags
             and (k[1] == row.function or k[1].endswith('::' + row.function))]
    return found[0] if len(found) == 1 else None


def code_of(row, funcs):
    """(set of codes, symbol description) of the function a row registers, or (None, why)."""
    if row.kind == 'raw':
        codes = funcs['raw'].get(row.wrapper)
        return (codes, row.wrapper) if codes else (None, 'no symbol %s' % row.wrapper)
    key = binder_key(row, funcs)
    if key is None:
        want_tags = tuple(sorted(row.tags))
        found = [k for k in funcs['binder'] if k[0] == row.entry and tuple(sorted(k[2])) == want_tags
                 and (k[1] == row.function or k[1].endswith('::' + row.function))]
        return None, '%d instantiations answer to %s' % (len(found), row.label())
    return funcs['binder'][key], key


# ---------------------------------------------------------------------------------------------------------------
# Object files: relocations, and the compile command of a source
# ---------------------------------------------------------------------------------------------------------------

def section_relocations(dumpbin, env, obj):
    """{section number: [(offset, symbol)]} of an object, sorted by offset."""
    out = {}
    for part in re.split(r'\n(?=RELOCATIONS #)', co.dumpbin_text(dumpbin, env, obj, '/relocations')):
        m = re.match(r'RELOCATIONS #([0-9A-F]+)', part)
        if m:
            # offset, type, the value applied to (two words for ADDR64), the symbol's index and name
            rows = re.findall(r'^\s*([0-9A-F]{8})\s+\w+\s+[0-9A-F]{8}(?:\s+[0-9A-F]{8})?\s+[0-9A-F]+\s+(\S+)', part,
                              re.M)
            out[int(m.group(1), 16)] = sorted((int(o, 16), s) for o, s in rows)
    return out


def defined_symbols(dumpbin, env, obj):
    """{symbol: (section number, value, is a function)} of the symbols an object defines."""
    out = {}
    for line in co.dumpbin_text(dumpbin, env, obj, '/symbols').splitlines():
        m = re.match(r'^[0-9A-F]+\s+([0-9A-F]{8})\s+SECT([0-9A-F]+)\s+notype( \(\))?\s+(?:External|Static)\s+'
                     r'\|\s+(\S+)', line)
        if m:
            out.setdefault(m.group(4), (int(m.group(2), 16), int(m.group(1), 16), bool(m.group(3))))
    return out


def object_references(dumpbin, env, obj):
    """{function symbol: [the symbols its relocations name, in the order of their offsets]} of an object's functions:
    the relocations of a section go to the first function symbol defined in that section (with /Gy each function is
    a section of its own)."""
    section_of = {}
    for symbol, (section, _, function) in defined_symbols(dumpbin, env, obj).items():
        if function:
            section_of.setdefault(section, symbol)
    out = collections.defaultdict(list)
    for section, rows in section_relocations(dumpbin, env, obj).items():
        if section in section_of:
            out[section_of[section]] += [s for _, s in rows]
    return out


# The binder's functions that build a row or return a wrapper: where the compiler did not inline them, a reference to
# one stands for the references in its body
ROW_HELPERS = re.compile(r'^\?\?\$(?:ScMethod|ScStatic|ScMethodFormat|ScStaticFormat|ScMethodWrapper|ScStaticWrapper|'
                         r'ScMethodFormatWrapper|ScStaticFormatWrapper|MethodCallOf|StaticCallOf|MethodFormatCallOf|'
                         r'StaticFormatCallOf)@')


def expand_references(refs, sequence, depth=0):
    """A function's references with each row helper defined in the object replaced by its own references."""
    out = []
    for s in sequence:
        if ROW_HELPERS.match(s) and s in refs and depth < 4:
            out += expand_references(refs, refs[s], depth + 1)
        else:
            out.append(s)
    return out


def compile_entry(build, source):
    """The entry of compile_commands.json of a build for a source (an absolute path)."""
    with open(os.path.join(build, 'compile_commands.json'), encoding='utf-8') as f:
        entries = json.load(f)
    want = os.path.normcase(os.path.abspath(source))
    found = [e for e in entries
             if os.path.normcase(os.path.abspath(os.path.join(e['directory'], e['file']))) == want]
    if not found:
        raise cb.Fail('%s/compile_commands.json has no entry for %s' % (build, source))
    return found[0]


def command_args(entry):
    """The compiler and its options, without the source, the outputs, /GL and the precompiled header options."""
    out = []
    for a in shlex.split(entry['command'], posix=False):
        a = a.strip('"') if a.startswith('"') else a
        # case matters: /Fp names the precompiled header, /fp: is the floating-point model
        if a[:1] in '/-' and (a[1:3] in ('Fo', 'Fd', 'Fp', 'Yu', 'Yc', 'FI') or a[1:] in ('GL', 'c')):
            continue
        if os.path.normcase(a.replace('/', os.sep)).endswith(os.path.normcase(entry['file'].replace('/', os.sep))):
            continue
        out.append(a)
    return out


def compile_source(entry, args, source, obj, env):
    """(exit code, output) of compiling a source to an object with the options."""
    if os.path.exists(obj):
        os.remove(obj)
    res = subprocess.run(args + ['/c', '/Fo' + obj, source], cwd=entry['directory'], env=env, capture_output=True,
                         text=True, errors='replace')
    return res.returncode, res.stdout + res.stderr


# ---------------------------------------------------------------------------------------------------------------
# Rows bound from a member: paired by compiling their template arguments
# ---------------------------------------------------------------------------------------------------------------

MEMBER_TEMPLATES = ('FieldGetter', 'FieldSetter', 'FlagGetter', 'FlagSetter')
PROBE_WRAPPERS = {'MethodCall': ('ScMethodWrapper', 'ScriptAPIObjectFunction'),
                  'StaticCall': ('ScStaticWrapper', 'ScriptAPIFunction')}


def is_member_row(row):
    return row.kind == 'binder' and any(row.function.startswith(t + '<') for t in MEMBER_TEMPLATES)


def becomes_member_row(ra, rb):
    return is_member_row(rb) and not is_member_row(ra) and ra.kind == 'binder'


def plugin_prefix(plugin):
    """The start of the decorated name of a function written as a name (N::F: ?F@N@@), or None."""
    name = (plugin or '').strip().lstrip('&').strip()
    if not re.fullmatch(r'\w+(::\w+)*', name):
        return None
    return '?' + '@'.join(reversed(name.split('::'))) + '@@'


def probe_text(api_text, rows):
    """A translation unit with the includes and using-directives of an API file and, per row index, a constant for
    the row's wrapper and one for its function."""
    head = [line for line in api_text.split('\n') if line.startswith(('#include', 'using namespace'))]
    out = ['// Generated by Script/compare_bindings.py: the wrapper and the function of each row', *head, '']
    for i, row in rows:
        wrapper, kind = PROBE_WRAPPERS[row.entry]
        out += ['extern %s *const kBindingWrapper_%d;' % (kind, i),
                '%s *const kBindingWrapper_%d = %s<%s>();' % (kind, i, wrapper, ', '.join(row.targs)),
                'extern void *const kBindingFunction_%d;' % i,
                'void *const kBindingFunction_%d = reinterpret_cast<void *>(%s);' % (i, row.targs[0])]
    return '\n'.join(out) + '\n'


def initial_symbol(dumpbin, env, obj, variable, defined, relocations, refs):
    """The symbol a constant of the probe is initialised with: its relocation, or its dynamic initializer's."""
    init = [s for s in refs if s.startswith('??__E%s@' % variable)]
    if init:
        found = [s for s in refs[init[0]] if not s.startswith('?kBinding')]
        return found[0] if found else None
    sym = [s for s in defined if s.startswith('?%s@@' % variable)]
    if len(sym) != 1:
        return None
    section, value, _ = defined[sym[0]]
    found = [s for offset, s in relocations.get(section, ()) if offset == value]
    return found[0] if len(found) == 1 else None


def probe_pairs(worktree, bdir, keep, label, rows_by_path, env, dumpbin):
    """{(path, row index): (wrapper symbol, function symbol)} of the ScMethod and ScStatic rows of the files given,
    compiled in a probe each with the file's command of the build. Fails when a probe does not compile or a symbol
    is not found."""
    os.makedirs(keep, exist_ok=True)
    out = {}
    for path, rows in sorted(rows_by_path.items()):
        probed = [(i, r) for i, r in enumerate(rows) if r.kind == 'binder' and r.entry in PROBE_WRAPPERS and r.targs]
        source = os.path.join(worktree, path)
        entry = compile_entry(bdir, source)
        stem = '%s-%s' % (label, os.path.basename(path)[:-4])
        probe = os.path.abspath(os.path.join(keep, stem + '.cpp'))
        obj = os.path.abspath(os.path.join(keep, stem + '.obj'))
        with open(probe, 'w', encoding='utf-8', newline='\n') as f:
            f.write(probe_text(cb.sb.read_text(source), probed))
        code, output = compile_source(entry, command_args(entry), probe, obj, env)
        if code != 0:
            raise cb.Fail('the probe of %s does not compile (%s):\n%s' % (path, probe, output[-4000:]))
        out.update(read_probe(dumpbin, env, obj, path, probed))
    return out


def read_probe(dumpbin, env, obj, path, probed):
    defined = defined_symbols(dumpbin, env, obj)
    relocations = section_relocations(dumpbin, env, obj)
    refs = object_references(dumpbin, env, obj)
    out = {}
    for i, row in probed:
        wrapper = initial_symbol(dumpbin, env, obj, 'kBindingWrapper_%d' % i, defined, relocations, refs)
        function = initial_symbol(dumpbin, env, obj, 'kBindingFunction_%d' % i, defined, relocations, refs)
        if not wrapper or not function:
            raise cb.Fail('%s: the probe of %s names no %s' % (obj, row.name, 'wrapper' if not wrapper else 'function'))
        out[(path, i)] = (wrapper, function)
    return out


def check_probe(probes, rows_by_path, wrapper_symbol, revision):
    """Fails where the probe names another wrapper or function than the name pairing and the row do.
    wrapper_symbol(row) gives the name pairing's set of symbols of a row's wrapper. Returns the rows checked."""
    checked = 0
    for (path, i), (wrapper, function) in sorted(probes.items()):
        row = rows_by_path[path][i]
        if is_member_row(row):
            template = row.function.split('<', 1)[0]
            if not wrapper.startswith('??$MethodCall@') or '??$%s@' % template not in wrapper \
                    or not function.startswith('??$%s@' % template):
                raise cb.Fail('%s, %s %s: the probe names the wrapper %s and the function %s'
                              % (revision, path, row.name, wrapper, function))
            continue
        symbols = wrapper_symbol(row)
        if symbols is None:
            continue  # the name pairing does not resolve it either: no check
        prefix = plugin_prefix(row.function)
        if wrapper not in symbols or (prefix and not function.startswith(prefix)):
            raise cb.Fail('%s, %s %s: the probe names the wrapper %s and the function %s, the name pairing %s and %s'
                          % (revision, path, row.name, wrapper, function, sorted(symbols), row.function))
        checked += 1
    return checked


def member_files(old_rows, new_rows):
    """{path: (base rows, new rows)} of the files with rows that become member rows."""
    return {p: (old_rows[p], new_rows[p]) for p in old_rows if p in new_rows and
            any(becomes_member_row(ra, rb) for ra, rb in zip(old_rows[p], new_rows[p]))}


def operands(lines):
    """The displacements of memory operands not on the stack, and the immediates, of instructions (in order: a register
    that a mov or lea set from rsp addresses the stack until it is set again)."""
    disp, imm = set(), set()
    stack = {'rsp', 'rbp'}
    for line in lines:
        for m in re.finditer(r'\[(\w+)([+-][0-9A-F]+h)?\]', line):
            if m.group(1) not in stack and m.group(2):
                disp.add('%+xh' % int(m.group(2)[:-1], 16))
        m = re.match(r'^(?:mov|lea)\s+(\w+),\s*(\[?rsp\b)?', line)
        if m and m.group(1) not in ('rsp', 'rbp'):
            if m.group(2):
                stack.add(m.group(1))
            else:
                stack.discard(m.group(1))
        for m in re.finditer(r',\s*(-?[0-9A-F]+h|\d+)$', line):
            imm.add(m.group(1))
    return disp, imm


def strip_addresses(code):
    return [re.sub(r'^[0-9A-F]{8,16}:\s*', '', x) for x in code]


def inlined_call(base_wrapper, new_wrapper, base_plugin, plugin_symbol, plugin_body):
    """None when the new wrapper is the base wrapper with its call of the plugin function replaced by that function's
    body, else why not. Checked: the base wrapper calls the plugin function once; the new one does not call it and
    calls what the base one calls besides it; the lines that differ hold every memory displacement (off the stack) and
    immediate of the plugin function's body, and no memory displacement that neither the body nor the base wrapper
    has."""
    a, b = strip_addresses(base_wrapper), strip_addresses(new_wrapper)
    calls_a = [x for x in a if re.match(r'^(call|jmp)\s', x) and not re.match(r'^jmp\s+[0-9A-F]+$', x)]
    calls_b = [x for x in b if re.match(r'^(call|jmp)\s', x) and not re.match(r'^jmp\s+[0-9A-F]+$', x)]
    own = [x for x in calls_a if x.split()[-1] == base_plugin]
    if len(own) != 1:
        return 'the base wrapper calls %s %d times' % (base_plugin, len(own))
    if any(plugin_symbol in x for x in b):
        return 'the new wrapper still calls %s' % plugin_symbol
    if [x for x in calls_a if x not in own] != calls_b:
        return 'the other calls differ: %s, %s' % (calls_a, calls_b)
    changed = []
    for tag, _, _, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag != 'equal':
            changed += b[j1:j2]
    body = [x for x in strip_addresses(plugin_body) if x != 'ret']
    want_disp, want_imm = operands(body)
    have_disp, have_imm = operands(changed)
    if not want_disp <= have_disp or not want_imm <= have_imm:
        return 'the changed lines lack %s' % sorted((want_disp - have_disp) | (want_imm - have_imm))
    base_disp, _ = operands(a)
    if not have_disp <= want_disp | base_disp:
        return 'the changed lines address %s, which neither the plugin function nor the base wrapper does' % sorted(
            have_disp - want_disp - base_disp)
    return None


def plugin_objects(rev, bdir, old_rows, new_rows):
    """The engine objects of a build that may define the base's functions of rows that become member rows (the
    sources that name them)."""
    names = set()
    for path, (a, b) in member_files(old_rows, new_rows).items():
        for ra, rb in zip(a, b):
            if becomes_member_row(ra, rb):
                names.add(ra.function.split('::')[-1])
    files = set()
    for name in sorted(names):
        out = subprocess.run(['git', '-C', REPO, 'grep', '-l', '-w', name, rev, '--', 'Engine'], capture_output=True,
                             text=True).stdout
        files |= {line.split(':', 1)[1] for line in out.splitlines() if line.endswith('.cpp')}
    with open(os.path.join(bdir, 'compile_commands.json'), encoding='utf-8') as f:
        entries = json.load(f)
    out = []
    for e in entries:
        source = os.path.abspath(os.path.join(e['directory'], e['file'])).replace('\\', '/')
        if 'engine.dir' in e['output'].replace('\\', '/') and any(source.endswith('/' + p) for p in files):
            out.append(os.path.join(e['directory'], e['output']))
    return sorted(out)


def single(codes):
    return next(iter(codes)) if codes and len(codes) == 1 else None


def compare_members(members, old_funcs, new_funcs, logic_code, missing, args):
    """Compares the rows that became member rows ({(base function, new function): {'names', 'base', 'new'}}, base and
    new the probe's (wrapper, function)): the plugin function (the base's named function against the instantiation)
    and the wrapper. Prints the results; returns the number of problems."""
    problems = 0
    for key, m in members.items():
        (base_wrapper, base_plugin), (new_wrapper, new_plugin) = m['base'], m['new']
        plugin_a = single(logic_code.get(base_plugin))
        plugin_b = single(new_funcs['code'].get(new_plugin))
        wrapper_a = single(old_funcs['code'].get(base_wrapper))
        wrapper_b = single(new_funcs['code'].get(new_wrapper))
        if None in (plugin_a, plugin_b, wrapper_a, wrapper_b):
            what = [n for n, c in (('base plugin function %s' % base_plugin, plugin_a),
                                   ('new plugin function %s' % new_plugin, plugin_b),
                                   ('base wrapper %s' % base_wrapper, wrapper_a),
                                   ('new wrapper %s' % new_wrapper, wrapper_b)) if c is None]
            missing.append('%s: not exactly one code of %s' % (', '.join(m['names']), ', '.join(what)))
            m['plugin'] = m['wrapper'] = 'missing'
            problems += 1
            continue
        m['plugin'] = 'identical' if strip_addresses(plugin_a) == strip_addresses(plugin_b) else 'differ'
        if wrapper_a == wrapper_b:
            m['wrapper'] = 'identical'
        else:
            why = inlined_call(wrapper_a, wrapper_b, base_plugin, new_plugin, plugin_b)
            m['wrapper'] = 'inlined' if why is None else 'differ'
            m['why'] = why
        m['code'] = (plugin_a, plugin_b, wrapper_a, wrapper_b)
        problems += (m['plugin'] != 'identical') + (m['wrapper'] == 'differ')
    done = [m for m in members.values() if m['plugin'] != 'missing']
    print('member rows: %d rows of %d functions; plugin functions %d identical, %d differ; wrappers %d identical, '
          '%d with the call replaced by the inlined body, %d differ'
          % (sum(len(m['names']) for m in members.values()), len(members),
             sum(m['plugin'] == 'identical' for m in done), sum(m['plugin'] == 'differ' for m in done),
             sum(m['wrapper'] == 'identical' for m in done), sum(m['wrapper'] == 'inlined' for m in done),
             sum(m['wrapper'] == 'differ' for m in done)))
    shown = 0
    for key, m in members.items():
        if m['plugin'] == 'differ' or m['wrapper'] == 'differ':
            if shown >= args.show:
                break
            shown += 1
            plugin_a, plugin_b, wrapper_a, wrapper_b = m['code']
            print('\n  DIFFER: %s -> %s (%s)%s' % (key[0], key[1], ', '.join(m['names']),
                                                   (': ' + m['why']) if m.get('why') else ''))
            if m['plugin'] == 'differ':
                for line in difflib.unified_diff(strip_addresses(plugin_a), strip_addresses(plugin_b), 'base', 'new',
                                                 lineterm='', n=2):
                    print('    ' + line)
            if m['wrapper'] == 'differ':
                for line in difflib.unified_diff(list(wrapper_a), list(wrapper_b), 'base', 'new', lineterm='', n=2):
                    print('    ' + line)
    return problems


def member_summary(members):
    if not members:
        return ''
    rows = sum(len(m['names']) for m in members.values())
    inlined = sum(len(m['names']) for m in members.values() if m['wrapper'] == 'inlined')
    return ('; %d rows (%d functions) bound from members: plugin functions identical, wrappers identical for %d rows, '
            'the call replaced by the inlined body for %d' % (rows, len(members), rows - inlined, inlined))


def collect_members(files, old_probe, new_probe):
    """{(base function, new function): {'names', 'base', 'new'}} of the rows that become member rows."""
    members = {}
    for path, (a, b) in sorted(files.items()):
        for i, (ra, rb) in enumerate(zip(a, b)):
            if becomes_member_row(ra, rb):
                m = members.setdefault((ra.function, rb.function), {'names': [], 'base': old_probe[(path, i)],
                                                                    'new': new_probe[(path, i)]})
                m['names'].append(ra.name)
    return members


# ---------------------------------------------------------------------------------------------------------------
# --release: the engine executable users get (MSVC Release: /O2 /GL, LTCG), paired through its map file
# ---------------------------------------------------------------------------------------------------------------

RELEASE_ARGS = ['-DCMAKE_BUILD_TYPE=Release', '-DAGS_BUILD_TOOLS=0', '-DAGS_TESTS=0',
                '-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/MAP', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON']


class Executable:
    """The functions of a linked executable: symbol -> address from the map file, address -> instructions from
    dumpbin; a function runs from its address to the next address any symbol has."""

    def __init__(self, dumpbin, env, exe, map_file):
        self.symbols = {}
        by_address = collections.defaultdict(list)
        with open(map_file, encoding='utf-8', errors='replace') as f:
            for line in f:
                m = re.match(r'^\s*[0-9a-f]{4}:[0-9a-f]+\s+(\S+)\s+([0-9a-f]{8,16})\s', line)
                if m:
                    address = int(m.group(2), 16)
                    self.symbols[m.group(1)] = address
                    by_address[address].append(m.group(1))
        # identical code folded by the linker (/OPT:ICF): several names at one address
        self.aliases = {a: sorted(n) for a, n in by_address.items()}
        self.names = {a: n[0] for a, n in self.aliases.items()}
        self.addresses = sorted(by_address)
        text = subprocess.run([dumpbin, '/nologo', '/disasm:nobytes', exe], env=env, capture_output=True, text=True,
                              errors='replace').stdout
        self.code = {}
        for line in text.splitlines():
            m = re.match(r'^\s+([0-9A-F]{16}): (.*)$', line)
            if m:
                self.code[int(m.group(1), 16)] = ' '.join(m.group(2).split())
        self.code_addresses = sorted(self.code)

    def body(self, symbol):
        """The normalised instructions of a function: absolute addresses as symbol names (or +offset inside the
        function, or ADDR)."""
        return self.body_at(self.symbols[symbol])

    def body_at(self, start):
        i = bisect.bisect_right(self.addresses, start)
        end = self.addresses[i] if i < len(self.addresses) else start + 4096
        j = bisect.bisect_left(self.code_addresses, start)
        out = []
        while j < len(self.code_addresses) and self.code_addresses[j] < end:
            out.append(re.sub(r'\b([0-9A-F]{16})h?\b', lambda m: self.address_name(int(m.group(1), 16), start, end),
                              self.code[self.code_addresses[j]]))
            j += 1
        while out and out[-1] == 'int 3':  # the padding up to the next function depends on where this one is
            out.pop()
        return tuple(out)

    def address_name(self, address, start, end):
        if start <= address < end:
            return '+%x' % (address - start)
        return self.names.get(address, 'ADDR')


def release_build(worktree, bdir, env, rev, keep):
    co.checkout(worktree, rev)
    cmake = co.tool('cmake', env)
    if not os.path.isfile(os.path.join(bdir, 'build.ninja')):
        co.run([cmake, '-S', worktree, '-B', bdir, '-G', 'Ninja', *RELEASE_ARGS], env=env, capture=True)
    co.run([cmake, '--build', bdir, '--target', 'ags'], env=env, capture=True)
    os.makedirs(keep, exist_ok=True)
    for name in ('ags.exe', 'ags.map'):
        with open(os.path.join(bdir, name), 'rb') as f, open(os.path.join(keep, name), 'wb') as g:
            g.write(f.read())
    return os.path.join(keep, 'ags.exe'), os.path.join(keep, 'ags.map')


def release_symbol(row, exe):
    """The decorated name of the function a row registers, in an executable."""
    if row.kind == 'raw':
        found = [s for s in exe.symbols if s.startswith('?%s@@' % row.wrapper)]
    else:
        want = tuple(sorted(row.tags))
        found = []
        for s in exe.symbols:
            key = entry_of_symbol(s)
            if key and key[0] == row.entry and tuple(sorted(key[2])) == want and \
                    (key[1] == row.function or key[1].endswith('::' + row.function)):
                found.append(s)
    return found[0] if len(found) == 1 else None


def compare_release(args, base, new, old_rows, new_rows):
    env = co.build_env()
    dumpbin = co.tool('dumpbin', env)
    worktree = os.path.join(args.work_dir, 'src')
    bdir = os.path.join(args.work_dir, 'release')
    probes = os.path.join(args.work_dir, 'binding-probes')
    files = member_files(old_rows, new_rows)
    print('building base (Release, LTCG)...', flush=True)
    old_exe = Executable(dumpbin, env,
                         *release_build(worktree, bdir, env, base, os.path.join(args.work_dir, 'rel-base')))
    old_probe = probe_pairs(worktree, bdir, probes, 'rel-base', {p: a for p, (a, _) in files.items()}, env, dumpbin)
    print('building new (Release, LTCG)...', flush=True)
    new_exe = Executable(dumpbin, env,
                         *release_build(worktree, bdir, env, new, os.path.join(args.work_dir, 'rel-new')))
    new_probe = probe_pairs(worktree, bdir, probes, 'rel-new', {p: b for p, (_, b) in files.items()}, env, dumpbin)

    def release_wrapper(exe):
        def symbols(row):
            symbol = release_symbol(row, exe)
            return None if symbol is None else {symbol}
        return symbols

    if files:
        checked = (check_probe(old_probe, {p: a for p, (a, _) in files.items()}, release_wrapper(old_exe), 'base'),
                   check_probe(new_probe, {p: b for p, (_, b) in files.items()}, release_wrapper(new_exe), 'new'))
        print('probes: %d files; %d and %d rows of base and new paired by name as by the probe'
              % (len(files), checked[0], checked[1]))
    pairs, missing = {}, []
    for path in sorted(old_rows):
        for ra, rb in zip(old_rows[path], new_rows.get(path, [])):
            if becomes_member_row(ra, rb):
                continue
            sa, sb_ = release_symbol(ra, old_exe), release_symbol(rb, new_exe)
            if not sa or not sb_:
                missing.append('%s %s: %s' % (path, ra.name, ra.label() if not sa else rb.label()))
                continue
            pairs.setdefault((sa, sb_), []).append(ra.name)
    same = [k for k in pairs if old_exe.body(k[0]) == new_exe.body(k[1])]
    differ = [k for k in pairs if k not in same]
    members = collect_members(files, old_probe, new_probe)
    member_differ = []
    for key, m in members.items():
        symbols = (*m['base'], *m['new'])
        absent = [s for s in symbols if s not in (old_exe.symbols if s in m['base'] else new_exe.symbols)]
        if absent:
            missing.append('%s: no symbol %s in the map' % (', '.join(m['names']), ', '.join(absent)))
            continue
        (wa, pa), (wb, pb) = m['base'], m['new']
        m['plugin'] = old_exe.body(pa) == new_exe.body(pb)
        m['wrapper'] = old_exe.body(wa) == new_exe.body(wb)
        if not (m['plugin'] and m['wrapper']):
            member_differ.append(key)
    insns = (sum(len(old_exe.body(a)) for a, _ in pairs), sum(len(new_exe.body(b)) for _, b in pairs))
    calls = (sum(sum(1 for i in old_exe.body(a) if i.startswith(('call', 'jmp ')) and '+' not in i) for a, _ in pairs),
             sum(sum(1 for i in new_exe.body(b) if i.startswith(('call', 'jmp ')) and '+' not in i) for _, b in pairs))
    print('release: %d wrapper pairs, %d identical, %d differ, %d rows not found; instructions %d -> %d, calls and '
          'tail jumps %d -> %d' % (len(pairs), len(same), len(differ), len(missing), insns[0], insns[1], calls[0],
                                   calls[1]))
    if members:
        done = [m for m in members.values() if 'plugin' in m]
        print('release, member rows: %d rows of %d functions; plugin functions %d identical, %d differ; wrappers %d '
              'identical, %d differ' % (sum(len(m['names']) for m in members.values()), len(members),
                                        sum(m['plugin'] for m in done), sum(not m['plugin'] for m in done),
                                        sum(m['wrapper'] for m in done), sum(not m['wrapper'] for m in done)))
    for m in missing[:20]:
        print('  not found: ' + m)
    for k in differ[:args.show]:
        print('\n  DIFFER: %s -> %s (%s)' % (k[0], k[1], ', '.join(pairs[k])))
        for line in difflib.unified_diff(list(old_exe.body(k[0])), list(new_exe.body(k[1])), 'base', 'new',
                                         lineterm='', n=2):
            print('    ' + line)
    for key in member_differ[:args.show]:
        m = members[key]
        print('\n  DIFFER: %s -> %s (%s)' % (key[0], key[1], ', '.join(m['names'])))
        for what, a, b in (('plugin function', m['base'][1], m['new'][1]), ('wrapper', m['base'][0], m['new'][0])):
            if old_exe.body(a) != new_exe.body(b):
                print('    %s %s -> %s (names at the new address: %s)'
                      % (what, a, b, ', '.join(new_exe.aliases.get(new_exe.symbols[b], ()))))
                for line in difflib.unified_diff(list(old_exe.body(a)), list(new_exe.body(b)), 'base', 'new',
                                                 lineterm='', n=2):
                    print('      ' + line)
    ok = not differ and not missing and not member_differ
    extra = ('; %d rows (%d functions) bound from members: plugin functions and wrappers identical'
             % (sum(len(m['names']) for m in members.values()), len(members))) if members else ''
    print('\nRESULT: release: %d of %d wrappers identical%s' % (len(same), len(pairs), extra) if ok
          else '\nRESULT: differences')
    return 0 if ok else 1


def api_objects(bdir, src):
    """The object files of the engine target compiled from the API directory."""
    with open(os.path.join(bdir, 'compile_commands.json'), encoding='utf-8') as f:
        entries = json.load(f)
    out = {}
    for e in entries:
        source = os.path.abspath(os.path.join(e['directory'], e['file'])).replace('\\', '/')
        if '/%s/' % API_DIR in source and 'engine.dir' in e['output'].replace('\\', '/'):
            out[source.rsplit('/', 1)[1]] = os.path.join(e['directory'], e['output'])
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('base', nargs='?')
    ap.add_argument('new', nargs='?')
    ap.add_argument('--work-dir', default=os.path.join(REPO, '.compare', 'cmp'))
    ap.add_argument('--show', type=int, default=10, help='diffs to print (default 10)')
    ap.add_argument('--tables-only', action='store_true')
    ap.add_argument('--reuse', action='store_true',
                    help='compare the objects of the last run again (no checkout, no build)')
    ap.add_argument('--release', action='store_true',
                    help='compare the Release engine executable (LTCG) instead of the MinSizeRel objects')
    ap.add_argument('--self-test', action='store_true')
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not args.base:
        ap.error('the base revision is required')
    base = co.git('rev-parse', '--verify', args.base + '^{commit}')
    new, new_label = co.resolve_new(args.new)
    print('base: %s (%s)\nnew:  %s (%s)' % (args.base, base[:10], new_label, new[:10]))

    old_rows, new_rows = tables(base), tables(new)
    count, problems = check_tables(old_rows, new_rows)
    print('tables: %d rows in %d files; %s' % (count, len(new_rows), 'same names, order and plugin functions'
                                                if not problems else '%d differences' % len(problems)))
    for p in problems:
        print('  ' + p)
    if args.tables_only:
        return 1 if problems else 0
    try:
        if args.release:
            return compare_release(args, base, new, old_rows, new_rows) or (1 if problems else 0)
        return compare_objects(args, base, new, old_rows, new_rows, problems)
    except cb.Fail as e:
        print('compare_bindings: %s' % e, file=sys.stderr)
        return 1


def compare_objects(args, base, new, old_rows, new_rows, problems):
    env = co.build_env()
    dumpbin = co.tool('dumpbin', env)
    worktree = os.path.join(args.work_dir, 'src')
    bdir = os.path.join(args.work_dir, 'build')
    kept = os.path.join(args.work_dir, 'binding-objects')
    kept_logic = os.path.join(kept, 'logic')
    probes = os.path.join(args.work_dir, 'binding-probes')
    files = member_files(old_rows, new_rows)
    old_files = {p: a for p, (a, _) in files.items()}
    new_files = {p: b for p, (_, b) in files.items()}
    if args.reuse:
        old_objects = sorted(os.path.join(kept, f) for f in os.listdir(kept) if f.endswith('.obj'))
        old_probe = {}
        for path, rows in old_files.items():
            probed = [(i, r) for i, r in enumerate(rows) if r.kind == 'binder' and r.entry in PROBE_WRAPPERS]
            obj = os.path.join(probes, 'base-%s.obj' % os.path.basename(path)[:-4])
            old_probe.update(read_probe(dumpbin, env, obj, path, probed))
    else:
        print('building base...', flush=True)
        co.checkout(worktree, base)
        co.build(worktree, bdir, env)
        if os.path.isdir(kept):
            co.shutil.rmtree(kept)
        os.makedirs(kept_logic)
        old_objects = []
        for name, path in sorted(api_objects(bdir, worktree).items()):
            copy = os.path.join(kept, name + '.obj')
            with open(path, 'rb') as f, open(copy, 'wb') as g:
                g.write(f.read())
            old_objects.append(copy)
        # the objects that define the base's functions of the rows that become member rows, and the base's probes
        for path in plugin_objects(base, bdir, old_rows, new_rows):
            with open(path, 'rb') as f, open(os.path.join(kept_logic, os.path.basename(path)), 'wb') as g:
                g.write(f.read())
        old_probe = probe_pairs(worktree, bdir, probes, 'base', old_files, env, dumpbin)
        print('building new...', flush=True)
        co.checkout(worktree, new)
        co.build(worktree, bdir, env)
    new_probe = probe_pairs(worktree, bdir, probes, 'new', new_files, env, dumpbin) if files else {}
    old_logic = sorted(os.path.join(kept_logic, f) for f in os.listdir(kept_logic)) if os.path.isdir(kept_logic) \
        else []
    new_objects = sorted(api_objects(bdir, worktree).values())
    old_funcs = functions_of(dumpbin, env, old_objects)
    new_funcs = functions_of(dumpbin, env, new_objects)

    def wrapper_symbols(funcs):
        def symbols(row):
            key = binder_key(row, funcs)
            return None if key is None else funcs['symbols'][key]
        return symbols

    if files:
        checked = (check_probe(old_probe, old_files, wrapper_symbols(old_funcs), 'base'),
                   check_probe(new_probe, new_files, wrapper_symbols(new_funcs), 'new'))
        print('probes: %d files; %d and %d rows of base and new paired by name as by the probe'
              % (len(files), checked[0], checked[1]))

    pairs = {}
    missing = []
    for path in sorted(old_rows):
        for ra, rb in zip(old_rows[path], new_rows.get(path, [])):
            if ra.name != rb.name or becomes_member_row(ra, rb):
                continue
            a, why_a = code_of(ra, old_funcs)
            b, why_b = code_of(rb, new_funcs)
            if a is None or b is None:
                missing.append('%s %s: %s' % (path, ra.name, why_a if a is None else why_b))
                continue
            pairs.setdefault((ra.label(), rb.label()), (a, b, []))[2].append(ra.name)
    members = collect_members(files, old_probe, new_probe)
    member_problems = compare_members(members, old_funcs, new_funcs, functions_of(dumpbin, env, old_logic)['code'],
                                      missing, args) if members else 0
    same = [k for k, (a, b, _) in pairs.items() if len(a) == 1 and a == b]
    copies = [k for k, (a, b, _) in pairs.items() if len(a) > 1 or len(b) > 1]
    differ = [k for k in pairs if k not in same and k not in copies]
    converted = [k for k in pairs if k[0] != k[1]]
    rows = sum(len(n) for _, _, n in pairs.values())
    print('wrappers: %d pairs for %d rows (%d converted to the binder, %d unchanged); %d identical, %d differ, '
          '%d with copies of different code, %d not found'
          % (len(pairs), rows, len(converted), len(pairs) - len(converted), len(same), len(differ), len(copies),
             len(missing)))
    for m in missing:
        print('  not found: ' + m)
    for k in copies:
        print('  copies differ: %s -> %s' % k)
    for k in differ[:args.show]:
        a, b, names = pairs[k]
        print('\n  DIFFER: %s -> %s (%s)' % (k[0], k[1], ', '.join(names)))
        for line in difflib.unified_diff(list(next(iter(a))), list(next(iter(b))), 'base', 'new', lineterm='', n=2):
            print('    ' + line)
    if not differ and not copies and not missing and not problems and not member_problems:
        print('\nRESULT: %d of %d wrappers identical (%d converted), tables unchanged%s'
              % (len(same), len(pairs), len(converted), member_summary(members)))
        return 0
    print('\nRESULT: differences')
    return 1


def self_test():
    text = '''
    ScFnRegister t[] = {
        {"A::B^1", API_FN_PAIR(A_B)},
        ScMethod<&A_C, ScBoolArg<1>, ScManagedBy<globalDynamicArray>>("A::C^2"),
        {"A::D", Sc_A_D, ScPl_A_D},
        ScStaticFormat<static_cast<const char *(*)(const char *)>(&Make)>(
            "A::Format^101", ScPl_Format),
        ScStatic<&Mouse::SetSpeed, ScUndefinedResult>("Mouse::set_Speed"),
    };
    ccAddExternalStaticFunction("__Builtin^1", ScStaticWrapper<&DynamicArray_Length>());
'''
    rows = file_rows(text)
    assert [r.name for r in rows] == ['A::B^1', 'A::C^2', 'A::D', 'A::Format^101', 'Mouse::set_Speed', '__Builtin^1'], \
        [r.name for r in rows]
    assert rows[0].wrapper == 'Sc_A_B' and rows[0].plugin == 'A_B'
    assert rows[1].tags == (('ScBoolArg', '1'), ('ScManagedBy', 'globalDynamicArray')), rows[1].tags
    assert rows[1].plugin == 'A_C' and rows[1].entry == 'MethodCall'
    assert rows[1].targs == ['&A_C', 'ScBoolArg<1>', 'ScManagedBy<globalDynamicArray>'], rows[1].targs
    assert rows[3].function == 'Make' and rows[3].plugin == 'ScPl_Format', (rows[3].function, rows[3].plugin)
    assert rows[4].function == 'Mouse::SetSpeed' and rows[4].tags == (('ScUndefinedResult', ''),)
    assert rows[5].entry == 'StaticCall' and rows[5].plugin is None
    # names as MSVC 19.44 decorates them and dumpbin prints them
    split = ('??$MethodCall@$MP6APEAXPEBD0H@Z1?String_Split@@YAPEAX00H@ZU?$TagList@U?$ScManagedBy@$MUCCDynamicArray@@'
             '1?globalDynamicArray@@3U1@A@@@ScriptBinderDetail@@$0A@$00@ScriptBinderDetail@@YA?AURuntimeScriptValue@@'
             'PEAXPEBU1@H@Z')
    split_label = split + (' (struct RuntimeScriptValue __cdecl ScriptBinderDetail::MethodCall<&void * __cdecl '
                           'String_Split(char const *,char const *,int),struct ScriptBinderDetail::TagList<struct '
                           'ScManagedBy<struct CCDynamicArray globalDynamicArray> >,0,1>(void *,struct '
                           'RuntimeScriptValue const *,int)):')
    tag = ('ScManagedBy', 'globalDynamicArray')
    assert entry_of_symbol(split) == ('MethodCall', 'String_Split', (tag,)), entry_of_symbol(split)
    assert demangled_tags(split_label) == (tag,), demangled_tags(split_label)
    replace = ('??$MethodCall@$MP6APEBDPEBD00H@Z1?String_Replace@@YAPEBD000H@ZU?$TagList@U?$ScBoolArg@$01@@@'
               'ScriptBinderDetail@@$0A@$00$01@ScriptBinderDetail@@YA?AURuntimeScriptValue@@PEAXPEBU1@H@Z')
    assert entry_of_symbol(replace) == ('MethodCall', 'String_Replace', (('ScBoolArg', '2'),)), entry_of_symbol(replace)
    assert mangled_number('A@') == 0 and mangled_number('9') == 10 and mangled_number('BA@') == 16

    # member rows, their probe, the check of a probe against the name pairing
    member_text = ('    ScMethod<&FieldGetter<A, &A::Z>>("A::get_Z"),\n'
                   '    ScMethod<&FieldSetter<A, &A::Pos, &Point::X>, ScUndefinedResult>("A::set_X"),\n'
                   '    ScMethod<&A_GetX>("A::get_X"),\n')
    rows = file_rows(member_text)
    assert is_member_row(rows[0]) and is_member_row(rows[1]) and not is_member_row(rows[2])
    assert rows[0].function == 'FieldGetter<A, &A::Z>' and rows[0].plugin == rows[0].function
    base_rows = file_rows(member_text.replace('&FieldGetter<A, &A::Z>', '&A_GetZ')
                          .replace('&FieldSetter<A, &A::Pos, &Point::X>', '&A_SetX'))
    assert becomes_member_row(base_rows[0], rows[0]) and not becomes_member_row(base_rows[2], rows[2])
    count, problems = check_tables({'a.cpp': base_rows}, {'a.cpp': rows})
    assert count == 3 and not problems, problems
    probe = probe_text('#include "a.h"\nint x;\nusing namespace AGS::Common;\n', list(enumerate(rows)))
    assert ('ScriptAPIObjectFunction *const kBindingWrapper_1 = ScMethodWrapper<&FieldSetter<A, &A::Pos, &Point::X>, '
            'ScUndefinedResult>();') in probe, probe
    assert 'kBindingFunction_0 = reinterpret_cast<void *>(&FieldGetter<A, &A::Z>);' in probe, probe
    assert 'int x' not in probe and 'using namespace AGS::Common;' in probe, probe
    assert plugin_prefix('Mouse::SetSpeed') == '?SetSpeed@Mouse@@' and plugin_prefix('&A_B') == '?A_B@@'
    assert plugin_prefix('static_cast<int (*)(int)>(&F)') is None
    member_wrapper = '??$MethodCall@$M1??$FieldGetter@VA@@$MPEQA@@H0BJA@@@YAHPEAVA@@@ZU?$TagList@$$V@'
    member_fn = '??$FieldGetter@VA@@$MPEQA@@H0BJA@@@YAHPEAVA@@@Z'
    setter_wrapper = '??$MethodCall@$M1??$FieldSetter@VA@@$MPEQA@@UPoint@@0BJA@$MPEQPoint@@H0A@@@YAXPEAVA@@H@Z'
    setter_fn = '??$FieldSetter@VA@@$MPEQA@@UPoint@@0BJA@$MPEQPoint@@H0A@@@YAXPEAVA@@H@Z'
    named_wrapper = '??$MethodCall@$MP6AHPEAVA@@@Z1?A_GetX@@YAH0@Z'
    probes = {('a.cpp', 0): (member_wrapper, member_fn), ('a.cpp', 1): (setter_wrapper, setter_fn),
              ('a.cpp', 2): (named_wrapper, '?A_GetX@@YAHPEAVA@@@Z')}
    assert check_probe(probes, {'a.cpp': rows}, lambda r: {named_wrapper}, 'new') == 1
    for wrong in ((named_wrapper, '?A_GetY@@YAHPEAVA@@@Z'), ('??$MethodCall@$MP6AHPEAVA@@@Z1?A_GetY@@YAH0@Z',
                                                              '?A_GetX@@YAHPEAVA@@@Z')):
        try:
            check_probe({**probes, ('a.cpp', 2): wrong}, {'a.cpp': rows}, lambda r: {named_wrapper}, 'new')
            raise AssertionError('the probe check passed %s' % (wrong,))
        except cb.Fail:
            pass
    try:
        check_probe({**probes, ('a.cpp', 0): (member_wrapper, setter_fn)}, {'a.cpp': rows}, lambda r: None, 'new')
        raise AssertionError('the probe check passed the function of another template')
    except cb.Fail:
        pass
    members = collect_members({'a.cpp': (base_rows, rows)},
                              {('a.cpp', 0): ('W0', 'F0'), ('a.cpp', 1): ('W1', 'F1'), ('a.cpp', 2): ('W2', 'F2')},
                              probes)
    assert sorted(members) == [('A_GetZ', 'FieldGetter<A, &A::Z>'), ('A_SetX', 'FieldSetter<A, &A::Pos, &Point::X>')]
    assert members[('A_GetZ', 'FieldGetter<A, &A::Z>')]['new'] == (member_wrapper, member_fn)
    args = command_args({'command': 'cl.exe /nologo /O2 /GL -Yupch.h /FoX.obj /fp:precise -c E:/a/b.cpp',
                         'file': 'E:/a/b.cpp'})
    assert args == ['cl.exe', '/nologo', '/O2', '/fp:precise'], args
    # the call replaced by the inlined body
    base = ['mov rcx,rdi', 'call ?A_GetX@@YAHPEAVA@@@Z', 'mov dword ptr [rsp+24h],eax', 'ret']
    new = ['mov eax,dword ptr [rdi+190h]', 'mov dword ptr [rsp+24h],eax', 'ret']
    body = ['mov eax,dword ptr [rcx+190h]', 'ret']
    assert inlined_call(base, new, '?A_GetX@@YAHPEAVA@@@Z', member_fn, body) is None
    assert inlined_call(base, ['mov eax,dword ptr [rdi+194h]', 'mov dword ptr [rsp+24h],eax', 'ret'],
                        '?A_GetX@@YAHPEAVA@@@Z', member_fn, body) is not None
    assert inlined_call(base, base, '?A_GetX@@YAHPEAVA@@@Z', '?A_GetX@@YAHPEAVA@@@Z', body) is not None
    flag_body = ['mov eax,dword ptr [rcx+18h]', 'and eax,0FFFFFFBFh', 'ret']
    assert inlined_call(base, ['mov eax,dword ptr [rdi+18h]', 'mov dword ptr [rsp+24h],eax', 'ret'],
                        '?A_GetX@@YAHPEAVA@@@Z', member_fn, flag_body) is not None  # the mask is missing
    print('self-test passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
