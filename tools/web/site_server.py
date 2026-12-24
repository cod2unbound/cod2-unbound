"""Put the game site on a server that already serves other sites, and take it off again.

On the machine that prepares a version:

    python3 tools/web/site_server.py prepare values.json SITE RUNTIME OUT

SITE is the finished site of pair_site.py, RUNTIME a folder with the relay's
Python packages for the server. OUT then holds everything, checksums included.
Copy it to the server and run there, as root, from inside that folder:

    python3 site_server.py install   --dry-run says each step and does nothing
    python3 site_server.py check     is everything as it should be?
    python3 site_server.py back      return to the version before
    python3 site_server.py off       take the site off the web in one step

`remove` is `off` and deletes every file of the site.

A step that fails undoes the ones before it. The web server's settings are
saved first and tested before they are loaded. They are not loaded when any
other site would change. A game in progress stays on the version it started
with, so an update interrupts nobody.
"""
import argparse
import hashlib
import http.client
import ipaddress
import json
import os
from pathlib import Path
import re
import shutil
import socket
import ssl
import subprocess
import sys
import time

RELAY_FILES = ('game_relay.py', 'server_directory.py', 'game_messages.py', 'release_files.py', 'relay_counts.py')
# Files whose content never changes under the same name. Everything else is
# asked for again at each visit and costs nothing when it is unchanged.
KEPT = '*.ttf *.webp'
NAME = 'cod2-web'
LOG = 'cod2_web'
# The kinds of messages that the site's log settings take out of Caddy's own log.
QUIET = ('http.handlers.reverse_proxy', f'http.log.error.{LOG}', f'http.log.access.{LOG}')
DEFAULTS = {
    # The folders and names of a usual Caddy on Ubuntu.
    'folder': '/srv/cod2-web', 'state': '/var/lib/cod2-web', 'caddyfile': '/etc/caddy/Caddyfile',
    'caddy_sites': '/etc/caddy/sites-enabled', 'caddy_service': 'caddy', 'caddy_group': 'caddy',
    'python': '/usr/bin/python3', 'resolver': '127.0.0.53',
    'masters': ['cod2master.activision.com:20710', 'master.cod2x.me:20710'],
    # Which hosted matches the game's own list hears about, such as stock=HOST:PORT. None at first.
    'announce': [],
    'match_ports': '28960-28971', 'connections': 200, 'busy_at': 70, 'memory_mib': 512,
    # zPAM for players who join, and zPAM and CoD2x's menus and icons for the site's own pages.
    'zpam': True, 'release_files': True,
}
# These depend on the server and on its owner, so nobody else chooses them.
REQUIRED = ('host', 'address', 'quiet_proxy_errors')


def values_from(path):
    given = json.loads(Path(path).read_text('utf-8'))
    unknown = set(given) - set(DEFAULTS) - set(REQUIRED)
    if unknown:
        raise ValueError(f'Unknown values: {", ".join(sorted(unknown))}')
    values = {**DEFAULTS, **given}
    if 'quiet_proxy_errors' not in values:
        raise ValueError('quiet_proxy_errors: the owner of the server decides whether the web server\'s messages about '
                         'interrupted requests leave out the visitor, for every site on it (true), or stay as they are (false)')
    if not re.fullmatch(r'[a-z0-9-]+(\.[a-z0-9-]+)+', values.get('host', '')):
        raise ValueError('host: the name of the site, such as play.example.org')
    ip = ipaddress.IPv4Address(values.get('address', ''))
    if not ip.is_global or ip.is_multicast:
        raise ValueError('address: the public IPv4 address of the server')
    for key in ('folder', 'state', 'caddyfile', 'caddy_sites', 'python'):
        if not re.fullmatch(r'(/[A-Za-z0-9._-]+)+', values[key]):
            raise ValueError(f'{key}: a full path without spaces')
    for key in ('caddy_service', 'caddy_group'):
        if not re.fullmatch(r'[a-z_][a-z0-9_-]*', values[key]):
            raise ValueError(f'{key}: a plain name')
    for text in values['masters']:
        if not re.fullmatch(r'[a-z0-9.-]+:[0-9]{1,5}', text):
            raise ValueError('masters: HOST:PORT')
    for text in values['announce']:
        if not re.fullmatch(r'(stock|cod2x)=[a-z0-9.-]+:[0-9]{1,5}', text):
            raise ValueError('announce: stock=HOST:PORT')
    first, last = match_ports(values)
    if not 1024 <= first <= last <= 65535 or last - first > 255:
        raise ValueError('match_ports: FIRST-LAST, at most 256 ports from 1024')
    for key, low, high in (('connections', 8, 5000), ('busy_at', 20, 100), ('memory_mib', 128, 65536)):
        if type(values[key]) is not int or not low <= values[key] <= high:
            raise ValueError(f'{key}: a number from {low} to {high}')
    for key in ('zpam', 'release_files', 'quiet_proxy_errors'):
        if type(values[key]) is not bool:
            raise ValueError(f'{key}: true or false')
    ipaddress.ip_address(values['resolver'])
    return values


