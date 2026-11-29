"""Print the product version for a checkout or a source archive."""

import argparse
from pathlib import Path
import re
import subprocess


def build_version(root):
    base = (root / "RELEASE_VERSION").read_text(encoding="ascii").strip()
    if not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}", base):
        raise ValueError("RELEASE_VERSION must contain major.minor.patch")
    if (root / ".git").exists():
        try:
            description = subprocess.check_output(
                ["git", "-C", str(root), "describe", "--tags", "--long", "--abbrev=8",
                 "--match", "v[0-9]*.[0-9]*.[0-9]*"],
                text=True, stderr=subprocess.DEVNULL,
            ).strip()
        except (OSError, subprocess.CalledProcessError):
            description = ""
        match = re.fullmatch(r"v([0-9]+\.[0-9]+\.[0-9]+)-([0-9]+)-(g[0-9a-f]{8,40})", description)
        if match:
            version, count, commit = match.groups()
            return version if count == "0" else f"{version}+{count}.{commit}"
    return f"{base}+unknown"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    print(build_version(parser.parse_args().root))
