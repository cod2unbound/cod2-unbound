#!/usr/bin/env python3
"""Render every launcher screen through the review harness and sanity-check the images.

Needs a login session whose window server supplies rendered window pixels (macOS 27
can return transparent captures while locked). Uses only the original fallback art
and fake documentation-range servers; no game data is read.
"""
import argparse
import atexit
import contextlib
import os
import select
import time
import json
import hashlib
import pathlib
import plistlib
import shutil
import struct
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from snapshot_phases import GROUPS, Phases, group_screens  # noqa: E402

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument("output", nargs="?", type=pathlib.Path, default=root / "output/ws28/unit/snapshots")
parser.add_argument("--group", choices=GROUPS, help="capture only this group of screens, full size and at the minimum; not the full suite")
parser.add_argument("--phase", action="append", default=[], metavar="NAME",
                    help="run only this phase of the full suite, by the name in its FAIL line (repeatable): retakes a phase"
                         " that failed, over the output of the run it failed in; not the full suite")
arguments = parser.parse_args()
out, group = arguments.output, arguments.group
assert not (group and arguments.phase), "--group and --phase are different runs"
build = out.parent / "snapshot-harness.noindex"
subprocess.run(["taskpolicy", "-b", "nice", "-n", "19", str(root / "scripts/build-launcher.sh"), str(build), "--snapshots"], check=True)
# A normal bundle gives the review host a stable application identity for native
# window activation and external interaction with AppKit's remote Save panel.
app = build / "LauncherSnapshots.app"
macos = app / "Contents/MacOS"
resources = app / "Contents/Resources"
macos.mkdir(parents=True, exist_ok=True)
resources.mkdir(parents=True, exist_ok=True)
shutil.copy2(build / "LauncherSnapshots", macos / "LauncherSnapshots")
for name in ["Fonts", "Assets.car", "ConfigCatalog.json", "ConfigRulesets.json", "ConfigOptimizer.json", "WeaponNames.json"]:
    source = build / name
    if source.is_dir():
        shutil.copytree(source, resources / name, dirs_exist_ok=True)
    elif source.exists():
        shutil.copy2(source, resources / name)
info = plistlib.loads((build / "Info.plist").read_bytes())
identity = hashlib.sha256(str(build.resolve()).encode()).hexdigest()[:12]
info.update(CFBundleIdentifier=f"com.cod2unbound.app.snapshots.{identity}", CFBundleExecutable="LauncherSnapshots", CFBundleName="CoD2 Launcher Review", CFBundlePackageType="APPL", CFBundleShortVersionString=(root / "RELEASE_VERSION").read_text().strip(), LSMinimumSystemVersion="26.0")
(app / "Contents/Info.plist").write_bytes(plistlib.dumps(info))
harness = macos / "LauncherSnapshots"
# The screens, the window each renders in and its groups, and the window-driving suites: each unit
# lists its own in its harness file (tests/launcher/Snapshots*.swift), so nothing is listed twice here.
listing = [line.split() for line in subprocess.run([str(harness), "--list"], check=True, capture_output=True, text=True).stdout.splitlines()]
surfaces = {name: surface for name, surface, _, _ in listing}
screens = [name for name, _, _, _ in listing]
configs = [name for name, _, group, _ in listing if group == "configs"]
pages = [name for name, _, _, group in listing if group == "pages"]
suites = subprocess.run([str(harness), "--list-suites"], check=True, capture_output=True, text=True).stdout.split()
atexit.register(lambda: subprocess.run(["/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister", "-u", str(app)], check=False))


lease = root.parent / "_agents/bench.lock"
lease_owned = False


def release_lease():
    global lease_owned
    if lease_owned and lease.exists() and lease.read_text().startswith(f"{root.name} {os.getpid()} "):
        lease.unlink()
    lease_owned = False


atexit.register(release_lease)


