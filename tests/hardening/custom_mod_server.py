#!/usr/bin/env python3
"""A live server with a custom mod: menus, sound aliases and language text.

The test writes a small mod itself, from nothing but the licensed game data it
reads (no outside mod), starts a dedicated server with it on 127.0.0.1, and has
a client that lacks the mod join, download it and load it. It records both
consoles from connect to the custom menu being open, the downloaded file's
digest on both sides, pictures of the custom menus, the sounds and translated
text the client reports, and how each process ended.

  run      one server and one client with one variant of the mod
  compare  two run folders: ordinary text and pictures must be identical
  check    a run of a bounded build: every edge case behaves as the
           intended-differences rows say (fails if a bound is removed)

Variants: `ordinary` is what real mods ship: an include, macros with a pasted
token, a wrapped and an auto-wrapped text, a long unbroken word, a game-type
menu name, a server-set menu text, a sound alias file with its own aliases and
a language file with its own references. `under`, `at`, `over` and `far` add
one menu, alias or language entry per bounded buffer, at the buffer's size
minus one, at it, one past it, and far past it.

Every engine start gets a private HOME and the CoD2x stand-in services. The
client opens a small window; run it only when the screen is free.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import time
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.game_data import require_archives

ROOT = Path(__file__).resolve().parents[2]
MOD = 'mod214'
IWD = 'mod214.iwd'
KEY = '000000000000000086D3'
STANDINS = {
    'COD2X_TEST_SERVICE_URL': 'http://127.0.0.1:9',
    'COD2X_TEST_UPDATER_ADDRESS': '127.0.0.1:9',
    'COD2X_TEST_UPDATER_URL': 'http://127.0.0.1:9/api/updater/check',
}
VARIANTS = ['ordinary', 'under', 'at', 'over', 'far']
# Sizes come from the code the intended-differences rows name (PR 238):
#   wrap     Item_Text_Wrapped_Paint      char buff[0x400]           a line before a CR
#   auto     Item_Text_AutoWrapped_Paint  char buff[0x400]           a run with no break
#   include  PC_Directive_include         char path[64]              an include name
#   paste    PC_MergeTokenPaste           token_t.string[1024]       a pasted token
#   menuname LoadScriptFile               script_t.filename[64]      a menu file name
#   alias    Com_LoadSoundAliasFile       snd_alias_build_t.szSourceFile[64]  an alias file name
#   strline  CStringEdPackage_ReadLine    STRINGED_LINE_SIZE 0x4000  a language file line
#   locmsg   SEH_LocalizeTextMessage      char szTokenBuf[1024]      a translated message
#   gametype Script_OpenForGameType       menu text used as a format a directive other than %s
SIZES = {'wrap': 1024, 'auto': 1024, 'include': 64, 'paste': 1024, 'menuname': 64,
         'alias': 64, 'strline': 0x4000, 'locmsg': 1024}
CASES = list(SIZES) + ['gametype']
# How far `far` goes past each buffer: far enough that the unbounded copy leaves
# its object (for the file-name field: past the punctuation table pointer).
FAR = {'wrap': 600, 'auto': 600, 'include': 700, 'paste': 900, 'menuname': 130,
       'alias': 60, 'strline': 4000, 'locmsg': 600}
# Stock sounds that no stock alias plays, so the client's list shows them only
# when the mod's aliases loaded.
SOUND_MENU = 'whizbys/whizby07.wav'
SOUND_GAME = 'weapons/alt_fire_switch.wav'
CR = '\r'


def length_for(case, variant):
    size = SIZES[case]
    return {'under': size - 1, 'at': size, 'over': size + 1, 'far': size + FAR[case]}[variant]


# ----------------------------------------------------------------------------------------
# The mod


def read_stock(data, name):
    for archive in sorted((data / 'main').glob('*.iwd'), reverse=True):
        with zipfile.ZipFile(archive) as z:
            if name in z.namelist():
                return z.read(name)
    raise SystemExit(f'the game data has no {name}')


def str_file(entries):
    lines = ['VERSION             "1"', 'CONFIG              "mod214"', 'FILENOTES           ""', '']
    for reference, text in entries:
        lines += [f'REFERENCE           {reference}', f'LANG_ENGLISH        "{text}"', '']
    lines += ['ENDMARKER', '']
    return '\r\n'.join(lines).encode('latin-1')


ALIAS_HEADER = ('name,sequence,file,vol_min,vol_max,vol_mod,pitch_min,pitch_max,dist_min,dist_max,'
                'channel,type,probability,loop,masterslave,loadspec,subtitle,compression,'
                'secondaryaliasname,volumefalloffcurve,startdelay,speakermap,reverb,lfe percentage')


def alias_rows(rows):
    return ('\r\n'.join([ALIAS_HEADER, ''] + [f'{name},,{sound},0.2,0.2,,1,1,,,local,loaded,,,,'
                                             for name, sound in rows]) + '\r\n').encode('latin-1')


MACROS = r'''// Macros the mod's menus share. MOD214_NAME pastes a token, as menu packs do.
#define MOD214_NAME(n)			mod214_##n
#define MOD214_BACKGROUND(colour) \
		itemDef \
		{ \
			style			WINDOW_STYLE_FILLED \
			rect			0 0 640 480 HORIZONTAL_ALIGN_FULLSCREEN VERTICAL_ALIGN_FULLSCREEN \
			backcolor		colour \
			visible			1 \
			decoration \
		}
#define MOD214_TEXT(n, r, t, kind) \
		itemDef \
		{ \
			name			MOD214_NAME(n) \
			type			ITEM_TYPE_TEXT \
			visible			1 \
			rect			r \
			forecolor		1 1 1 1 \
			text			t \
			textfont		UI_FONT_NORMAL \
			textscale		0.3 \
			textaligny		14 \
			kind \
			decoration \
		}
'''


def menu(name, body, on_open='', include_extra=''):
    return f'''#include "ui_mp/menudef.h"
#include "ui_mp/mod214/macros.inc"
{include_extra}
{{
	menuDef
	{{
		name			"{name}"
		rect			0 0 640 480
		focuscolor		GLOBAL_FOCUSED_COLOR
		style			WINDOW_STYLE_EMPTY
		onOpen
		{{
			{on_open}
		}}
		onEsc
		{{
			close {name};
		}}
		MOD214_BACKGROUND(0.08 0.10 0.16 1)
{body}
	}}
}}
'''


def main_menu():
    word = 'Unbroken' + 'x' * 120 + 'End'
    body = f'''
		MOD214_TEXT(title, 40 24 560 30 0 0, "@MOD214_TITLE", textstyle ITEM_TEXTSTYLE_SHADOWED)
		MOD214_TEXT(wrapped, 40 70 560 80 0 0, "@MOD214_WRAPPED", wrapped)
		MOD214_TEXT(autowrapped, 40 160 300 120 0 0, "@MOD214_AUTOWRAPPED", autowrapped)
		MOD214_TEXT(longword, 360 160 240 120 0 0, "{word}", autowrapped)
		itemDef
		{{
			name			MOD214_NAME(motd)
			type			ITEM_TYPE_TEXT
			visible			1
			rect			40 300 560 24
			forecolor		0.6 1 0.6 1
			dvar			"mod214_motd"
			textfont		UI_FONT_NORMAL
			textscale		0.3
			textaligny		14
			decoration
		}}
		itemDef
		{{
			name			"mod214_gametype"
			type			ITEM_TYPE_BUTTON
			visible			1
			rect			40 340 200 24
			forecolor		1 0.8 0.4 1
			dvar			"mod214_gt"
			text			"@MOD214_GAMETYPE_BUTTON"
			textfont		UI_FONT_NORMAL
			textscale		0.3
			textaligny		18
			onFocus
			{{
				play "mod214_menu_open";
				openForGameType "mod214_gt_%s";
			}}
		}}
'''
    return menu('mod214_main', body, on_open='play "mod214_menu_open"; setfocus "mod214_gametype";')


def gametype_menu(name, text_ref, top):
    body = f'''
		MOD214_TEXT(gt_text, 40 8 560 24 0 0, "{text_ref}", textstyle ITEM_TEXTSTYLE_SHADOWED)
'''
    return f'''#include "ui_mp/menudef.h"
#include "ui_mp/mod214/macros.inc"
{{
	menuDef
	{{
		name			"{name}"
		rect			0 {top} 640 40
		style			WINDOW_STYLE_FILLED
		backcolor		0.3 0.1 0.1 1
{body}
	}}
}}
'''


def gametype_script(precache, requests):
    pre = '\n'.join(f'\tprecacheMenu("{m}");' for m in precache)
    req = '\n'.join(f'\t\t\telse if (r == "{key}") {line}' for key, line in requests)
    return f'''// mod214: what a custom mod's gametype hook does: precache its menus and
// strings and talk to players. The test drives it through the mod214_request dvar
// and reads its answers in the server's game log (script println needs developer).
init()
{{
{pre}
	precacheString(&"MOD214_GREETING");
	precacheString(&"MOD214_MOTD");
	logPrint("MOD214_READY\\n");
	setcvar("mod214_request", "");
	level thread requests();
}}

requests()
{{
	for (;;)
	{{
		wait 0.05;
		r = getcvar("mod214_request");
		if (r == "")
			continue;
		setcvar("mod214_request", "");
		players = getentarray("player", "classname");
		for (i = 0; i < players.size; i++)
		{{
			p = players[i];
			if (r == "cvars")
			{{
				p setClientCvar("mod214_motd", "@MOD214_MOTD");
				p setClientCvar("mod214_gt", "dm");
			}}
			else if (r == "greet") p iprintln(&"MOD214_GREETING", "from the server");
			else if (r == "sound") p playLocalSound("mod214_game_sound");
{req}
		}}
		logPrint("MOD214_DONE " + r + " " + players.size + "\\n");
	}}
}}
'''


def build_mod(data, variant, cases, folder):
    """Writes the mod's files into folder and returns {path: bytes} and the edge plan."""
    files = {}
    refs = [('TITLE', 'Custom mod menu (mod214)'),
            ('WRAPPED', 'Wrapped line one' + CR + 'Wrapped line two' + CR + 'Wrapped line three'),
            ('AUTOWRAPPED', 'This sentence is long enough that the menu wraps it by itself '
                            'over several lines inside its box, as mod menus do.'),
            ('MOTD', 'Server-set menu text, translated from the mod'),
            ('GREETING', 'Greeting from the mod: &&1'),
            ('GAMETYPE_BUTTON', 'Game type menu'),
            ('GAMETYPE_DM', 'Game-type menu for dm opened by name')]
    aliases = [('mod214_menu_open', SOUND_MENU), ('mod214_game_sound', SOUND_GAME)]
    precache = ['mod214_main', 'mod214_gt_dm']
    requests = []
    menus = {'mod214_main': main_menu(),
             'mod214_gt_dm': gametype_menu('mod214_gt_dm', '@MOD214_GAMETYPE_DM', 380)}
    plan = {'variant': variant, 'cases': {}, 'open': ['mod214_main']}
    extra_files = {}
    extra_str = []
    edge = variant != 'ordinary'
    for case in (cases if edge else []):
        if case == 'gametype':
            # A game-type menu name with a directive other than %s.
            menus['mod214_e_gametype'] = menu('mod214_e_gametype', '''
		itemDef
		{
			name			"mod214_e_gt_button"
			type			ITEM_TYPE_BUTTON
			visible			1
			rect			40 340 200 24
			forecolor		1 0.8 0.4 1
			dvar			"mod214_gt"
			text			"directive"
			textfont		UI_FONT_NORMAL
			textscale		0.3
			onFocus
			{
				openForGameType "mod214_gt_%d";
			}
		}
''', on_open='setfocus "mod214_e_gt_button";')
            menus['mod214_gt_pct'] = gametype_menu('mod214_gt_%d', 'literal menu name mod214_gt_%d', 420)
            precache += ['mod214_e_gametype', 'mod214_gt_pct']
            plan['open'].append('mod214_e_gametype')
            plan['cases'][case] = {'directive': 'mod214_gt_%d'}
            continue
        n = length_for(case, variant)
        plan['cases'][case] = {'length': n, 'size': SIZES[case]}
        if case == 'wrap':
            # A wrapped line of n characters before a carriage return, from the language file.
            extra_str.append(('E_WRAP', 'W' * n + CR + 'tail line' + CR + 'last line'))
            menus['mod214_e_wrap'] = menu('mod214_e_wrap', '''
		MOD214_TEXT(e_wrap, 20 40 600 300 0 0, "@MOD214_E_WRAP", wrapped)
''')
            precache.append('mod214_e_wrap')
            plan['open'].append('mod214_e_wrap')
        elif case == 'auto':
            # An auto-wrapped run of n characters with no break.
            extra_str.append(('E_AUTO', 'A' * n + ' tail words after the run'))
            menus['mod214_e_auto'] = menu('mod214_e_auto', '''
		MOD214_TEXT(e_auto, 20 40 600 300 0 0, "@MOD214_E_AUTO", autowrapped)
''')
            precache.append('mod214_e_auto')
            plan['open'].append('mod214_e_auto')
        elif case == 'include':
            # An include name of n characters whose first 63 do not name a file.
            name = 'ui_mp/mod214/' + 'i' * (n - len('ui_mp/mod214/') - len('.inc')) + '.inc'
            assert len(name) == n
            menus['mod214_e_include'] = menu('mod214_e_include', '''
		MOD214_TEXT(e_include, 40 40 560 30 0 0, "include case: this text is after the include", textstyle 0)
''', include_extra=f'#include "{name}"')
            if n < SIZES[case]:
                extra_files[name] = b'// an include that exists\n'
            precache.append('mod214_e_include')
            plan['open'].append('mod214_e_include')
            plan['cases'][case]['name'] = name
        elif case == 'paste':
            # Two quoted strings pasted into one token of n characters with its quotes.
            left = (n - 2) // 2
            right = n - 2 - left
            menus['mod214_e_paste'] = menu('mod214_e_paste', f'''
#define MOD214_PASTE(a, b) a##b
		itemDef
		{{
			name			"mod214_e_paste_text"
			type			ITEM_TYPE_TEXT
			visible			1
			rect			20 40 600 300 0 0
			forecolor		1 1 1 1
			text			MOD214_PASTE("{'P' * left}", "{'Q' * right}")
			textfont		UI_FONT_NORMAL
			textscale		0.3
			textaligny		14
			autowrapped
			decoration
		}}
''')
            precache.append('mod214_e_paste')
            plan['open'].append('mod214_e_paste')
        elif case == 'menuname':
            # A script menu whose file name is n characters; only its first 63 name a file.
            prefix, suffix = 'ui_mp/scriptmenus/', '.menu'
            stem = 'mod214_e_name_' + 'n' * (n - len(prefix) - len(suffix) - len('mod214_e_name_'))
            path = prefix + stem + suffix
            assert len(path) == n
            opened = path[:63]
            extra_files[opened] = menu('mod214_e_name', '''
		MOD214_TEXT(e_name, 40 40 560 30 0 0, "menu loaded from a cut file name", textstyle 0)
''').encode()
            precache.append(stem)
            plan['open'].append('mod214_e_name')
            plan['cases'][case].update(stem=stem, opened=opened)
        elif case == 'alias':
            # A sound alias file whose name is n characters; the file the engine
            # opens is the first 63 characters of its path.
            stem = 'mod214_' + 'a' * (n - len('mod214_') - len('.csv'))
            listed = stem + '.csv'
            assert len(listed) == n
            opened = ('soundaliases/' + listed)[:63]
            table = alias_rows([('mod214_e_dup', SOUND_GAME), ('mod214_e_dup', SOUND_GAME),
                                ('mod214_e_alias', SOUND_GAME)])
            extra_files['soundaliases/' + listed] = table
            extra_files[opened] = table
            plan['cases'][case].update(listed=listed, opened=opened)
        elif case == 'strline':
            # A language file line of n characters, then an ordinary reference.
            # The reader's line is everything before the newline, the file's CR included.
            body = 'S' * (n - len('LANG_ENGLISH        ""') - len('\r'))
            extra_str.append(('E_LONGLINE', body))
            extra_str.append(('E_AFTER', 'The reference after the long line'))
            # Shown in a menu: game messages are not drawn before the player picks a team.
            menus['mod214_e_strline'] = menu('mod214_e_strline', '''
		MOD214_TEXT(e_after, 40 40 560 30 0 0, "@MOD214_E_AFTER", textstyle 0)
''')
            precache.append('mod214_e_strline')
            plan['open'].append('mod214_e_strline')
            requests.append(('strline', 'p iprintln(&"MOD214_E_AFTER");'))
            plan['cases'][case]['request'] = 'strline'
        elif case == 'locmsg':
            # A translated message of n characters sent by the server.
            extra_str.append(('E_LOCMSG', 'M' * n))
            requests.append(('locmsg', 'p iprintln(&"MOD214_E_LOCMSG");'))
            plan['cases'][case]['request'] = 'locmsg'
    files['localizedstrings/mod214.str'] = str_file(refs + extra_str)
    files['soundaliases/mod214.csv'] = alias_rows(aliases)
    files['ui_mp/mod214/macros.inc'] = MACROS.encode()
    for name, text in menus.items():
        files[f'ui_mp/scriptmenus/{name}.menu'] = text.encode()
    files.update(extra_files)
    script = gametype_script(precache, requests)
    script = script.replace('\tprecacheString(&"MOD214_MOTD");',
                            '\tprecacheString(&"MOD214_MOTD");\n' + ''.join(
                                f'\tprecacheString(&"MOD214_{r}");\n' for r, _ in extra_str
                                if r in ('E_AFTER', 'E_LOCMSG')))
    files['maps/mp/gametypes/_mod214.gsc'] = script.encode()
    callbacks = read_stock(data, 'maps/mp/gametypes/_callbacksetup.gsc').decode('latin-1')
    anchor = re.search(r'CodeCallback_StartGameType\(\)\s*\{', callbacks)
    if not anchor:
        raise SystemExit('cannot find CodeCallback_StartGameType in the stock callbacks')
    callbacks = (callbacks[:anchor.end()] + '\n\tmaps\\mp\\gametypes\\_mod214::init();\n'
                 + callbacks[anchor.end():])
    files['maps/mp/gametypes/_callbacksetup.gsc'] = callbacks.encode('latin-1')
    folder.mkdir(parents=True, exist_ok=True)
    archive = folder / IWD
    # Fixed times and order, so the same variant gives the same archive bytes.
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for name in sorted(files):
            info = zipfile.ZipInfo(name, date_time=(2026, 11, 30, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, files[name])
    plan['iwd_sha256'] = hashlib.sha256(archive.read_bytes()).hexdigest()
    plan['files'] = {name: len(body) for name, body in sorted(files.items())}
    return plan


# ----------------------------------------------------------------------------------------
# Running


class Engine:
    def __init__(self, name, command, env, cwd, log):
        self.name = name
        self.log = log
        self.stream = log.open('w')
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=self.stream,
                                        stderr=subprocess.STDOUT, text=True, cwd=cwd, env=env,
                                        start_new_session=True)

    def text(self):
        return self.log.read_text(errors='replace')

    def game_log(self):
        try:
            return self.games.read_text(errors='replace')
        except (AttributeError, OSError):
            return ''

    def wait_game(self, pattern, limit, start=0):
        deadline = time.monotonic() + limit
        while time.monotonic() < deadline:
            if re.search(pattern, self.game_log()[start:]):
                return True
            if not self.alive():
                return False
            time.sleep(0.2)
        return False

    def alive(self):
        return self.process.poll() is None

    def send(self, line):
        if self.alive():
            try:
                self.process.stdin.write(line + '\n')
                self.process.stdin.flush()
            except (BrokenPipeError, OSError):
                pass

    def wait_for(self, pattern, limit, start=0):
        deadline = time.monotonic() + limit
        while time.monotonic() < deadline:
            text = self.text()
            if re.search(pattern, text[start:]):
                return True
            if not self.alive():
                return False
            time.sleep(0.2)
        return False

    def stop(self, quit_first=True):
        if self.alive() and quit_first:
            self.send('quit')
            try:
                self.process.wait(timeout=20)
            except subprocess.TimeoutExpired:
                pass
        if self.alive():
            os.killpg(self.process.pid, signal.SIGTERM)
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                os.killpg(self.process.pid, signal.SIGKILL)
                self.process.wait()
        self.stream.close()
        code = self.process.returncode
        return {'returncode': code, 'signal': signal.Signals(-code).name if code is not None and code < 0 else None}