def match_ports(values):
    found = re.fullmatch(r'([0-9]{4,5})-([0-9]{4,5})', values['match_ports'])
    if not found:
        raise ValueError('match_ports: FIRST-LAST')
    return int(found[1]), int(found[2])


def service_name(revision):
    return f'{NAME}-{revision[:12]}'


def release_folder(values, revision):
    return f'{values["folder"]}/releases/{revision}'


def socket_path(revision):
    return f'/run/{service_name(revision)}/proxy/browser.sock'


# --- The settings, all made here from the values ----------------------------------------------------------------------


def relay_command(values, revision):
    """One process, because the key check, the matches and the players' limits are only in its memory."""
    command = [values['python'], '-Bs', 'relay/game_relay.py',
               '--origin', f'https://{values["host"]}', '--proxy-socket', socket_path(revision)]
    for master in values['masters']:
        command += ['--master', master]
    command += ['--warm-directory', '--any-server', '--server-downloads', '--forward-authorization',
                '--browser-matches', values['address'], '--match-ports', values['match_ports']]
    for master in values['announce']:
        command += ['--announce', master]
    if values['release_files']:
        command += ['--release-files']
    return command + ['--connections', str(values['connections']), '--busy-at', str(values['busy_at'])]


def unit(values, revision):
    name, folder = service_name(revision), release_folder(values, revision)
    proxy = str(Path(socket_path(revision)).parent)
    return f'''# Made by site_server.py. Change the values and prepare a new version instead.
[Unit]
Description=Multiplayer relay of the game site, version {revision[:12]}
After=network-online.target
Wants=network-online.target

[Service]
Type=exec
# An account of its own that exists only while this runs and owns no file.
DynamicUser=yes
User={name}
RuntimeDirectory={name}
RuntimeDirectoryMode=0711
ExecStartPre=+/usr/bin/install -d -m 2710 -o {name} -g {values['caddy_group']} {proxy}
WorkingDirectory={folder}
Environment=PYTHONPATH={folder}/runtime
ExecStart={' '.join(relay_command(values, revision))}
Restart=on-failure
RestartSec=5
TimeoutStopSec=30

# It says one line about an unexpected error: the kind and the place in its code, never a message or a value.
# What a library or Python would say can hold both, so that is thrown away. No memory of it reaches the disk.
StandardOutput=journal
StandardError=null
SyslogIdentifier={NAME}
LimitCORE=0
MemorySwapMax=0

# Two files for each player. Other sites on this server come first.
LimitNOFILE=16384
MemoryHigh={values['memory_mib'] * 3 // 4}M
MemoryMax={values['memory_mib']}M
TasksMax=64
CPUWeight=50

# It can write nowhere but to its own socket, and reach the internet but no private network.
UMask=0077
ProtectSystem=strict
ProtectHome=yes
PrivateTmp=yes
PrivateDevices=yes
ProtectProc=invisible
ProtectClock=yes
ProtectHostname=yes
ProtectKernelLogs=yes
ProtectKernelTunables=yes
ProtectKernelModules=yes
ProtectControlGroups=yes
NoNewPrivileges=yes
CapabilityBoundingSet=
RestrictNamespaces=yes
RestrictRealtime=yes
RestrictSUIDSGID=yes
LockPersonality=yes
MemoryDenyWriteExecute=yes
SystemCallArchitectures=native
SystemCallFilter=@system-service
RestrictAddressFamilies=AF_UNIX AF_INET AF_INET6 AF_NETLINK
IPAddressAllow={values['resolver']}
IPAddressDeny=127.0.0.0/8 10.0.0.0/8 100.64.0.0/10 169.254.0.0/16 172.16.0.0/12 192.168.0.0/16 ::1/128 fc00::/7 fe80::/10

[Install]
WantedBy=multi-user.target
'''


ZPAM = '''
	# The league mod's own files, from one fixed address. The names are checked and nothing else passes.
	@zpam {
		method GET HEAD
		path_regexp pack ^/zpam/main/((?i:zpam(_maps_v)?[0-9]+[.]iwd))$
		expression `{http.request.uri.query} == ""`
	}
	handle @zpam {
		rewrite * /zpam/main/{re.pack.1}
		reverse_proxy https://cod2x.me {
			header_up -*
			header_up Host cod2x.me
			header_up User-Agent CoD2x
			header_up Accept-Encoding identity
			header_up Range {http.request.header.Range}
			header_up If-Range {http.request.header.If-Range}
			header_down -Set-Cookie
			header_down -Location
			header_down Content-Type application/octet-stream
			header_down Content-Disposition attachment
		}
	}
'''


