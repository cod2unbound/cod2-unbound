"""The site's server script against a made-up server in a temporary folder. Nothing is installed or contacted."""
import io
import json
from contextlib import redirect_stdout
from pathlib import Path
import re
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/web'))
import site_server as site

HOST = 'play.example.org'
# The script takes public addresses only, so no documentation address passes. Nothing here is contacted.
VALUES = {'host': HOST, 'address': '1.1.1.1', 'python': sys.executable, 'quiet_proxy_errors': True}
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
        return {'logging': {'logs': logs}, 'apps': {'http': {'servers': {'srv0': {
            'listen': [':443'], 'routes': routes, 'logs': {'logger_names': {HOST: ['cod2_web']}, 'skip_hosts': ['x']}}}}}}

    def run(self, *command, check=True):
        self.world['commands'].append(command)
        name, action = command[0], command[1]
        if name == 'caddy' and action == 'adapt':
            return json.dumps(self.adapt())
        if name == 'caddy' and self.world.get('invalid') and self.read(self.site_file()):
            raise site.Stop('caddy validate failed: line 7')
        if name == 'systemctl' and action == 'reload':
            self.world['loaded'] = self.saved()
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
        if name == 'ss':
            return 'UNCONN 0 0 0.0.0.0:%d 0.0.0.0:*\n' % self.world.get('port', 53)
        if name == 'ufw' and action == 'status':
            return 'Status: active'
        if name == 'ufw':
            self.world['open'] = command[1] == 'allow'
        if name == 'journalctl':
            return self.world.get('journal', '')
        return ''

    def counts(self, revision):
        return self.world.get('counts')

    def answers(self, revision):
        return site.service_name(revision) in self.world['running'] and not self.world.get('silent')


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
        self.world = {'commands': [], 'running': set()}
        for name, stand_in in ((('shutil', 'which'), lambda name: name), (('time', 'sleep'), lambda _: None),
                               (('served',), lambda server, revision: iter(()))):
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
        self.assertTrue(self.world['open'])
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
        self.assertFalse(self.world['open'])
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
            self.assertFalse(self.world.get('open'), fault)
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
        shop = next(route for route in server.adapt()['apps']['http']['servers']['srv0']['routes']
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
        self.assertEqual(relay, ['/ping', '/servers', '/route', '/authorize', '/match', '/archive', '/release/*'])
        self.assertIn('--release-files', options)
        self.assertIn('@notpages not path', caddy)
        self.assertEqual(caddy.count('{'), caddy.count('}'))
        # Every module the relay needs is there.
        for name in site.RELAY_FILES:
            for module in re.findall(r'^(?:import|from) ([a-z_]+)', (folder / 'relay' / name).read_text(), re.M):
                if (Path(site.__file__).parent / f'{module}.py').is_file():
                    self.assertIn(f'{module}.py', site.RELAY_FILES)

    def test_the_owners_choice_has_to_be_made(self):
        given = self.tmp / 'values.json'
        given.write_text(json.dumps({key: value for key, value in VALUES.items() if key != 'quiet_proxy_errors'}))
        out = self.tmp / 'out'
        with self.assertRaisesRegex(ValueError, '^quiet_proxy_errors: the owner of the server decides'):
            site.prepare(SimpleNamespace(values=given, site=self.tmp, runtime=self.tmp, out=out, revision=FIRST))
        self.assertFalse(out.exists())

    def test_wrong_values_are_refused(self):
        for values in ({'address': '192.168.1.4'}, {'host': 'play'}, {'match_ports': '80-90'}, {'busy_at': 0},
                       {'folder': '/srv/a b'}, {'masters': ['x; reboot:1']}, {'zpam': 'yes'}, {'quiet_proxy_errors': None}, {'unknown': 1}):
            given = self.tmp / 'wrong.json'
            given.write_text(json.dumps({**VALUES, **values}))
            with self.subTest(values=values), self.assertRaises(ValueError):
                site.values_from(given)


if __name__ == '__main__':
    unittest.main()
