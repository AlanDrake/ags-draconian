#!/usr/bin/env python3
"""
Binds the script properties of one type that only return a data member, assign one, or test or set one bit of a
flags member, from the member: the row binds an instantiation of FieldGetter, FieldSetter, FlagGetter or FlagSetter
(Engine/script/script_binder.h) and the hand-written function is deleted (docs/refactor/PLAN.md 5.9 step 3).

    python Script/bind_fields.py --type Character --logic Engine/game/world/character.cpp
                                 --header Engine/game/world/character.h
                                 --api Engine/game/script_api/character_api.cpp
                                 [--build .tidy/build] [--dry-run] [--verbose] [--keep <dir>] [--clang-format <exe>]
    python Script/bind_fields.py --self-test

Candidates. A function is a candidate when a binder row of the API file binds it as a property (ScMethod<&F...>
with the script name <Type>::get_<X> or <Type>::set_<X>), the logic file defines it, and its body has one of these
forms exactly (comments and the braces of a one-statement if dropped; <obj> is its first parameter, the script
object, whose type is the row's object type; <v> its second parameter, of type int, float or bool):

    return <obj>-><M>;                              FieldGetter<T, &T::M>
    return <obj>-><M>.<S>;                          FieldGetter<T, &T::M, &<type of M>::S>
    <obj>-><M> = <v>;   <obj>-><M> = static_cast<U>(<v>);   and the same of <obj>-><M>.<S>      FieldSetter
    if (<obj>-><F> & K) return 1; return 0;         FlagGetter<T, &T::F, K, true>  (0 and 1 the other way: false)
    return (<obj>-><F> & K) ? 1 : 0;   return ((<obj>-><F> & K) != 0) ? 1 : 0;   (== 0 turns it round)
    return (<obj>-><F> & K) != 0;   return (<obj>-><F> & K) == 0;
    return <obj>-><predicate>();                    a predicate { return (F & K) != 0; } (or == 0) of a header
    <obj>-><F> &= ~K; if (<v>) <obj>-><F> |= K;     FlagSetter<T, &T::F, K, true>  (!<v> or <v> == 0: false)
    if (<v>) <obj>-><F> |= K; else <obj>-><F> &= ~K;   (and turned round)              FlagSetter, the if / else form
    <obj>-><setter>(<v>);                           a setter { F = (F & ~K) | (K * on); } of a header

0 and 1 may be false and true. A getter's result and a setter's value of type bool add ", bool" to a flag template's
arguments (its Result, Value). The type of a member of a member (M above) is read from the headers of Common/ and
Engine/: the declarations of a data member named M, which must all give one type; a predicate or setter is found
the same way and must have one body. Anything else is not a candidate: a second statement, a call, a + 1, a clamp,
a ternary on another value, another parameter list.

A candidate is not converted when its name is used anywhere but its definition, its declarations in the header and
the template argument of its rows (git grep -w over Engine, Common and Tools; not Plugins: a plugin gets the function
by its script name from the engine and keeps it in a variable of its own, which may have the function's name), or
when the gate says its code differs.

The gate. A probe translation unit (in --keep, default .compare/bind_fields) holds every candidate's definition,
copied from the logic file under the name BindFieldsHand_<F>, and a table of rows: each hand-written function's row
and the row that would replace it, in pairs; a static_assert per pair requires the two functions to have one
signature (a pair that fails it is "signature differs" and is left out of a second compile). It is compiled with the
compile command of the API file from <build>/compile_commands.json (a CMake build's; /GL and the precompiled header
options removed): once as it is (/O2), once with /O1 /Ob1 in place of /O2 (an /Ob2 dropped, which would override
/Ob1). The two functions of a pair are found through two constants of the probe initialised with their addresses
(kBindFieldsHand_<i>, kBindFieldsNew_<i>: the relocation of each, or of its dynamic initializer, names the function;
each checked by its name and template), and compared by their instructions (dumpbin /disasm, addresses
dropped; they reference nothing). A pair is converted only when its code is identical at both levels. The tool fails,
and changes nothing, when the probe does not compile for another reason or a pair cannot be found.

The conversion: every binder row of the function (two rows that bind one function, get_X and get_x, both) gets the
instantiation as its template argument; the definition in the logic file and the declarations in the header are
deleted, each with the comment lines right above it when the comment is its own: in the logic file a comment block
right above the definition, unless it is a banner (// ===, // ***, // ---); in the header a comment block right above
a run of declarations covers the declarations of the run that belong to the first one's property (<Type>_Get<X> and
<Type>_Set<X>), and goes when all of those go. A blank line left doubled is dropped. The three files are then
clang-formatted (clang-format 19.1.7: --clang-format, AGS_CLANG_FORMAT or .compare/cfenv).

The report: converted (script names, old function, new template argument), not identical (with both listings at
the level that differs), called elsewhere (with the first line found), signature differs, not a candidate (a count;
each with its reason under --verbose). --dry-run prints the diff of the three files and writes nothing.
"""
import argparse
import difflib
import os
import re
import subprocess
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import compare_bindings as cbind  # noqa: E402  (binder rows, references of an object's functions)
import compare_objects as co  # noqa: E402
import split_bindings as sb  # noqa: E402  (parser of top-level items, text helpers)

