"""Both clients must accept the same 29-field custom screen effect files."""
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[2]
source = root / 'src/PC/cgame_mp/cg_shellshock.c'


def fields(define):
    text = subprocess.check_output(['cc', '-E', '-P', '-D' + define, '-Isrc', '-Isrc/headers',
                                    '-I.', str(source)], cwd=root, text=True)
    names = re.search(r'cg_shock_dvar_names\[\d+\]\s*=\s*\{([^}]+)}', text)[1]
    count = int(re.search(r'Com_LoadDvarsFromBuffer\(cg_shock_dvar_names,\s*(\d+)', text)[1])
    return re.findall(r'"(cg_shock_\w+)"', names)[:count]


desktop = fields('COD2_X64=1')
browser = fields('__EMSCRIPTEN__=1')
assert len(set(desktop)) == 29 and desktop[-1] == 'cg_shock_mouse_fadeTime'
assert browser == desktop, (set(browser) - set(desktop), set(desktop) - set(browser))
print('Both clients read the same 29 screen effect fields')
