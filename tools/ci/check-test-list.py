#!/usr/bin/env python3
"""Every script under tests/ that can be started stands in tests/README.md, in exactly one place, and that place is true.

The list is made of lines "- `folder/`: `a.py`, `b.sh`" under headings. A name in backticks that ends in .py, .sh or
.mjs is a script of that folder; `*` stands for the scripts of a runner that finds its files by itself. What is
checked beyond "listed once and there":
  "The regular checks"      the workflow starts each one, not only in a comment
  "Run by another script"   the script named first on the line names it
  "The launcher"            tests/launcher/run.sh names it
Run by the harness job; a new script fails here until it has a place."""
from collections import Counter
from fnmatch import fnmatch
from pathlib import Path
from posixpath import normpath
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = re.compile(r'`([\w/.*-]+\.(?:py|sh|mjs))`')


def names(text, script):
    """A shell line or a list names the file, an import only its stem."""
    stem = re.escape(Path(script).stem)
    return Path(script).name in text or re.search(rf'\b(?:import|from)\b[^\n]*\b{stem}\b|[\'"]{stem}[\'"]', text)


def started(workflow, script):
    """In a command, or found by a unittest line's folder and pattern."""
    if re.search(rf'\btests/{re.escape(script)}\b', workflow):
        return True
    folder, name = str(Path(script).parent), Path(script).name
    return any(fnmatch(name, pattern) for pattern in
               re.findall(rf"-s tests/{re.escape(folder)} -p '?([\w*.]+)", workflow))


def check(root):
    tests = root / 'tests'
    found = sorted(str(p.relative_to(tests)) for p in tests.rglob('*')
                   if p.suffix in ('.py', '.sh', '.mjs') and not {'node_modules', '__pycache__'} & set(p.parts))
    workflow = re.sub(r'^\s*#.*$', '', (root / '.github/workflows/ci.yml').read_text(), flags=re.M)
    listed, problems, heading = Counter(), [], ''
    for number, line in enumerate((tests / 'README.md').read_text().splitlines(), 1):
        if line.startswith('#'):
            heading = line.lstrip('# ').strip()
        folder = re.match(r'- `([\w/]+/)`', line)
        if not folder:
            if line.startswith('- ') and SCRIPT.search(line):
                problems.append(f'tests/README.md:{number}: the line does not begin with a folder')
            continue
        here = [normpath(folder[1] + name) for name in SCRIPT.findall(line)]
        caller = 'launcher/run.sh' if heading == 'The launcher' else None
        if heading == 'Run by another script':
            caller, here = here[0], here[1:]  # the caller has its own place elsewhere
            if caller not in found:
                problems.append(f'tests/README.md:{number}: tests/{caller} does not exist')
                continue
        for name in here:
            if '*' in name:
                listed.update(f for f in found if fnmatch(f, name))
                continue
            listed[name] += 1
            if name not in found:
                problems.append(f'tests/README.md:{number}: tests/{name} does not exist')
            elif heading == 'The regular checks' and not started(workflow, name):
                problems.append(f'tests/{name} is listed as a regular check, and the workflow does not start it')
            elif caller and name != caller and not names((tests / caller).read_text(), name):
                problems.append(f'tests/{name} is listed as run by tests/{caller}, which does not name it')
    problems += [f'tests/{name} is in no list of tests/README.md: say who runs it, or why nobody does'
                 for name in found if not listed[name]]
    problems += [f'tests/{name} stands in tests/README.md {count} times' for name, count in listed.items() if count > 1]
    return found, problems


if __name__ == '__main__':
    scripts, wrong = check(ROOT)
    for problem in wrong:
        print(problem)
    print(f'{len(scripts)} test scripts, {len(wrong)} problems')
    sys.exit(bool(wrong))
