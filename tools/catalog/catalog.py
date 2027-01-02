#!/usr/bin/env python3
"""Source registration catalog. No game files, private extraction tools or deps.

Clang evaluates build gates and macros; the bounded C reader handles literals,
constructor calls and reviewed indirections. Unknown registration names fail
closed. Facts describe registration sites, not a fabricated startup trace.
"""
import argparse
import ast
import collections
import json
import operator
import os
import re
import subprocess
import struct
from pathlib import Path

MODES = ('stock', 'cod2x')
GROUPS = [
    ('aim', 'Aim & input'), ('net', 'Network'), ('vis', 'Visibility'),
    ('hud', 'HUD & crosshair'), ('audio', 'Audio'), ('gfx', 'Graphics'),
    ('frame', 'Performance'), ('other', 'Other'),
]
FLAG_NAMES = {1: 'archive', 2: 'userinfo', 4: 'serverinfo', 8: 'systeminfo',
              16: 'writeProtected', 32: 'latched', 64: 'readOnly', 128: 'cheatProtected',
              256: 'gameplaySynced', 512: 'savedBit', 1024: 'scriptinfo',
              4096: 'engineOwned', 8192: 'rendererOwned', 16384: 'external', 32768: 'autoexec'}
CALL = re.compile(r'\b(Dvar_Register(?:Bool|Int|Float|String|Enum|Color|Vec[234])(?:_mac|_inl)?|Dvar_RegisterVariantReg|Cmd_AddCommand|CL_AddCgameCommand|UI_Cod2xFontLimit)\s*\(')
ANY_REGISTER = re.compile(r'\b(Dvar_Register\w+)\s*\(')
STRING = re.compile(r'"(?:\\.|[^"\\])*"')


class CatalogError(ValueError):
    pass


def dump(value):
    return json.dumps(value, indent=2, ensure_ascii=False, allow_nan=False) + '\n'


def strip_comments(text):
    return re.sub(r'"(?:\\.|[^"\\])*"|/\*.*?\*/|//[^\n]*',
                  lambda m: m[0] if m[0].startswith('"') else re.sub(r'[^\n]', ' ', m[0]),
                  text, flags=re.S)


def split_args(text):
    parts, start, depth, quoted, escaped = [], 0, 0, False, False
    for i, c in enumerate(text):
        if quoted:
            if escaped:
                escaped = False
            elif c == '\\':
                escaped = True
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
        elif c in '({[':
            depth += 1
        elif c in ')}]':
            depth -= 1
        elif c == ',' and depth == 0:
            parts.append(text[start:i].strip())
            start = i + 1
    parts.append(text[start:].strip())
    return parts


def call_end(text, start):
    depth, quoted, escaped = 1, False, False
    for i in range(start, len(text)):
        c = text[i]
        if quoted:
            if escaped:
                escaped = False
            elif c == '\\':
                escaped = True
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
        elif c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0:
                return i
    raise CatalogError('unterminated registration call')


def uncast(expr):
    return re.sub(r'\(\s*(?:const\s+)?(?:unsigned\s+)?(?:char|int|float|double|short|long|void|dvar_t|qboolean|Bool)(?:\s*\*)?\s*\)', '', expr).strip()


