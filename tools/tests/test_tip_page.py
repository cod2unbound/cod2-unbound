#!/usr/bin/env python3
"""The tip page: one address and one wording in the three launchers, the README and the Sponsor button, and
nothing anywhere while there is no address."""
import pathlib
import re
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
SWIFT = "launcher/Presentation.swift"
SHARP = "dotnet/CoD2Unbound.Core/TipPage.cs"
PAGE = "src/web/launcher/src/lib/tips.ts"
ADDRESS = re.compile(r"https://ko-fi\.com/[A-Za-z0-9_]+")
OWN = {SWIFT, SHARP, PAGE, "README.md", "tools/tests/test_tip_page.py"}


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def one(pattern, text):
    found = re.findall(pattern, text)
    assert len(found) == 1, (pattern, found)
    return found[0]


class TipPage(unittest.TestCase):
    def setUp(self):
        self.swift = re.search(r"\nenum TipPage \{.*?\n\}\n", read(SWIFT), re.S).group()
        self.sharp, self.page = read(SHARP), read(PAGE)
        self.address = one(r'static let address = "(.*)"', self.swift)

    def test_one_address(self):
        self.assertEqual(self.address, one(r'const string Address = "(.*)";', self.sharp))
        self.assertEqual(self.address, one(r'const address: string = "(.*)"', self.page))
        self.assertTrue(self.address == "" or ADDRESS.fullmatch(self.address), self.address)

    def test_one_wording(self):
        body = one(r'static let body = "(.*)"', self.swift)
        parts = [one(rf'const string {name} = "(.*)";', self.sharp) for name in ("BeforeLink", "LinkText", "AfterLink")]
        self.assertEqual(body, "".join(parts))
        self.assertEqual(parts, [one(rf'\b{name}: "(.*)",', self.page) for name in ("before", "link", "after")])
        for swift, sharp, page in (("title", "Title", "title"), ("action", "Action", "action")):
            words = one(rf'static let {swift} = "(.*)"', self.swift)
            self.assertEqual(words, one(rf'const string {sharp} = "(.*)";', self.sharp))
            self.assertEqual(words, one(rf'\b{page}: "(.*)",', self.page))
        self.assertIn(f'text.range(of: "{parts[1]}")', self.swift)

    def test_shown_only_with_an_address(self):
        for name, gate, count in (
            ("launcher/SettingsPanes.swift", "if let link = TipPage.link {", 1),
            ("launcher/HomeView.swift", "if let link = TipPage.link {", 1),
            ("launcher/ModelUsage.swift", "TipPage.link == nil ? [] : [TipPage.contact]", 1),
            ("dotnet/CoD2Unbound.Windows/Views/SettingsPage.About.cs", "if (TipPage.Link is { } tip)", 1),
            ("dotnet/CoD2Unbound.Windows/Views/HomePage.News.cs", "if (TipPage.Link is { } tip)", 1),
            ("dotnet/CoD2Unbound.Windows/Views/SettingsPage.xaml.cs", "if (TipPage.Link is not null)", 1),
            ("src/web/launcher/src/components/settings.tsx", "{tips.page !== null && (", 1),
            ("src/web/launcher/src/components/help.tsx", "{tips.page !== null && (", 1),
            ("src/web/launcher/src/lib/contacts.ts", "tips.page === null ? [] : [tips.contact]", 1),
        ):
            self.assertEqual(read(name).count(gate), count, name)

    def test_nowhere_else(self):
        files = subprocess.check_output(["git", "ls-files", "-z", "launcher", "dotnet", "src/web/launcher/src", "docs", "README.md", ".github"],
                                        cwd=ROOT, text=True).split("\0")
        for name in filter(None, files):
            path = ROOT / name
            if name in OWN or name.startswith("dotnet/CoD2Unbound.Core.Tests/") or not path.is_file():
                continue
            self.assertNotRegex(path.read_text(encoding="utf-8", errors="ignore"), ADDRESS, name)

    def test_readme_and_sponsor_button(self):
        funding = ROOT / ".github/FUNDING.yml"
        named = re.findall(r"^ko_fi: (\S+)$", funding.read_text(encoding="utf-8"), re.M) if funding.exists() else []
        self.assertEqual(ADDRESS.findall(read("README.md")), [self.address] if self.address else [])
        self.assertEqual(named, [self.address.rsplit("/", 1)[1]] if self.address else [])


if __name__ == "__main__":
    unittest.main()