def private_env(home, data, asan_log=None):
    home.mkdir(parents=True, exist_ok=True)
    (home / '.cod2').mkdir(mode=0o700, exist_ok=True)
    preferences = home / '.cod2/preferences'
    preferences.write_text(f'codkey={KEY}\n')
    preferences.chmod(0o600)
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COD2_', 'DYLD_'))}
    env.update(STANDINS)
    env.update(HOME=str(home), CFFIXED_USER_HOME=str(home), COD2_SETUP_NONINTERACTIVE='1',
               COD2_SETUP_GAME_DIR=str(data), COD2_SETUP_CD_KEY=KEY)
    # An ASan build reports to a file per process and stops at the first fault.
    env['ASAN_OPTIONS'] = 'abort_on_error=1:detect_leaks=0:halt_on_error=1' + (
        f':log_path={asan_log}' if asan_log else '')
    return env


def free_port(start):
    for port in range(start, start + 200):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            try:
                s.bind(('127.0.0.1', port))
                return port
            except OSError:
                continue
    raise SystemExit('no free UDP port')


def quoted(path):
    text = str(path)
    if any(c in text for c in '"+;\r\n'):
        raise SystemExit(f'{path}: the engine cannot read a path with a quote, plus sign or semicolon')
    return f'"{text}"'