REPO = os.path.abspath(os.path.join(SCRIPT_DIR, '..'))
HAND_PREFIX = 'BindFieldsHand_'
TABLE = 'kBindFieldsRows'
TEMPLATES = ('FieldGetter', 'FieldSetter', 'FlagGetter', 'FlagSetter')
GREP_DIRS = ('Engine', 'Common', 'Tools')
BANNER = re.compile(r'^//\s*(=|\*|-){3,}')
Fail = sb.Fail


# ---------------------------------------------------------------------------------------------------------------
# What a function's body does
# ---------------------------------------------------------------------------------------------------------------

class Form:
    """A candidate: the template and its arguments."""

    def __init__(self, template, object_type, members=(), flag=None, is_set=None, extra=None):
        self.template = template      # one of TEMPLATES
        self.object_type = object_type
        self.members = list(members)  # [(class or None for the object type, member)]
        self.flag = flag              # the bit, as written
        self.is_set = is_set
        self.extra = extra            # 'bool' for a bool Result or Value of a flag template
        self.shape = ''               # 'if / else' and 'setter call' for the flag setter forms written so

    def expression(self):
        """The template argument of the row: &FieldGetter<T, &T::M>."""
        args = [self.object_type]
        for cls, member in self.members:
            args.append('&%s::%s' % (cls or self.object_type, member))
        if self.template.startswith('Flag'):
            args += [self.flag, 'true' if self.is_set else 'false']
            if self.extra:
                args.append(self.extra)
        return '&%s<%s>' % (self.template, ', '.join(args))


IDENT = r'[A-Za-z_]\w*'
FLAG = r'[A-Za-z_][\w:]*'


def body_statements(body):
    """The body as one normalised line: comments dropped, whitespace collapsed, the braces of a one-statement block
    dropped; None when braces remain."""
    code = ' '.join(sb.strip_code(body).split())
    code = re.sub(r'\{\s*([^{};]*;)\s*\}', r'\1 ', code)
    code = ' '.join(code.split())
    if '{' in code or '}' in code:
        return None
    code = re.sub(r'\(\s+', '(', code)
    return re.sub(r'\s+\)', ')', code)


def truth(text):
    return {'0': False, 'false': False, '1': True, 'true': True}.get(text)


def condition_sense(cond, param):
    """True for a test that <param> is true (v, v != 0), False for one that it is false (!v, v == 0), else None."""
    p = re.escape(param)
    if re.fullmatch(r'%s(?: != (?:0|false))?' % p, cond):
        return True
    if re.fullmatch(r'!%s|%s == (?:0|false)' % (p, p), cond):
        return False
    return None


def recognise(signature, body, object_type, predicates):
    """(Form, None) for a body of a candidate's form, or (None, reason). signature: (result type, [(type, name)])."""
    result, params = signature
    if not params or params[0][0] != object_type + ' *':
        return None, 'the first parameter is not %s *' % object_type
    obj = re.escape(params[0][1])
    code = body_statements(body)
    if code is None:
        return None, 'a block of more than one statement'
    access = r'%s->(%s)' % (obj, IDENT)
    if len(params) == 1:
        if result not in ('int', 'float', 'bool'):
            return None, 'a getter of type %s' % result
        extra = 'bool' if result == 'bool' else None
        m = re.fullmatch(r'return %s(?:\.(%s))?;' % (access, IDENT), code)
        if m:
            return Form('FieldGetter', object_type, member_path(m.group(1), m.group(2))), None
        flag_test = r'\(?%s & (%s)\)?' % (access, FLAG)
        m = re.fullmatch(r'if \(%s & (%s)\) return (\w+); return (\w+);' % (access, FLAG), code)
        if m and truth(m.group(3)) is not None and truth(m.group(4)) == (not truth(m.group(3))):
            return flag_form('FlagGetter', object_type, m.group(1), m.group(2), truth(m.group(3)), extra), None
        m = re.fullmatch(r'return \(%s & (%s)\) \? (\w+) : (\w+);' % (access, FLAG), code)
        if m and truth(m.group(3)) is not None and truth(m.group(4)) == (not truth(m.group(3))):
            return flag_form('FlagGetter', object_type, m.group(1), m.group(2), truth(m.group(3)), extra), None
        m = re.fullmatch(r'return \(%s (!=|==) 0\) \? (\w+) : (\w+);' % flag_test, code)
        if m and truth(m.group(4)) is not None and truth(m.group(5)) == (not truth(m.group(4))):
            is_set = truth(m.group(4)) if m.group(3) == '!=' else truth(m.group(5))
            return flag_form('FlagGetter', object_type, m.group(1), m.group(2), is_set, extra), None
        m = re.fullmatch(r'return \(%s & (%s)\) (!=|==) 0;' % (access, FLAG), code)
        if m:
            return flag_form('FlagGetter', object_type, m.group(1), m.group(2), m.group(3) == '!=', extra), None
        m = re.fullmatch(r'return %s->(%s)\(\);' % (obj, IDENT), code)
        if m:
            found = predicates.get(m.group(1))
            if not found or found[0] != 'test':
                return None, 'calls %s(), not a flag predicate of one body' % m.group(1)
            _, member, flag, is_set = found
            return flag_form('FlagGetter', object_type, member, flag, is_set, extra), None
        return None, 'not a getter form'
    if len(params) != 2 or result != 'void':
        return None, 'not a getter or a setter'
    vtype, value = params[1]
    if vtype not in ('int', 'float', 'bool'):
        return None, 'a setter of type %s' % vtype
    v = re.escape(value)
    extra = 'bool' if vtype == 'bool' else None
    m = re.fullmatch(r'%s(?:\.(%s))? = (?:static_cast<[\w:\s]+>\(%s\)|%s);' % (access, IDENT, v, v), code)
    if m:
        return Form('FieldSetter', object_type, member_path(m.group(1), m.group(2))), None
    m = re.fullmatch(r'%s &= ~(%s); if \(([^()]*)\) %s->(%s) \|= (%s);' % (access, FLAG, obj, IDENT, FLAG), code)
    if m and m.group(1) == m.group(4) and m.group(2) == m.group(5):
        sense = condition_sense(m.group(3), value)
        if sense is not None:
            return flag_form('FlagSetter', object_type, m.group(1), m.group(2), sense, extra), None
    m = re.fullmatch(r'if \(([^()]*)\) %s (\|=|&=) (~?)(%s); else %s->(%s) (\|=|&=) (~?)(%s);'
                     % (access, FLAG, obj, IDENT, FLAG), code)
    if m and m.group(2) == m.group(6) and m.group(5) == m.group(9) and {m.group(3), m.group(7)} == {'|=', '&='} \
            and (m.group(4) == '~') == (m.group(3) == '&=') and (m.group(8) == '~') == (m.group(7) == '&='):
        sense = condition_sense(m.group(1), value)
        if sense is not None:
            form = flag_form('FlagSetter', object_type, m.group(2), m.group(5), sense == (m.group(3) == '|='), extra)
            form.shape = 'if / else'
            return form, None
    m = re.fullmatch(r'%s->(%s)\(%s\);' % (obj, IDENT, v), code)
    if m:
        found = predicates.get(m.group(1))
        if not found or found[0] != 'set':
            return None, 'calls %s(), not a flag setter of one body' % m.group(1)
        form = flag_form('FlagSetter', object_type, found[1], found[2], found[3], extra)
        form.shape = 'setter call'
        return form, None
    return None, 'not a setter form'


