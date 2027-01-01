"""Bind the one-command check to the experimental x64 executable."""
import argparse
import hashlib
from pathlib import Path
import re

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("probe", type=Path)
parser.add_argument("folder", type=Path)
args = parser.parse_args()
binary = args.probe.read_bytes()
if not re.search(rb"A=v0\.6\.3 C=[a-f0-9]{40}\+ticks D=[a-f0-9]{40}\+phase QPC_Hz=", binary):
    parser.error("Build the experimental probe with --qpc first")
args.folder.mkdir()
(args.folder / "frame-wait.exe").write_bytes(binary)
script = Path(__file__).with_name("Run.ps1").read_text(encoding="ascii")
(args.folder / "Run.ps1").write_text(script.replace("PROBE_SHA256", hashlib.sha256(binary).hexdigest()),
                                    encoding="ascii", newline="\r\n")