def run(args):
    out = args.output.resolve()
    if out.exists():
        raise SystemExit(f'{out} exists; use a new folder for each run')
    for binary in (args.server, args.client):
        if not binary.is_file() or not os.access(binary, os.X_OK):
            raise SystemExit(f'missing game executable: {binary}')
    data = args.data.expanduser().resolve()
    require_archives(data / 'main')
    out.mkdir(parents=True)
    cases = args.cases.split(',') if args.cases else CASES
    for case in cases:
        if case not in CASES:
            raise SystemExit(f'unknown case {case}')
    server_home = out / 'server-home'
    plan = build_mod(data, args.variant, cases, server_home / MOD)
    (out / 'plan.json').write_text(json.dumps(plan, indent=2) + '\n')
    port = free_port(args.port)
    client_port = free_port(port + 7)
    server_cmd = [str(args.server.resolve()), '+set', 'fs_basepath', quoted(data),
                  '+set', 'fs_homepath', quoted(server_home), '+set', 'fs_game', MOD,
                  '+set', 'dedicated', '1', '+set', 'net_ip', '127.0.0.1', '+set', 'net_port', str(port),
                  '+set', 'net_lanauthorize', '0', '+set', 'sv_punkbuster', '0', '+set', 'sv_pure', '1',
                  '+set', 'sv_allowDownload', '1', '+set', 'sv_maxclients', '4', '+set', 'developer', '0',
                  '+set', 'logfile', '2', '+set', 'g_logSync', '1', '+set', 'g_gametype', 'dm', '+map', 'mp_toujane']
    client_home = out / 'client-home'
    profile = client_home / 'main/players/mod214'
    profile.mkdir(parents=True)
    (client_home / 'main/players/active.txt').write_text('mod214')
    (profile / 'config_mp.cfg').write_text(
        'seta r_mode "640x480"\nseta r_fullscreen "0"\nseta snd_volume "0"\nseta cl_allowDownload "1"\n'
        'seta name "mod214client"\nseta com_introPlayed "1"\n')
    client_cmd = [str(args.client.resolve()), '+set', 'fs_basepath', quoted(data),
                  '+set', 'fs_homepath', quoted(client_home), '+set', 'r_mode', '640x480',
                  '+set', 'r_fullscreen', '0', '+set', 'com_introPlayed', '1', '+set', 'snd_volume', '0',
                  '+set', 'cl_allowDownload', '1', '+set', 'cl_wwwDownload', '0', '+set', 'developer', '0',
                  '+set', 'logfile', '2', '+set', 'name', 'mod214client', '+set', 'net_port', str(client_port),
                  '+set', 'cl_punkbuster', '0', '+set', 'loc_warnings', '1']
    record = {'variant': args.variant, 'cases': cases, 'label': args.label,
              'server_binary': str(args.server.resolve()), 'client_binary': str(args.client.resolve()),
              'server_sha256': hashlib.sha256(args.server.read_bytes()).hexdigest(),
              'client_sha256': hashlib.sha256(args.client.read_bytes()).hexdigest(),
              'port': port, 'client_port': client_port, 'steps': [], 'pictures': {}}
    (out / 'command.json').write_text(json.dumps({'server': server_cmd, 'client': client_cmd}, indent=2) + '\n')
    server = Engine('server', server_cmd, private_env(out / 'server-user', data, out / 'asan-server'),
                    out, out / 'server-console.log')
    server.games = server_home / MOD / 'games_mp.log'
    client = None

    def step(name, ok, detail=''):
        record['steps'].append({'step': name, 'ok': bool(ok), 'detail': detail})
        print(f'  {"ok " if ok else "NO "} {name} {detail}', flush=True)
        return ok

    try:
        if not step('server ready', server.wait_game(r'MOD214_READY', 90)):
            return finish(out, record, server, client)
        if args.server_only:
            # Without a window: the server loads the mod and answers each request with no players.
            for request in ['cvars', 'greet'] + [c['request'] for c in plan['cases'].values() if 'request' in c]:
                mark_server = len(server.game_log())
                server.send(f'set mod214_request {request}')
                step(f'server request {request}', server.wait_game(rf'MOD214_DONE {request} 0', 20, mark_server))
            return finish(out, record, server, client)
        client = Engine('client', client_cmd, private_env(out / 'client-user', data, out / 'asan-client'),
                        out, out / 'client-console.log')
        if not step('client menu', client.wait_for(r'--- Common Initialization Complete ---', 180)):
            return finish(out, record, server, client)
        mark = len(client.text())
        client.send(f'connect 127.0.0.1:{port}')
        step('client connect sent', True, f'127.0.0.1:{port}')
        if not step('client active', client.wait_for(r'CL_InitCGame:', 240, mark)):
            return finish(out, record, server, client)
        time.sleep(3)
        mark_server = len(server.game_log())
        server.send('set mod214_request cvars')
        step('server set the menu dvars', server.wait_game(r'MOD214_DONE cvars 1', 20, mark_server))
        time.sleep(1)
        for name in plan['open']:
            mark = len(client.text())
            client.send(f'openmenu {name}')
            time.sleep(2.5)
            if not client.alive():
                step(f'open {name}', False, 'client exited')
                break
            client.send(f'screenshot {name}')
            shot = wait_file(client_home, f'screenshots/{name}.tga', client, 20)
            step(f'open {name}', shot is not None, '')
            if shot:
                record['pictures'][name] = picture_digest(shot, out / 'pictures' / f'{name}.tga')
            client.send(f'closemenu {name}')
            for other in ('mod214_gt_dm', 'mod214_gt_%d'):
                client.send(f'closemenu {other}')
            time.sleep(0.5)
        if not client.alive():
            return finish(out, record, server, client)
        # Close the stock game-type briefing the server opened, so game messages show.
        for stock in ('serverinfo_dm', 'team_britishgerman', 'team_americangerman', 'team_russiangerman'):
            client.send(f'closemenu {stock}')
        time.sleep(1)
        for request in ['greet', 'sound'] + [c['request'] for c in plan['cases'].values() if 'request' in c]:
            mark_server = len(server.game_log())
            server.send(f'set mod214_request {request}')
            step(f'server request {request}', server.wait_game(rf'MOD214_DONE {request} 1', 20, mark_server))
            time.sleep(1.5)
            if not client.alive():
                step(f'client after {request}', False, 'client exited')
                return finish(out, record, server, client)
        mark = len(client.text())
        client.send('snd_list')
        step('client sound list', client.wait_for(r'total usage', 20, mark))
        mark = len(client.text())
        client.send('fs_referencedList')
        step('client file list', client.wait_for(r'Referenced IWD Names', 20, mark))
        # Game messages go to the console window, not to standard output: dump it.
        client.send('condump mod214_condump.txt')
        dump = wait_file(client_home, 'mod214_condump.txt', client, 20)
        step('client console dump', dump is not None)
        if dump:
            shutil.copyfile(dump, out / 'client-condump.txt')
        mark = len(client.text())
        client.send('disconnect')
        step('client disconnect', client.wait_for(r'.', 5, mark) or True)
        time.sleep(2)
    except Exception as error:  # still stop both engines and keep what was recorded
        record['error'] = repr(error)
    return finish(out, record, server, client)