def member_path(member, sub):
    return [(None, member)] + ([('?', sub)] if sub else [])


def flag_form(template, object_type, member, flag, is_set, extra):
    return Form(template, object_type, [(None, member)], flag=flag, is_set=is_set, extra=extra)


# ---------------------------------------------------------------------------------------------------------------
# The headers: the type of a member, flag predicates and setters
# ---------------------------------------------------------------------------------------------------------------

class Headers:
    """The classes defined in the headers of Common/ and Engine/ (third-party code left out): what a type and its bases
    declare."""

    CLASS = re.compile(r'\b(?:struct|class)\s+(%s)\s*(?:final\s*)?(?::([^{;]*))?\{' % IDENT)

    def __init__(self, repo):
        self.classes = {}  # name -> [(bases, body)], a name defined in several headers has several
        for path in sb.code_files(repo, '.h'):
            if not path.startswith(('Common/', 'Engine/')):
                continue
            text = sb.strip_code(sb.read_text(os.path.join(repo, path)))
            for m in self.CLASS.finditer(text):
                end = cbind.balanced(text, m.end() - 1, '{', '}')
                bases = [b.split()[-1] for b in sb.split_top(m.group(2) or '', ',') if b.strip()]
                self.classes.setdefault(m.group(1), []).append(([re.sub(r'^.*::', '', b) for b in bases],
                                                                text[m.end():end - 1]))

    def bodies(self, type_name):
        """The bodies of the class and of its bases, the class first; Fail for a class defined more than once."""
        out, todo, seen = [], [type_name], set()
        while todo:
            name = todo.pop(0)
            if name in seen:
                continue
            seen.add(name)
            found = self.classes.get(name, [])
            if len(found) > 1:
                raise Fail('the class %s is defined %d times in the headers' % (name, len(found)))
            for bases, body in found:
                out.append((name, body))
                todo += bases
        return out

    def member_type(self, type_name, member):
        """The type of the data member that the class or one of its bases declares, or (None, the types found)."""
        rx = re.compile(r'^\s+((?:const\s+)?[A-Za-z_][\w:<>]*)\s+%s\s*(?:=[^;]*|\{[^;]*\})?;' % re.escape(member),
                        re.M)
        types = sorted({m.group(1) for _, body in self.bodies(type_name) for m in rx.finditer(body)}
                       - {'return', 'else'})
        return (types[0], types) if len(types) == 1 else (None, types)

    def predicates(self, type_name):
        """{name: ('test', member, flag, is_set) or ('set', member, flag, True)} of the inline flag predicates and
        setters that the class and its bases define; a name with more than one body is left out."""
        found = {}
        test = re.compile(r'\bbool\s+(%s)\s*\(\s*\)\s*const\s*\{\s*return\s*\(\s*(%s)\s*&\s*(%s)\s*\)\s*(!=|==)\s*0\s*;'
                          r'\s*\}' % (IDENT, IDENT, FLAG))
        setter = re.compile(r'\bvoid\s+(%s)\s*\(\s*bool\s+(%s)\s*\)\s*\{\s*(%s)\s*=\s*\(\s*\3\s*&\s*~(%s)\s*\)\s*\|'
                            r'\s*\(\s*\4\s*\*\s*\2\s*\)\s*;\s*\}' % (IDENT, IDENT, IDENT, FLAG))
        for _, body in self.bodies(type_name):
            for m in test.finditer(body):
                found.setdefault(m.group(1), set()).add(('test', m.group(2), m.group(3), m.group(4) == '!='))
            for m in setter.finditer(body):
                found.setdefault(m.group(1), set()).add(('set', m.group(3), m.group(4), True))
        return {k: next(iter(v)) for k, v in found.items() if len(v) == 1}