def literal(expr):
    original = expr
    expr = uncast(expr)
    if re.fullmatch(r'(?:"(?:\\.|[^"\\])*"\s*)+', expr):
        return ''.join(ast.literal_eval(s) for s in STRING.findall(expr))
    if '/' in expr and re.search(r'\(\s*(?:float|double|unsigned)\b', original):
        return None  # Cast-sensitive arithmetic requires a reviewed evaluator.
    # Hexadecimal f/F digits are digits, not floating-point suffixes.
    expr = re.sub(r'\b(0[xX][0-9a-fA-F]+)[uUlL]*\b|(?<![\w.])((?:\d+\.\d*|\.\d+|\d+)(?:[eE][+-]?\d+)?)[fFuUlL]+\b',
                  lambda m: m[1] or m[2], expr)
    ops = {ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul,
           ast.Div: operator.truediv, ast.BitOr: operator.or_, ast.BitAnd: operator.and_,
           ast.LShift: operator.lshift, ast.RShift: operator.rshift}

    def evaluate(node):
        if isinstance(node, ast.Constant) and isinstance(node.value, (int, float)):
            return node.value
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.USub, ast.UAdd, ast.Invert)):
            return {ast.USub: operator.neg, ast.UAdd: operator.pos, ast.Invert: operator.invert}[type(node.op)](evaluate(node.operand))
        if isinstance(node, ast.BinOp) and type(node.op) in ops:
            left, right = evaluate(node.left), evaluate(node.right)
            if isinstance(node.op, ast.Div) and isinstance(left, int) and isinstance(right, int):
                return (abs(left) // abs(right)) * (-1 if (left < 0) != (right < 0) else 1)
            return ops[type(node.op)](left, right)
        raise ValueError()

    try:
        value = evaluate(ast.parse(expr, mode='eval').body)
        if '(int)' in expr:
            value = (int(value) + 2**31) % 2**32 - 2**31
        return value
    except (ValueError, SyntaxError, TypeError, ZeroDivisionError, OverflowError):
        return None


def fact(expr, kind=None):
    value = literal(expr)
    # C's explicit int casts on hexadecimal signed bounds.
    if value is not None and kind == 'int' and '(int)' in expr:
        value = (int(value) + 2**31) % 2**32 - 2**31
    if value is not None and kind == 'bool':
        value = bool(value)
    return {'status': 'literal', 'value': value} if value is not None else {
        'status': 'dynamic', 'value': None, 'expression': expr.strip()}


def native_sources(root, mode):
    """Mirror the native client globs/filters, rejecting unhandled source rules."""
    cmake = root / 'cmake/macos-arm64.cmake'
    if not cmake.exists():  # Synthetic fixtures have only src/.
        return sorted((root / 'src').rglob('*.c'))
    text = cmake.read_text()
    if not re.search(r'set\(MACOS_C\s+\$\{MACOS_PC_C\}\s+\$\{MACOS_MAC_C\}\s+\$\{MACOS_STUBS_C\}\s+\$\{MACOS_ROOT_C\}\s*\)', text):
        raise CatalogError('unreviewed source selection: MACOS_C seed')
    for variable, directory, recursive in [('MACOS_PC_C', 'PC/', True), ('MACOS_MAC_C', 'Mac/', True),
                                            ('MACOS_STUBS_C', 'stubs/', True), ('MACOS_ROOT_C', '', False)]:
        expected = f'GLOB_RECURSE {variable} CONFIGURE_DEPENDS "${{COD2_SRC_DIR}}/{directory}*.c"' if recursive else f'GLOB {variable} CONFIGURE_DEPENDS "${{COD2_SRC_DIR}}/*.c"'
        found = re.findall(r'file\(\s*(GLOB(?:_RECURSE)?\s+' + variable + r'\b[^)]*)\)', text)
        if len(found) != 1 or ' '.join(found[0].split()) != expected:
            raise CatalogError('unreviewed source selection: ' + variable + ' glob')
    paths = set()
    for directory in ('PC', 'Mac', 'stubs'):
        paths.update((root / 'src' / directory).rglob('*.c'))
    paths.update((root / 'src').glob('*.c'))
    for pattern in re.findall(r'list\(FILTER MACOS_C EXCLUDE REGEX "([^"]+)"\)', text):
        pattern = pattern.replace('\\\\', '\\')
        paths = {p for p in paths if not re.search(pattern, '/' + p.relative_to(root).as_posix())}
    # The Metal engines (COD2_MAC_D3D9) add sources of their own. What those register is either
    # a setting the OpenGL engines register the same way (r_borderless) or a developer switch
    # that is never saved, so the catalogue is read from the OpenGL engines' sources alone.
    metal = re.findall(r'\nif\(COD2_MAC_D3D9\)\n.*?\nendif\(\)\n', text, re.S)
    if len(metal) > 1:
        raise CatalogError('unreviewed source selection: COD2_MAC_D3D9 blocks')
    for block in metal:
        text = text.replace(block, '\n')
    for body in re.findall(r'(?:list\(APPEND MACOS_C|target_sources\(cod2_macos PRIVATE)\s+([^)]*)\)', text):
        variables = set(re.findall(r'\$\{([^}]+)\}', body))
        if variables - {'MACOS_GEN_C'}:
            raise CatalogError('unreviewed source selection: ' + ', '.join(sorted(variables)))
        for name in re.findall(r'\bsrc/[\w/.-]+\.(?:c|m|cpp)\b', body):
            if '/cod2x_native' not in name or mode == 'cod2x':
                paths.add(root / name)
    # CMake HEADER_FILE_ONLY exclusions are independent of preprocessor gates.
    if mode == 'stock':
        paths = {p for p in paths if not re.search(r'/cod2x_(?:identity|protocol|runtime|policy|features|demo|url|pose)\.c$|/cg_cod2x_radar\.c$', str(p))}
    return sorted(paths)


def expand_project_includes(root, path, cache, stack=(), expanded_cache=None, cycles=None):
    """Expand source-local headers; leave SDK declarations out of this reader.

    Include guards/macros are evaluated by Clang after expansion. Keeping #line
    markers lets header constructors retain their own evidence paths.
    """
    expanded_cache = {} if expanded_cache is None else expanded_cache
    cycles = [0] if cycles is None else cycles
    if path in stack:
        cycles[0] += 1
        return ''
    if path in expanded_cache:
        return expanded_cache[path]
    before_cycles = cycles[0]
    if path not in cache:
        cache[path] = path.read_text()
    raw = cache[path]
    rel = path.relative_to(root).as_posix()
    include = re.compile(r'^[ \t]*#[ \t]*include[ \t]*[<"]([^>"\n]+)[>"][^\n]*(?:\n|$)', re.M)

    def replace(match):
        name = match[1]
        search = (path.parent, root / 'src', root / 'src/headers', root / 'src/PC/speex', root)
        target = next((base / name for base in search if (base / name).is_file()), None)
        following_line = raw.count('\n', 0, match.end()) + 1
        if target is None:
            return '\n' if match[0].endswith('\n') else ''  # Preserve system include lines.
        target = target.resolve()
        if not target.is_relative_to(root.resolve()):
            raise CatalogError('include escapes source root: ' + name)
        return expand_project_includes(root, target, cache, stack + (path,), expanded_cache, cycles) + f'\n#line {following_line} "{rel}"\n'

    expanded = f'#line 1 "{rel}"\n' + include.sub(replace, raw)
    # Acyclic expansions are context independent. A cycle-truncated expansion
    # must never be reused with a different include stack.
    if cycles[0] == before_cycles:
        expanded_cache[path] = expanded
    return expanded


def preprocess(root, path, mode, expanded=None, cache=None, *, windows=False):
    cache = {} if cache is None else cache
    source = expanded if expanded is not None else expand_project_includes(root, path, cache)
    prelude = '#include <float.h>\n#include <limits.h>\n'
    for name in ('src/headers/cod2_feature_config.h', 'src/PC/qcommon/cod2x.h'):
        header = root / name
        if header.exists():
            prelude += re.sub(r'^\s*#\s*include[^\n]*', '', header.read_text(), flags=re.M) + '\n'
    rel = path.relative_to(root).as_posix()
    source = prelude + '\n' + source
    language = {'.m': 'objective-c', '.cpp': 'c++'}.get(path.suffix, 'c')
    platform = (['-U__APPLE__', '-D_WIN32=1', '-DCOD2_WINDOWS_NATIVE=1'] if windows else
                ['-DCOD2_APPLE_SDK=1', '-D__APPLE__=1', '-D__aarch64__=1', '-D__arm64__=1'])
    result = subprocess.run(['clang', '-E', '-x', language, '-DCOD2_X64=1', *platform,
                             *(['-DCOD2_CODX=1'] if mode == 'cod2x' else []),
                             *(['-DCOD2_CODX_147=1'] if mode == 'cod2x' and os.environ.get('COD2_CODX_147') == '1' else []),
                             '-'],
                            input=source, text=True, capture_output=True, check=True)
    included_paths = set(re.findall(r'^#line \d+ "([^"]+)"', source, re.M))
    evidence_paths = {rel}
    for name in included_paths:
        raw = cache.get(root / name, '')
        if CALL.search(raw) or ANY_REGISTER.search(raw):
            evidence_paths.add(name)
    lines, line_numbers, active, number, current_path = [], [], False, 0, rel
    for line in result.stdout.splitlines(keepends=True):
        marker = re.match(r'# (\d+) "([^"]+)"', line)
        if marker:
            number, current_path = int(marker[1]), marker[2]
            active = current_path in evidence_paths
        elif active:
            lines.append(line)
            line_numbers.append((current_path, number))
            number += 1
    return ''.join(lines), line_numbers


def tables(text):
    found = []
    for match in re.finditer(r'\b(\w+)\s*\[[^]]*\]\s*=\s*\{', text):
        start = match.end()
        depth, end = 1, start
        # All reviewed tables contain no braces in string literals.
        for end in range(start, len(text)):
            if text[end] == '{': depth += 1
            if text[end] == '}': depth -= 1
            if depth == 0: break
        found.append((match[1], match.start(), text[start:end]))
    return found


def tables_at(found, offset):
    # Functions in one file reuse local table names. A use reads the nearest
    # definition before it; a table defined only below its use still counts.
    view = {}
    for name, position, body in found:
        if position < offset or name not in view:
            view[name] = body
    return view


def formatted_table(text, start, args, arrays):
    """A loop over a struct table that writes each name with
    snprintf(buffer[i], sizeof(buffer[i]), "prefix%s", table[i].field) and then
    registers buffer[i]. Returns the table, its names and, when the default is
    table[i].other, each entry's default expression; None for any other shape."""
    target = re.fullmatch(r'(\w+)\[(\w+)\]', args[0])
    if not target:
        return None
    buffer, index = re.escape(target[1]), re.escape(target[2])
    loops = list(re.finditer(r'for\s*\(\s*(?:int\s+)?' + index + r'\s*=\s*(\d+)\s*;\s*' + index + r'\s*<\s*(\d+)\s*;\s*(?:\+\+\s*' + index + '|' + index + r'\s*\+\+)\s*\)', text[:start]))
    if not loops:
        return None
    write = re.fullmatch(r'\s*\{\s*snprintf\s*\(\s*' + buffer + r'\[' + index + r'\]\s*,\s*sizeof\s*\(\s*' + buffer + r'\[' + index + r'\]\s*\)\s*,\s*'
                         r'("(?:\\.|[^"\\])*")\s*,\s*(\w+)\[' + index + r'\]\.(\w+)\s*\)\s*;\s*(?:\w+(?:\[[^]]+\])?\s*=\s*)?', text[loops[-1].end():start])
    if not write or write[2] not in arrays:
        return None
    pattern = ast.literal_eval(write[1])
    declaration = re.search(r'struct\s*\{([^{}]*)\}\s*' + re.escape(write[2]) + r'\s*\[', text)
    if pattern.count('%') != 1 or '%s' not in pattern or not declaration:
        return None
    fields = [re.findall(r'\w+', member)[-1] for member in declaration[1].split(';') if member.strip()]
    entries = [split_args(entry) for entry in re.findall(r'\{([^{}]*)\}', arrays[write[2]])]
    if (write[3] not in fields or not entries or any(len(entry) != len(fields) for entry in entries)
            or int(loops[-1][1]) != 0 or int(loops[-1][2]) != len(entries)):
        raise CatalogError('unreviewed formatted table registration: ' + args[0])
    values = [literal(entry[fields.index(write[3])]) for entry in entries]
    if not all(isinstance(value, str) for value in values):
        raise CatalogError('formatted table registration without literal names: ' + args[0])
    default = re.fullmatch(re.escape(write[2]) + r'\[' + index + r'\]\.(\w+)', args[1]) if len(args) > 1 else None
    defaults = [entry[fields.index(default[1])] for entry in entries] if default and default[1] in fields else None
    return write[2], [pattern.replace('%s', value) for value in values], defaults


def function_at(text, offset):
    text = re.sub(r'__attribute__\s*\(\([^\n]*?\)\)', '', text[:offset])
    matches = list(re.finditer(r'^[A-Za-z_][^\n;{}()]*?\b(\w+)\s*\([^;{}]*\)\s*\{', text, re.M))
    return matches[-1][1] if matches else ''


def startup_privacy_flag_additions(text, start, end, numbers, path, owner, name, flags, flags_expression):
    # Reviewed MatchSummary_Init sequence: consume startup privacy, then freeze
    # the same dvar. Constructor inputs remain separate from the added flags.
    # Historical snapshots register ROM directly and need no added-flag fact.
    if name.lower() != 'cl_matchsummaries' or flags == 0x1040:
        return []
    # This reviewed sequence accepts literal flag words only. The general
    # bounded evaluator strips casts and cannot establish narrowing semantics.
    if flags != 0x1000 or not re.fullmatch(r'(?:4096|0[xX]1000)', flags_expression.strip()):
        raise CatalogError('unreviewed startup privacy flag addition')
    prefix = re.search(r'\bvoid\s+MatchSummary_Init\s*\(\s*void\s*\)\s*\{\s*'
                       r'const\s+dvar_t\s*\*\s*privacy\s*=\s*$', text[:start])
    suffix = re.match(r';\s*matchEnabled\s*=\s*privacy\s*->\s*current\s*\.\s*enabled\s*;\s*'
                      r'(?P<addition>Dvar_AddFlags)\s*\(\s*privacy\s*,\s*(?P<flags>[^;]+?)\s*\)\s*;\s*'
                      r'memset\s*\(\s*&match\s*,\s*0\s*,\s*sizeof\s*\(\s*match\s*\)\s*\)\s*;\s*'
                      # The frame-activity recorder set up after it does not touch the dvar.
                      r'(?:memset\s*\(\s*&frameActivity\s*,\s*0\s*,\s*sizeof\s*\(\s*frameActivity\s*\)\s*\)\s*;\s*'
                      r'cod2_frame_activity\s*=\s*matchEnabled\s*\?\s*&frameActivity\s*:\s*NULL\s*;\s*)?}',
                      text[end + 1:])
    if (path != 'src/PC/qcommon/match_summary.c' or owner != 'MatchSummary_Init'
            or not prefix or not suffix or not re.fullmatch(r'(?:64|0[xX]40)', suffix['flags'].strip())):
        raise CatalogError('unreviewed startup privacy flag addition')
    offset = end + 1 + suffix.start('addition')
    addition_path, line = numbers[text.count('\n', 0, offset)]
    return [{'path': addition_path, 'line': line, 'mechanism': 'Dvar_AddFlags', 'flags': 0x40}]


def restriction_fields(sites):
    flags = 0
    for site in sites:
        for candidate in site.get('flagCandidates', [site['flags']]):
            flags |= candidate
        for addition in site.get('flagAdditions', []):
            flags |= addition['flags']
    return {'flags': flags, 'flagNames': [v for k, v in FLAG_NAMES.items() if flags & k],
            'flagsDynamic': any(s['flags'] is None for s in sites),
            'serverControlled': bool(flags & (8 | 256)), 'editable': not bool(flags & (16 | 64 | 128))}


def mode_site_signature(site):
    signature = {k: v for k, v in site.items() if k not in ('path', 'line', 'name')}
    if 'flagAdditions' in signature:
        signature['flagAdditions'] = [{k: v for k, v in addition.items() if k != 'line'}
                                      for addition in signature['flagAdditions']]
    return signature


# Generic runtime factories accept arbitrary names. The allowlist is by owner
# AND function, not by argument spelling, so new named registrations cannot hide.
FACTORIES = {
    ('src/PC/universal/dvar.c', 'Dvar_RegisterString_inl'),
    ('src/PC/universal/dvar.c', 'Dvar_SetBoolByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetIntByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetFloatByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetVec2ByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetVec3ByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetVec4ByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetStringByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetColorByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetFromStringByName'),
    ('src/PC/universal/dvar.c', 'Dvar_SetFromStringByNameFromSource'),
    ('src/PC/qcommon/dvar_cmds.c', 'Dvar_RegisterBool_f'),
    ('src/PC/qcommon/dvar_cmds.c', 'Dvar_RegisterInt_f'),
    ('src/PC/qcommon/dvar_cmds.c', 'Dvar_RegisterFloat_f'),
    ('src/PC/game_mp/g_scr_main_mp.c', 'GScr_MakeDvarServerInfo'),
    ('src/PC/client_mp/cl_cgame_mp.c', 'CL_AddCgameCommand'),
    ('src/PC/universal/dvar.c', 'Dvar_RegisterVariantReg'),
}


def extract_source(root, mode, *, windows_features=False):
    root = Path(root).resolve()
    settings, commands, dispatch = (collections.defaultdict(list) for _ in range(3))
    dynamic, unresolved = [], []
    font_calls, font_limits = [], set()
    fps_imports, fps_tables = [], []
    include_cache = {}
    expanded_cache = {}
    sources = ([root / 'src/PC/qcommon/cod2x_features.c'] if windows_features else native_sources(root, mode))
    for path in sources:
        if not path.exists():
            continue
        expanded = expand_project_includes(root, path, include_cache, expanded_cache=expanded_cache)
        if not (CALL.search(expanded) or ANY_REGISTER.search(expanded) or path.name in ('g_cmds_mp.c', 'g_svcmds_mp.c')):
            continue
        text, numbers = preprocess(root, path, mode, expanded, include_cache, windows=windows_features)
        text = strip_comments(text)
        rel = path.relative_to(root).as_posix()
        for m in ANY_REGISTER.finditer(text):
            if CALL.match(text, m.start()):
                continue
            args = split_args(text[m.end():call_end(text, m.end())])
            if re.match(r'(?:const|char|unsigned|int|float|void)\b', args[0]):
                continue
            if (rel == 'src/PC/universal/dvar.c' and m[1] in ('Dvar_RegisterVariant', 'Dvar_RegisterVariant_impl')
                    and args[0] == 'dvarName'):
                continue  # Reviewed internal constructor forwarding.
            raise CatalogError(f'{rel}: unreviewed registration constructor {m[1]}')
        if rel in ('src/PC/game_mp/g_cmds_mp.c', 'src/PC/game_mp/g_svcmds_mp.c'):
            for m in re.finditer(r'I_stricmp\(\s*cmd\s*,\s*("(?:\\.|[^"\\])*")\s*\)', text):
                owner = function_at(text, m.start())
                if owner in ('ClientCommand', 'ConsoleCommand'):
                    name = ast.literal_eval(m[1])
                    evidence_path, evidence_line = numbers[text.count('\n', 0, m.start())]
                    dispatch[name.lower()].append({'name': name, 'path': evidence_path,
                        'line': evidence_line, 'mechanism': owner + ':dispatch'})
        # Source-local bit-pattern float constants, not values from the binary.
        for m in re.finditer(r'\b(flt_\w+)\s*=\s*\{\s*(0x[\da-fA-F]+)\s*\}', text):
            value = struct.unpack('!f', struct.pack('!I', int(m[2], 16)))[0]
            text = re.sub(r'\b' + m[1] + r'\.f\b', repr(value), text)
        defined = tables(text)
        for match in CALL.finditer(text):
            arrays = tables_at(defined, match.start())
            end = call_end(text, match.end())
            args = split_args(text[match.end():end])
            func = match[1]
            # Function prototypes/definitions are not calls.
            if re.match(r'(?:const|char|unsigned|int|float|void)\b', args[0]):
                continue
            line_index = text.count('\n', 0, match.start())
            rel, evidence_line = numbers[line_index]
            site = {'path': rel, 'line': evidence_line, 'mechanism': func}
            names = [literal(args[0])]
            name_defaults = None
            owner = function_at(text, match.start())
            if (rel == 'src/PC/universal/dvar.c' and owner in {
                    'Dvar_RegisterBool', 'Dvar_RegisterInt', 'Dvar_RegisterFloat',
                    'Dvar_RegisterString', 'Dvar_RegisterEnum', 'Dvar_RegisterColor',
                    'Dvar_RegisterVec2', 'Dvar_RegisterVec3', 'Dvar_RegisterVec4'}
                    or rel == 'src/stubs/link_stubs.c' and owner in {
                        'Dvar_RegisterString_mac', 'Dvar_RegisterBool_mac'}):
                continue  # Constructor forwarding, not another registration.
            # The menu sets a fixed limit after registering it. Preserve the
            # literal at each call and take bounds and flags from the helper.
            if func == 'UI_Cod2xFontLimit':
                if len(args) != 2 or not isinstance(names[0], str) or not isinstance(literal(args[1]), (float, int)):
                    raise CatalogError('unreviewed font limit: ' + ', '.join(args))
                font_calls.append(dict(site, name=names[0], type='float', default=fact(args[1], 'float')))
                continue
            if (rel == 'src/PC/ui_mp/ui_cod2x_menu.c' and owner == 'UI_Cod2xFontLimit'
                    and func == 'Dvar_RegisterFloat' and args[:2] == ['name', 'value'] and len(args) == 5
                    and all(isinstance(literal(arg), (float, int)) for arg in args[2:])
                    and isinstance(literal(args[4]), int)):
                font_limits.add(tuple(args[2:]))
                continue
            if not isinstance(names[0], str):
                table = re.fullmatch(r'(\w+)\[[^]]+\](?:\.cmd)?', args[0])
                if table and table[1] in arrays:
                    body = arrays[table[1]]
                    if args[0].endswith('.cmd'):
                        names = [ast.literal_eval(s) for s in re.findall(r'\{\s*("(?:\\.|[^"\\])*")', body)]
                    else:
                        names = [ast.literal_eval(s) for s in STRING.findall(body)]
                    index_expression = re.search(r'\[([^]]+)\]', args[0])[1]
                    index = literal(index_expression)
                    if isinstance(index, int):
                        if not 0 <= index < len(names):
                            raise CatalogError('table registration index outside source table')
                        names = [names[index]]
                    else:
                        variable = re.escape(index_expression)
                        array = re.escape(table[1])
                        bounds = r'\d+'
                        # Accept a full array traversal only for an inferred-size
                        # array of literals, using the same array in both sizeofs.
                        declaration = next((pos for name, pos, _ in reversed(defined)
                                            if name == table[1] and pos < match.start()), None)
                        if (declaration is not None and re.match(array + r'\s*\[\s*\]', text[declaration:])
                                and re.fullmatch(r'\s*(?:' + STRING.pattern + r'\s*,\s*)*' + STRING.pattern + r'\s*,?\s*', body)):
                            bounds += (r'|sizeof\s*\(\s*' + array + r'\s*\)\s*/\s*sizeof\s*\(\s*\*\s*'
                                       + array + r'\s*\)')
                        loops = list(re.finditer(
                            r'for\s*\(\s*(?:(?:int|unsigned)\s+)?' + variable + r'\s*=\s*(\d+)\s*;\s*'
                            + variable + r'\s*<\s*(' + bounds + r')\s*;\s*(?:\+\+\s*' + variable + '|'
                            + variable + r'\s*\+\+)\s*\)', text[:match.start()]))
                        loop = loops[-1] if loops else None
                        prefix = text[loop.end():match.start()] if loop else ''
                        stop = int(loop[2]) if loop and loop[2].isdigit() else len(names)
                        if (not loop or not re.fullmatch(r'\s*\{?\s*(?:[^;{}]*;\s*)*(?:\w+(?:\[[^]]+\])?\s*=\s*)?(?:\(\s*\w+\s*\*?\s*\)\s*)?', prefix)
                                or not 0 <= int(loop[1]) <= stop <= len(names)):
                            raise CatalogError('unreviewed table registration index: ' + args[0])
                        names = names[int(loop[1]):stop]
                    site['mechanism'] += ':table:' + table[1]
                elif formatted := formatted_table(text, match.start(), args, arrays):
                    names, name_defaults = formatted[1], formatted[2]
                    site['mechanism'] += ':table:' + formatted[0]
                elif rel == 'src/PC/cgame_mp/cg_consolecmds_mp.c' and owner == 'CG_InitConsoleCommands':
                    names = [ast.literal_eval(s) for s in re.findall(r'\{\s*("(?:\\.|[^"\\])*")', arrays['commandsList'])]
                    site['mechanism'] += ':table:commandsList'
                elif (rel == 'src/PC/stringed/stringed_hooks.c' and owner == 'SEH_UpdateLanguageInfo'
                      and args[0] in ('loc_language->name', 'loc_forceEnglish->name')):
                    names = [args[0].split('->')[0]]
                    if not re.search(r'Dvar_Register\w+\("' + names[0] + '"', text):
                        raise CatalogError('localization alias has no literal registration')
                    site['mechanism'] += ':existingName'
                elif (rel, owner) in FACTORIES:
                    dynamic.append(dict(site, function=owner, nameExpression=args[0]))
                    continue
                else:
                    unresolved.append(f'{rel}:{site["line"]} ({owner}): unresolved registration name {args[0]}')
                    continue
            if func in ('Cmd_AddCommand', 'CL_AddCgameCommand'):
                for name in names:
                    commands[name.lower()].append(dict(site, name=name))
                continue
            if func == 'Dvar_RegisterVariantReg':
                # Reviewed Dvar_Init constructor initializes integer/domain to 0.
                if rel != 'src/PC/universal/dvar.c' or owner != 'Dvar_Init' or args[:3] != ['"sv_cheats"', 'DVAR_TYPE_BOOL', '0x1018']:
                    raise CatalogError(f'{rel}:{site["line"]}: unreviewed variant constructor')
                args, typ = ['"sv_cheats"', '0', '0x1018'], 'bool'
            else:
                typ = re.search(r'Register(\w+?)(?:_mac|_inl)?$', func)[1].lower()
            site['type'] = typ
            flags = literal(args[-1])
            if not isinstance(flags, int):
                choice = re.fullmatch(r'\w+\s*\?\s*(\w+)\s*:\s*(\w+)', args[-1])
                candidates = [literal(choice[1]), literal(choice[2])] if choice else []
                if not candidates or not all(isinstance(x, int) for x in candidates):
                    raise CatalogError(f'{rel}:{site["line"]}: unresolved flags {args[-1]}')
                flags = None
                site.update(flagsExpression=args[-1], flagCandidates=candidates)
            site['flags'] = flags
            if typ in ('vec2', 'vec3', 'vec4', 'color'):
                count = 4 if typ == 'color' else int(typ[-1])
                components = [fact(x) for x in args[1:count + 1]]
                site['default'] = {'status': 'literal', 'value': [x['value'] for x in components]} if all(x['status'] == 'literal' for x in components) else {'status': 'dynamic', 'value': None, 'expression': ', '.join(args[1:count + 1])}
                if typ != 'color':
                    site['minimum'], site['maximum'] = fact(args[count + 1]), fact(args[count + 2])
            elif typ == 'enum':
                site['default'] = fact(args[2], 'int')  # Constructor index, not a guessed display-mode string.
                values = arrays.get(args[1])
                # The early frame counter and the in-game counter register
                # the same exported choices before and after a map starts.
                if names == ['cg_drawFPS'] and args[1] == 'cg_drawFpsNames':
                    if rel == 'src/PC/cgame_mp/cg_main_mp.c' and values and re.search(
                            r'(?m)^const char\s*\*cg_drawFpsNames\[\d+\]\s*=', text):
                        fps_tables.append(values)
                    elif rel == 'src/PC/client_mp/cl_scrn_mp.c' and not values and re.search(
                            r'extern const char\s*\*cg_drawFpsNames\[\]\s*;', text):
                        fps_imports.append(site)
                site['enumValues'] = {'status': 'literal', 'value': [ast.literal_eval(s) for s in STRING.findall(values)]} if values and STRING.search(values) else {'status': 'dynamic', 'value': None, 'expression': args[1]}
            else:
                site['default'] = fact(args[1], typ)
                if typ in ('int', 'float'):
                    site['minimum'], site['maximum'] = fact(args[2], typ), fact(args[3], typ)
            for position, name in enumerate(names):
                named_site = dict(site, name=name)
                if name_defaults:
                    named_site['default'] = fact(name_defaults[position], typ)
                additions = startup_privacy_flag_additions(text, match.start(), end, numbers,
                                                          rel, owner, name, flags, args[-1])
                if additions:
                    named_site['flagAdditions'] = additions
                settings[name.lower()].append(named_site)
    if fps_imports:
        if len(fps_tables) != 1 or not STRING.search(fps_tables[0]):
            raise CatalogError('missing or ambiguous frame counter choices')
        for site in fps_imports:
            choices = site['enumValues']
            choices.clear()
            choices.update(status='literal', value=[ast.literal_eval(s) for s in STRING.findall(fps_tables[0])])
    if font_calls or font_limits:
        if len(font_limits) != 1 or not font_calls:
            raise CatalogError('unresolved font limit registration')
        minimum, maximum, flags = next(iter(font_limits))
        for site in font_calls:
            site.update(minimum=fact(minimum, 'float'), maximum=fact(maximum, 'float'), flags=literal(flags))
            settings[site['name'].lower()].append(site)
    if unresolved:
        raise CatalogError('\n'.join(unresolved))
    def unique(sites):
        return list({json.dumps(s, sort_keys=True): s for s in sites}.values())
    for collection in (settings, commands, dispatch):
        for name in collection:
            collection[name] = unique(collection[name])
    dynamic = unique(dynamic)
    return {'settings': dict(settings), 'commands': dict(commands), 'dispatchCommands': dict(dispatch), 'dynamicRegistrations': dynamic}


def coverage_errors(document, facts, mode):
    errors = []
    for plural, singular in [('settings', 'setting'), ('commands', 'command')]:
        claimed = {}
        for entry in document[plural]:
            name = entry['name'].lower()
            if entry['availability'] in ('registered', 'dispatchOnly') and mode in entry['variants']:
                if name in claimed:
                    errors.append(f'duplicate {singular} {name}')
                claimed[name] = entry['variants'][mode]
        actual = dict(facts[plural])
        if plural == 'commands':
            for name, sites in facts['dispatchCommands'].items():
                actual[name] = actual.get(name, []) + sites
        errors.extend(f'missing {singular} {name}' for name in sorted(actual.keys() - claimed.keys()))
        errors.extend(f'extra {singular} {name}' for name in sorted(claimed.keys() - actual.keys()))
        if plural == 'settings':
            for name in sorted(actual.keys() & claimed.keys()):
                sites = claimed[name].get('sites', [])
                for field in ('type', 'default', 'flags', 'minimum', 'maximum', 'enumValues', 'flagCandidates', 'flagsExpression'):
                    a = sorted(json.dumps(s.get(field), sort_keys=True) for s in actual[name])
                    b = sorted(json.dumps(s.get(field), sort_keys=True) for s in sites)
                    if a != b:
                        errors.append(f'{field} mismatch {name}')
                addition_signature = lambda sites: sorted(json.dumps([
                    {k: v for k, v in addition.items() if k != 'line'}
                    for addition in s.get('flagAdditions', [])], sort_keys=True) for s in sites)
                if addition_signature(actual[name]) != addition_signature(sites):
                    errors.append(f'flagAdditions mismatch {name}')
                if any(s.get('flagAdditions') for s in actual[name]):
                    for field, value in restriction_fields(actual[name]).items():
                        if claimed[name].get(field) != value:
                            errors.append(f'effective {field} mismatch {name}')
        else:
            for name in sorted(actual.keys() & claimed.keys()):
                signature = lambda sites: sorted(json.dumps({k: v for k, v in s.items() if k != 'line'}, sort_keys=True) for s in sites)
                if signature(claimed[name].get('sites', [])) != signature(actual[name]):
                    errors.append(f'sites mismatch {name}')
    dynamic_signature = lambda sites: sorted(json.dumps({k: v for k, v in s.items() if k != 'line'}, sort_keys=True) for s in sites)
    if 'dynamicRegistrations' in document and dynamic_signature(document['dynamicRegistrations'].get(mode, [])) != dynamic_signature(facts['dynamicRegistrations']):
        errors.append('dynamic registration evidence mismatch')
    return errors


def group_for(name, sites):
    if name.startswith(('snd_', 'mss_', 'winvoice_', 'cl_voice')): return 'audio'
    if name.startswith(('m_', 'in_', 'cl_mouse', 'sensitivity', 'input_', 'gpad_')): return 'aim'
    if name.startswith(('cl_', 'net_', 'sv_', 'rate', 'snaps', 'protocol', 'g_competitive', 'g_cod2x', 'match_')): return 'net'
    if name.startswith(('cg_hud', 'cg_draw', 'cg_chat', 'cg_cross', 'con_', 'hud_', 'ui_hud')): return 'hud'
    if name.startswith(('r_gamma', 'r_picmip', 'r_lod', 'r_fog')): return 'vis'
    if name.startswith(('r_', 'sc_', 'fx_', 'cg_brass', 'cg_marks', 'cg_blood', 'vid_')): return 'gfx'
    if name.startswith(('com_maxfps', 'cg_bob', 'bg_', 'player_', 'jump_', 'mantle_', 'friction', 'stopspeed', 'inertia', 'com_timescale')): return 'frame'
    return 'other'


def generic_title(name):
    # Technical references still have readable titles; the raw spelling remains
    # solely in the separate Expert name field.
    words = re.sub(r'([a-z])([A-Z])', r'\1 \2', name).replace('_', ' ').split()
    prefixes = {'r', 'cg', 'cl', 'sv', 'g', 'bg', 'ui', 'com', 'net', 'fx', 'mss', 'snd', 'con'}
    if words and words[0] in prefixes:
        words = words[1:]
    return ' '.join(words).capitalize() or 'Engine setting'


def build_catalog(root, revision, copy_path):
    facts = {mode: extract_source(root, mode) for mode in MODES}
    document = catalog_entries(facts, revision, json.loads(Path(copy_path).read_text()))
    if os.environ.get('COD2_CODX_147') == '1':
        document['windowsTiming'] = windows_timing(root)
    return document


def windows_timing(root):
    # This one menu replaces two legacy Windows controls. Its affinity
    # options also differ from the compatibility setting on the Mac.
    facts = extract_source(root, 'cod2x', windows_features=True)
    names = {'com_timerresolution', 'com_timerresolutionvalue', 'com_affinity', 'com_priority',
             'com_framesleeptype', 'ui_fpstune'}
    if names - facts['settings'].keys() or 'fpstune' not in facts['commands']:
        raise CatalogError('missing Windows timing controls')
    if {'com_autoaffinity', 'r_autopriority'} & facts['settings'].keys():
        raise CatalogError('legacy Windows timing controls still registered')
    empty = dict(settings={}, commands={}, dispatchCommands={}, dynamicRegistrations=[])
    controls = dict(empty, settings={name: facts['settings'][name] for name in names},
                    commands={'fpstune': facts['commands']['fpstune']})
    fragment = catalog_entries({'stock': empty, 'cod2x': controls}, '', {})
    for row in fragment['settings'] + fragment['commands']:
        row['group'] = 'frame'
    return {key: fragment[key] for key in ('settings', 'commands')}


def catalog_entries(facts, revision, authored):
    allowed_copy = {'title', 'summary', 'details', 'group', 'guided', 'control', 'bindable', 'menuLabel', 'menuExposed', 'effectSources', 'runtimeNotes'}
    for plural in ('settings', 'commands'):
        actual_names = set().union(*(set(facts[m][plural]) | (set(facts[m]['dispatchCommands']) if plural == 'commands' else set()) for m in MODES))
        for entry in authored.get('supplemental', {}).get(plural, []):
            if entry['name'].lower() in actual_names:
                raise CatalogError('supplemental shadows registration: ' + entry['name'])
        for name, entry in authored.get(plural, {}).items():
            if entry.keys() - allowed_copy:
                raise CatalogError('authored copy cannot replace source facts: ' + name)
            if not any(name in facts[m][plural] or plural == 'commands' and name in facts[m]['dispatchCommands'] for m in MODES):
                raise CatalogError('copy for unregistered name: ' + name)
    document = {'schemaVersion': 1, 'sourceRevision': revision,
                'groups': [{'id': key, 'title': label} for key, label in GROUPS],
                'settings': [], 'commands': [],
                'dynamicRegistrations': {mode: facts[mode]['dynamicRegistrations'] for mode in MODES}}
    for plural in ('settings', 'commands'):
        mode_sites = {mode: dict(facts[mode][plural]) for mode in MODES}
        if plural == 'commands':
            for mode in MODES:
                for name, sites in facts[mode]['dispatchCommands'].items():
                    mode_sites[mode][name] = mode_sites[mode].get(name, []) + sites
        for name in sorted(set(mode_sites['stock']) | set(mode_sites['cod2x'])):
            variants = {mode: {'sites': mode_sites[mode][name]} for mode in MODES if name in mode_sites[mode]}
            sites = [s for v in variants.values() for s in v['sites']]
            display_name = sites[0]['name']
            signatures = {m: [mode_site_signature(s) for s in v['sites']] for m, v in variants.items()}
            entry = {'name': display_name, 'availability': 'dispatchOnly' if plural == 'commands' and all(s['mechanism'].endswith(':dispatch') for s in sites) else 'registered', 'variants': variants,
                     'cod2x': 'added' if 'stock' not in variants else ('changed' if 'cod2x' in variants and signatures['stock'] != signatures['cod2x'] else 'unchanged'),
                     'origins': ['cod2x'] if 'stock' not in variants else ['stock'],
                     'group': group_for(name, sites), 'title': generic_title(display_name),
                     'summary': 'An engine reference setting. See Expert for its registered values and restrictions.',
                     'details': 'The source establishes registration metadata. Its effect has not been independently documented here.',
                     'sources': sorted({s['path'] + ':' + str(s['line']) for s in sites})}
            if any('/platform/' in s['path'] or '/Mac/' in s['path'] and s['name'].lower() in ('in_rawmouse', 'r_presentmode', 'r_borderless') for s in sites):
                entry['origins'] = ['port']
            if entry['cod2x'] == 'changed':
                entry['origins'] = ['stock', 'cod2x']
            if plural == 'settings':
                entry['guided'] = False
                types = {s['type'] for s in sites}
                kind = {'bool': 'switch', 'enum': 'menu', 'color': 'colour', 'int': 'number', 'float': 'number', 'vec2': 'vector', 'vec3': 'vector', 'vec4': 'vector', 'string': 'text'}
                entry['control'] = {'kind': kind[next(iter(types))] if len(types) == 1 else 'text'}
                for variant in variants.values():
                    variant.update(restriction_fields(variant['sites']))
            else:
                entry.update(bindable=display_name.startswith(('+', '-')), menuLabel=None,
                             summary='An engine command. See Expert for where it is registered.',
                             details='Command availability may depend on the current game state. Registration alone does not establish that it is safe or useful in a bind.')
            overrides = authored.get(plural, {}).get(name, {})
            entry.update(overrides)
            if plural == 'settings' and any(not v['editable'] for v in variants.values()):
                # A Guided flag cannot create an editable cheat/read-only control.
                entry['guided'] = False
            document[plural].append(entry)
        document[plural].extend(authored.get('supplemental', {}).get(plural, []))
        document[plural].sort(key=lambda e: e['name'].lower())
    return document


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest='action', required=True)
    gen = sub.add_parser('generate')
    gen.add_argument('--source-root', type=Path, required=True)
    gen.add_argument('--source-revision', required=True)
    gen.add_argument('--copy', type=Path, default=Path(__file__).with_name('copy.json'))
    gen.add_argument('--output', type=Path, required=True)
    check = sub.add_parser('check')
    check.add_argument('--source-root', type=Path, required=True)
    check.add_argument('--catalog', type=Path, required=True)
    check.add_argument('--mode', choices=MODES, required=True)
    args = parser.parse_args()
    try:
        if args.action == 'generate':
            doc = build_catalog(args.source_root, args.source_revision, args.copy)
            args.output.write_text(dump(doc))
            print(f'generated {len(doc["settings"])} settings, {len(doc["commands"])} commands')
        else:
            doc = json.loads(args.catalog.read_text())
            facts = extract_source(args.source_root, args.mode)
            errors = coverage_errors(doc, facts, args.mode)
            if args.mode == 'cod2x' and os.environ.get('COD2_CODX_147') == '1':
                if doc.get('windowsTiming') != windows_timing(args.source_root):
                    errors.append('Windows timing controls differ')
            dispatch_only = facts['dispatchCommands'].keys() - facts['commands'].keys()
            print(f'{args.mode}: {len(facts["settings"])} settings, {len(facts["commands"])} registered commands + {len(dispatch_only)} dispatch-only, {len(errors)} differences')
            for error in errors: print(error)
            return 1 if errors else 0
    except (CatalogError, subprocess.CalledProcessError) as error:
        print(error)
        return 2
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