def caddy_site(values, revision, policies):
    """The site for Caddy. `policies` are the lines that site_policy.py makes from the finished pages."""
    pages = '\n'.join('\t\t' + line for line in policies.split('\n'))
    return f'''# Made by site_server.py. Change the values and prepare a new version instead.
{values['host']} {{
	# No visit is recorded.{f' The name also lets the settings in {NAME}-log.caddy leave the player out of errors.' if values['quiet_proxy_errors'] else ''}
	log {LOG} {{
		output discard
	}}
	header {{
		Cross-Origin-Opener-Policy same-origin
		Cross-Origin-Embedder-Policy require-corp
		Cross-Origin-Resource-Policy same-origin
		X-Content-Type-Options nosniff
		Referrer-Policy no-referrer
		-Server
	}}
{ZPAM if values['zpam'] else ''}
	# Joining, hosting, the server list, the key check, files of a joined server, and zPAM's and CoD2x's releases.
	# All of it passes through at once: nothing is held back or kept.
	@relay path /ping /servers /route /authorize /match /archive{' /release/*' if values['release_files'] else ''}
	handle @relay {{
		reverse_proxy unix/{socket_path(revision)} {{
			# A new version leaves running games on the one before.
			stream_close_delay 24h
			# Replaced, never added to, so nobody can claim another address.
			header_up X-Real-IP {{remote_host}}
			header_up -X-Forwarded-For
			header_up -Cookie
			header_up -Authorization
		}}
	}}

	handle {{
		root * {release_folder(values, revision)}/site
		@kept path {KEPT}
		header @kept Cache-Control "public, max-age=2592000"
		@asked not path {KEPT}
		header @asked Cache-Control "no-cache"
{pages}
		encode zstd gzip
		file_server
	}}
}}
'''


def caddy_log():
    """Caddy writes the address, the page and the file a visitor asked for next to an error. Leave them out.

    An interrupted download is such an error, and its address names the server
    somebody joined. Caddy tells these messages apart by kind and not by site, so
    other sites' messages of this one kind lose the visitor as well.
    """
    return f'''# Made by site_server.py. Read inside the first block of the main settings.
log default {{
	exclude {' '.join(QUIET)}
}}
log {NAME}-proxy {{
	output stderr
	include http.handlers.reverse_proxy http.log.error.{LOG}
	format filter {{
		request>remote_ip delete
		request>remote_port delete
		request>client_ip delete
		request>uri delete
		request>headers delete
		wrap json
	}}
}}
'''


def with_log(text, line):
    """The main settings with one line at the start of their first block, or None if a person has to look."""
    if line in text.split('\n'):
        return text
    if re.search(r'^\s*log\b[^\n]*\{', global_block(text) or '', re.M):
        return None
    start = re.search(r'\A(?:[ \t]*(?:#[^\n]*)?\n)*[ \t]*\{[ \t]*\n', text)
    if start:
        return text[:start.end()] + line + '\n' + text[start.end():]
    return '{\n' + line + '\n}\n\n' + text


def global_block(text):
    start = re.search(r'\A(?:[ \t]*(?:#[^\n]*)?\n)*[ \t]*\{[ \t]*\n', text)
    if not start:
        return None
    depth, lines = 1, []
    for each in text[start.end():].split('\n'):
        code = re.sub(r'(^|\s)#.*', '', each).rstrip()
        depth -= code.strip() == '}'
        if not depth:
            break
        depth += code.endswith('{')
        lines.append(each)
    return '\n'.join(lines)


def without_log(text, line):
    return text.replace('{\n' + line + '\n}\n\n', '', 1).replace(line + '\n', '', 1)


def reads_folder(text, values):
    """Whether the main settings read every file of the folder with the sites."""
    at = Path(values['caddyfile']).parent
    return any(os.path.normpath(at / name) == values['caddy_sites']
               for name in re.findall(r'^\s*import\s+(\S+)/\*\s*(?:#.*)?$', text, re.M))


def without_end(text, added):
    """Take out what this script put at the end, also when the owner has written more below it."""
    if added and text.endswith(added):
        return text[:-len(added)]
    return text.replace(added.lstrip('\n'), '', 1) if added else text


# --- Prepare a version ------------------------------------------------------------------------------------------------


# How long the relay remembers what. A test compares these times with the relay's own.
MEMORY = """Kept in memory while it runs, by network address, never written down, and gone at a restart
  the ID worked out from a player's CD key   for up to 12 hours after they last play. The key itself is never kept
  the servers' files a player asked for      up to 31 minutes after they first asked
  how much they downloaded                   up to 70 minutes after the last download began
  the servers they looked up                 up to 2 minutes
  the last packets of the server they play on, that they play, and how much they send   while they are connected
  the last goodbye their game left for that server, with their latest moves and any command or chat line
                                             the server hasn't confirmed yet   while they are connected
  who writes to a match hosted here          up to 2 minutes after the last packet, players up to 6, or until it ends
  the address itself                         as long as the longest of these, otherwise up to 2 minutes
"""