# ---------------------------------------------------------------------------------------------------------------
# The files
# ---------------------------------------------------------------------------------------------------------------

def signature_of(header, name):
    """(result type, [(parameter type, name)]) of a definition's header text, or None."""
    m = re.fullmatch(r'\s*((?:const\s+)?[\w:<>]+(?:\s*[\*&])?)\s*\b%s\s*\((.*)\)\s*' % re.escape(name), header)
    if not m:
        return None
    params = []
    for p in sb.split_top(m.group(2), ','):
        p = ' '.join(p.split())
        if not p:
            continue
        pm = re.fullmatch(r'((?:const )?[\w:<>]+(?: ?[\*&])?) ?(%s)' % IDENT, p)
        if not pm:
            return None
        params.append((re.sub(r'\s*([\*&])$', r' \1', pm.group(1)), pm.group(2)))
    return ' '.join(m.group(1).split()), params


def property_rows(api_text, type_name):
    """{function: [script names]} of the ScMethod rows that bind a function of the type as a property."""
    out = {}
    for _, row in cbind.binder_rows(api_text):
        if row.entry != 'MethodCall' or not re.fullmatch(r'%s_\w+' % type_name, row.function):
            continue
        if re.fullmatch(r'%s::(get|set)_\w+' % type_name, row.name):
            out.setdefault(row.function, []).append(row.name)
    return out


def definitions(lines, path):
    """{name: [Item]} of the functions a logic file defines at the top level."""
    out = {}
    for item in sb.parse(lines, path):
        if item.kind == 'code' and item.function and item.name and item.namespace == 0:
            out.setdefault(item.name, []).append(item)
    return out


def item_body(lines, item):
    text = sb.item_text(lines, item)
    return text[text.find('{') + 1:text.rfind('}')]


def called_elsewhere(repo, name, logic, items, header, api):
    """The first line that names the function outside its definition, its declarations in the header and the template
    argument of its rows, or None."""
    res = subprocess.run(['git', '-C', repo, 'grep', '-n', '-w', name, '--', *GREP_DIRS], capture_output=True,
                         text=True, encoding='utf-8', errors='replace')
    if res.returncode not in (0, 1):
        raise Fail('git grep failed: %s' % res.stderr.strip())
    for line in res.stdout.splitlines():
        m = re.match(r'^(.*?):(\d+):(.*)$', line)
        if not m:
            raise Fail('unread git grep line: %s' % line)
        path, number, text = m.group(1), int(m.group(2)), m.group(3)
        if path == logic and any(it.start < number <= it.end for it in items):
            continue
        if path == header and is_declaration(text, name):
            continue
        if path == api and re.search(r'\bSc\w+<\s*&%s\s*[,>]' % re.escape(name), text) \
                and text.count(name) == 1:
            continue
        return line
    return None


def is_declaration(line, name):
    return re.match(r'^[A-Za-z_][\w\s\*&:<>]*?\b%s\s*\([^;{]*\)\s*;\s*$' % re.escape(name), line) is not None


# ---------------------------------------------------------------------------------------------------------------
# The gate
# ---------------------------------------------------------------------------------------------------------------

def at_level(args, level):
    """The options at /O2 (as they are) or at /O1 /Ob1."""
    if level == 'O2':
        if not any(a in ('/O2', '-O2') for a in args):
            raise Fail('the compile command has no /O2: %s' % ' '.join(args))
        return list(args)
    out = []
    for a in args:
        if a in ('/O2', '-O2'):
            out += ['/O1', '/Ob1']
        elif re.fullmatch(r'[/-]Ob\d', a):
            continue
        else:
            out.append(a)
    return out


def probe_text(logic_lines, api_text, candidates, skip):
    """The probe translation unit: the includes and using-directives of the logic and the API file, the hand-written
    functions renamed, a signature check per pair, and the table of pairs."""
    head = []
    for text in (''.join(logic_lines), api_text):
        lines = text.split('\n')
        last = max([i for i, line in enumerate(lines) if line.startswith('#include')] or [0])
        if any(line.startswith('#if') for line in lines[:last]):
            raise Fail('an #include under #if: the probe copies the include lines only')
        for line in lines:
            if (line.startswith('#include') or line.startswith('using namespace')) and line not in head:
                head.append(line)
    includes = [h for h in head if h.startswith('#include')]
    usings = [h for h in head if h.startswith('using')]
    out = ['// Generated by Script/bind_fields.py: hand-written functions beside the rows that would replace them',
           *includes, '#include <type_traits>', '', *usings, '']
    pairs = [c for c in candidates if c.name not in skip]
    for c in pairs:
        text = sb.item_text(logic_lines, c.item)
        out.append(re.sub(r'\b%s\b' % re.escape(c.name), HAND_PREFIX + c.name, text, count=1).rstrip('\n'))
        out.append('static_assert(std::is_same_v<std::decay_t<decltype(&%s%s)>, std::decay_t<decltype(%s)>>, '
                   '"bind_fields signature %s");' % (HAND_PREFIX, c.name, c.form.expression(), c.name))
        out.append('')
    # the functions of each pair, by constants of their own (exact: no reliance on the order of references)
    for i, c in enumerate(pairs):
        for side, expression in (('Hand', '&' + HAND_PREFIX + c.name), ('New', c.form.expression())):
            out.append('extern void *const kBindFields%s_%d;' % (side, i))
            out.append('void *const kBindFields%s_%d = reinterpret_cast<void *>(%s);' % (side, i, expression))
    # and the rows: the row that would replace each function compiles as a row
    out.append('extern const ScFnRegister %s[];' % TABLE)
    out.append('const ScFnRegister %s[] = {' % TABLE)
    for c in pairs:
        out.append('    ScMethod<&%s%s>("A::%s"),' % (HAND_PREFIX, c.name, c.name))
        out.append('    ScMethod<%s>("B::%s"),' % (c.form.expression(), c.name))
    out.append('};')
    return '\n'.join(out) + '\n', pairs


