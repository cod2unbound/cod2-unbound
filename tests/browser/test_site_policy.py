"""The content policy of the site: only a page's own scripts run, and it reaches nothing it doesn't need."""
import base64
import hashlib
from pathlib import Path
import re
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/web'))
import site_policy

PAGES = [ROOT / 'src/web/shell.html', ROOT / 'src/web/launcher/dist/index.html']


def rules(policy):
    return {name: sources for name, *sources in (rule.split() for rule in policy.split('; '))}


class SitePolicy(unittest.TestCase):
    def test_a_page_names_its_own_scripts_only(self):
        page = ('<script src="a.js"></script><script>one()</script><!-- <script>old()</script> -->'
                '<script type="module">two()\r\nthree()</script><template><script>never()</script></template>')
        self.assertEqual(list(site_policy.inline_scripts(page)), ['one()', 'two()\nthree()'])
        digest = base64.b64encode(hashlib.sha256(b'one()').digest()).decode()
        self.assertIn(f"'sha256-{digest}'", rules(site_policy.policy(page))['script-src'])

    def test_nothing_is_open(self):
        policy = rules(site_policy.policy())
        self.assertEqual(policy['default-src'], ["'none'"])
        self.assertEqual(policy['script-src'], ["'self'", 'blob:', "'wasm-unsafe-eval'"])
        self.assertEqual(policy['connect-src'], ["'self'", 'https:', 'wss:'])
        self.assertEqual(rules(site_policy.policy(local=True))['connect-src'], ["'self'", 'https:', 'wss:', 'http:', 'ws:'])
        for name in ('base-uri', 'form-action'):
            self.assertEqual(policy[name], ["'none'"])
        for sources in policy.values():
            self.assertNotIn('*', sources)
            self.assertNotIn("'unsafe-eval'", sources)
        self.assertNotIn("'unsafe-inline'", policy['script-src'])

    def test_the_pages_have_no_inline_event_code(self):
        # The policy cannot allow it without allowing every inline script.
        for page in PAGES:
            text = re.sub(r'<script\b.*?</script>', '', page.read_text(), flags=re.S)
            self.assertEqual(re.findall(r'<[^>]*\s(on[a-z]+)\s*=', text), [], page)
            self.assertNotIn('javascript:', text)
            self.assertTrue(list(site_policy.inline_scripts(page.read_text())), page)

    def test_settings_for_the_site(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'stock').mkdir()
            (root / 'cod2x').mkdir()
            (root / 'index.html').write_text('<script>home()</script>')
            for edition in ('stock', 'cod2x'):
                (root / edition / 'cod2.html').write_text('<script>game()</script>')
            settings = site_policy.caddy(site_policy.site(root))
        lines = settings.split('\n')
        self.assertEqual(len(lines), 6)
        self.assertEqual(lines[0], '@notpages not path /cod2x/cod2.html /index.html / /stock/cod2.html')
        self.assertEqual(lines[1], f'header @notpages Content-Security-Policy "{site_policy.policy()}"')
        self.assertIn('@page1 path /cod2x/cod2.html /stock/cod2.html', lines)
        self.assertIn('@page2 path /index.html /', lines)
        self.assertEqual(settings.count('"'), 6)
        with tempfile.TemporaryDirectory() as empty, self.assertRaises(ValueError):
            site_policy.site(empty)


if __name__ == '__main__':
    unittest.main()