def runs(values, revision):
    """What the server runs, in words, for whoever gives the go-ahead."""
    first, last = match_ports(values)
    settings = f"  {values['caddy_sites']}/{values['host']}"
    if values['quiet_proxy_errors']:
        settings += f""", {Path(values['caddyfile']).parent}/{NAME}-log.caddy   the site's settings
  one line in {values['caddyfile']}   reads the second of these"""
        recorded = """Recorded about players: nothing. No visits, addresses, keys, names or servers.
For that, the web server's messages about interrupted requests leave out the visitor and the address they asked
for. It cannot do so for one site alone: messages of this kind about the other sites on this server lose them too."""
    else:
        settings += f"""   the site's settings
  {values['caddyfile']} stays as it is, but for the line below"""
        recorded = """Recorded about players: no visits, keys or names. But an interrupted download on this site, or any request that
fails half way, leaves the visitor's address and the file's path in the web server's log. That path names the server
they joined. The Privacy page may then not say that no record of it is kept."""
    return f'''What runs for https://{values['host']}, version {revision[:12]}

One program besides the web server that is there already:
  {service_name(revision)}, under an account of its own that exists only while it runs
  {' '.join(relay_command(values, revision))}

Folders
  {release_folder(values, revision)}   pages, relay and its Python packages, never written to while running
  {values['state']}   which version is on, and the web server's settings as they were before
{settings}
  if {values['caddyfile']} does not read that folder yet, one line at its end does, and goes with the site

Open to the internet
  TCP 80 and 443   the web server, open already
  UDP {first} to {last}   one for each match that a browser hosts, {last - first + 1} at once

Limits
  {values['connections']} connections, and nobody new while the relay uses {values['busy_at']} percent of one processor
  {values['memory_mib']} MB of memory, then the system ends and restarts the relay

Reached from here, besides game servers and the servers' own file hosts
  the game's server lists and its key server
  {'cod2x.me for zPAM' if values['zpam'] else 'no zPAM for players who join'}, {'GitHub for the releases of zPAM and CoD2x' if values['release_files'] else 'no releases for hosts'}

Written to disk while it runs: one line in the system's journal when the relay meets an unexpected error, with the
kind and the place in its code and nothing of a person. The web server keeps its certificate.
{recorded}

{MEMORY}
"check" also shows what the relay counted since its start: joins, key checks, downloads and matches, as numbers only.
'''


def checksums(folder):
    return ''.join(f'{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(folder).as_posix()}\n'
                   for path in sorted(folder.rglob('*')) if path.is_file() and path.name != 'SHA256SUMS')


def prepare(args):
    import site_policy
    here = Path(__file__).resolve().parent
    values = values_from(args.values)
    revision = args.revision or subprocess.run(['git', '-C', here, 'rev-parse', 'HEAD'], check=True,
                                               capture_output=True, text=True).stdout.strip()
    if not re.fullmatch('[0-9a-f]{40}', revision):
        raise ValueError('Expected a full revision')
    if not (args.site / 'index.html').is_file() or not (args.runtime / 'aiohttp').is_dir():
        raise ValueError('Expected a finished site and the relay packages')
    args.out.mkdir(mode=0o700)
    for source, name in ((args.site, 'site'), (args.runtime, 'runtime')):
        if any(path.is_symlink() for path in source.rglob('*')):
            raise ValueError(f'{source} contains links')
        shutil.copytree(source, args.out / name, ignore=shutil.ignore_patterns('__pycache__', 'bin'))
    (args.out / 'relay').mkdir()
    for name in RELAY_FILES:
        shutil.copyfile(here / name, args.out / 'relay' / name)
    shutil.copyfile(__file__, args.out / 'site_server.py')
    (args.out / 'server').mkdir()
    for name, text in {
        'REVISION': revision + '\n', 'values.json': json.dumps(values, indent=2) + '\n',
        'RUNS.txt': runs(values, revision), 'server/relay.service': unit(values, revision),
        'server/site.caddy': caddy_site(values, revision, site_policy.caddy(site_policy.site(args.out / 'site'))),
        **({'server/log.caddy': caddy_log()} if values['quiet_proxy_errors'] else {}),
    }.items():
        (args.out / name).write_text(text, 'utf-8')
    (args.out / 'SHA256SUMS').write_text(checksums(args.out), 'utf-8')
    print(runs(values, revision))


# --- On the server ----------------------------------------------------------------------------------------------------


class Stop(Exception):
    """Something a person has to look at. The text says what."""


