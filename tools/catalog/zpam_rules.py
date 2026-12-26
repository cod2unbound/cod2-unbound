#!/usr/bin/env python3
"""Does a new zPAM version force other client settings than the newest one in ConfigRulesets.json?

zpam_rules.py [VERSION]   without a version: the newest tag. Reads the scripts from GitHub as text; nothing is run.
Same settings: add the version to "alsoVersions" of its ruleset. Different ones: it needs a ruleset of its own."""
import base64, json, os, re, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

API = "https://api.github.com/repos/eyza-cod2/zpam3/"
RULES = Path(__file__).resolve().parents[2] / "launcher/Resources/ConfigRulesets.json"
FORCED = re.compile(r'setClientCvar2?\s*\(\s*"([A-Za-z0-9_]+)"\s*,\s*([^;\n]{0,80})|setCvar\s*\(\s*"(g_competitive)"\s*,\s*([^;\n]{0,20})')


def ask(path):
    headers = {"Accept": "application/vnd.github+json"}
    if token := os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + token
    with urllib.request.urlopen(urllib.request.Request(API + path, headers=headers), timeout=30) as answer:
        return json.load(answer)


def scripts(version):
    tree = ask(f"git/trees/{version}?recursive=1")
    if tree["truncated"]:
        sys.exit(f"GitHub cut the list of files of {version}")
    return {item["path"]: item["sha"] for item in tree["tree"] if item["type"] == "blob" and item["path"].endswith((".gsc", ".menu", ".cfg"))}


def forced(files, texts):
    return {(path.rsplit("/", 1)[-1], m[1] or m[3], (m[2] or m[4] or "").strip())
            for path, sha in files.items() if sha in texts for m in FORCED.finditer(texts[sha]) if not (m[1] or "").startswith("ui_")}


def main():
    number = lambda text: tuple(map(int, text.split(".")))
    known = [v for item in json.loads(RULES.read_text())["rulesets"] if item["id"].startswith("zpam-")
             for v in [item["version"], *item.get("alsoVersions", [])]]
    tags = [tag["name"] for tag in ask("tags?per_page=30") if re.fullmatch(r"\d+\.\d+", tag["name"])]
    new = sys.argv[1] if len(sys.argv) > 1 else max(tags, key=number)
    if new in known:
        print(f"{new} is known already"); return 0
    old = max((v for v in known if number(v)[0] == number(new)[0]), key=number, default=max(known, key=number))
    before, after = scripts(old), scripts(new)
    changed = set(before.values()) ^ set(after.values())
    with ThreadPoolExecutor(6) as pool:
        texts = dict(pool.map(lambda sha: (sha, base64.b64decode(ask("git/blobs/" + sha)["content"]).decode("latin-1")), changed))
    a, b = forced(before, texts), forced(after, texts)
    print(f"{old} to {new}: {len(changed)} script files differ, {len(b - a)} settings added or changed, {len(a - b)} gone")
    for sign, items in (("+", b - a), ("-", a - b)):
        for item in sorted(items):
            print(" ", sign, *item)
    return 1 if a != b else 0


if __name__ == "__main__":
    sys.exit(main())
