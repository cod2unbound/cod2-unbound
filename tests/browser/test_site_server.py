"""The site's server script against a made-up server in a temporary folder. Nothing is installed or contacted."""
import io
import json
from contextlib import redirect_stdout
from pathlib import Path
import re
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import site_server as site

HOST = 'play.example.org'
# From the addresses set aside for documentation. The script takes public ones only, so setUp lets this one pass.
ADDRESS = '192.0.2.10'
VALUES = {'host': HOST, 'address': ADDRESS, 'python': sys.executable, 'quiet_proxy_errors': True}
WEB, MATCHES = f'proto tcp to {ADDRESS} port 80,443', f'proto udp to {ADDRESS} port 28960:28971'
FIRST, SECOND = 'a' * 40, 'b' * 40
MAIN = '# The owner\'s notes\n{\n\temail someone@example.org\n}\n\nimport sites-enabled/*\n'
OTHER = 'other.example.org {\n\trespond "still here"\n}\n'


class FakeServer(site.Server):
    """A server whose services, firewall and web server are lists in memory."""

    def __init__(self, values, dry, root, world):
        super().__init__(values, dry, root)
        self.world = world

    def adapt(self):
        """What matters of Caddy's reading: one route for each site, and the logs."""
        main = self.read('/etc/caddy/Caddyfile')
        hosts, logs = {}, {}
        for found in re.finditer(r'^([a-z.]+\.org) \{\n.*?^\}$', main, re.M | re.S):
            hosts[found[1]] = found[0]
        if re.search(r'^import (/etc/caddy/)?sites-enabled/\*$', main, re.M):
            for path in sorted(self.path('/etc/caddy/sites-enabled').glob('*')):
                text = path.read_text()
                hosts[text[:text.index(' {')].split('\n')[-1]] = text
        if self.log_line() in main.split('\n'):
            assert 'log default' in self.read(self.log_file())
            logs = {'default': {'exclude': ['http.handlers.reverse_proxy', 'http.log.error.cod2_web']},
                    'cod2-web-proxy': {'encoder': {'format': 'filter'}}}
        if re.search(r'log cod2_web \{\s+output discard', hosts.get(HOST, '')):
            logs['cod2_web'] = {'writer': {'output': 'discard'}}
        # A site with a log of its own has a second one, which the main log leaves out.
        if any('\tlog {' in text for host, text in hosts.items() if host != HOST) and not self.world.get('loses log'):
            logs['log0'] = {'writer': {'output': 'file'}, 'include': ['http.log.access.log0']}
            logs.setdefault('default', {}).setdefault('exclude', []).append('http.log.access.log0')
        routes, groups = [], 0
        for host, text in sorted(hosts.items()):
            # The handle blocks of one site exclude each other, so they share a group. Its number counts through all sites.
            blocks = re.findall(r'^\thandle.*$', text, re.M)
            inner = [{'group': f'group{groups}', 'handle': [{'text': block}]} for block in blocks]
            groups += bool(blocks)
            if self.world.get('splits') and HOST in hosts and host != HOST and inner:
                inner[-1]['group'] = f'group{groups}'
            routes.append({'match': [{'host': [host]}], 'handle': [{'text': text}, {'routes': inner}]})
        if self.world.get('interferes') and HOST in hosts:
            next(route for route in routes if route['match'] != [{'host': [HOST]}])['handle'] = []
        # Sites with the same addresses share a listener. Listeners are numbered in the order of what they listen on.
        listeners = {}
        for route in routes:
            host = route['match'][0]['host'][0]
            bound = re.search(r'^\tbind (\S+)$', hosts[host], re.M)
            listeners.setdefault(f'{bound[1] if bound else ""}:443', []).append(route)
        if self.world.get('ignores bind'):
            listeners = {':443': routes}
        if self.world.get('twice'):
            listeners[':443'] = routes
        servers = {f'srv{number}': {'listen': [listen], 'routes': listeners[listen],
                                    'logs': {'logger_names': {HOST: ['cod2_web']}, 'skip_hosts': ['x']}}
                   for number, listen in enumerate(sorted(listeners))}
        # A bound site has rules for its certificate, so that it is asked for from the same address.
        policies = [{'subjects': [host], 'issuers': [{'module': 'acme', 'challenges': {'bind_host': 'the address'}}]}
                    for host, text in sorted(hosts.items()) if '\tbind ' in text]
        policies += [{'subjects': ['other.example.org'], 'issuers': [{'module': self.world.get('issuer', 'internal')}]}]
        return {'logging': {'logs': logs}, 'apps': {'http': {'servers': servers}, 'tls': {'automation': {'policies': policies}}}}

    def loaded(self):
        """The listeners as they are since the last load."""
        return self.world.get('on', {}).get('servers', {})

    def ask(self, name, port, shown=None):
        """What Linux and the web server make of a request to the site's address."""
        self.world['asked'].append((name, port, self.web_open()))
        servers = self.loaded().values()
        at = [each for each in servers if each['listen'] == [f'{ADDRESS}:443']] or list(servers)
        there = any(name in match['host'] for each in at for route in each['routes'] for match in route['match'])
        if port == 80:
            return 308, [('location', 'https://NAME/')], b'' if name.endswith('.invalid') else self.world.get('extra', b'')
        # Caddy has the other site's certificate, so it takes the name, and has nothing for it.
        if there or name == 'other.example.org' and self.world.get('answers inside') == (shown == HOST):
            return 200, [('server', 'Caddy')], b'its page'
        return None if name.endswith('.invalid') and shown is None else (200, [('server', 'Caddy')], b'')

    def web_open(self):
        return site.web_rule(self.values) in self.world['rules']

    def run(self, *command, check=True):
        self.world['commands'].append(command)
        name, action = command[0], command[1]
        if name == 'caddy' and action == 'adapt':
            return json.dumps(self.adapt())
        if name == 'caddy' and self.world.get('invalid') and self.read(self.site_file()):
            raise site.Stop('caddy validate failed: line 7')
        if name == 'systemctl' and action == 'reload':
            self.world['loaded'] = self.saved()
            self.world['on'] = self.adapt()['apps']['http']
            # What would be on the internet at this moment: any site that shares a listener on all addresses.
            own = any(each['listen'] == [f'{ADDRESS}:443'] for each in self.loaded().values())
            self.world['exposed'] = self.world.get('exposed') or self.web_open() and not own
        if name == 'systemctl' and action == 'enable':
            self.world['running'].add(command[3])
        if name == 'systemctl' and action == 'disable':
            self.world['running'].discard(command[3])
        if name == 'systemctl' and action in ('is-active', 'is-enabled'):
            on = command[2] in self.world['running']
            return {'is-active': 'active', 'is-enabled': 'enabled'}[action] if on else 'inactive'
        if name == 'systemctl' and action == 'show':
            return '2\n'
        if name == 'ss' and command[1] == '-xH':
            return ''.join(f'u_str ESTAB 0 0 /run/{service}/proxy/browser.sock 1 * 2\n' * count
                           for service, count in self.world.get('players', {}).items())
        if name == 'ss' and command[1] == '-ltnH':
            own = any(each['listen'] == [f'{ADDRESS}:443'] for each in self.loaded().values())
            lines = ['0.0.0.0:443', '0.0.0.0:80'] + [f'{ADDRESS}:{port}' for port in (443, 80) if own and port != self.world.get('deaf')]
            return ''.join(f'LISTEN 0 4096 {line} 0.0.0.0:*\n' for line in lines)
        if name == 'ss':
            return 'UNCONN 0 0 0.0.0.0:%d 0.0.0.0:*\n' % self.world.get('port', 53)
        if name == 'ufw' and action == 'status':
            return 'Status: inactive' if self.world.get('no ufw') else 'Status: active'
        if name == 'ufw' and action == 'show':
            # ufw writes a rule in an order of its own.
            return 'Added user rules (see \'ufw status\' for running firewall):\n' + ''.join(
                f'ufw allow {rule}\n' for rule in map(shown, self.world['rules']))
        if name == 'ufw' and action == 'allow' and ' '.join(command[2:]) not in self.world['rules']:
            self.world['rules'].append(' '.join(command[2:]))
        if name == 'ufw' and action == 'delete':
            if self.world.get('stuck'):
                raise site.Stop('ufw delete failed: locked')
            self.world['rules'].remove(' '.join(command[3:]))
        if name == 'journalctl':
            return self.world.get('journal', '')
        return ''

    def counts(self, revision):
        return self.world.get('counts')

    def answers(self, revision):
        return site.service_name(revision) in self.world['running'] and not self.world.get('silent')