class Server:
    """The machine's files and services. `root` is another folder than / only in tests."""

    def __init__(self, values, dry=False, root='/'):
        self.values = values
        self.dry = dry
        self.root = Path(root)
        self.undo = []

    def path(self, name):
        return self.root / str(name).lstrip('/')

    def run(self, *command, check=True):
        done = subprocess.run(command, capture_output=True, text=True)
        if check and done.returncode:
            raise Stop(f'{command[0]} {command[1] if len(command) > 1 else ""} failed: '
                       f'{(done.stderr or done.stdout).strip()[-600:]}')
        return done.stdout

    def step(self, text, do, undo=None):
        print(('would: ' if self.dry else '- ') + text, flush=True)
        if self.dry:
            return
        # Noted first: a step can fail half way.
        if undo:
            self.undo.append((text, undo))
        do()

    def undone(self):
        for text, undo in reversed(self.undo):
            print('  undo: ' + text, flush=True)
            try:
                undo()
            except (Stop, OSError) as error:
                print(f'  NOT undone, please look at it: {error}', flush=True)
        self.undo = []

    def write(self, name, text):
        path = self.path(name)
        path.parent.mkdir(parents=True, exist_ok=True)
        fresh = path.with_name(f'.{path.name}.new')
        fresh.write_text(text, 'utf-8')
        fresh.chmod(0o644)
        fresh.replace(path)

    def read(self, name):
        path = self.path(name)
        return path.read_text('utf-8') if path.is_file() else None

    def restore(self, name, text):
        if text is None:
            self.path(name).unlink(missing_ok=True)
        else:
            self.write(name, text)

    # Which versions there are

    def state(self):
        return json.loads(self.read(f'{self.values["state"]}/state.json') or '{"current": null, "before": null, "ports": []}')

    def keep(self, state):
        self.write(f'{self.values["state"]}/state.json', json.dumps(state, indent=2) + '\n')

    def release(self, revision):
        return release_folder(self.values, revision)

    def services(self):
        return sorted(path.stem for path in self.path('/etc/systemd/system').glob(NAME + '-*.service')
                      if re.fullmatch(NAME + '-[0-9a-f]{12}', path.stem))

    def players(self, service):
        """Connections of one version, counted and not looked at."""
        path = f'/run/{service}/proxy/browser.sock'
        lines = self.run('ss', '-xH', 'state', 'connected', check=False).split('\n')
        return sum(path in line for line in lines)

    # The relay

    def start(self, revision):
        service = service_name(revision)
        self.write(f'/etc/systemd/system/{service}.service', self.read(self.release(revision) + '/server/relay.service'))
        self.run('systemctl', 'daemon-reload')
        self.run('systemctl', 'enable', '--now', service)
        for _ in range(60):
            if self.answers(revision):
                return
            time.sleep(.5)
        raise Stop(f'{service} did not answer within 30 seconds. "systemctl status {service}" says how it ended')

    def answers(self, revision):
        reply = self.ask_relay(revision, '/ping', {'X-Real-IP': '192.0.2.1'})
        return reply is not None and reply[0] == 204

    def counts(self, revision):
        """The relay's numbers. It gives them to nobody who comes through the web server."""
        reply = self.ask_relay(revision, '/counts', {})
        return json.loads(reply[1]) if reply and reply[0] == 200 else None

    def ask_relay(self, revision, page, headers):
        """Ask the relay itself, past the web server. This contacts nobody else."""
        link = http.client.HTTPConnection('localhost', timeout=3)
        try:
            link.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            link.sock.settimeout(3)
            link.sock.connect(str(self.path(socket_path(revision))))
            link.request('GET', page, headers=headers)
            reply = link.getresponse()
            return reply.status, reply.read()
        except OSError:
            return None
        finally:
            link.close()

    def end(self, service):
        self.run('systemctl', 'disable', '--now', service, check=False)
        self.path(f'/etc/systemd/system/{service}.service').unlink(missing_ok=True)
        self.run('systemctl', 'daemon-reload')

    # The web server

    def site_file(self):
        return f'{self.values["caddy_sites"]}/{self.values["host"]}'

    def log_file(self):
        return f'{Path(self.values["caddyfile"]).parent}/{NAME}-log.caddy'

    def log_line(self):
        return f'\timport {self.log_file()}'

    def site_folder(self):
        return self.path(self.values['caddy_sites'])

    def added(self):
        """What the main settings still need at their end to read the folder with the sites."""
        main = self.read(self.values['caddyfile'])
        if reads_folder(main, self.values):
            return ''
        return ('' if main.endswith('\n') else '\n') + f'\nimport {self.values["caddy_sites"]}/*\n'

    def neighbours(self):
        """Files of other sites in the folder."""
        folder = self.site_folder()
        return sorted(path.name for path in folder.iterdir() if path.name != self.values['host']) if folder.is_dir() else []

    def adapted(self):
        text = self.run('caddy', 'adapt', '--config', str(self.path(self.values['caddyfile'])), '--adapter', 'caddyfile')
        return json.loads(text)

    def other_sites(self):
        """Caddy's own reading of everything that is not this site."""
        host = self.values['host']
        # Caddy numbers the groups of routes through all sites, so this site shifts the numbers of the others.
        # Counted again from the first one seen, they still say which routes share a group.
        groups = {}

        def strip(value):
            if isinstance(value, dict):
                kept = {key: groups.setdefault(each, len(groups)) if key == 'group' and 'handle' in value else strip(each)
                        for key, each in value.items() if key not in (host, 'skip_hosts')}
                if 'listen' in kept and not kept.get('routes'):
                    return {}  # A server that has nothing but this site.
                return {key: each for key, each in kept.items() if each not in ({}, [])}
            if isinstance(value, list):
                kept = [strip(each) for each in value if each != host and not (
                    isinstance(each, dict) and any(match.get('host') == [host] for match in each.get('match') or []))]
                return [each for each in kept if each != {}]
            return value

        settings = self.adapted()
        logs = {name: dict(log) for name, log in (settings.get('logging', {}).get('logs') or {}).items()
                if name not in (LOG, f'{NAME}-proxy')}
        if 'exclude' in logs.get('default', {}):
            logs['default']['exclude'] = sorted(set(logs['default']['exclude']) - set(QUIET))
        return strip({'apps': settings.get('apps') or {}, 'logs': logs})

    def saved(self):
        """The three files this site has in the web server's settings, as they are now."""
        return {name: self.read(name) for name in (self.values['caddyfile'], self.site_file(), self.log_file())}

    def put_back(self, files):
        for name, text in files.items():
            self.restore(name, text)
        self.reload()

    def reload(self):
        self.run('caddy', 'validate', '--config', str(self.path(self.values['caddyfile'])), '--adapter', 'caddyfile')
        self.run('systemctl', 'reload', self.values['caddy_service'])

    def show(self, files):
        """Load changed settings, unless they are wrong or change another site."""
        others = self.other_sites()
        for name, text in files.items():
            self.restore(name, text)
        if self.other_sites() != others:
            raise Stop('Another site would change. Nothing was loaded')
        self.reload()

    def settings(self, revision):
        """What the three files become. With no version the site is off."""
        main = self.read(self.values['caddyfile'])
        if revision is None:
            # Sites that came into the folder since are read through that line too, so then it stays.
            mine = '' if self.neighbours() else self.state().get('added', '')
            return {self.values['caddyfile']: without_log(without_end(main, mine), self.log_line()), self.site_file(): None,
                    self.log_file(): None}
        quiet = self.read(self.release(revision) + '/server/log.caddy')
        changed = without_log(main, self.log_line()) if quiet is None else with_log(main, self.log_line())
        if changed is None:
            raise Stop(f'{self.values["caddyfile"]} has log settings of its own. Join them with '
                       f'{self.release(revision)}/server/log.caddy by hand first')
        return {self.log_file(): quiet,
                self.values['caddyfile']: changed + self.added(),
                self.site_file(): self.read(self.release(revision) + '/server/site.caddy')}

    # The firewall

    def firewall(self):
        """ufw if it is in use. Any other firewall is somebody's own work and stays as it is."""
        if not shutil.which('ufw'):
            return False
        return 'Status: active' in self.run('ufw', 'status', check=False)

    def ports(self, change, ports):
        rule = ('allow', ports.replace('-', ':') + '/udp')
        self.run('ufw', *(rule if change == 'open' else ('delete', *rule)))