# MARK: - ship-play: catch a brief release after the required retry delay.
def wait_for_lease_release():
    try:
        descriptor = os.open(lease, os.O_RDONLY)
    except FileNotFoundError:
        return
    try:
        with contextlib.closing(select.kqueue()) as queue:
            event = select.kevent(descriptor, filter=select.KQ_FILTER_VNODE,
                                 flags=select.KQ_EV_ADD | select.KQ_EV_CLEAR,
                                 fflags=select.KQ_NOTE_DELETE | select.KQ_NOTE_RENAME)
            queue.control([event], 0, 0)
            while lease.exists():
                if queue.control(None, 1, 30):
                    return
                try:
                    if lease.stat().st_ino != os.fstat(descriptor).st_ino:
                        return
                    owner = lease.read_text().split()
                    if len(owner) > 1:
                        os.kill(int(owner[1]), 0)
                except (FileNotFoundError, ProcessLookupError):
                    return
    finally:
        os.close(descriptor)


def take_lease():
    global lease_owned
    # Parallel worktrees share one desktop. Standalone checkouts have no agent bench.
    if not lease.parent.exists() or lease_owned:
        return
    while True:
        try:
            with lease.open("x") as stream:
                stream.write(f"{root.name} {os.getpid()} {time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime())}\n")
            lease_owned = True
            return
        except FileExistsError:
            try:
                owner = lease.read_text()
            except FileNotFoundError:
                continue
            if len(owner.split()) < 2:
                time.sleep(60)
                wait_for_lease_release()
                continue
            try:
                os.kill(int(owner.split()[1]), 0)
            except ProcessLookupError:
                if lease.read_text() == owner:
                    lease.unlink()
                print(f"Reclaimed inactive window lease: {owner.strip()}", flush=True)
                continue
            print(f"Waiting for window lease: {owner.strip()}", flush=True)
            time.sleep(60)
            wait_for_lease_release()


def run(target, *extra, env=None):
    take_lease()
    target.mkdir(parents=True, exist_ok=True)
    # LaunchServices activates the real app; a shell-launched process may have no key window.
    # `open -W` masks app exit codes, so require the harness's own success result as well.
    private_home = build / "home"
    private_tmp = build / "tmp"
    private_home.mkdir(exist_ok=True)
    private_tmp.mkdir(exist_ok=True)
    run_env = {"HOME": str(private_home), "CFFIXED_USER_HOME": str(private_home), "TMPDIR": str(private_tmp), **(env or {})}
    for attempt in range(2):
        with tempfile.TemporaryDirectory(prefix="run-", dir=build) as temporary:
            folder = pathlib.Path(temporary)
            result, stdout, stderr = [folder / name for name in ["result", "stdout", "stderr"]]
            try:
                command = ["open", "-n", "-W", "--stdout", str(stdout), "--stderr", str(stderr)]
                for key, value in run_env.items():
                    command.extend(["--env", f"{key}={value}"])
                # Both appearances of the merged 155-state matrix exceed the old ten-minute budget.
                timeout = max(600, len(screens) * 6)
                subprocess.run(command + [str(app), "--args", str(target), *extra, "--result-file", str(result)], check=True, timeout=timeout)
            except subprocess.TimeoutExpired:
                if result.exists():
                    try:
                        os.kill(int(result.read_text().splitlines()[0]), 15)
                    except ProcessLookupError:
                        pass
                raise
            finally:
                logs = "".join(log.read_text() for log in [stdout, stderr] if log.exists())
                print(logs, end="", flush=True)
            if result.exists() and result.read_text().splitlines()[1] == "0":
                release_lease()
                return
            # macOS can refuse activation even through LaunchServices. Retry only this
            # environmental failure; shape, accessibility and action failures still fail.
            if "did not become active and key" not in logs or attempt == 1:
                raise AssertionError(f"Review harness failed: {target} {extra}")
            print("Retrying the review app after macOS refused key-window activation", flush=True)


# The window server captures at the display's scale: 1440x900 points is 2880x1800 on a Retina display.
WINDOW = {(1440, 900), (2880, 1800)}
# The launcher's minimum window, 1100x760 points.
MINIMUM = {(1100, 760), (2200, 1520)}
# The Settings window: 900x700 points, 900x560 at its minimum.
SETTINGS = {(900, 700), (1800, 1400)}
SETTINGS_MINIMUM = {(900, 560), (1800, 1120)}