def shown(rule):
    words = rule.split()
    return ' '.join(words[2:] + words[:2]) if words[0] == 'proto' else rule


def only_here(address, *rest, connect=socket.create_connection, **options):
    if address[0] != '127.0.0.1':
        raise AssertionError(f'A test contacts {address[0]}')
    return connect(address, *rest, **options)


class SiteServer(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.tmp = Path(folder.name)
        self.root = self.tmp / 'root'
        (self.root / 'etc/caddy/sites-enabled').mkdir(parents=True)
        (self.root / 'etc/systemd/system').mkdir(parents=True)
        (self.root / 'etc/caddy/Caddyfile').write_text(MAIN)
        (self.root / 'etc/caddy/sites-enabled/other').write_text(OTHER)
        self.world = {'commands': [], 'running': set(), 'rules': [], 'asked': []}
        for name, stand_in in ((('shutil', 'which'), lambda name: name), (('time', 'sleep'), lambda _: None),
                               (('is_public',), lambda ip: str(ip) == ADDRESS or ip.is_global),
                               (('socket', 'create_connection'), only_here), (('served',), lambda server, revision: iter(()))):
            target = site if len(name) == 1 else getattr(site, name[0])
            patcher = patch.object(target, name[-1], stand_in)
            patcher.start()
            self.addCleanup(patcher.stop)

    def prepare(self, revision, **values):
        made = self.tmp / f'site-{revision[:4]}'
        (made / 'stock').mkdir(parents=True)
        (made / 'index.html').write_text('<script>home()</script>')
        (made / 'stock/cod2.html').write_text('<script>game()</script>')
        runtime = self.tmp / f'runtime-{revision[:4]}'
        (runtime / 'aiohttp').mkdir(parents=True)
        (runtime / 'aiohttp/__init__.py').write_text('')
        given = self.tmp / 'values.json'
        given.write_text(json.dumps({**VALUES, **values}))
        out = self.tmp / f'out-{revision[:4]}'
        with redirect_stdout(io.StringIO()):
            site.prepare(SimpleNamespace(values=given, site=made, runtime=runtime, out=out, revision=revision))
        return out

    def do(self, command, folder, dry=False):
        values, revision = site.package_values(folder)
        server = FakeServer(values, dry, self.root, self.world)
        said = io.StringIO()
        with redirect_stdout(said):
            try:
                if command == 'install':
                    site.install(server, folder, revision)
                else:
                    getattr(site, command)(server)
            except BaseException:
                server.undone()
                raise
        return said.getvalue()

    def files(self):
        return {path.relative_to(self.root).as_posix(): path.read_bytes()
                for path in self.root.rglob('*') if path.is_file() and 'saved-' not in path.name}

    def current(self):
        return json.loads((self.root / 'var/lib/cod2-web/state.json').read_text())

    def test_install_update_back_and_off(self):
        before = self.files()
        first = self.prepare(FIRST)
        self.do('install', first)
        self.assertIn('ok     the relay answers', self.do('check', first))
        self.assertEqual(self.world['rules'], [WEB, MATCHES])
        shown = (self.root / f'etc/caddy/sites-enabled/{HOST}').read_text()
        self.assertIn(f'unix//run/{site.service_name(FIRST)}/proxy/browser.sock', shown)
        second = self.prepare(SECOND)
        self.world['players'] = {site.service_name(FIRST): 3}
        self.do('install', second)
        # Whoever plays stays on the first version, which can also come back.
        self.assertEqual(self.world['running'], {site.service_name(FIRST), site.service_name(SECOND)})
        self.assertEqual(self.current()['before'], FIRST)
        self.do('back', second)
        self.assertEqual((self.root / f'etc/caddy/sites-enabled/{HOST}').read_text(), shown)
        self.assertEqual(self.current()['current'], FIRST)
        self.do('off', second)
        self.assertFalse(self.world['running'])
        self.assertEqual(self.world['rules'], [])
        for name in ('etc/caddy/Caddyfile', 'etc/caddy/sites-enabled/other'):
            self.assertEqual(self.files()[name], before[name])
        self.assertIsNone(self.world['loaded'][f'/etc/caddy/sites-enabled/{HOST}'])
        self.do('remove', second)
        self.assertEqual(self.files(), before)

    def test_a_version_nobody_uses_ends_and_a_used_one_goes_on(self):
        third = 'c' * 40
        for revision in (FIRST, SECOND):
            self.do('install', self.prepare(revision))
        self.world['players'] = {site.service_name(FIRST): 2}
        self.assertIn('still has 2 connections', self.do('install', self.prepare(third)))
        self.assertIn(site.service_name(FIRST), self.world['running'])
        self.world['players'] = {}
        self.do('install', self.prepare('d' * 40))
        self.assertEqual(self.world['running'], {site.service_name(third), site.service_name('d' * 40)})

    def test_a_dry_run_changes_nothing(self):
        before, first = self.files(), self.prepare(FIRST)
        said = self.do('install', first, dry=True)
        self.assertEqual(self.files(), before)
        self.assertFalse(self.world['running'])
        self.assertFalse([command for command in self.world['commands'] if command[:2] in (
            ('systemctl', 'reload'), ('systemctl', 'enable'), ('ufw', 'allow'))])
        self.assertIn('would: start the relay', said)
        self.do('install', first)
        there = self.files()
        for command in ('off', 'remove'):
            self.do(command, first, dry=True)
            self.assertEqual(self.files(), there)

    def test_a_failed_step_undoes_the_ones_before(self):
        before, first = self.files(), self.prepare(FIRST)
        for fault, reason in (('silent', 'did not answer'), ('invalid', 'line 7'), ('interferes', 'Another site')):
            self.world[fault] = True
            with self.subTest(fault=fault), self.assertRaisesRegex(site.Stop, reason):
                self.do('install', first)
            self.world[fault] = False
            self.assertEqual(self.files(), before, fault)
            self.assertFalse(self.world['running'], fault)
            self.assertEqual(self.world['rules'], [], fault)
        self.assertNotIn(HOST, json.dumps(self.world.get('loaded', {}).get(f'/etc/caddy/sites-enabled/{HOST}')))

    def test_a_failed_update_leaves_the_running_version(self):
        self.do('install', self.prepare(FIRST))
        before = self.files()
        self.world['invalid'] = True
        second = self.prepare(SECOND)
        with self.assertRaises(site.Stop):
            # The settings of the first version pass, those of the second do not.
            real = FakeServer.run

            def run(server, *command, **options):
                self.world['invalid'] = SECOND[:12] in (server.read(server.site_file()) or '')
                return real(server, *command, **options)

            with patch.object(FakeServer, 'run', run):
                self.do('install', second)
        self.assertEqual(self.files(), before)
        self.assertEqual(self.world['running'], {site.service_name(FIRST)})

    def test_it_stops_before_the_first_change(self):
        first = self.prepare(FIRST)
        main = self.root / 'etc/caddy/Caddyfile'
        for text, reason in ((MAIN.replace('import sites-enabled/*', ''), 'does not read .* in there: other'),
                             (MAIN.replace('import ', '# import '), 'does not read'),
                             (MAIN.replace('email', 'log default {\n\t\tlevel WARN\n\t}\n\temail'), 'log settings')):
            main.write_text(text)
            with self.assertRaisesRegex(site.Stop, reason):
                self.do('install', first)
        main.write_text(MAIN)
        self.world['port'] = 28965
        with self.assertRaisesRegex(site.Stop, '28965'):
            self.do('install', first)
        self.assertFalse(self.world['running'])
        (first / 'site/index.html').write_text('changed')
        with self.assertRaisesRegex(site.Stop, 'differ from the prepared version'):
            self.do('install', first)

    def test_the_check_finds_a_visitor_in_the_messages(self):
        first = self.prepare(FIRST)
        self.do('install', first)
        self.world['journal'] = json.dumps({'request': {'remote_ip': '192.0.2.77', 'host': HOST, 'uri': '/archive?url=x'}})
        with self.assertRaisesRegex(site.Stop, 'wrong') as found:
            self.do('check', first)
        self.assertNotIn('192.0.2.77', str(found.exception))

    def test_only_a_question_for_this_site_names_its_visitor(self):
        def request(host, logger='http.log.access.log0', **more):
            return {'level': 'info', 'logger': logger, 'msg': 'handled request', 'request': {
                'remote_ip': '192.0.2.77', 'remote_port': '50000', 'client_ip': '192.0.2.77', 'proto': 'HTTP/1.1', 'method': 'GET',
                'host': host, 'uri': '/', 'headers': {}, 'tls': {'resumed': False, 'version': 772, 'server_name': HOST}} | more,
                'bytes_read': 0, 'status': 200}

        def without(message, *keys):
            return {**message, 'request': {key: value for key, value in message['request'].items() if key not in keys}}

        def other(message, **more):
            return {'level': 'info', 'logger': 'tls', 'msg': message, **more}

        remote = {'remote': '192.0.2.77:50000'}
        for line, names in (
                (request('other.example.org'), False), (request(HOST), True), (request(HOST + ':443'), True),
                (request(HOST.upper() + '.'), True), (request('x' + HOST), False), (request(HOST + '.example.org'), False),
                (request('other.example.org', 'http.log.error.cod2_web'), True), (request('192.0.2.10'), False),
                (without(request(HOST), 'remote_ip'), True), (without(request(HOST), 'client_ip'), True),
                (without(request(HOST), 'remote_ip', 'client_ip'), False),
                (other('served key authentication certificate', server_name=HOST, challenge='tls-alpn-01', **remote), False),
                (other('served key authentication', identifier=HOST, challenge='http-01', **remote), False),
                (other('something else', server_name=HOST, **remote), True),
                (other('something else', server_name='other.example.org', **remote), False),
                (other('certificate obtained successfully', identifier=HOST), False),
                (f'text {HOST} "remote_ip" 192.0.2.77', True), (f'text {HOST}', False), ('[1]', False), ('', False)):
            with self.subTest(line=line):
                self.assertEqual(site.names_visitor(line if isinstance(line, str) else json.dumps(line), HOST), names)
        # All of it as check reads it, after its own question.
        first = self.prepare(FIRST)
        self.do('install', first)
        self.world['journal'] = json.dumps(request('other.example.org')) + '\n'
        self.assertIn('ok     the web server\'s messages of the last day name no visitor', self.do('check', first))
        self.do('install', self.prepare(SECOND))
        self.world['journal'] += json.dumps(request(HOST)) + '\n'
        with self.assertRaisesRegex(site.Stop, 'wrong'):
            self.do('check', first)

    def test_the_owner_may_leave_the_main_settings_alone(self):
        first = self.prepare(FIRST, quiet_proxy_errors=False)
        main = self.root / 'etc/caddy/Caddyfile'
        # Then not even log settings of the owner's own are in the way.
        own = MAIN.replace('email', 'log default {\n\t\tlevel WARN\n\t}\n\temail')
        main.write_text(own)
        self.do('install', first)
        self.assertEqual(main.read_text(), own)
        self.assertFalse((self.root / 'etc/caddy/cod2-web-log.caddy').exists())
        said = re.sub(r'\s+', ' ', (first / 'RUNS.txt').read_text())
        self.assertIn("leaves the visitor's address and the file's path in the web server's log", said)
        self.assertNotIn('nothing. No visits', said)
        self.assertIn('by choice', self.do('check', first))
        # The choice belongs to a version, so it comes and goes with it.
        main.write_text(MAIN)
        self.do('install', self.prepare(SECOND))
        self.assertIn('import /etc/caddy/cod2-web-log.caddy', main.read_text())
        self.do('back', first)
        self.assertEqual(main.read_text(), MAIN)

    def test_the_check_shows_the_numbers(self):
        first = self.prepare(FIRST)
        self.do('install', first)
        self.world['counts'] = {'seconds': 90061, 'now': {'connections': 3}, 'most': {'connections': 40},
                                'joins': {'worked': 7, 'password': 2, 'other': 0}, 'errors': {'unexpected': 0}}
        said = self.do('check', first)
        for line in ('1 d 1 h 1 min ago, restarted by the system 2 times', 'connections: 3 now, 40 at most',
                     'joins: 7 worked, 2 password', 'errors: none'):
            self.assertIn(line, said)

    # The shape of a server that has only its main file: a site first, a log inside it, no global block, no import.
    ONE_SITE = '# notes\nshop.example.org {\n\tlog {\n\t\toutput file /var/log/shop.log\n\t}\n\trespond "shop"\n}\n'

    def one_site(self, text=ONE_SITE):
        (self.root / 'etc/caddy/sites-enabled/other').unlink(missing_ok=True)
        folder = self.root / 'etc/caddy/sites-enabled'
        if folder.is_dir():
            folder.rmdir()
        (self.root / 'etc/caddy/Caddyfile').write_text(text)
        return folder, self.root / 'etc/caddy/Caddyfile'

    def test_a_main_file_that_reads_no_folder(self):
        first, second = self.prepare(FIRST), self.prepare(SECOND, quiet_proxy_errors=False)
        # The last line may lack its end, and all of it comes back to the byte.
        for text in (self.ONE_SITE, self.ONE_SITE[:-1]):
            folder, main = self.one_site(text)
            before = self.files()
            self.assertIn('would: make the folder', self.do('install', first, dry=True))
            self.assertEqual((self.files(), folder.exists()), (before, False))
            said = self.do('install', first)
            self.assertIn('at its end: import /etc/caddy/sites-enabled/*', said)
            changed = main.read_text()
            self.assertTrue(changed.endswith('\n}\n\nimport /etc/caddy/sites-enabled/*\n'))
            self.assertIn(text, changed)
            self.assertNotIn('WRONG', self.do('check', first))
            # An update adds no second line, and coming back takes none away.
            self.do('install', second)
            self.assertEqual(main.read_text(), text + '\n' * (text[-1] != '\n') + '\nimport /etc/caddy/sites-enabled/*\n')
            self.do('back', second)
            self.assertEqual(main.read_text(), changed)
            self.do('remove', first)
            self.assertEqual((self.files(), folder.exists()), (before, False))

    def test_a_failure_takes_the_line_and_the_folder_back(self):
        first = self.prepare(FIRST)
        folder, main = self.one_site()
        before = self.files()
        for fault, reason in (('invalid', 'line 7'), ('interferes', 'Another site')):
            self.world[fault] = True
            with self.subTest(fault=fault), self.assertRaisesRegex(site.Stop, reason):
                self.do('install', first)
            self.world[fault] = False
            self.assertEqual((self.files(), folder.exists()), (before, False))

    def test_shifted_group_numbers_are_no_change_and_a_split_group_is_one(self):
        first = self.prepare(FIRST)
        folder, main = self.one_site(self.ONE_SITE.replace('\trespond "shop"\n', '\thandle /a {\n\t}\n\thandle /b {\n\t}\n\thandle {\n\t}\n'))
        before, server = self.files(), FakeServer(site.package_values(first)[0], False, self.root, self.world)
        self.assertIn('"group": "group0"', json.dumps(server.adapt()))
        self.world['splits'] = True
        with self.assertRaisesRegex(site.Stop, 'Another site'):
            self.do('install', first)
        self.assertEqual((self.files(), folder.exists()), (before, False))
        self.world['splits'] = False
        self.do('install', first)
        shop = next(route for each in server.adapt()['apps']['http']['servers'].values() for route in each['routes']
                    if route['match'] == [{'host': ['shop.example.org']}])
        self.assertIn('"group": "group1"', json.dumps(shop))
        self.do('remove', first)
        self.assertEqual((self.files(), folder.exists()), (before, False))

    def test_another_sites_log_is_compared_too(self):
        first = self.prepare(FIRST)
        folder, main = self.one_site()
        before, real = self.files(), FakeServer.adapt

        def adapt(server):
            self.world['loses log'] = bool(server.read(server.site_file()))
            return real(server)

        with patch.object(FakeServer, 'adapt', adapt), self.assertRaisesRegex(site.Stop, 'Another site'):
            self.do('install', first)
        self.assertEqual(self.files(), before)

    def test_what_the_owner_did_since_stays(self):
        first = self.prepare(FIRST)
        folder, main = self.one_site()
        self.do('install', first)
        # Another site below the line.
        more = 'more.example.org {\n\trespond "more"\n}\n'
        main.write_text(main.read_text() + more)
        self.do('off', first)
        self.assertEqual(main.read_text(), self.ONE_SITE + '\n' + more)
        # Another site in the folder is read through that line.
        folder, main = self.one_site()
        self.do('install', self.prepare(SECOND))
        (folder / 'other').write_text(OTHER)
        self.assertIn('goes on reading /etc/caddy/sites-enabled, for: other', self.do('off', first))
        self.assertEqual(main.read_text(), self.ONE_SITE + '\nimport /etc/caddy/sites-enabled/*\n')
        self.assertEqual((folder / 'other').read_text(), OTHER)

    def test_only_the_whole_folder_counts_as_read(self):
        values = {**site.DEFAULTS}
        for text, reads in (('import sites-enabled/*', True), ('  import /etc/caddy/sites-enabled/*  # all', True),
                            ('import ./sites-enabled/*', True), ('import /srv/sites-enabled/*', False),
                            ('import sites-enabled/*.caddy', False), ('#import sites-enabled/*', False)):
            self.assertEqual(site.reads_folder('a {\n}\n' + text + '\n', values), reads, text)

    def test_the_line_in_the_main_settings_comes_and_goes(self):
        line = '\timport /etc/caddy/cod2-web-log.caddy'
        for text in (MAIN, 'import sites-enabled/*\n', '{\n}\nimport sites-enabled/*\n', 'a.example.org {\n\tlog {\n\t}\n}\n'):
            changed = site.with_log(text, line)
            self.assertEqual(changed.count(line), 1)
            self.assertIn(line, site.global_block(changed))
            self.assertEqual(site.with_log(changed, line), changed)
            self.assertEqual(site.without_log(changed, line), text)

    def test_the_settings_say_what_the_relay_takes(self):
        folder = self.prepare(FIRST, announce=['stock=master.example.org:20710'])
        unit = (folder / 'server/relay.service').read_text()
        command = re.search('^ExecStart=(.*)$', unit, re.M)[1].split()
        options = {word for word in command if word.startswith('--')}
        known = set(re.findall(r'add_argument\("(--[a-z0-9-]+)"', (folder / 'relay/game_relay.py').read_text()))
        self.assertLessEqual(options, known)
        for option in ('--any-server', '--server-downloads', '--forward-authorization', '--browser-matches', '--busy-at'):
            self.assertIn(option, options)
        # Servers are asked only when a player refreshes the list.
        self.assertNotIn('--warm-directory', options)
        self.assertIn('StandardError=null', unit)
        # Only what the relay says itself reaches the journal, and it says nothing but places in its code.
        self.assertIn('StandardOutput=journal', unit)
        for name in site.RELAY_FILES:
            said = re.findall(r'^.*\bprint\(.*$', (folder / 'relay' / name).read_text(), re.M)
            self.assertLessEqual({line.strip() for line in said}, {'print(line, flush=True)', 'print(lan.links, flush=True)'})
        caddy = (folder / 'server/site.caddy').read_text()
        relay = re.search('@relay path (.*)', caddy)[1].split()
        self.assertEqual(relay, ['/ping', '/servers', '/route', '/authorize', '/match', '/match/*', '/archive', '/release/*'])
        self.assertIn('--release-files', options)
        self.assertIn('@notpages not path', caddy)
        self.assertEqual(caddy.count('{'), caddy.count('}'))
        # Every module the relay needs is there.
        for name in site.RELAY_FILES:
            for module in re.findall(r'^(?:import|from) ([a-z_]+)', (folder / 'relay' / name).read_text(), re.M):
                if (Path(site.__file__).parent / f'{module}.py').is_file():
                    self.assertIn(f'{module}.py', site.RELAY_FILES)

    def test_steam_is_only_there_when_the_values_say_so(self):
        off, on = self.prepare(FIRST), self.prepare(SECOND, steam_downloads=2)
        texts = [[(folder / name).read_text() for name in ('server/relay.service', 'server/site.caddy', 'RUNS.txt')] for folder in (off, on)]
        self.assertNotIn('steam', ''.join(texts[0][:2]))
        self.assertIn('nothing of Steam', texts[0][2])
        self.assertIn(' --steam-downloads 2 ', texts[1][0])
        self.assertIn(' /steam/*\n', texts[1][1])
        self.assertIn('2 downloads from Steam at once', texts[1][2])

    # The site has its address to itself

    def test_the_ports_open_last_and_close_first(self):
        first = self.prepare(FIRST)
        self.do('install', first)
        self.assertEqual({(name, port) for name, port, _ in self.world['asked'] if name == 'other.example.org'},
                         {('other.example.org', 443), ('other.example.org', 80)})
        self.assertFalse(self.world['asked'][0][2], 'asked before the ports opened')
        self.assertTrue(self.world['asked'][-1][2], 'and again after')
        servers = FakeServer(site.package_values(first)[0], False, self.root, self.world).adapt()['apps']['http']['servers']
        self.assertEqual([(each['listen'], [route['match'][0]['host'] for route in each['routes']]) for each in servers.values()],
                         [([f'{ADDRESS}:443'], [[HOST]]), ([':443'], [['other.example.org']])])
        self.world['rules'].remove(MATCHES)  # By hand, since.
        self.do('install', self.prepare(SECOND))
        self.assertEqual(self.world['rules'], [WEB, MATCHES], 'an update opens what is missing, and nothing twice')
        self.assertEqual(self.current()['opened'], [WEB, MATCHES])
        self.do('back', first)
        self.assertEqual(self.world['rules'], [WEB, MATCHES])
        said = self.do('off', first, dry=True)
        for rule in (WEB, MATCHES):
            self.assertIn(f': ufw delete allow {rule}\n', said)
        self.do('off', first)
        self.assertEqual((self.world['rules'], self.world['exposed']), ([], False))
        # Control: with the ports open and the listener gone, the stand-in does notice.
        self.world['rules'].append(WEB)
        FakeServer(VALUES | site.DEFAULTS, False, self.root, self.world).run('systemctl', 'reload', 'caddy')
        self.assertTrue(self.world['exposed'])

    def test_another_site_at_the_address_stops_it_before_the_ports_open(self):
        first, before = self.prepare(FIRST), self.files()
        for fault, value, reason in (('ignores bind', True, 'asked\\): other.example.org'),
                                     ('answers inside', True, 'asked\\): other.example.org'),
                                     ('answers inside', False, 'asked\\): other.example.org'),
                                     ('extra', b'more', 'asked\\): other.example.org'),
                                     ('twice', True, 'set to listen on 192.0.2.10 alone'),
                                     ('deaf', 443, 'listens on 192.0.2.10 itself, port 443'),
                                     ('deaf', 80, 'listens on 192.0.2.10 itself, port 80')):
            self.world[fault] = value
            self.world['commands'].clear()
            with self.subTest(fault=fault, value=value), self.assertRaisesRegex(site.Stop, reason):
                self.do('install', first)
            self.assertFalse([each for each in self.world['commands'] if each[:2] == ('ufw', 'allow')])
            self.assertEqual((self.files(), self.world['running']), (before, set()))
            del self.world[fault]
        self.do('install', first)
        # Later the check finds the same, and going back to another version stops too.
        self.do('install', self.prepare(SECOND))
        there = self.files()
        self.world['answers inside'] = True
        for command in ('check', 'back'):
            with self.subTest(command=command), self.assertRaises(site.Stop):
                self.do(command, first)
            self.assertEqual(self.files(), there)

    def test_only_what_this_script_opened_is_closed(self):
        first = self.prepare(FIRST)
        for own, opened in ((['80,443/tcp'], [MATCHES]), (['80/tcp', '443'], [MATCHES]), ([f'to {ADDRESS} port 80,443 proto tcp'], [MATCHES]),
                            (['28000:29000/udp'], [WEB]), (["in 80,443/tcp comment 'my web'"], [MATCHES]), (['28960:28970/udp', '80/tcp'], [WEB, MATCHES]),
                            (['in on tailscale0', 'from 10.0.0.0/8', 'from 10.0.0.0/8 to any port 80,443 proto tcp', '443/udp', '80/udp',
                              'in on eth1 to any port 80,443 proto tcp', 'to 192.0.2.11 port 80,443 proto tcp', "'Some App'"], [WEB, MATCHES])):
            with self.subTest(own=own):
                self.world['rules'][:] = own
                said = self.do('install', first)
                self.assertEqual(self.world['rules'], own + opened)
                self.assertEqual('are open already' in said, len(opened) == 1)
                self.assertIn('ok     the firewall lets players in at the web ports', self.do('check', first))
                self.do('remove', first)
                self.assertEqual(self.world['rules'], own)

    def test_a_state_from_before_closes_its_ports(self):
        first = self.prepare(FIRST)
        self.do('install', first)
        state = {key: value for key, value in self.current().items() if key != 'opened'} | {'ports': ['28960-28971']}
        (self.root / 'var/lib/cod2-web/state.json').write_text(json.dumps(state))
        self.world['rules'][:] = ['80,443/tcp', '28960:28971/udp']
        self.do('install', self.prepare(SECOND))
        self.assertEqual(self.world['rules'], ['80,443/tcp', '28960:28971/udp'])
        self.do('off', first)
        self.assertEqual(self.world['rules'], ['80,443/tcp'])

    def test_no_way_back_to_a_version_that_shares_a_listener(self):
        first, second = self.prepare(FIRST), self.prepare(SECOND)
        self.do('install', first)
        self.do('install', second)
        old = self.root / f'srv/cod2-web/releases/{FIRST}/server/site.caddy'
        text = old.read_text()
        old.write_text(text.replace(f'\tbind {ADDRESS}\n', ''))
        there = self.files()
        with self.assertRaisesRegex(site.Stop, 'does not listen on 192.0.2.10 alone'):
            self.do('back', second)
        self.assertEqual(self.files(), there)
        old.write_text(text)
        self.do('back', second)
        self.assertEqual(self.current()['current'], FIRST)

    def test_a_new_address_closes_the_one_before(self):
        self.do('install', self.prepare(FIRST))
        # The stand-in knows one address, so the one before is made up in what was noted.
        old = 'proto tcp to 192.0.2.99 port 80,443'
        self.world['rules'][:] = [old, MATCHES]
        path = self.root / 'var/lib/cod2-web/state.json'
        path.write_text(json.dumps(self.current() | {'opened': [old, MATCHES]}))
        second = self.prepare(SECOND)
        with patch.object(site, 'must_be_right', side_effect=site.Stop('later')), self.assertRaisesRegex(site.Stop, 'later'):
            self.do('install', second)
        self.assertEqual(sorted(self.world['rules']), sorted([old, MATCHES]))
        self.assertIn(f'ufw delete allow {old}', self.do('install', second))
        self.assertEqual(sorted(self.world['rules']), sorted([WEB, MATCHES]))
        self.assertEqual(sorted(self.current()['opened']), sorted([WEB, MATCHES]))

    def test_ports_that_do_not_close_keep_the_listener(self):
        first = self.prepare(FIRST)
        for command in ('off', 'install'):
            self.world['stuck'] = False
            if command == 'off':
                self.do('install', first)
            self.world['stuck'] = True
            wrong = patch.object(site, 'must_be_right', side_effect=site.Stop('later'))
            with self.subTest(command=command), wrong, self.assertRaises(site.Stop):
                self.do(command, first)
            self.assertIn(WEB, self.world['rules'])
            self.assertIn(f'bind {ADDRESS}', (self.root / f'etc/caddy/sites-enabled/{HOST}').read_text())
            self.assertFalse(self.world['exposed'])
            self.world['stuck'] = False
            if command == 'off':
                self.do('remove', first)

    def test_a_site_that_the_owner_bound_there_is_named_and_left_alone(self):
        path, first = self.root / 'etc/caddy/sites-enabled/other', self.prepare(FIRST)
        path.write_text(OTHER.replace('{\n', '{\n\tbind ' + ADDRESS + '\n', 1))
        said = self.do('install', first)
        self.assertIn(f'- other.example.org is bound to {ADDRESS} by the owner', said)
        self.assertNotIn('other.example.org', {name for name, _, _ in self.world['asked']})
        self.assertIn('other.example.org is there too', self.do('check', first))
        self.do('off', first)
        self.assertIn('bind', path.read_text())

    def test_the_listeners_are_read(self):
        read = {'a': {'listen': ['tcp/192.0.2.10:443', 'unix//run/a.sock|0660', '[::1]:8080-8081'], 'routes': [{'match': [{'host': ['a.b']}]}]},
                'b': {'listen': [':80']}}
        server = FakeServer(VALUES | site.DEFAULTS, False, self.root, self.world)
        with patch.object(FakeServer, 'adapt', lambda _: {'apps': {'http': {'servers': read}}}):
            self.assertEqual(list(server.listeners()), [('192.0.2.10', range(443, 444), {'a.b'}), ('[::1]', range(8080, 8082), {'a.b'}),
                                                        ('', range(80, 81), set())])

    def test_another_sites_certificate_rules_are_compared(self):
        first, real = self.prepare(FIRST), FakeServer.adapt

        def adapt(server):
            self.world['issuer'] = 'acme' if server.read(server.site_file()) else 'internal'
            return real(server)

        with patch.object(FakeServer, 'adapt', adapt), self.assertRaisesRegex(site.Stop, 'Another site'):
            self.do('install', first)

    def test_without_ufw_the_firewall_is_left_alone(self):
        first = self.prepare(FIRST)
        self.world['no ufw'] = True
        self.assertIn('ufw is not in use here', self.do('install', first))
        self.assertEqual(self.world['rules'], [])
        self.assertTrue([name for name, _, _ in self.world['asked'] if name == 'other.example.org'])
        self.assertIn('the ports were not looked at', self.do('check', first))

    def test_the_dry_run_says_the_firewall_lines(self):
        first = self.prepare(FIRST)
        said = self.do('install', first, dry=True)
        web, asks = said.index('would: add the site to the web server'), said.index(f'would: ask at {ADDRESS}, on ports 443 and 80')
        opens = said.index(f'would: open TCP 80 and 443 of this address only: ufw allow {WEB}\n')
        self.assertLess(web, asks)
        self.assertLess(asks, opens)
        self.assertLess(opens, said.index(f'only: ufw allow {MATCHES}\n'))
        self.assertIn('other.example.org. None may answer', said)
        self.assertEqual((self.world['asked'], self.world['rules']), ([], []))
        listed = (first / 'RUNS.txt').read_text()
        self.assertIn(f'    ufw allow {WEB}\n    ufw allow {MATCHES}\n', listed)
        self.assertNotIn('open already\n', listed)

    def test_the_question_itself(self):
        """Real connections, to programs of this test on this computer only."""
        key, made = self.tmp / 'key.pem', self.tmp / 'made.pem'
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '1', '-subj', '/CN=site',
                        '-keyout', key, '-out', made], check=True, capture_output=True)
        default = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        default.load_cert_chain(made, key)
        default.sni_callback = lambda link, name, _: \
            None if name in ('other.example.org', HOST) else ssl.ALERT_DESCRIPTION_UNRECOGNIZED_NAME

        def serve(listener, secure):
            while True:
                try:
                    link = listener.accept()[0]
                except OSError:
                    return
                try:
                    link = default.wrap_socket(link, server_side=True) if secure else link
                    asked = link.recv(4096).decode()
                    host = re.search('Host: (.*)\r', asked)[1]
                    body = b'' if host.endswith('.invalid') else f'page of {host}'.encode()
                    link.sendall(f'HTTP/1.1 200 OK\r\nServer: Caddy\r\nContent-Length: {len(body)}\r\n\r\n'.encode() + body)
                    link.close()
                except OSError:
                    link.close()

        ports = []
        for secure in (True, False):
            listener = socket.create_server(('127.0.0.1', 0))
            self.addCleanup(listener.close)
            threading.Thread(target=serve, args=(listener, secure), daemon=True).start()
            ports.append(listener.getsockname()[1])
        page = (200, [('content-length', '25'), ('server', 'Caddy')], b'page of NAME')
        for port, shown in ((ports[0], 'other.example.org'), (ports[0], HOST), (ports[1], None)):
            self.assertEqual(site.ask_at('127.0.0.1', port, 'other.example.org', shown), page)
        self.assertFalse(site.nothing(page))
        self.assertIsNone(site.ask_at('127.0.0.1', ports[0], 'nobody.invalid', 'nobody.invalid'))
        for port, shown in ((ports[0], HOST), (ports[1], None)):
            self.assertTrue(site.nothing(site.ask_at('127.0.0.1', port, 'nobody.invalid', shown)))
        self.assertFalse(site.nothing((200, [('set-cookie', 'a')], b'')))
        self.assertFalse(site.nothing((401, [('server', 'Caddy')], b'')))
        with self.assertRaises(ConnectionRefusedError), socket.create_server(('127.0.0.1', 0)) as closed:
            port = closed.getsockname()[1]
            closed.close()
            site.ask_at('127.0.0.1', port, 'other.example.org', None)

    def test_the_owners_choice_has_to_be_made(self):
        given = self.tmp / 'values.json'
        given.write_text(json.dumps({key: value for key, value in VALUES.items() if key != 'quiet_proxy_errors'}))
        out = self.tmp / 'out'
        with self.assertRaisesRegex(ValueError, '^quiet_proxy_errors: the owner of the server decides'):
            site.prepare(SimpleNamespace(values=given, site=self.tmp, runtime=self.tmp, out=out, revision=FIRST))
        self.assertFalse(out.exists())

    def test_wrong_values_are_refused(self):
        for values in ({'address': '192.168.1.4'}, {'host': 'play'}, {'match_ports': '80-90'}, {'busy_at': 0},
                       {'folder': '/srv/a b'}, {'masters': ['x; reboot:1']}, {'zpam': 'yes'}, {'steam_downloads': True}, {'quiet_proxy_errors': None}, {'unknown': 1}):
            given = self.tmp / 'wrong.json'
            given.write_text(json.dumps({**VALUES, **values}))
            with self.subTest(values=values), self.assertRaises(ValueError):
                site.values_from(given)


if __name__ == '__main__':
    unittest.main()