def package_values(folder):
    """Check every file of the prepared version before anything of it is used."""
    given = (folder / 'SHA256SUMS').read_text('utf-8')
    if given != checksums(folder):
        raise Stop('The files differ from the prepared version. Copy the folder again')
    revision = (folder / 'REVISION').read_text('utf-8').strip()
    return values_from(folder / 'values.json'), revision


def ready(server, revision):
    """Everything that can be known before the first change."""
    values = server.values
    if os.geteuid() and server.root == Path('/'):
        raise Stop('Run this as root')
    for name in ('caddy', 'systemctl', 'ss'):
        if not shutil.which(name):
            raise Stop(f'{name} is not on this server')
    main = server.read(values['caddyfile'])
    if main is None:
        raise Stop(f'{values["caddyfile"]} is not on this server')
    if server.added() and server.neighbours():
        raise Stop(f'{values["caddyfile"]} does not read {values["caddy_sites"]}, and files are in there: '
                   f'{", ".join(server.neighbours())}. Reading the folder would put them on the web too')
    state = server.state()
    if server.read(server.site_file()) is not None and not state['current']:
        raise Stop(f'{server.site_file()} is there already and not from this script')
    if state['current'] == revision:
        raise Stop('This version is on already. "check" looks at it')
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.bind((values['address'] if server.root == Path('/') else '127.0.0.1', 0))
        except OSError:
            raise Stop(f'This server does not hold {values["address"]} itself, so matches of browsers could not be reached')
    if not state['current']:
        first, last = match_ports(values)
        taken = {int(port) for port in re.findall(r':([0-9]+)\s', server.run('ss', '-lunH'))} & set(range(first, last + 1))
        if taken:
            raise Stop(f'UDP ports in use by something else: {", ".join(map(str, sorted(taken)))}')
    if shutil.disk_usage(server.path('/')).free < 500 * 1024 * 1024:
        raise Stop('Less than 500 MB of disk are free')
    if values['quiet_proxy_errors'] and with_log(main, server.log_line()) is None:
        raise Stop(f'{values["caddyfile"]} has log settings of its own. Join them with server/log.caddy by hand first')