def wait_file(home, relative, engine, limit):
    deadline = time.monotonic() + limit
    while time.monotonic() < deadline:
        found = sorted(home.glob(f'*/{relative}'))
        if found and found[0].stat().st_size > 18:
            size = found[0].stat().st_size
            time.sleep(0.5)
            if found[0].stat().st_size == size:
                return found[0]
        if engine and not engine.alive():
            return None
        time.sleep(0.2)
    return None


def picture_digest(path, keep):
    keep.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(path, keep)
    raw = path.read_bytes()
    idlen = raw[0]
    width, height = struct.unpack('<HH', raw[12:16])
    pixels = raw[18 + idlen:]
    return {'width': width, 'height': height, 'pixels_sha256': hashlib.sha256(pixels).hexdigest(),
            'file': str(keep.relative_to(keep.parents[1]))}


def finish(out, record, server, client):
    if client:
        record['client_end'] = client.stop()
    record['server_end'] = server.stop()
    server_iwd = out / 'server-home' / MOD / IWD
    client_iwd = out / 'client-home' / MOD / IWD
    record['server_iwd_sha256'] = hashlib.sha256(server_iwd.read_bytes()).hexdigest() if server_iwd.exists() else None
    record['client_iwd_sha256'] = hashlib.sha256(client_iwd.read_bytes()).hexdigest() if client_iwd.exists() else None
    record['asan'] = {p.name: p.read_text(errors='replace') for p in sorted(out.glob('asan-*'))}
    record['crash_reports'] = sorted(str(p.relative_to(out)) for p in crash_files(out))
    record['faults'] = faults(record['asan'], out)
    for side in ('server', 'client'):
        log = out / f'{side}-console.log'
        if log.exists():
            (out / f'{side}-console.normal.txt').write_text(normalise(log.read_text(errors='replace'), out))
    if client and (out / 'client-console.log').exists():
        dump = out / 'client-condump.txt'
        record['observed'] = observe(out, (out / 'client-console.log').read_text(errors='replace')
                                     + (dump.read_text(errors='replace') if dump.exists() else ''),
                                     json.loads((out / 'plan.json').read_text()))
    (out / 'result.json').write_text(json.dumps(record, indent=2) + '\n')
    print(f'  client end {record.get("client_end")}, server end {record["server_end"]}', flush=True)
    return record


