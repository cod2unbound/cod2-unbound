#!/usr/bin/env python3
"""Exercise real Cocoa setup with empty homes; never access a real CD key."""
import os
import pathlib
import plistlib
import subprocess
import tempfile

# A CoD2x engine asks CoD2x's own services at every start; a test points it at a local stand-in.
os.environ.setdefault('COD2X_TEST_SERVICE_URL', 'http://127.0.0.1:9')
os.environ.setdefault('COD2X_TEST_UPDATER_ADDRESS', '127.0.0.1:9')
os.environ.setdefault('COD2X_TEST_UPDATER_URL', 'http://127.0.0.1:9/api/updater/check')

ROOT = pathlib.Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix="cod2-unbound-first-run-", suffix=".noindex") as directory:
    scratch = pathlib.Path(directory)
    executable = scratch / "first-run"
    subprocess.run(["taskpolicy", "-b", "nice", "-n", "19", "clang", "-fobjc-arc",
                    "-mmacosx-version-min=26.0", "-DCOD2_X64=1", "-DCOD2_CODX=1", "-Isrc",
                    "tests/packaging/first_run.m", "src/platform/cod2x_native_shaders.m",
                    "-framework", "AppKit", "-lz", "-o", str(executable)], cwd=ROOT, check=True)
    app = scratch / "CoD2 Unbound.app"
    subprocess.run(["taskpolicy", "-b", "nice", "-n", "19", "python3",
                    "tools/cod2x/make_macos_app.py", str(executable), str(app), "--engine-only"], cwd=ROOT, check=True)
    info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    assert "CoD2GameDirectory" not in info
    assert info["CFBundleIdentifier"] == "com.cod2unbound.app"
    assert info["CFBundleShortVersionString"] == (ROOT / "RELEASE_VERSION").read_text().strip()
    assert not (app / "Contents/Resources/tools").exists()
    home = scratch / "home"
    game = home / "Games/CoD2"
    (game / "main").mkdir(parents=True)
    for i in range(16):
        (game / f"main/iw_{i:02}.iwd").touch()
    old = home / "Library/Application Support/CoD2x Native"
    (old / "main").mkdir(parents=True)
    (old / "main/config_mp.cfg").write_text('// fake migration fixture\n')
    environment = {**os.environ, "CFFIXED_USER_HOME": str(home), "HOME": str(home),
                   "COD2_SETUP_NONINTERACTIVE": "1", "COD2_SETUP_CD_KEY": '000000000000000086D3'}
    command = [str(app / "Contents/MacOS/cod2_macos")]
    subprocess.run(command, env=environment, check=True)
    new = home / "Library/Application Support/CoD2 Unbound"
    assert (new / "main/config_mp.cfg").read_bytes() == (old / "main/config_mp.cfg").read_bytes()
    assert (new / "data-path.txt").read_text() == str(game)
    preferences = home / ".cod2/preferences"
    assert preferences.stat().st_mode & 0o777 == 0o600
    assert preferences.read_text() == "codkey=" + '000000000000000086D3' + "\n"
    del environment["COD2_SETUP_CD_KEY"]
    preferences.write_text("codkey=" + " " * 16 + "0000\n")
    assert subprocess.run(command, env=environment).returncode == 1
    environment["COD2_SETUP_CD_KEY"] = '000000000000000086D3'
    subprocess.run(command, env=environment, check=True)
    del environment["COD2_SETUP_CD_KEY"]
    moved = scratch / "remembered-game"
    game.rename(moved)
    (new / "data-path.txt").write_text(str(moved))
    subprocess.run(command, env=environment, check=True)
    (new / "main/config_mp.cfg").write_text('// changed after migration\n')
    (new / "data-path.txt").unlink()
    steam = home / "Library/Application Support/Steam/steamapps"
    steam.mkdir(parents=True)
    library = scratch / "Steam Library"
    steam_game = library / "steamapps/common/Call of Duty 2"
    steam_game.parent.mkdir(parents=True)
    moved.rename(steam_game)
    (steam / "libraryfolders.vdf").write_text(f'"libraryfolders" {{ "1" {{ "path" "{library}" }} }}')
    subprocess.run(command, env=environment, check=True)
    assert (new / "data-path.txt").read_text() == str(steam_game)
    assert (new / "main/config_mp.cfg").read_text() == '// changed after migration\n'
    # Steam records the folder a game was installed into in the library's manifest. A copy
    # under another name, in a second library, is found through that record (issue 202).
    (new / "data-path.txt").unlink()
    second = scratch / "Second Library"
    named = second / "steamapps/common/CoD2 (my copy)"
    named.parent.mkdir(parents=True)
    steam_game.rename(named)
    (steam / "libraryfolders.vdf").write_text(
        f'"libraryfolders" {{ "1" {{ "path" "{library}" }} "2" {{ "path" "{second}" }} }}')
    manifest = second / "steamapps/appmanifest_2630.acf"
    # A recorded name that is a path is never followed out of the library.
    outside = scratch / "outside"
    manifest.write_text('"AppState" { "appid" "2630" "installdir" "../../../outside" }')
    assert subprocess.run(command, env=environment).returncode == 1
    assert not (new / "data-path.txt").exists() and not outside.exists()
    manifest.write_text('"AppState"\n{\n\t"appid"\t\t"2630"\n\t"installdir"\t\t"CoD2 (my copy)"\n}\n')
    subprocess.run(command, env=environment, check=True)
    assert (new / "data-path.txt").read_text() == str(named)
    named.rename(steam_game)
    (new / "data-path.txt").write_text(str(steam_game))
    environment["COD2_SETUP_GAME_DIR"] = str(scratch / "absent")
    assert subprocess.run(command, env=environment).returncode == 1
    # 0.3.6 renamed the app. A home that only has the old folder is taken over whole, once;
    # a home that already has the new one keeps both as they are.
    del environment["COD2_SETUP_GAME_DIR"]
    renamed = scratch / "renamed-home"
    before = renamed / "Library/Application Support/CoD2 Silicon"
    (before / "main").mkdir(parents=True)
    (before / "main/config_mp.cfg").write_text("// set under the old name\n")
    (before / "data-path.txt").write_text(str(steam_game))
    (before / "launcher-settings.json").write_text("kept\n")
    environment.update(CFFIXED_USER_HOME=str(renamed), HOME=str(renamed), COD2_SETUP_CD_KEY="000000000000000086D3")
    subprocess.run(command, env=environment, check=True)
    after = renamed / "Library/Application Support/CoD2 Unbound"
    assert not before.exists() and (after / "main/config_mp.cfg").read_text() == "// set under the old name\n"
    assert (after / "launcher-settings.json").read_text() == "kept\n" and (after / "data-path.txt").read_text() == str(steam_game)
    (before / "main").mkdir(parents=True)
    (before / "main/config_mp.cfg").write_text("// an older copy started again\n")
    subprocess.run(command, env=environment, check=True)
    assert (before / "main/config_mp.cfg").read_text() == "// an older copy started again\n"
    assert (after / "main/config_mp.cfg").read_text() == "// set under the old name\n"
    subprocess.run(["codesign", "--verify", "--deep", "--strict", str(app)], check=True)
    subprocess.run(["/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister",
                    "-u", str(app)], check=True)
    print("PASS: identity, no baked path/runtime Python, empty home, private fake key, auto/remembered/Steam data, a Steam copy under another folder name in a second library, migration once, invalid data, the old folder taken over once")