def strip_address(line):
    return re.sub(r'^[0-9A-F]{8,16}:\s*', '', line)


def pair_codes(dumpbin, env, obj, pairs):
    """{candidate name: (hand code, new code, new symbol)} of a compiled probe, each pair found through the
    constants kBindFieldsHand_<i> and kBindFieldsNew_<i>."""
    code = {}
    for label, lines in co.disassembly_functions(dumpbin, env, obj):
        code.setdefault(label.split(' (', 1)[0].rstrip(':'), [strip_address(x) for x in lines])
    defined = cbind.defined_symbols(dumpbin, env, obj)
    relocations = cbind.section_relocations(dumpbin, env, obj)
    refs = cbind.object_references(dumpbin, env, obj)
    out = {}
    for i, c in enumerate(pairs):
        hand = cbind.initial_symbol(dumpbin, env, obj, 'kBindFieldsHand_%d' % i, defined, relocations, refs)
        new = cbind.initial_symbol(dumpbin, env, obj, 'kBindFieldsNew_%d' % i, defined, relocations, refs)
        if not hand or not hand.startswith('?%s%s@@' % (HAND_PREFIX, c.name)) or not new or \
                not new.startswith('??$%s@' % c.form.template):
            raise Fail('%s: pair %d (%s) reads %s and %s' % (obj, i, c.name, hand, new))
        if hand not in code or new not in code:
            raise Fail('%s: no code of %s' % (obj, hand if hand not in code else new))
        out[c.name] = (code[hand], code[new], new)
    return out