# Where a sanitizer or crash report points, by the bounded function on its stack.
FAULT_FUNCTIONS = [('CStringEdPackage_ReadLine', 'strline'), ('SE_Load', 'strline'),
                   ('Item_Text_Wrapped_Paint', 'wrap'), ('Item_Text_AutoWrapped_Paint', 'auto'),
                   ('PC_Directive_include', 'include'), ('PC_MergeTokenPaste', 'paste'), ('PC_ExpandDefine', 'paste'),
                   ('LoadScriptFile', 'menuname'), ('PS_CreatePunctuationTable', 'menuname'),
                   ('Com_LoadSoundAliasFile', 'alias'), ('Com_SoundAliasInitBuildDefaults', 'alias'),
                   ('SEH_LocalizeTextMessage', 'locmsg'), ('Script_OpenForGameType', 'gametype'),
                   ('Script_CloseForGameType', 'gametype')]


def crash_files(out):
    # The engine's own report lands in the working folder; the CoD2x edition's in its home.
    return sorted(out.glob('cod2_crash_*.txt')) + sorted(out.glob('*-home/cod2x_crash*.log'))


def faults(asan, out):
    found = []
    reports = list(asan.items()) + [(p.name, p.read_text(errors='replace')) for p in crash_files(out)]
    for name, text in reports:
        summary = re.search(r'(ERROR: AddressSanitizer: [^\n]*|runtime error: [^\n]*|SUMMARY: [^\n]*)', text)
        case = None
        for frame in re.findall(r'#\d+\s+0x[0-9a-f]+\s+(?:in\s+)?(\w+)|^\s*\d+\s+0x[0-9a-f]+\s+\S+ \((\w+)', text, re.M):
            frame = frame[0] or frame[1]
            case = next((c for f, c in FAULT_FUNCTIONS if f == frame), None)
            if case:
                break
        found.append({'report': name, 'summary': summary.group(1) if summary else text.strip().splitlines()[0][:200] if text.strip() else '',
                      'case': case})
    return found