def retire(server, keep):
    """End versions that nobody plays on any more."""
    for service in server.services():
        if service in {service_name(revision) for revision in keep if revision}:
            continue
        if count := server.players(service):
            print(f'- {service} still has {count} connections and goes on. The next install looks again')
        else:
            server.step(f'end {service}, which nobody uses', lambda service=service: server.end(service))


def install(server, folder, revision):
    ready(server, revision)
    state, target = server.state(), server.path(server.release(revision))
    before = server.saved()

    def copy():
        if target.exists():
            raise Stop(f'{target} is there already')
        shutil.copytree(folder, target)
        for path in (target, *target.rglob('*')):
            path.chmod(0o755 if path.is_dir() else 0o644)

    server.step(f'copy the version to {server.release(revision)}', copy, lambda: shutil.rmtree(target))
    server.step(f'start the relay {service_name(revision)} and wait for its answer', lambda: server.start(revision),
                lambda: server.end(service_name(revision)))
    ports, wanted = state['ports'], server.values['match_ports']
    if wanted not in ports and server.firewall():
        server.step(f'open UDP {wanted} in ufw', lambda: server.ports('open', wanted),
                    lambda: server.ports('close', wanted))
        ports = [*ports, wanted]
    stamp = time.strftime('%Y%m%d-%H%M%S')
    server.step(f'save the web server\'s settings to {server.values["state"]}/saved-{stamp}.json',
                lambda: server.write(f'{server.values["state"]}/saved-{stamp}.json', json.dumps(before, indent=2) + '\n'))
    folder_made, added = state.get('folder_made', False), server.added()
    if not server.site_folder().is_dir():
        server.step(f'make the folder {server.values["caddy_sites"]}', lambda: server.site_folder().mkdir(mode=0o755),
                    lambda: server.site_folder().rmdir())
        folder_made = True
    if added:
        print(f'  {server.values["caddyfile"]} does not read that folder. The next step puts this at its end: {added.strip()}')
    server.step('add the site to the web server: compare all other sites, test, then load',
                lambda: server.show(server.settings(revision)), lambda: server.put_back(before))
    server.step('note which version is on',
                lambda: server.keep({'current': revision, 'before': state['current'], 'ports': ports,
                                     'added': added or state.get('added', ''), 'folder_made': folder_made}),
                lambda: server.keep(state))
    server.step('look at the result', lambda: must_be_right(server))
    server.undo = []
    retire(server, (revision, state['current']))
    print('Nothing was changed.' if server.dry else 'The site is on.')


def back(server):
    state, before = server.state(), server.saved()
    if not state['before']:
        raise Stop('There is no version before this one. "off" takes the site off')
    revision = state['before']
    server.step(f'start the relay of the version before, {service_name(revision)}, if it is not running',
                lambda: server.start(revision))
    server.step('show that version: compare all other sites, test, then load',
                lambda: server.show(server.settings(revision)), lambda: server.put_back(before))
    server.step('note which version is on', lambda: server.keep({**state, 'current': revision, 'before': state['current']}),
                lambda: server.keep(state))
    server.undo = []
    print('Nothing was changed.' if server.dry else 'The version before is on. Games on the other one go on.')


def off(server):
    state, before = server.state(), server.saved()
    server.step('take the site out of the web server: compare all other sites, test, then load',
                lambda: server.show(server.settings(None)), lambda: server.put_back(before))
    server.undo = []
    if server.neighbours():
        if state.get('added'):
            print(f'- {server.values["caddyfile"]} goes on reading {server.values["caddy_sites"]}, for: '
                  f'{", ".join(server.neighbours())}')
    elif state.get('folder_made'):
        server.step(f'delete the empty folder {server.values["caddy_sites"]}', lambda: server.site_folder().rmdir())
    for service in server.services():
        server.step(f'end {service}, with every game on it', lambda service=service: server.end(service))
    for ports in state['ports']:
        server.step(f'close UDP {ports} in ufw', lambda ports=ports: server.ports('close', ports))
    server.step('note that the site is off', lambda: server.keep({'current': None, 'before': None, 'ports': []}))
    print('Nothing was changed.' if server.dry else 'The site is off. Its files are still there.')


def remove(server):
    off(server)
    for key in ('folder', 'state'):
        path = server.path(server.values[key])
        server.step(f'delete {server.values[key]}', lambda path=path: shutil.rmtree(path, ignore_errors=True))