def sizes(screen, minimum=False):
    if surfaces.get(screen) == "settings":
        return SETTINGS_MINIMUM if minimum else SETTINGS
    return MINIMUM if minimum else WINDOW


def size(png):
    data = png.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n" and data[12:16] == b"IHDR", png
    return struct.unpack(">II", data[16:24]), len(data)


# MARK: - ship-integrate
# Keep the original floor for full-size captures, but scale it down for smaller windows.
# Sparse 900×700 Settings panes are complete at 1× even when their PNG is below 60 KB.
def content_floor(width, height):
    return min(60_000, 60_000 * width * height / (1440 * 900))


# MARK: - ship-play
# Child windows can extend outside the parent. Verify the exact parent first, then independently
# recompute the captured union (clipped to the display) from the harness's window frames.
def check_capture(png, screen, minimum=False):
    (width, height), length = size(png)
    records = json.loads((png.parent / "capture-geometry.json").read_text())
    geometry = next(row["geometry"] for row in records if row["screen"] == png.stem)
    parent = geometry["parent"]
    expected = (900, 560 if minimum else 700) if surfaces.get(screen) == "settings" else ((1100, 760) if minimum else (1440, 900))
    assert tuple(parent[2:]) == expected, (png, "parent points", parent, expected)
    assert tuple(geometry["parentPixels"]) in sizes(screen, minimum), (png, "parent pixels", geometry)
    scale = geometry["parentPixels"][0] / parent[2]
    assert geometry["parentPixels"][1] / parent[3] == scale
    children = geometry["children"]
    if not children:
        assert (width, height) in sizes(screen, minimum), (png, width, height)
        assert geometry["capture"] == parent
    else:
        frames = [parent, *children]
        left, bottom = min(f[0] for f in frames), min(f[1] for f in frames)
        right, top = max(f[0] + f[2] for f in frames), max(f[1] + f[3] for f in frames)
        dx, dy, dw, dh = geometry["display"]
        left, bottom, right, top = max(left, dx), max(bottom, dy), min(right, dx + dw), min(top, dy + dh)
        union = [left, bottom, right - left, top - bottom]
        assert geometry["capture"] == union, (png, "union", geometry, union)
        # Quartz rounds the requested rectangle out to whole pixels.
        import math
        expected_pixels = (math.ceil(right * scale) - math.floor(left * scale), math.ceil(top * scale) - math.floor(bottom * scale))
        assert (width, height) == expected_pixels, (png, "composite pixels", (width, height), expected_pixels)
    if screen == "settings-privacy-usage-sent":
        left, bottom, wide, high = geometry["capture"]
        x, y, sheet_width, sheet_height = geometry["sheet"]
        assert left <= x and bottom <= y and x + sheet_width <= left + wide and y + sheet_height <= bottom + high, (png, "sheet was clipped", geometry)
        (sw, sh), sheet_bytes = size(png.with_stem(png.stem + "-sheet"))
        assert abs(sw - sheet_width * scale) <= 1 and abs(sh - sheet_height * scale) <= 1, (png, "sheet pixels", sw, sh)
        assert sheet_bytes > content_floor(sw, sh), (png, "sheet looks blank", sheet_bytes)
    assert length > content_floor(width, height), f"{png} looks blank ({length} bytes)"


def check_pair(folder, screen, minimum=False, label=None):
    """Both appearances of one screen: whole, not blank, and different from each other."""
    shots = {}
    for appearance in ["dark", "light"]:
        png = folder / f"{screen}-{appearance}.png"
        (width, height), length = size(png)
        check_capture(png, screen, minimum=minimum)
        assert length > content_floor(width, height), f"{png} looks blank ({length} bytes)"
        shots[appearance] = png.read_bytes()
    assert shots["dark"] != shots["light"], label or screen


# Each phase runs even when an earlier one failed, unless it reads that phase's output; every
# failure is listed again at the end, and the last line is the summary to read.
phases = Phases(after_failure=release_lease, only=arguments.phase)
minimum = out / "minimum"