NORMAL = [
    (re.compile(r'0x[0-9a-fA-F]+'), '0xADDR'),
    (re.compile(r'127\.0\.0\.1:\d+'), '127.0.0.1:PORT'),
    (re.compile(r'\b\d+(\.\d+)? ?(msec|ms|seconds|sec)\b'), 'N ms'),
    (re.compile(r'(challenge|serverid|sv_serverid|checksum|checksumFeed|qport|ping)(["=: ]+)-?\d+', re.I), r'\1\2N'),
    (re.compile(r'\b\d{1,2}:\d{2}(:\d{2})?\b'), 'HH:MM'),
    (re.compile(r'connecting with \d+ challenge ping'), 'connecting with N challenge ping'),
    (re.compile(r'Using sum: -?\d+'), 'Using sum: N'),
    (re.compile(r'smoke grenades at time \d+'), 'smoke grenades at time N'),
    (re.compile(r'\b\d+(\.\d+)? ?(KB|MB|kb/s|KB/s)\b'), 'N KB'),
]


def normalise(text, out):
    text = text.replace(str(out), '<RUN>')
    for build in sorted({str(Path(p).parent) for p in re.findall(r'/[^\s"\']+/cod2_macos(?:_ded)?', text)}, key=len, reverse=True):
        text = text.replace(build, '<BUILD>')
    # export-begin: app
    graphics_api = r'Metal|GL_|OpenGL'
    # export-else
    #| graphics_api = r'GL_|OpenGL'
    # export-end
    lines = []
    for line in text.splitlines():
        if re.search(r'frame time|fps|Hunk_|hunk usage|took \d|Time to|realtime|milliseconds|bytes in|'
                     + graphics_api +
                     r'|renderer|GPU|display|window|monitor|pixel format|driver|Auto-Updater', line, re.I):
            continue
        for pattern, replacement in NORMAL:
            line = pattern.sub(replacement, line)
        lines.append(line)
    return '\n'.join(lines) + '\n'


