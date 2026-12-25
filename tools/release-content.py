"""Check a release payload directory, ZIP archive or mounted macOS disk image."""

import argparse
from contextlib import contextmanager
import getpass
import hashlib
import io
from itertools import chain
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import subprocess
import sys
import tempfile
import zipfile

from release_components import disk_image_components, report_components

RULES = Path(__file__).with_name("release-content-rules.json")
MEMBER_LIMIT = 512 * 1024 * 1024
# A folder with one of these is a page of the browser version, its sources or a build.
PAGE_FILES = {"shell.html", "cod2.html", "home.js"}
UTF16_ASCII = re.compile(rb"(?:[\x20-\x7e]\x00){4,}|(?:\x00[\x20-\x7e]){4,}")


def in_pages(names):
    """The files inside a page's folder, at any depth."""
    names = [PurePosixPath(name) for name in names]
    pages = {name.parent for name in names if name.name in PAGE_FILES}
    return {name.as_posix() for name in names if not pages.isdisjoint(name.parents)}


def media(data):
    """A picture, sound, film or model by its first bytes, whatever its name."""
    return (data.startswith((b"\x89PNG\r\n", b"\xff\xd8\xff", b"GIF8", b"DDS ", b"IWi", b"II*\x00", b"MM\x00*", b"OggS", b"ID3",
                             b"fLaC", b"glTF", b"BIK", b"\x1aE\xdf\xa3"))
            or data[4:8] == b"ftyp" or data.startswith(b"RIFF") and data[8:12] in (b"WEBP", b"WAVE", b"AVI "))


def pe_wrapper(data):
    """Return the mapped Inno Setup PE. Its appended payload is scanned before compilation."""
    if len(data) < 64 or not data.startswith(b"MZ"):
        raise ValueError("Expected an Inno Setup PE wrapper")
    header, = struct.unpack_from("<I", data, 0x3C)
    if header + 24 > len(data) or data[header:header + 4] != b"PE\x00\x00":
        raise ValueError("Invalid Inno Setup PE header")
    sections, = struct.unpack_from("<H", data, header + 6)
    optional, = struct.unpack_from("<H", data, header + 20)
    table = header + 24 + optional
    end = table + 40 * sections
    if not sections or end > len(data):
        raise ValueError("Invalid Inno Setup PE sections")
    for section in range(table, end, 40):
        size, offset = struct.unpack_from("<II", data, section + 16)
        if size:
            end = max(end, offset + size)
    if end > len(data):
        raise ValueError("Truncated Inno Setup PE section")
    return data[:end]


def key_shaped(pattern, data, ignored=(), fixture_keys=()):
    for match in pattern.finditer(data):
        candidate = match.group().upper().replace(b"-", b"").replace(b" ", b"")
        if fixture_keys and hashlib.sha256(candidate).hexdigest() in fixture_keys:
            continue
        if len(match.group()) != len(candidate) or (candidate == match.group() and not candidate.isdigit()):
            if not ignored or hashlib.sha256(candidate).hexdigest() not in ignored:
                return True
        # Unlabelled decimal constants and lowercase identifiers are common
        # in runtimes. A valid key in either spelling still has its CRC.
        checksum = 0
        for value in candidate[:16]:
            checksum ^= value
            for _ in range(8):
                checksum = (checksum >> 1) ^ (0xa001 if checksum & 1 else 0)
        if checksum == int(candidate[16:], 16):
            return True
    return False