if group:
    # One group of screens, full size and at the minimum: enough for a change to one page.
    chosen = group_screens(listing, group)
    assert chosen, f"no screens in group {group}"

    def group_captures():
        run(out, "--screens", ",".join(chosen))
        for screen in chosen:
            check_pair(out, screen)

    def group_minimum():
        run(minimum, "--minimum", "--screens", ",".join(chosen))
        for screen in chosen:
            check_pair(minimum, screen, minimum=True, label=f"minimum {screen}")

    phases.phase("captures", [], group_captures)
    phases.phase("minimum", [], group_minimum)
    status = phases.report()
    if status == 0:
        print(f"PASS: group {group}: {len(chosen) * 2} captures at full size and {len(chosen) * 2} at the 1100x760 minimum, with a clean shape audit."
              " This is not the full suite: run without --group before a release.")
    sys.exit(status)


def captures():
    run(out)
    for screen in screens:
        check_pair(out, screen)


def material_fallback():
    fallback = out / "fallback"
    run(fallback, "--fallback", "--only", "servers")
    for appearance in ["dark", "light"]:
        (width, height), length = size(fallback / f"servers-{appearance}.png")
        assert (width, height) in WINDOW and length > content_floor(width, height)
        assert (fallback / f"servers-{appearance}.png").read_bytes() != (out / f"servers-{appearance}.png").read_bytes()
    run(fallback, "--fallback", "--only", "configs-guided")


# Config Studio under Increase Contrast and Reduce Transparency (set for the capture only).
# Increase Contrast changes every screen's palette. Reduce Transparency swaps glass for
# opaque fills, so only screens whose shape audit lists glass must change; a screen of
# opaque panels (Guided, the read-only banner) can capture identically.
def contrast_and_transparency():
    audit = {entry["screen"]: entry["items"] for entry in json.loads((out / "shape-audit.json").read_text())}
    # Behind the import sheet the window shows no translucent surface of its own, and the sheet's
    # material belongs to the system, so Reduce Transparency can leave those captures unchanged.
    sheets = {"configs-import", "configs-import-everything", "configs-import-link", "configs-import-windows", "configs-import-loading",
              "configs-import-windows-profiles"}
    for variant in ["increase-contrast", "reduce-transparency"]:
        folder = out / variant
        run(folder, "--group", "configs", f"--{variant}")
        for screen in configs:
            for appearance in ["dark", "light"]:
                png = folder / f"{screen}-{appearance}.png"
                (width, height), length = size(png)
                assert (width, height) in WINDOW and length > content_floor(width, height), png
                if variant == "reduce-transparency" and screen in sheets:
                    continue
                glass = any("glass" in item["name"] for item in audit[f"{screen}-{appearance}"])
                if variant == "increase-contrast" or glass:
                    assert png.read_bytes() != (out / f"{screen}-{appearance}.png").read_bytes(), f"{png} matches the standard capture"


# Every page at the launcher's 1100x760 minimum: actual window images, both appearances, with the
# same shape audit (the harness fails on a finding).
def minimum_size():
    run(minimum, "--minimum")
    for screen in screens:
        check_pair(minimum, screen, minimum=True, label=f"minimum {screen}")


# Reduce Motion, set in the view environment for the capture only (never the Mac's setting).
# Stills can match the standard captures; each must still be a whole window.
def reduce_motion():
    motion = out / "reduce-motion"
    run(motion, "--group", "configs", "--reduce-motion")
    for screen in configs:
        for appearance in ["dark", "light"]:
            (width, height), length = size(motion / f"{screen}-{appearance}.png")
            assert (width, height) in WINDOW and length > content_floor(width, height), (screen, appearance, width, height, length)


# Window-driving suites from every unit (setup keyboard and validation, page actions with real saved
# settings and media, …), each isolated from the player's home in a private one below the output.
def window_suite(suite):
    private_home = out / f"{suite}-home"
    if private_home.exists():
        shutil.rmtree(private_home)
    private_home.mkdir(parents=True, exist_ok=True)
    run(out / suite, "--suite", suite, env={"HOME": str(private_home), "CFFIXED_USER_HOME": str(private_home)})


def setup_variants():
    for variant in ["increase-contrast", "reduce-transparency", "reduce-motion"]:
        run(out / variant, "--only", "setup-ready-approximate", f"--{variant}")