def observe(out, text, plan):
    seen = {}
    lists = text.split('currently loaded in-game sounds:')
    seen['menu_sound_loaded'] = SOUND_MENU in text.split('________________________________________')[-1] or SOUND_MENU in text
    seen['game_sound_loaded'] = SOUND_GAME in lists[-1] if len(lists) > 1 else False
    # With loc_warnings a reference the client cannot translate is reported; none of the
    # mod's may be. (Game messages are not drawn before a team is picked, so the greeting
    # is checked by the translator's silence, not on screen.)
    seen['greeting'] = not re.search(r'Could not translate[^\n]*GREETING', text)
    seen['menus_loaded'] = sorted(set(re.findall(r"Loading '(ui_mp/scriptmenus/[^']*mod214[^']*)'", text)))
    seen['not_found'] = sorted(set(re.findall(r'file (\S*mod214\S*) not found', text)))
    seen['duplicate_alias'] = re.findall(r"sound alias file (\S+): duplicate alias '(mod214[^']*)'", text)
    seen['menu_errors'] = sorted(set(re.findall(r'(?:Error|Warning|Menu load error): file (?:ui_mp/scriptmenus/)?(?:\S*mod214\S*)[^\n]*|Menu load error: \S*mod214[^\n]*', text)))
    seen['translation_warnings'] = sorted(set(re.findall(r'Could not translate[^\n]*MOD214[^\n]*', text)))
    seen['too_long'] = len(re.findall(r'too long when translated', text))
    seen['after_long_line'] = not re.search(r'Could not translate[^\n]*E_AFTER', text)
    seen['download'] = bool(re.search(r'mod214\.iwd', text))
    return seen


# ----------------------------------------------------------------------------------------
# Comparing and checking


def compare(args):
    a, b = (json.loads((p / 'result.json').read_text()) for p in (args.first, args.second))
    differences = []
    for side in ('server', 'client'):
        ta = normalise((args.first / f'{side}-console.log').read_text(errors='replace'), args.first.resolve()).splitlines()
        tb = normalise((args.second / f'{side}-console.log').read_text(errors='replace'), args.second.resolve()).splitlines()
        if ta != tb:
            import difflib
            diff = list(difflib.unified_diff(ta, tb, f'{args.first.name}/{side}', f'{args.second.name}/{side}', lineterm='', n=1))
            differences.append({'what': f'{side} console', 'diff': diff[:400], 'lines': len(diff)})
    for key in ('server_iwd_sha256', 'client_iwd_sha256'):
        if a.get(key) != b.get(key):
            differences.append({'what': key, 'first': a.get(key), 'second': b.get(key)})
    for name in sorted(set(a['pictures']) | set(b['pictures'])):
        pa, pb = a['pictures'].get(name), b['pictures'].get(name)
        if not pa or not pb or pa['pixels_sha256'] != pb['pixels_sha256']:
            differences.append({'what': f'picture {name}', 'first': pa, 'second': pb,
                                'pixels_differing': pixel_difference(args.first, args.second, name)})
    for key in ('observed', 'client_end', 'server_end'):
        if a.get(key) != b.get(key):
            differences.append({'what': key, 'first': a.get(key), 'second': b.get(key)})
    steps_a = [(s['step'], s['ok']) for s in a['steps']]
    steps_b = [(s['step'], s['ok']) for s in b['steps']]
    if steps_a != steps_b:
        differences.append({'what': 'steps', 'first': steps_a, 'second': steps_b})
    print(json.dumps(differences, indent=2))
    return 1 if differences else 0