class Gate:
    def __init__(self, rules, fixture=False, require_publisher=False, build_users=()):
        self.rules = rules
        self.fixture = fixture
        self.require_publisher = require_publisher
        self.files = 0
        self.findings = []
        self.names = {
            rule: re.compile("|".join(rules[key]), re.IGNORECASE)
            for key, rule in (("game_names", "game-file"), ("environment_files", "environment-file"),
                              ("private_key_files", "private-key-file"))
        }
        self.media_names = re.compile("|".join(rules["media_files"]), re.IGNORECASE)
        self.contents = {
            rule: re.compile("|".join(rules[key]).encode(), re.IGNORECASE if rule in
                             {"cd-key-assignment", "personal-path"} else 0)
            for key, rule in (("private_key", "private-key"), ("cd_key", "cd-key"),
                              ("cd_key_assignment", "cd-key-assignment"), ("personal_path", "personal-path"))
        }
        self.markers = re.compile("|".join(rules["fixture_code"]).encode())
        engine_markers = rules.get("engine_fixture_code")
        self.engine_markers = re.compile("|".join(engine_markers).encode()) if engine_markers else None
        words = {name for name in build_users if len(name) >= 3 and name.lower() not in {"root", "admin", "administrator"}}
        names = "|".join(re.escape(name) for name in sorted(words))
        self.user = re.compile(fr"(?<![\w-])(?:{names})(?![\w-])".encode(), re.IGNORECASE) if names else None

    def issue(self, rule, location):
        # Diagnostics describe where to look and never include matched contents.
        self.findings.append((rule, location))

    def content(self, location, data, launcher=False, ignored_keys=(), fixture_keys=(), sample_paths=()):
        remaining = set(self.contents)
        marker = launcher and not self.fixture
        user = self.user
        wide = (value.group()[::2] if value.group()[0] else value.group()[1::2]
                for value in UTF16_ASCII.finditer(data))
        for fragment in chain((data,), wide):
            for rule in tuple(sorted(remaining)):
                pattern = self.contents[rule]
                if rule == "cd-key":
                    found = key_shaped(pattern, fragment, ignored_keys, fixture_keys)
                elif rule == "personal-path" and sample_paths:
                    found = any(match[0].lower() not in sample_paths for match in pattern.finditer(fragment))
                else:
                    found = pattern.search(fragment)
                if found:
                    self.issue(rule, location)
                    remaining.remove(rule)
            if user and user.search(fragment):
                self.issue("build-user", location)
                user = None
            if marker and self.markers.search(fragment):
                self.issue("fixture-code", location)
                marker = False

    def entry(self, location, name, stream, size, depth, inno_wrapper=False, page=False):
        self.files += 1
        leaf = PurePosixPath(name).name
        for rule, pattern in self.names.items():
            if pattern.search(leaf):
                self.issue(rule, location)
                return
        self.content(location, name.encode())
        if size > MEMBER_LIMIT:
            self.issue("size-limit", location)
            return
        data = stream.read(MEMBER_LIMIT + 1)
        if len(data) != size:
            self.issue("unreadable-size", location)
            return
        digest = hashlib.sha256(data).hexdigest()
        if digest in self.rules["stock_sha256"]:
            self.issue("game-digest", location)
            return
        if page and (self.media_names.search(leaf) or media(data)) and digest not in self.rules["page_media_sha256"]:
            self.issue("page-media", location)
        if inno_wrapper:
            data = pe_wrapper(data)
        if data.startswith((b"PK\x03\x04", b"PK\x05\x06")) or leaf.lower().endswith(".zip"):
            with zipfile.ZipFile(io.BytesIO(data)) as archive:
                self.archive(archive, location, depth + 1, page)
            return
        program = leaf.lower()
        launcher = program in self.rules["fixture_launchers"]
        fixture_keys = self.rules["fixture_key_sha256"].get(program, ()) if self.fixture else ()
        if (not self.fixture and program.endswith(".exe") and self.engine_markers and
                self.engine_markers.search(data)):
            self.issue("fixture-code", location)
        # A public program may carry its own sample paths.
        sample_paths = self.rules.get("sample_personal_paths", {}).get(program, ())
        self.content(location, data, launcher=launcher,
                     ignored_keys=self.rules["non_key_sha256"].get(program, ()),
                     fixture_keys=fixture_keys,
                     sample_paths=tuple(path.lower().encode() for path in sample_paths))
        if (self.require_publisher and program == "cod2unbound.windows.dll" and
                b"UpdatePublisherRules" not in data):
            self.issue("publisher-identity", location)

    def archive(self, archive, prefix="", depth=0, page=False):
        if depth > 5:
            self.issue("archive-depth", prefix)
            return
        pages = in_pages(archive.namelist())
        for member in archive.infolist():
            if not member.is_dir():
                location = f"{prefix}!{member.filename}" if prefix else member.filename
                with archive.open(member) as stream:
                    self.entry(location, member.filename, stream, member.file_size, depth,
                               page=page or PurePosixPath(member.filename).as_posix() in pages)

    def path(self, path, inno_wrapper=False):
        if inno_wrapper:
            with path.open("rb") as stream:
                self.entry(path.name, path.name, stream, path.stat().st_size, 0, inno_wrapper=True)
            return
        if path.is_dir():
            children = {child.relative_to(path).as_posix(): child for child in sorted(path.rglob("*"))}
            if (path / "shell.html").is_file():
                # Packages for building the launcher lie beside its sources and never leave this computer.
                children = {name: child for name, child in children.items() if "node_modules" not in PurePosixPath(name).parts}
            pages = in_pages(children)
            for name, child in children.items():
                if child.is_symlink():
                    data = str(child.readlink()).encode()
                    self.entry(name, name, io.BytesIO(data), len(data), 0, page=name in pages)
                elif stat.S_ISREG(child.stat().st_mode):
                    with child.open("rb") as stream:
                        self.entry(name, name, stream, child.stat().st_size, 0, page=name in pages)
        elif path.suffix.lower() == ".zip":
            with zipfile.ZipFile(path) as archive:
                self.archive(archive)
        else:
            with path.open("rb") as stream:
                self.entry(path.name, path.name, stream, path.stat().st_size, 0)


