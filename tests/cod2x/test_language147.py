"""A fake translation service, local files and no account or game data."""
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import zipfile
from http.server import BaseHTTPRequestHandler, HTTPServer

probe = Path(sys.argv[1]).resolve()
calls = []
reply = "normal"


class StandIn(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        data = self.rfile.read(int(self.headers['Content-Length']))
        calls.append((self.path, data))
        response = b'{}'
        if self.path.endswith('/language-files'):
            manifest = json.loads(data)
            keys = [f['key'] for f in manifest['files'] if f['path'].startswith('fonts/')]
            if reply == 'invalid':
                keys.append(None)
            if reply == 'withdraw':
                settings.write_text('{"shareCoD2xTranslations":false}')
            if reply == 'unknown':
                keys.extend(('unknown', 'old build key which exceeds the local key length'))
            response = json.dumps({'wanted': keys + keys}).encode()
        self.send_response(503 if reply == 'fail' and self.path.endswith('/upload') else 200)
        self.send_header('Content-Length', str(len(response)))
        self.end_headers()
        self.wfile.write(response)


with tempfile.TemporaryDirectory() as work, HTTPServer(('127.0.0.1', 0), StandIn) as server:
    root = Path(work)
    main = root / 'main'
    main.mkdir()
    with zipfile.ZipFile(main / 'localized_polish_iw00.iwd', 'w') as archive:
        archive.writestr('localizedstrings/test.str', b'example')
        archive.writestr('fonts/polish/big', b'synthetic data', zipfile.ZIP_DEFLATED)
        archive.writestr('images/gamefonts1.iwi', b'dummy')
        archive.writestr('players/profile/config_mp.cfg', b'excluded')
        archive.writestr('fonts/../config_mp.cfg', b'excluded')
        archive.writestr('fonts/oversized', bytes(4 * 1024 * 1024 + 1), zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(main / 'localized_CoD2x_01.iwd', 'w') as archive:
        archive.writestr('fonts/a', b'excluded')
    (main / 'localized_alias.iwd').symlink_to('localized_polish_iw00.iwd')
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    url = f'http://127.0.0.1:{server.server_port}'
    settings = root / 'launcher-settings.json'
    environment = {
        'COD2_UNBOUND_LANGUAGE_SETTINGS': str(settings),
        'HOME': work, 'CFFIXED_USER_HOME': work, 'NO_PROXY': '*',
        'COD2X_TEST_SERVICE_URL': url, 'COD2X_TEST_UPDATER_ADDRESS': '127.0.0.1:9',
        'COD2X_TEST_UPDATER_URL': url + '/api/updater/check',
        'COD2_UNBOUND_COD2X_REPORTS': '1',
        'COD2_UNBOUND_LANGUAGE_INSTALL_ID': '11111111-2222-3333-4444-555555555555',
        'COD2_UNBOUND_SYSTEM_LANGUAGE': 'pl',
    }

    def run(consent, expected, endpoint=url):
        env = dict(environment, COD2X_TEST_LANGUAGE_URL=endpoint)
        if consent is not None:
            env['COD2_UNBOUND_COD2X_LANGUAGES'] = consent
        subprocess.run([probe, str(expected)], env=env, cwd=work, timeout=12, check=True)

    try:
        for answer in (None, '', '0', 'true', '11'):
            run(answer, 0)
        run('1', 0, url + '/other')
        run('1', 0, 'http://127.0.0.1:99@invalid')
        assert not calls and not (root / '.cod2x-language-test').exists()
        run('1', 1)  # No saved answer.
        settings.write_text(json.dumps({'shareCoD2xTranslations': True, 'translationInstallId': 'other'}))
        run('1', 1)
        assert not calls
        choice = json.dumps({'shareCoD2xTranslations': True,
                             'translationInstallId': environment['COD2_UNBOUND_LANGUAGE_INSTALL_ID']})
        for rejected in (choice[:-1], choice + '{}', choice + '\0', choice.replace('true', '1'),
                         choice.replace('true', 'false')):
            settings.write_text(rejected)
            run('1', 1)
        assert not calls
        settings.write_text(choice)
        reply = 'withdraw'
        run('1', 1)
        assert len(calls) == 1 and not (root / '.cod2x-language-test').exists()
        settings.write_text(choice)
        calls.clear()
        reply = 'invalid'
        run('1', 1)
        assert len(calls) == 1
        reply = 'fail'
        run('1', 1)
        assert len(calls) == 3 and not (root / '.cod2x-language-test').exists()
        reply = 'unknown'
        run('1', 1)
        run('1', 1)
        assert len(calls) == 5
        manifest = json.loads(calls[-2][1])
        assert set(manifest) == {'version', 'language', 'systemLanguage', 'installId', 'hwid2', 'iwds', 'files'}
        assert manifest['iwds'] == ['localized_polish_iw00.iwd']
        assert manifest['language'] == 'polish' and manifest['systemLanguage'] == 'pl'
        assert len(manifest['files']) == 3 and b'excluded' not in calls[-2][1]
        assert calls[-1][0] == '/api/telemetry/language-files/upload'
        with zipfile.ZipFile(io.BytesIO(calls[-1][1])) as upload:
            assert upload.namelist() == ['localized_polish_iw00.iwd/fonts/polish/big']
            assert upload.read(upload.namelist()[0]) == b'synthetic data'
        print('Language consent, local inventory, requested ZIP, failure and delivery cache passed')
    finally:
        server.shutdown()
        thread.join()