def pixel_difference(first, second, name):
    try:
        ra = (first / 'pictures' / f'{name}.tga').read_bytes()
        rb = (second / 'pictures' / f'{name}.tga').read_bytes()
    except OSError:
        return None
    pa, pb = ra[18 + ra[0]:], rb[18 + rb[0]:]
    if len(pa) != len(pb):
        return 'sizes differ'
    width = struct.unpack('<H', ra[12:14])[0]
    bpp = ra[16] // 8
    count = 0
    box = None
    for i in range(0, len(pa), bpp):
        if pa[i:i + bpp] != pb[i:i + bpp]:
            count += 1
            x, y = (i // bpp) % width, (i // bpp) // width
            box = [min(box[0], x), min(box[1], y), max(box[2], x), max(box[3], y)] if box else [x, y, x, y]
    return {'pixels': count, 'box_x0_y0_x1_y1_bottom_up': box}


def red_pixels(path):
    try:
        raw = path.read_bytes()
    except OSError:
        return 0
    pixels = raw[18 + raw[0]:]
    step = raw[16] // 8
    return sum(1 for i in range(0, len(pixels) - 2, step) if pixels[i + 2] > pixels[i + 1] + 40)


def check(args):
    result = json.loads((args.run / 'result.json').read_text())
    plan = json.loads((args.run / 'plan.json').read_text())
    seen = result.get('observed') or {}
    failures = []

    def expect(ok, text):
        if not ok:
            failures.append(text)

    expect(result.get('client_end', {}).get('returncode') == 0, f'client ended {result.get("client_end")}')
    expect(result.get('server_end', {}).get('returncode') == 0, f'server ended {result.get("server_end")}')
    expect(not any('AddressSanitizer' in t or 'runtime error' in t for t in result['asan'].values()),
           'a sanitizer reported a fault')
    expect(all(s['ok'] for s in result['steps']), 'a step did not complete: ' +
           ', '.join(s['step'] for s in result['steps'] if not s['ok']))
    expect(result.get('client_iwd_sha256') == result.get('server_iwd_sha256') == plan['iwd_sha256'],
           'the downloaded mod differs from the server copy')
    expect(seen.get('greeting'), 'the localized greeting with its server argument was not translated')
    expected_errors = [e for e in seen.get('menu_errors', []) if not re.search(r'mod214_e_include\.menu, line \d+: file ui_mp/mod214/i+(\.i?n?c?)? not found', e)]
    expect(not expected_errors, f'menu errors: {expected_errors}')
    expect(not seen.get('translation_warnings'), f'untranslated mod references: {seen.get("translation_warnings")}')
    expect(seen.get('game_sound_loaded'), 'the mod sound alias did not load its sound')
    expect('mod214_main' in result['pictures'], 'no picture of the custom menu')
    for case, info in plan['cases'].items():
        n = info.get('length')
        if case == 'alias':
            names = [name for name, alias in seen.get('duplicate_alias', []) if alias == 'mod214_e_dup']
            expect(names, 'alias: no duplicate-alias message for the long alias file')
            expect(all(len(name) == min(n, 63) for name in names),
                   f'alias: the file name in the message is {[len(x) for x in names]} characters, '
                   f'expected {min(n, 63)} (field of 64)')
        elif case == 'include':
            if n >= 64:
                expect(seen.get('not_found') == [info['name'][:63]],
                       f'include: expected the cut name refused as not found, saw {seen.get("not_found")}')
        elif case == 'strline':
            expect(seen.get('after_long_line') and 'mod214_e_strline' in result['pictures'],
                   'strline: the reference after the long line was not read')
        elif case == 'locmsg':
            # The copy is cut to the 1,023 characters its buffer holds, but the length check
            # sees the whole translation, as the original's did: 1,024 or more is reported.
            expect((seen.get('too_long', 0) > 0) == (n >= 1024),
                   f'locmsg: a translation of {n} characters gave {seen.get("too_long", 0)} "too long when translated" lines')
        elif case == 'gametype':
            # The menu named literally "mod214_gt_%d" is a red band; it opens only when
            # the directive is not used as a format.
            expect(red_pixels(args.run / 'pictures' / 'mod214_e_gametype.tga') > 10000,
                   'gametype: the menu named with a directive was not opened by its literal name')
        elif case in ('wrap', 'auto', 'paste', 'menuname'):
            name = {'menuname': 'mod214_e_name', 'gametype': 'mod214_e_gametype'}.get(case, f'mod214_e_{case}')
            expect(name in result['pictures'], f'{case}: no picture of its menu')
    print('\n'.join(failures) if failures else f'{args.run.name}: every check passed')
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)
    r = sub.add_parser('run')
    r.add_argument('--client', type=Path, required=True, help='cod2_macos of the build under test')
    r.add_argument('--server', type=Path, required=True, help='cod2_macos_ded of the same build')
    r.add_argument('--data', type=Path, default=Path('~/Games/CoD2'), help='licensed game folder (read only)')
    r.add_argument('--output', type=Path, required=True, help='a new folder for this run')
    r.add_argument('--variant', choices=VARIANTS, default='ordinary')
    r.add_argument('--cases', help='comma-separated subset of the edge cases: ' + ','.join(CASES))
    r.add_argument('--label', default='')
    r.add_argument('--port', type=int, default=28214)
    r.add_argument('--server-only', action='store_true', help='start only the server (no window)')
    c = sub.add_parser('compare')
    c.add_argument('first', type=Path)
    c.add_argument('second', type=Path)
    k = sub.add_parser('check')
    k.add_argument('run', type=Path)
    args = parser.parse_args()
    if args.command == 'run':
        run(args)
        return 0
    return compare(args) if args.command == 'compare' else check(args)


if __name__ == '__main__':
    sys.exit(main())