@contextmanager
def disk_image(path):
    with tempfile.TemporaryDirectory(prefix="release-content-") as mount:
        command = ["hdiutil", "attach", "-readonly", "-nobrowse", "-noautoopen", "-mountpoint", mount, str(path)]
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
        try:
            yield Path(mount)
        finally:
            subprocess.run(["hdiutil", "detach", mount], check=True, stdout=subprocess.DEVNULL)


def require_clean(paths, *, rules=RULES, fixture=False, require_publisher=False, build_users=(), inno_wrapper=False,
                  components=None):
    gate = Gate(json.loads(rules.read_text()), fixture, require_publisher, build_users)
    for path in paths:
        if inno_wrapper:
            gate.path(path, inno_wrapper=True)
        elif path.suffix.lower() == ".dmg":
            with disk_image(path) as volume:
                gate.path(volume)
                if components is not None:
                    expected, optional = disk_image_components(components)
                    report_components(volume, expected, optional=optional, label=path.name)
        else:
            gate.path(path)
    if gate.findings:
        raise ValueError("\n".join(f"{rule}: {location!r}" for rule, location in gate.findings))
    if not gate.files:
        raise ValueError("Package contains no readable files")
    return gate.files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("paths", type=Path, nargs="+", help="payload folder, ZIP, disk image or individual file")
    parser.add_argument("--rules", type=Path, default=RULES)
    parser.add_argument("--fixture", action="store_true", help="allow test launcher code in a fixture package")
    parser.add_argument("--require-publisher", action="store_true", help="require updater identity in a Windows launcher")
    parser.add_argument("--inno-wrapper", action="store_true",
                        help="check the generated Setup executable after separately scanning the staged payload")
    parser.add_argument("--build-user", action="append", default=[], help="additional build account name to check")
    parser.add_argument("--components", type=Path, help="report disk image inventory against this app component manifest")
    args = parser.parse_args()
    try:
        build_users = os.environ.get("COD2_RELEASE_BUILD_USERS", "").split(";")
        components = json.loads(args.components.read_text()) if args.components else None
        count = require_clean(args.paths, rules=args.rules, fixture=args.fixture, require_publisher=args.require_publisher,
                              build_users=[getpass.getuser(), *build_users, *args.build_user], inno_wrapper=args.inno_wrapper,
                              components=components)
    except (OSError, ValueError, RuntimeError, zipfile.BadZipFile, subprocess.CalledProcessError) as error:
        print(f"Release content gate failed\n{error}", file=sys.stderr)
        return 1
    print(f"Release content gate passed ({count} files)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