def gate(args, logic_lines, api_text, candidates):
    """Compiles the probe at both levels; returns ({name: {level: (hand, new, symbol)}}, signature failures)."""
    os.makedirs(args.keep, exist_ok=True)
    env = co.build_env()
    dumpbin = co.tool('dumpbin', env)
    entry = cbind.compile_entry(args.build, os.path.join(REPO, args.api))
    base_args = cbind.command_args(entry)
    logic_args = cbind.command_args(cbind.compile_entry(args.build, os.path.join(REPO, args.logic)))
    if base_args != logic_args:
        print('note: the logic file and the API file are compiled with different options:')
        for line in difflib.unified_diff(logic_args, base_args, 'logic', 'api', lineterm='', n=0):
            print('    ' + line)
    skip = set()
    results = {}
    for level in ('O2', 'O1'):
        source = os.path.abspath(os.path.join(args.keep, 'bind_fields_probe.cpp'))
        for attempt in range(2):
            text, pairs = probe_text(logic_lines, api_text, candidates, skip)
            with open(source, 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
            obj = os.path.abspath(os.path.join(args.keep, 'bind_fields_probe_%s_%d.obj' % (level, len(skip))))
            code, output = cbind.compile_source(entry, at_level(base_args, level), source, obj, env)
            if code == 0:
                break
            # a pair whose signatures differ is left out once; any other error fails the second compile too
            failed = set(re.findall(r'bind_fields signature (\w+)', output)) - skip
            if not failed or attempt == 1:
                raise Fail('the probe does not compile at /%s (%s):\n%s' % (level, source, output[-6000:]))
            skip |= failed
        for name, value in pair_codes(dumpbin, env, obj, pairs).items():
            results.setdefault(name, {})[level] = value
    return results, skip


# ---------------------------------------------------------------------------------------------------------------
# The edits
# ---------------------------------------------------------------------------------------------------------------

def drop_lines(lines, start, end):
    """Deletes lines [start, end); one blank line where two meet."""
    del lines[start:end]
    if 0 < start < len(lines) and not lines[start].strip() and not lines[start - 1].strip():
        del lines[start]
    elif start == 0 and lines and not lines[0].strip():
        del lines[0]


def comment_above(lines, index):
    """The first line of the // block right above lines[index] (index itself for none)."""
    start = index
    while start > 0 and lines[start - 1].lstrip().startswith('//'):
        start -= 1
    return start


def remove_definitions(lines, items):
    """Deletes the definitions, each with its own comment block."""
    for item in sorted(items, key=lambda it: -it.start):
        start = comment_above(lines, item.start)
        if start < item.start and any(BANNER.match(lines[i].strip()) for i in range(start, item.start)):
            start = item.start
        drop_lines(lines, start, item.end)


def property_key(name, type_name):
    m = re.match(r'^%s_(?:Get|Set)(\w+)$' % re.escape(type_name), name)
    return m.group(1) if m else name


def remove_declarations(lines, names, type_name):
    """Deletes the declarations of the names, and a comment block above a run of declarations when every
    declaration it covers goes. Returns the names whose declaration was found."""
    decl_name = re.compile(r'^[A-Za-z_][\w\s\*&:<>]*?\b(%s_\w+)\s*\([^;{]*\)\s*;\s*$' % re.escape(type_name))

    def declared(i):
        m = decl_name.match(lines[i]) if i < len(lines) else None
        return m.group(1) if m else None

    found = set()
    doomed = set()
    for i in range(len(lines)):
        name = declared(i)
        if name in names:
            found.add(name)
            doomed.add(i)
    comments = set()
    for i in sorted(doomed):
        start = comment_above(lines, i)
        if start == i:
            continue
        key = property_key(declared(i), type_name)
        covered = []
        j = i
        while declared(j) and property_key(declared(j), type_name) == key:
            covered.append(j)
            j += 1
        if all(k in doomed for k in covered) and not any(BANNER.match(lines[k].strip()) for k in range(start, i)):
            comments |= set(range(start, i))
    for i in sorted(doomed | comments, reverse=True):
        del lines[i]
        if 0 < i < len(lines) and not lines[i].strip() and not lines[i - 1].strip():
            del lines[i]
    return found


def convert_rows(api_text, name, expression):
    text, count = re.subn(r'(\bScMethod<\s*)&%s(?=\s*[,>])' % re.escape(name), lambda m: m.group(1) + expression,
                          api_text)
    if not count:
        raise Fail('no row of %s to convert' % name)
    return text, count


# ---------------------------------------------------------------------------------------------------------------
# The run
# ---------------------------------------------------------------------------------------------------------------

class Candidate:
    def __init__(self, name, item, form, scripts):
        self.name = name
        self.item = item
        self.form = form
        self.scripts = scripts


def find_candidates(args, logic_lines, api_text, headers):
    """([Candidate], {name: reason}) of the property functions of the type."""
    rows = property_rows(api_text, args.type)
    defs = definitions(logic_lines, args.logic)
    predicates = headers.predicates(args.type)
    candidates, refused = [], {}
    for name in sorted(rows, key=lambda n: api_text.find('&' + n)):
        items = defs.get(name, [])
        if len(items) != 1:
            refused[name] = '%d definitions in %s' % (len(items), args.logic)
            continue
        item = items[0]
        head = sb.strip_code(sb.item_text(logic_lines, item))
        head = ' '.join(head[:head.find('{')].split())
        sig = signature_of(head, name)
        if sig is None:
            refused[name] = 'unread signature: %s' % head
            continue
        form, why = recognise(sig, item_body(logic_lines, item), args.type, predicates)
        if form is None:
            refused[name] = why
            continue
        if len(form.members) == 2:
            cls, types = headers.member_type(args.type, form.members[0][1])
            if cls is None:
                refused[name] = 'the type of %s is not one: %s' % (form.members[0][1], types or 'none found')
                continue
            form.members[1] = (cls, form.members[1][1])
        candidates.append(Candidate(name, item, form, rows[name]))
    return candidates, refused


def listing(code):
    return ['        ' + line for line in code]


def run(args):
    logic_full, header_full, api_full = (os.path.join(REPO, p) for p in (args.logic, args.header, args.api))
    logic_text, logic_eol, logic_bom = sb.read_eol(logic_full)
    header_text, header_eol, header_bom = sb.read_eol(header_full)
    api_text, api_eol, api_bom = sb.read_eol(api_full)
    logic_lines = logic_text.splitlines(True)
    headers = Headers(REPO)
    candidates, refused = find_candidates(args, logic_lines, api_text, headers)
    print('%s: %d property functions bound by %d rows; %d candidates, %d not candidates'
          % (args.type, len(candidates) + len(refused),
             sum(len(v) for v in property_rows(api_text, args.type).values()),
             len(candidates), len(refused)))
    defs = definitions(logic_lines, args.logic)
    elsewhere = {}
    for c in candidates:
        line = called_elsewhere(REPO, c.name, args.logic, defs[c.name], args.header, args.api)
        if line:
            elsewhere[c.name] = line
    gated = [c for c in candidates if c.name not in elsewhere]
    results, signature = gate(args, logic_lines, api_text, gated) if gated else ({}, set())
    converted, differ = [], []
    for c in gated:
        if c.name in signature:
            continue
        levels = results[c.name]
        if all(levels[lv][0] == levels[lv][1] for lv in ('O2', 'O1')):
            converted.append(c)
        else:
            differ.append(c)

    print('\nconverted: %d' % len(converted))
    for c in converted:
        print('  %s  %s -> %s' % (', '.join(c.scripts), c.name, c.form.expression()))
    print('\nnot identical: %d' % len(differ))
    for c in differ:
        print('  %s  %s -> %s%s' % (', '.join(c.scripts), c.name, c.form.expression(),
                                    ' (%s form)' % c.form.shape if c.form.shape else ''))
        for level in ('O2', 'O1'):
            hand, new, _ = results[c.name][level]
            if hand != new:
                label = '/O2' if level == 'O2' else '/O1 /Ob1'
                print('    %s, hand-written:' % label)
                print('\n'.join(listing(hand)))
                print('    %s, bound:' % label)
                print('\n'.join(listing(new)))
    print('\ncalled elsewhere: %d' % len(elsewhere))
    for name, line in elsewhere.items():
        print('  %s: %s' % (name, line[:150]))
    print('\nsignature differs: %d%s' % (len(signature), (' (' + ', '.join(sorted(signature)) + ')') if signature
                                          else ''))
    print('not a candidate: %d' % len(refused))
    if args.verbose:
        for name, why in refused.items():
            print('  %s: %s' % (name, why))

    # the edits
    new_api = api_text
    for c in converted:
        new_api, _ = convert_rows(new_api, c.name, c.form.expression())
    new_logic = list(logic_lines)
    remove_definitions(new_logic, [c.item for c in converted])
    new_header = header_text.splitlines(True)
    declared = remove_declarations(new_header, {c.name for c in converted}, args.type)
    for c in converted:
        if c.name not in declared:
            print('note: %s has no declaration in %s' % (c.name, args.header))
    changes = [(args.api, api_text, new_api, api_eol, api_bom),
               (args.logic, logic_text, ''.join(new_logic), logic_eol, logic_bom),
               (args.header, header_text, ''.join(new_header), header_eol, header_bom)]
    if args.dry_run:
        for path, old, new, _, _ in changes:
            for line in difflib.unified_diff(old.splitlines(), new.splitlines(), 'a/' + path, 'b/' + path,
                                             lineterm=''):
                print(line)
        print('dry run: %d rows of %d functions would be converted' % (
            sum(len(c.scripts) for c in converted), len(converted)))
        return 0
    if not converted:
        return 0
    if args.clang_format:
        os.environ['AGS_CLANG_FORMAT'] = args.clang_format
    for path, old, new, eol, bom in changes:
        sb.write_text(os.path.join(REPO, path), new, eol, bom)
        sb.format_file(REPO, path)
    removed = {path: len(old.splitlines()) - len(sb.read_text(os.path.join(REPO, path)).splitlines())
               for path, old, _, _, _ in changes}
    print('\nwritten: %d functions converted; lines removed: %s' % (
        len(converted), ', '.join('%s %d' % (p, n) for p, n in removed.items())))
    return 0


# ---------------------------------------------------------------------------------------------------------------
# Self-test
# ---------------------------------------------------------------------------------------------------------------

def self_test():
    preds = {'is_enabled': ('test', 'Flags', 'CHF_ENABLED', True),
             'set_enabled': ('set', 'Flags', 'CHF_ENABLED', True)}
    get = ('int', [('Character *', 'ch')])
    getb = ('bool', [('Character *', 'ch')])
    seti = ('void', [('Character *', 'ch'), ('int', 'v')])
    setf = ('void', [('Character *', 'ch'), ('float', 'v')])
    setb = ('void', [('Character *', 'ch'), ('bool', 'v')])

    def expr(sig, body):
        form, why = recognise(sig, body, 'Character', preds)
        return form.expression() if form else 'refused: ' + why

    cases = [
        (get, '\n    return ch->Z;\n', '&FieldGetter<Character, &Character::Z>'),
        (('float', [('Character *', 'ch')]), ' return ch->Pivot.X; ',
         '&FieldGetter<Character, &Character::Pivot, &?::X>'),
        (seti, ' ch->BlockingWidth = static_cast<int16_t>(v); ', '&FieldSetter<Character, &Character::BlockingWidth>'),
        (setf, ' ch->Pivot.Y = v; // a comment\n', '&FieldSetter<Character, &Character::Pivot, &?::Y>'),
        (get, ' if (ch->Flags & CHF_NOINTERACT)\n {\n return 0;\n }\n return 1; ',
         '&FlagGetter<Character, &Character::Flags, CHF_NOINTERACT, false>'),
        (get, ' return (ch->Flags & CHF_MANUALSCALING) ? 1 : 0; ',
         '&FlagGetter<Character, &Character::Flags, CHF_MANUALSCALING, true>'),
        (get, ' return ((ch->Flags & CHF_NOTURNWHENWALK) != 0) ? 0 : 1; ',
         '&FlagGetter<Character, &Character::Flags, CHF_NOTURNWHENWALK, false>'),
        (getb, ' return (ch->Flags & CHF_NOLIGHTING) == 0; ',
         '&FlagGetter<Character, &Character::Flags, CHF_NOLIGHTING, false, bool>'),
        (getb, ' return ch->is_enabled(); ', '&FlagGetter<Character, &Character::Flags, CHF_ENABLED, true, bool>'),
        (seti, ' ch->Flags &= ~CHF_NOINTERACT;\n if (v == 0)\n {\n ch->Flags |= CHF_NOINTERACT;\n }\n',
         '&FlagSetter<Character, &Character::Flags, CHF_NOINTERACT, false>'),
        (seti, ' ch->Flags &= ~CHF_NOLIGHTING; if (v) ch->Flags |= CHF_NOLIGHTING; ',
         '&FlagSetter<Character, &Character::Flags, CHF_NOLIGHTING, true>'),
        (seti, ' if (v)\n ch->Flags &= ~CHF_NOTURNWHENWALK;\n else\n ch->Flags |= CHF_NOTURNWHENWALK; ',
         '&FlagSetter<Character, &Character::Flags, CHF_NOTURNWHENWALK, false>'),
        (setb, ' ch->set_enabled(v); ', '&FlagSetter<Character, &Character::Flags, CHF_ENABLED, true, bool>'),
        # not candidates
        (get, ' return ch->View + 1; ', 'refused'),
        (get, ' if (ch->Baseline < 1) { return 0; } return ch->Baseline; ', 'refused'),
        (seti, ' ch->X = v; ch->UpdateGraphicSpace(); ', 'refused'),
        (seti, ' ch->Volume = Math::Clamp(v, 0, 100); ', 'refused'),
        (seti, ' ch->Flags &= ~CHF_A; if (v) ch->Flags |= CHF_B; ', 'refused'),
        (get, ' return ch->Speaking ? 1 : 0; ', 'refused'),
        (get, ' return other->Z; ', 'refused'),
        (('int', [('Object *', 'obj')]), ' return obj->Z; ', 'refused'),
        (get, ' return ch->is_moving(); ', 'refused'),
    ]
    for sig, body, want in cases:
        got = expr(sig, body)
        assert got == want or (want == 'refused' and got.startswith('refused')), (body, got, want)

    assert signature_of('int Character_GetZ(Character *ch)', 'Character_GetZ') == ('int', [('Character *', 'ch')])
    assert signature_of('void Character_SetX(Character *ch, int new_value)', 'Character_SetX') == \
        ('void', [('Character *', 'ch'), ('int', 'new_value')])
    assert condition_sense('!on', 'on') is False and condition_sense('on != 0', 'on') is True

    args = ['cl.exe', '/nologo', '/O2', '/Ob2', '/GL', '-Yupch.h', '/FoX.obj', '-c', 'E:/a/b.cpp', '/DNDEBUG']
    cleaned = cbind.command_args({'command': ' '.join(args), 'file': 'E:/a/b.cpp'})
    assert cleaned == ['cl.exe', '/nologo', '/O2', '/Ob2', '/DNDEBUG'], cleaned
    assert at_level(cleaned, 'O1') == ['cl.exe', '/nologo', '/O1', '/Ob1', '/DNDEBUG']

    header = ['void Character_RemoveTint(Character *ch);\n', '// Character.HasExplicitTint.\n',
              'int Character_GetHasExplicitTint(Character *ch);\n', 'void Character_Say(Character *ch);\n',
              '// Character.DiagonalLoops.\n', 'int Character_GetDiagonalWalking(Character *ch);\n',
              'void Character_SetDiagonalWalking(Character *ch, int v);\n', '\n',
              '// Script API: Character::get_Z\n', 'int Character_GetZ(Character *ch);\n', '\n',
              '// Script API: Character::get_Y\n', 'int Character_GetY(Character *ch);\n', '\n']
    lines = list(header)
    remove_declarations(lines, {'Character_GetHasExplicitTint', 'Character_GetDiagonalWalking',
                                'Character_GetZ'}, 'Character')
    assert lines == ['void Character_RemoveTint(Character *ch);\n', 'void Character_Say(Character *ch);\n',
                     '// Character.DiagonalLoops.\n', 'void Character_SetDiagonalWalking(Character *ch, int v);\n',
                     '\n', '// Script API: Character::get_Y\n', 'int Character_GetY(Character *ch);\n', '\n'], lines

    text = ('    ScMethod<&Character_GetX>("Character::get_X"),\n    ScMethod<&Character_GetX>("Character::get_x"),\n'
            '    ScMethod<&Character_GetXY, ScVoidResult>("Character::get_XY"),\n')
    new, count = convert_rows(text, 'Character_GetX', '&FieldGetter<Character, &Character::X>')
    assert count == 2 and 'Character_GetXY' in new and 'Character_GetX>' not in new, new

    lines = ['int a;\n', '\n', '// own comment\n', 'int F()\n', '{\n', '}\n', '\n', 'int G();\n']
    item = sb.Item('code', 3, 6, name='F', function=True)
    remove_definitions(lines, [item])
    assert lines == ['int a;\n', '\n', 'int G();\n'], lines
    print('self-test passed')
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[1].strip())
    ap.add_argument('--type')
    ap.add_argument('--logic')
    ap.add_argument('--header')
    ap.add_argument('--api')
    ap.add_argument('--build', default=os.path.join(REPO, '.tidy', 'build'),
                    help='a CMake build directory with compile_commands.json (default .tidy/build)')
    ap.add_argument('--keep', default=os.path.join(REPO, '.compare', 'bind_fields'),
                    help='where the probe and its objects go')
    ap.add_argument('--clang-format', default=None)
    ap.add_argument('--dry-run', action='store_true')
    ap.add_argument('--verbose', action='store_true')
    ap.add_argument('--self-test', action='store_true')
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not (args.type and args.logic and args.header and args.api):
        ap.error('--type, --logic, --header and --api are required')
    if not args.clang_format and not os.environ.get('AGS_CLANG_FORMAT'):
        local = os.path.join(REPO, '.compare', 'cfenv', 'Scripts', 'clang-format.exe')
        args.clang_format = local if os.path.isfile(local) else None
    try:
        return run(args)
    except Fail as e:
        print('bind_fields: %s' % e, file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main())