# Real clicks on Config Studio controls (including a Binds key capture and Check-up Apply and
# Undo) write exact bytes and History rows in a temporary home.
def config_actions():
    run(out / "actions", "--actions")


# A Mouse speed keyboard step or typed value never lands on the loadout chosen before it saved, and
# Show Controls with a text draft asks to Apply, Discard or Keep Editing; each with a positive save.
def review_controls():
    run(out / "actions", "--actions", "--only", "review-controls")


# Every Config Studio control has a name in the accessibility tree VoiceOver reads; the trees
# are written in reading order for review.
def accessibility_trees():
    run(out, "--accessibility")
    for screen in configs:
        assert (out / "accessibility" / f"{screen}.txt").stat().st_size > 1000, screen


# Sheets, popovers and alerts, opened by real clicks and captured over their window.
overlays = ["configs-jump", "configs-new-loadout", "configs-expert-note", "configs-binds-keyboard", "configs-binds-pointer", "configs-binds-confirm",
            "configs-import-confirm"]


def overlay_captures():
    run(out / "overlays", "--overlays")
    for overlay in overlays:
        for appearance in ["dark", "light"]:
            (width, height), length = size(out / "overlays" / f"overlay-{overlay}-{appearance}.png")
            assert width >= 1440 and height >= 900 and length > content_floor(width, height), (overlay, appearance, width, height, length)


# Expert's group rail as navigation in a real window: active and inactive, with the window's sidebar
# hidden and shown by its own toolbar button, and resized to the minimum and back.
def navigation_captures():
    navigation = out / "navigation"
    run(navigation, "--navigation")
    for step in ["active", "inactive", "sidebar-hidden", "sidebar-shown", "minimum", "minimum-sidebar-hidden", "minimum-sidebar-shown", "resized-back"]:
        for appearance in ["dark", "light"]:
            (width, height), length = size(navigation / f"navigation-{step}-{appearance}.png")
            assert (width, height) in (MINIMUM if step.startswith("minimum") else WINDOW) and length > content_floor(width, height), (step, appearance, width, height, length)


def page_variant(variant):
    folder = out / f"pages-{variant}"
    run(folder, "--group", "pages", f"--{variant}")
    for screen in pages:
        for appearance in ["dark", "light"]:
            # A popover extends past its parent window here too: check the capture as the full-size pass does.
            check_capture(folder / f"{screen}-{appearance}.png", screen)


phases.phase("captures", [], captures)
phases.phase("material fallback", ["captures"], material_fallback)
phases.phase("contrast and transparency", ["captures"], contrast_and_transparency)
phases.phase("minimum size", [], minimum_size)
phases.phase("reduce motion", [], reduce_motion)
for suite in suites:
    phases.phase(f"suite {suite}", [], lambda suite=suite: window_suite(suite))
phases.phase("setup variants", [], setup_variants)
phases.phase("config actions", [], config_actions)
phases.phase("review controls", [], review_controls)
phases.phase("accessibility trees", [], accessibility_trees)
phases.phase("overlays", [], overlay_captures)
phases.phase("navigation", [], navigation_captures)
for variant in ["increase-contrast", "reduce-transparency", "reduce-motion"]:
    phases.phase(f"pages {variant}", [], lambda variant=variant: page_variant(variant))

status = phases.report()
if status == 0 and arguments.phase:
    print(f"PASS: retake of {', '.join(arguments.phase)}. This is not the full suite.")
elif status == 0:
    # The harness exits non-zero on any shape-audit finding, so reaching here means none.
    print(f"PASS: {len(screens) * 2} launcher screens (main window 1440x900, Settings 900x700 points) in dark and light, plus the material fallback, with bundled fonts"
          " and a clean shape audit (capsule buttons, concentric nesting, equal insets); Config Studio under Increase Contrast,"
          f" Reduce Transparency and Reduce Motion, and {len(screens) * 2} captures at the 1100x760 minimum; Config Studio clicks"
          " write exact bytes; every launcher page control is named for VoiceOver;"
          f" {len(overlays) * 2} sheet, popover and alert captures")
    print(f"PASS: suites {', '.join(suites)}; page captures under all three accessibility appearance preferences")
sys.exit(status)