def findings(server):
    """Each thing that has to be true, with whether it is."""
    values, revision = server.values, server.state()['current']
    if not revision:
        yield 'the site is off', True
        return
    folder, service = server.path(server.release(revision)), service_name(revision)
    yield 'the files are those of the prepared version', (folder / 'SHA256SUMS').read_text('utf-8') == checksums(folder)
    yield f'{service} runs and starts with the server', \
        server.run('systemctl', 'is-active', service, check=False).strip() == 'active' and \
        server.run('systemctl', 'is-enabled', service, check=False).strip() == 'enabled'
    yield 'the relay answers', server.answers(revision)
    yield 'the web server has the settings of this version', all(
        server.read(name) == text for name, text in server.settings(revision).items())
    logs = server.adapted().get('logging', {}).get('logs', {})
    named = f'http.log.error.{LOG}'
    yield 'no visit is recorded', logs.get(LOG, {}).get('writer', {}).get('output') == 'discard'
    if server.read(server.release(revision) + '/server/log.caddy') is None:
        yield 'by choice, an interrupted download leaves the visitor and the file in the web server\'s log', None
        yield from served(server, revision)
        return
    yield 'errors leave out who was visiting', all(
        name in (logs.get('default', {}).get('exclude') or []) for name in ('http.handlers.reverse_proxy', named)) and \
        logs.get(f'{NAME}-proxy', {}).get('encoder', {}).get('format') == 'filter'
    written = server.run('journalctl', '-u', values['caddy_service'], '--since', '-1day', '-o', 'cat', '--no-pager', check=False)
    # Counted here and never shown.
    yield 'the web server\'s messages of the last day name no visitor of this site', not any(
        values['host'] in line and ('"remote_ip"' in line or '"client_ip"' in line) for line in written.split('\n'))
    yield from served(server, revision)


def served(server, revision):
    """The site as a browser on this server sees it. Before the site's name points here there is no certificate."""
    host = server.values['host']
    trust = ssl.create_default_context()
    trust.check_hostname, trust.verify_mode = False, ssl.CERT_NONE
    folder = server.path(server.release(revision)) / 'site'
    try:
        with socket.create_connection((server.values['address'], 443), 5) as plain, \
                trust.wrap_socket(plain, server_hostname=host) as link:
            def ask(path):
                link.sendall(f'GET {path} HTTP/1.1\r\nHost: {host}\r\nConnection: keep-alive\r\n\r\n'.encode())
                reply = http.client.HTTPResponse(link)
                reply.begin()
                return reply.status, reply.headers, reply.read()

            status, headers, page = ask('/')
            yield 'the page arrives unchanged', status == 200 and page == (folder / 'index.html').read_bytes()
            yield 'it is isolated and has its content policy', \
                headers.get('Cross-Origin-Embedder-Policy') == 'require-corp' and \
                "'sha256-" in (headers.get('Content-Security-Policy') or '')
            yield 'pages are asked for again at each visit', headers.get('Cache-Control') == 'no-cache'
            yield 'the relay answers through the web server', ask('/ping')[0] == 204
    except OSError as error:
        yield f'NOT CHECKED: no secure connection yet ({type(error).__name__}). Normal until the name points here', None


def must_be_right(server):
    wrong = [text for text, right in findings(server) if right is False]
    if wrong:
        raise Stop('Not right: ' + '; '.join(wrong))


def numbers(server, revision):
    """How it went since the relay started. Whoever reads this sees that joins fail, and nobody's name."""
    found = server.counts(revision)
    if not found:
        return
    restarts = server.run('systemctl', 'show', '-p', 'NRestarts', '--value', service_name(revision), check=False).strip()
    minutes = found['seconds'] // 60
    yield f'since the relay started {minutes // 1440} d {minutes // 60 % 24} h {minutes % 60} min ago, ' \
          f'restarted by the system {restarts or "?"} times'
    for name, now in found['now'].items():
        yield f'  {name.replace("_", " ")}: {now} now, {found["most"][name]} at most'
    for kind, ends in found.items():
        if kind not in ('seconds', 'now', 'most'):
            some = ', '.join(f'{number} {name.replace("_", " ")}' for name, number in ends.items() if number)
            yield f'  {kind.replace("_", " ")}: {some or "none"}'


def check(server):
    wrong = 0
    for text, right in findings(server):
        print({True: 'ok     ', False: 'WRONG  ', None: '       '}[right] + text)
        wrong += right is False
    for service in server.services():
        print(f'       {service}: {server.players(service)} connections')
    if revision := server.state()['current']:
        for line in numbers(server, revision):
            print('       ' + line)
    if wrong:
        raise Stop(f'{wrong} of these are wrong')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--root', default='/', help=argparse.SUPPRESS)
    commands = parser.add_subparsers(dest='command', required=True)
    make = commands.add_parser('prepare')
    make.add_argument('values', type=Path)
    make.add_argument('site', type=Path)
    make.add_argument('runtime', type=Path)
    make.add_argument('out', type=Path)
    make.add_argument('--revision')
    for name in ('install', 'check', 'back', 'off', 'remove'):
        commands.add_parser(name).add_argument('--dry-run', action='store_true')
    args = parser.parse_args()
    if args.command == 'prepare':
        prepare(args)
        return
    folder = Path(__file__).resolve().parent
    values, revision = package_values(folder)
    server = Server(values, args.dry_run, args.root)
    try:
        if args.command == 'install':
            install(server, folder, revision)
        else:
            {'check': check, 'back': back, 'off': off, 'remove': remove}[args.command](server)
    except BaseException:
        server.undone()
        raise


if __name__ == '__main__':
    try:
        main()
    except (Stop, ValueError, OSError) as problem:
        sys.exit(f'STOPPED: {problem}')
