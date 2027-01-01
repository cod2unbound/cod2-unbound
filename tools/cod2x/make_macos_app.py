#!/usr/bin/env python3
"""Bundle an arm64 COD2_CODX-enabled client and register its cod2x URL scheme.

With --stock-engine, the original 1.3 engine built from the same sources (without
COD2_CODX) travels beside it as cod2_macos_stock. It shares the game app's frameworks,
shader generator, entitlements and signature; the launcher's Settings choose which one starts.

With --metal-engine and --stock-metal-engine, the same two engines built with
COD2_MAC_D3D9 (they draw with Metal through libd3d9metal) travel beside them as
cod2_macos_metal and cod2_macos_stock_metal, with the library from --d3d9metal.
"""
import argparse
import json
import pathlib
import plistlib
import shutil
import subprocess
import re
import sys
import tempfile
import os

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from release_components import report_components

# "-" signs ad hoc. A real identity, such as "Developer ID Application: Name (TEAMID)",
# also gets the hardened runtime and a secure timestamp, which notarization requires.
SIGN_IDENTITY = os.environ.get("COD2_SIGN_IDENTITY", "-")


# Voice chat records from the microphone. The hardened runtime refuses that
# without this entitlement, whatever the player answers when macOS asks.
ENTITLEMENTS = {"com.apple.security.device.audio-input": True}

# The redistributables named in the app's notices. Keep the aliases explicit so
# an extra dylib or license picked up by a directory copy appears in the report.
SDL_LIBRARIES = ("libSDL2.dylib", "libSDL2-2.0.dylib", "libSDL2-2.0.0.dylib",
                 "libSDL3.dylib", "libSDL3.0.dylib")
SDL_LICENSES = ("SDL3-LICENSE.txt", "sdl2-compat-LICENSE.txt")
METAL_LICENSES = ("mtld3d-LICENSE.txt", "mtld3d-crates.txt")
VKD3D_LICENSES = ("vkd3d-COPYING.txt", "vkd3d-LICENSE.txt", "vkd3d-AUTHORS.txt")


def codesign(path, entitlements=None, identifier=None):
    if os.environ.get("COD2_CHECK_RELEASE_CONTENT") == "1":
        gate = pathlib.Path(__file__).resolve().parents[1] / "release-content.py"
        subprocess.run([sys.executable, "-B", gate, path], check=True)
    command = ["codesign", "--force", "--sign", SIGN_IDENTITY]
    if SIGN_IDENTITY != "-":
        command += ["--options", "runtime", "--timestamp"]
    if entitlements:
        command += ["--entitlements", str(entitlements)]
    if identifier:
        command += ["--identifier", identifier]
    subprocess.run(command + [str(path)], check=True)


def make_portable(parser, machos, executables, frameworks):
    """Point each Mach-O at the bundle's own Frameworks folder and check that nothing else is needed."""
    bundle_rpath = "@executable_path/../Frameworks"
    for macho in machos:
        # Edit signed Mach-O files directly and re-sign afterwards. Stripping the
        # signature first leaves a __LINKEDIT gap that Xcode 16's install_name_tool
        # rejects, and no-op edits are skipped entirely.
        dependencies = subprocess.check_output(["otool", "-L", str(macho)], text=True).splitlines()[1:]
        for line in dependencies:
            dependency = line.strip().rsplit(" (", 1)[0]
            name = pathlib.PurePosixPath(dependency).name
            if (frameworks / name).is_file() and not dependency.startswith(("/System/", "/usr/lib/")) \
                    and dependency != "@rpath/" + name:
                subprocess.run(["install_name_tool", "-change", dependency, "@rpath/" + name, str(macho)], check=True)
        if macho not in executables:
            current = subprocess.check_output(["otool", "-D", str(macho)], text=True).splitlines()[1:]
            if [line.strip() for line in current] != ["@rpath/" + macho.name]:
                subprocess.run(["install_name_tool", "-id", "@rpath/" + macho.name, str(macho)], check=True)
        commands = subprocess.check_output(["otool", "-l", str(macho)], text=True)
        rpaths = re.findall(r"cmd LC_RPATH\n.*?path (.*?) \(offset", commands, re.DOTALL)
        for rpath in rpaths:
            if rpath != bundle_rpath:
                subprocess.run(["install_name_tool", "-delete_rpath", rpath, str(macho)], check=True)
        if bundle_rpath not in rpaths:
            subprocess.run(["install_name_tool", "-add_rpath", bundle_rpath, str(macho)], check=True)
    for macho in machos:
        dependencies = subprocess.check_output(["otool", "-L", str(macho)], text=True).splitlines()[1:]
        for line in dependencies:
            dependency = line.strip().rsplit(" (", 1)[0]
            if not dependency.startswith(("/System/", "/usr/lib/", "@rpath/", "@executable_path/")):
                parser.error(f"non-portable dependency in {macho.name}: {dependency}")
        build = subprocess.check_output(["vtool", "-show-build", str(macho)], text=True)
        if not re.search(r"minos 26\.0(?:\.0)?\s", build):
            parser.error(f"{macho.name} must be built for macOS 26.0")


def build_icon(root, output):
    """Compile CoD2 Unbound.icon, or draw the static fallback without Xcode's actool."""
    result = subprocess.run([str(root / "scripts/compile-launcher-icon.sh"), str(output)])
    if result.returncode == 0:
        with (output / "icon-info.plist").open("rb") as file:
            keys = plistlib.load(file)
        files = [output / "Assets.car", output / (keys["CFBundleIconFile"] + ".icns")]
        if set(keys) != {"CFBundleIconFile", "CFBundleIconName", "NSAccentColorName"} or not all(path.is_file() for path in files):
            raise SystemExit("actool did not produce the expected icon files")
        return files, keys
    if result.returncode != 3:
        raise SystemExit("actool failed to compile CoD2 Unbound.icon")
    print("Using the static icon fallback; install Xcode for the layered macOS 26 icon.")
    iconset = output / "CoD2 Unbound.iconset"
    # The drawer takes its shapes from the launcher's generated file, so both go to swift as one script.
    drawer = output / "app_icon.swift"
    drawer.write_text((root / "launcher/BrandShapes.swift").read_text() + (root / "tools/cod2x/app_icon.swift").read_text())
    subprocess.run(["swift", str(drawer), str(iconset)], check=True)
    icns = output / "CoD2 Unbound.icns"
    subprocess.run(["iconutil", "-c", "icns", str(iconset), "-o", str(icns)], check=True)
    return [icns], {"CFBundleIconFile": "CoD2 Unbound"}


def main():
    root = pathlib.Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=pathlib.Path)
    parser.add_argument("app", type=pathlib.Path, help="new output path ending in .app")
    parser.add_argument("--launcher", type=pathlib.Path, help="prebuilt Swift 6 launcher; built locally if omitted")
    parser.add_argument("--engine-only", action="store_true", help="legacy engine-only bundle for native engine fixtures")
    parser.add_argument("--stock-engine", type=pathlib.Path,
                        help="original 1.3 engine (built without COD2_CODX) to bundle beside the CoD2x one")
    parser.add_argument("--metal-engine", type=pathlib.Path,
                        help="CoD2x engine built with COD2_MAC_D3D9, which draws with Metal")
    parser.add_argument("--stock-metal-engine", type=pathlib.Path,
                        help="original 1.3 engine built with COD2_MAC_D3D9")
    parser.add_argument("--d3d9metal", type=pathlib.Path,
                        help="libd3d9metal install prefix from scripts/build-d3d9metal.sh")
    parser.add_argument("--server-engine", type=pathlib.Path,
                        help="CoD2x dedicated server (cod2_macos_ded) for Servers > Hosting")
    parser.add_argument("--stock-server-engine", type=pathlib.Path,
                        help="original 1.3 dedicated server for Servers > Hosting")
    parser.add_argument("--game-dir", type=pathlib.Path, default=None,
                        help="optional developer override; omitted in release bundles")
    parser.add_argument("--frameworks", type=pathlib.Path, help="pinned SDL install prefix for a self-contained bundle")
    parser.add_argument("--demofacts", type=pathlib.Path, help="demofacts executable (reads recordings for the launcher) to bundle")
    parser.add_argument("--mapplan", type=pathlib.Path, help="mapplan executable (draws a recording's map for the launcher) to bundle")
    parser.add_argument("--shadergen", type=pathlib.Path, help="cod2-shadergen executable to bundle")
    parser.add_argument("--vkd3d", type=pathlib.Path, help="libvkd3d-shader install prefix from scripts/build-vkd3d.sh")
    parser.add_argument("--version", help="override the numeric release version")
    parser.add_argument("--component-manifest", type=pathlib.Path, help="report expected components and save the list for the disk image")
    parser.add_argument("--resolution", default="1920x1080")
    fullscreen = parser.add_mutually_exclusive_group()
    fullscreen.add_argument("--borderless", dest="fullscreen", action="store_const", const="borderless",
                            help="desktop fullscreen")
    fullscreen.add_argument("--exclusive", dest="fullscreen", action="store_const", const="exclusive",
                            help="select an explicit display mode")
    parser.add_argument("--no-game-mode", action="store_true", help="disable eligibility for a controlled comparison")
    parser.add_argument("--bundle-id", default="com.cod2unbound.app")
    parser.add_argument("--replace", action="store_true", help="replace an existing bundle with the same ID after verification")
    parser.add_argument("--sentry-dsn", default="",
                        help="crash report receiver for the launcher (a Sentry DSN); without one the launcher never sends reports")
    parser.add_argument("--posthog-key", default="",
                        help="public PostHog project token for the launcher; without one usage data is unavailable")
    args = parser.parse_args()
    campaign = os.environ.get("COD2_UNBOUND_CAMPAIGN") == "1"
    if campaign and (args.engine_only or not args.stock_engine or not args.frameworks
                     or SIGN_IDENTITY != "-" or args.bundle_id == "com.cod2unbound.app"):
        parser.error("Use a private test bundle ID, ad hoc signing, SDL and the plain build for campaign checks.")
    if args.posthog_key and not re.fullmatch(r"phc_[A-Za-z0-9_-]{1,200}", args.posthog_key):
        parser.error("--posthog-key needs a public PostHog token starting with phc_")
    build_version = subprocess.check_output([sys.executable, "-B", root / "tools/build-version.py"], text=True).strip()
    release_version = build_version.split("+", 1)[0]
    args.version = args.version or release_version
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", args.version):
        parser.error("version must be N.N.N")
    if not args.executable.is_file():
        parser.error("executable does not exist")
    if args.app.suffix != ".app":
        parser.error("output must end in .app")
    if args.app.exists():
        if not args.replace:
            parser.error("output exists; use --replace to rebuild it")
        with (args.app / "Contents/Info.plist").open("rb") as file:
            if plistlib.load(file).get("CFBundleIdentifier") != args.bundle_id:
                parser.error("refusing to replace a different application")
    if not re.fullmatch(r"[1-9][0-9]*x[1-9][0-9]*", args.resolution):
        parser.error("resolution must be WIDTHxHEIGHT with positive dimensions")
    game_dir = str(args.game_dir.resolve()) if args.game_dir else None
    if game_dir and any(c in game_dir for c in '\";+\r\n'):
        parser.error("game directory cannot contain quotes, semicolons, plus signs, or newlines")
    if not re.fullmatch(r"[A-Za-z0-9.-]+", args.bundle_id):
        parser.error("bundle ID must contain only letters, numbers, dots, and hyphens")
    if shutil.which("lipo") is None:
        parser.error("lipo is required (provided by Xcode); no packages were installed")
    subprocess.run(["lipo", str(args.executable), "-verify_arch", "arm64"], check=True)
    symbols = subprocess.check_output(["nm", "-g", str(args.executable)], text=True)
    if "_Cod2xNativeApp_Arguments" not in symbols:
        parser.error("client needs COD2_CODX=1 and bundle argument support; rebuild the native target")
    if args.stock_engine:
        if args.engine_only:
            parser.error("--stock-engine needs the launcher bundle, not --engine-only")
        if not args.stock_engine.is_file():
            parser.error("stock engine does not exist")
        subprocess.run(["lipo", str(args.stock_engine), "-verify_arch", "arm64"], check=True)
        stock_symbols = subprocess.check_output(["nm", "-g", str(args.stock_engine)], text=True)
        if "_Cod2x_Init" in stock_symbols:
            parser.error("--stock-engine is a CoD2x build; build it without COD2_CODX")
        if "_Cod2xNativeApp_Arguments" not in stock_symbols:
            parser.error("--stock-engine lacks bundle argument support; rebuild the native target")
    if "libd3d9metal" in subprocess.check_output(["otool", "-L", str(args.executable)], text=True) or \
            (args.stock_engine and "libd3d9metal" in subprocess.check_output(["otool", "-L", str(args.stock_engine)], text=True)):
        parser.error("the first engine and --stock-engine are the OpenGL builds; Metal builds go in --metal-engine and --stock-metal-engine")
    # The same two engines drawing with Metal. They load libd3d9metal and compile the game's
    # shaders with libvkd3d-shader, which the shader generator brings into the bundle.
    metal_engines = [(args.metal_engine, "cod2_macos_metal", True), (args.stock_metal_engine, "cod2_macos_stock_metal", False)]
    for source, name, codx in metal_engines:
        if source is None:
            continue
        if args.engine_only or not source.is_file():
            parser.error(f"{name} needs the launcher bundle and an existing file")
        if not (args.d3d9metal and args.vkd3d and args.shadergen and args.frameworks):
            parser.error(f"{name} needs --d3d9metal, --frameworks, --shadergen and --vkd3d")
        subprocess.run(["lipo", str(source), "-verify_arch", "arm64"], check=True)
        metal_symbols = subprocess.check_output(["nm", "-g", str(source)], text=True)
        if ("_Cod2x_Init" in metal_symbols) != codx:
            parser.error(f"{name}: wrong build; the CoD2x engine needs COD2_CODX=1 and the original one must not have it")
        if "_Cod2xNativeApp_Arguments" not in metal_symbols:
            parser.error(f"{name} lacks bundle argument support; rebuild the native target")
        if "libd3d9metal" not in subprocess.check_output(["otool", "-L", str(source)], text=True):
            parser.error(f"{name} is not a Metal build; configure it with COD2_MAC_D3D9=ON")
    # The readers of recordings and maps need no library but the system's own.
    readers = [(name, source) for name, source in [("demofacts", args.demofacts), ("mapplan", args.mapplan)] if source]
    for name, source in readers:
        if not source.is_file():
            parser.error(f"--{name} does not exist")
        subprocess.run(["lipo", str(source), "-verify_arch", "arm64"], check=True)
        for line in subprocess.check_output(["otool", "-L", str(source)], text=True).splitlines()[1:]:
            dependency = line.split()[0]
            if not dependency.startswith(("/usr/lib/", "/System/Library/")):
                parser.error(f"{name}: non-system dependency {dependency}")
    # The dedicated servers the launcher starts for Servers > Hosting. They have no window, sound or
    # renderer, so anything but a system library among their dependencies is a build mistake.
    servers = [(args.server_engine, "cod2_macos_ded", True), (args.stock_server_engine, "cod2_macos_ded_stock", False)]
    for source, name, codx in servers:
        if source is None:
            continue
        if args.engine_only or not source.is_file():
            parser.error(f"--{'server' if codx else 'stock-server'}-engine needs the launcher bundle and an existing file")
        subprocess.run(["lipo", str(source), "-verify_arch", "arm64"], check=True)
        # The server has no CoD2x client start-up; its master heartbeat tells the two builds apart.
        if ("_SV_Cod2xMasterHeartbeat" in subprocess.check_output(["nm", "-g", str(source)], text=True)) != codx:
            parser.error(f"{name}: wrong build; the CoD2x server needs COD2_CODX=1 and the original one must not have it")
        for line in subprocess.check_output(["otool", "-L", str(source)], text=True).splitlines()[1:]:
            dependency = line.split()[0]
            if not dependency.startswith(("/usr/lib/", "/System/Library/")):
                parser.error(f"{name}: non-system dependency {dependency}")
    destination = args.app.expanduser().resolve()
    destination.parent.mkdir(parents=True, exist_ok=True)
    staging = tempfile.TemporaryDirectory(prefix=".cod2x-build-", dir=destination.parent)
    app = pathlib.Path(staging.name) / destination.name
    contents = app / "Contents"
    expected = set()

    def expect(directory, *names):
        prefix = directory.relative_to(app)
        expected.update((prefix / name).as_posix() for name in names)

    expect(contents, "Info.plist", "_CodeSignature/CodeResources")
    macos = contents / "MacOS"
    macos.mkdir(parents=True)
    game_contents = contents if args.engine_only else contents / "Helpers/CoD2 Game.app/Contents"
    game_macos = game_contents / "MacOS"
    game_macos.mkdir(parents=True, exist_ok=True)
    binary = game_macos / "cod2_macos"
    shutil.copy2(args.executable, binary)
    binary.chmod(binary.stat().st_mode | 0o111)
    engines = [binary]
    if args.stock_engine:
        stock = game_macos / "cod2_macos_stock"
        shutil.copy2(args.stock_engine, stock)
        stock.chmod(stock.stat().st_mode | 0o111)
        engines.append(stock)
    for source, name, _ in metal_engines:
        if source is not None:
            engine = game_macos / name
            shutil.copy2(source, engine)
            engine.chmod(engine.stat().st_mode | 0o111)
            engines.append(engine)
    hosted = []
    for source, name, _ in servers:
        if source is not None:
            server = game_macos / name
            shutil.copy2(source, server)
            server.chmod(server.stat().st_mode | 0o111)
            hosted.append(server)
    expect(game_macos, *(executable.name for executable in engines + hosted))
    resources = contents / "Resources"
    resources.mkdir(parents=True)
    if args.frameworks:
        frameworks = game_contents / "Frameworks"
        expect(frameworks, *SDL_LIBRARIES)
        expect(resources / "licenses", *SDL_LICENSES)
        frameworks.mkdir()
        for source in sorted((args.frameworks / "lib").glob("libSDL*.dylib")):
            target = frameworks / source.name
            if source.is_symlink():
                target.symlink_to(os.readlink(source))
            else:
                shutil.copy2(source, target)
        if not (frameworks / "libSDL3.dylib").is_file() or not (frameworks / "libSDL2.dylib").is_file():
            parser.error("SDL install prefix must contain SDL3 and sdl2-compat dylibs")
        shutil.copytree(args.frameworks / "licenses", resources / "licenses")
        if len(engines) > 1 + bool(args.stock_engine):
            shutil.copy2(args.d3d9metal / "lib/libd3d9metal.dylib", frameworks / "libd3d9metal.dylib")
            expect(frameworks, "libd3d9metal.dylib")
            expect(resources / "licenses", *METAL_LICENSES)
            for licence in sorted((args.d3d9metal / "licenses").iterdir()):
                shutil.copy2(licence, resources / "licenses" / licence.name)
        machos = engines + sorted(p for p in frameworks.glob("*.dylib") if not p.is_symlink())
        make_portable(parser, machos, set(engines), frameworks)
        for dylib in machos[len(engines):]:
            codesign(dylib)
    if args.shadergen:
        # The shader generator and its HLSL compiler travel in the game app, where both
        # the game and the launcher find them. The compiler stays a separate library.
        if not args.vkd3d:
            parser.error("--shadergen needs --vkd3d, the libvkd3d-shader install prefix")
        frameworks = game_contents / "Frameworks"
        frameworks.mkdir(exist_ok=True)
        helpers = game_contents / "Helpers"
        helpers.mkdir(exist_ok=True)
        tool = helpers / "cod2-shadergen"
        library = frameworks / "libvkd3d-shader.1.dylib"
        expect(helpers, tool.name)
        expect(frameworks, library.name)
        expect(resources / "licenses", *VKD3D_LICENSES)
        shutil.copy2(args.shadergen, tool)
        shutil.copy2(args.vkd3d / "lib/libvkd3d-shader.1.dylib", library)
        (resources / "licenses").mkdir(exist_ok=True)
        for licence in sorted((args.vkd3d / "licenses").iterdir()):
            shutil.copy2(licence, resources / "licenses" / licence.name)
        make_portable(parser, [tool, library], {tool}, frameworks)
        codesign(library)
        codesign(tool)
    for name, source in readers:
        # They read recordings and maps, which can come from strangers, for the launcher. They need nothing but
        # the system's own libraries and get no entitlements.
        helpers = game_contents / "Helpers"
        helpers.mkdir(exist_ok=True)
        reader = helpers / name
        expect(helpers, reader.name)
        shutil.copy2(source, reader)
        reader.chmod(reader.stat().st_mode | 0o111)
        codesign(reader, None, f"{args.bundle_id}.{name}")
    # Every library an engine asks for by name must be in the bundle.
    for engine in engines:
        for line in subprocess.check_output(["otool", "-L", str(engine)], text=True).splitlines()[1:]:
            dependency = line.strip().rsplit(" (", 1)[0]
            if dependency.startswith("@rpath/") and not (game_contents / "Frameworks" / dependency[7:]).exists():
                parser.error(f"{engine.name} needs {dependency[7:]}, which is not in the bundle")
    icon_files, icon_keys = build_icon(root, pathlib.Path(staging.name) / "icon")
    entitlements = pathlib.Path(staging.name) / "entitlements.plist"
    with entitlements.open("wb") as file:
        plistlib.dump(ENTITLEMENTS, file)
    for icon_file in icon_files:
        shutil.copy2(icon_file, resources / icon_file.name)
    expect(resources, *(icon_file.name for icon_file in icon_files))
    info = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleExecutable": "cod2_macos" if args.engine_only else "CoD2Launcher",
        "CFBundleIdentifier": args.bundle_id,
        "CFBundleName": "CoD2 Unbound",
        "CFBundleDisplayName": "CoD2 Unbound",
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": args.version,
        "CFBundleVersion": "1",
        **icon_keys,
        "LSMinimumSystemVersion": "26.0",
        "NSHighResolutionCapable": not args.engine_only,
        # macOS shows this when voice chat first opens the microphone.
        "NSMicrophoneUsageDescription": "Voice chat sends your microphone to the players on your server while you hold the voice chat key.",
        "NSLocalNetworkUsageDescription": (
            "CoD2 Unbound uses your local network to find and join games and let other players join games you host."
        ),
        "LSApplicationCategoryType": "public.app-category.action-games",
        "LSSupportsGameMode": not args.no_game_mode,
        "CoD2AutomaticShaderSetup": True,
        # No frame cap here: the engine defaults to 250 and the player's own setting (the launcher's,
        # or config_mp.cfg) decides.
        "CoD2LaunchArguments": f'+set r_mode {args.resolution} '
            f'+set r_fullscreen 1 +set r_borderless {int(args.fullscreen != "exclusive")} '
            '+set r_swapInterval 0 +set in_rawmouse 1 +set m_filter 0 +set cl_mouseAccel 0 '
            '+set logfile 0 +set developer 0 +set com_introPlayed 1',
        # Join links: cod2x://host:port, and cod2:// read the same way. Both open Connect to Address.
        "CFBundleURLTypes": [{
            "CFBundleURLName": "CoD2x server link",
            "CFBundleTypeRole": "Viewer",
            "CFBundleURLSchemes": ["cod2x", "cod2"],
        }, {
            # The website's "Open in CoD2 Unbound": cod2unbound://setup/<id> opens that player setup.
            "CFBundleURLName": "CoD2 Unbound setup link",
            "CFBundleTypeRole": "Viewer",
            "CFBundleURLSchemes": ["cod2unbound"],
        }],
        # Opening a recording plays it; opening a config shows the import review (only as an
        # alternate handler, so .cfg files keep opening in the player's text editor by default).
        "CFBundleDocumentTypes": [
            {"CFBundleTypeName": "Call of Duty 2 demo", "CFBundleTypeRole": "Viewer", "LSHandlerRank": "Default",
             "LSItemContentTypes": ["com.cod2unbound.app.demo"]},
            {"CFBundleTypeName": "Call of Duty 2 config", "CFBundleTypeRole": "Viewer", "LSHandlerRank": "Alternate",
             "LSItemContentTypes": ["com.cod2unbound.app.config"]},
        ],
        "UTImportedTypeDeclarations": [
            {"UTTypeIdentifier": "com.cod2unbound.app.demo", "UTTypeDescription": "Call of Duty 2 demo",
             "UTTypeConformsTo": ["public.data"], "UTTypeTagSpecification": {"public.filename-extension": ["dm_1"]}},
            {"UTTypeIdentifier": "com.cod2unbound.app.config", "UTTypeDescription": "Call of Duty 2 config",
             "UTTypeConformsTo": ["public.plain-text"], "UTTypeTagSpecification": {"public.filename-extension": ["cfg"]}},
        ],
    }
    if args.version == release_version and build_version != release_version:
        info["CoD2BuildVersion"] = build_version
    if game_dir:
        info["CoD2GameDirectory"] = game_dir
    if not args.engine_only:
        launcher = args.launcher
        if launcher is None:
            launcher_output = pathlib.Path(staging.name) / "launcher-build"
            subprocess.run([str(root / "scripts/build-launcher.sh"), str(launcher_output)], check=True)
            launcher = launcher_output / "CoD2Launcher"
        if not launcher.is_file():
            parser.error("Swift launcher executable does not exist")
        subprocess.run(["lipo", str(launcher), "-verify_arch", "arm64"], check=True)
        launcher_build = subprocess.check_output(["vtool", "-show-build", str(launcher)], text=True)
        if not re.search(r"minos 26\.0(?:\.0)?\s", launcher_build):
            parser.error("launcher must be built for macOS 26.0")
        for line in subprocess.check_output(["otool", "-L", str(launcher)], text=True).splitlines()[1:]:
            dependency = line.strip().rsplit(" (", 1)[0]
            if not dependency.startswith(("/System/", "/usr/lib/")):
                parser.error(f"non-system launcher dependency: {dependency}")
        shutil.copy2(launcher, macos / "CoD2Launcher")
        expect(macos, "CoD2Launcher")
        expect(game_contents, "Info.plist", "_CodeSignature/CodeResources")
        game_info = dict(info)
        game_info.update(CFBundleExecutable="cod2_macos", CFBundleIdentifier=args.bundle_id + ".game",
                         NSHighResolutionCapable=False, CoD2AutomaticShaderSetup=False, CoD2LaunchArguments="")
        for key in ("CFBundleURLTypes", "CFBundleDocumentTypes", "UTImportedTypeDeclarations"):
            game_info.pop(key, None)
        game_info.pop("CoD2GameDirectory", None)
        game_resources = game_contents / "Resources"
        game_resources.mkdir()
        for icon_file in icon_files:
            shutil.copy2(icon_file, game_resources / icon_file.name)
        expect(game_resources, *(icon_file.name for icon_file in icon_files))
        with (game_contents / "Info.plist").open("wb") as file:
            plistlib.dump(game_info, file)
        # A second engine is nested code: it carries its own signature and entitlements
        # before the game app's signature seals it.
        for engine in engines[1:]:
            codesign(engine, entitlements, args.bundle_id + ".game" + engine.name[len("cod2_macos"):].replace("_", "."))
        for server in hosted:
            # No entitlements: a server records nothing and loads only system libraries.
            codesign(server, None, args.bundle_id + ".server" + (".stock" if server.name.endswith("_stock") else ""))
        codesign(game_contents.parent, entitlements)
        info["LSSupportsGameMode"] = False
        info["CoD2AutomaticShaderSetup"] = False
        info["CoD2DefaultResolution"] = args.resolution
        info["CoD2DefaultFullscreen"] = args.fullscreen or "spaces"
        if args.sentry_dsn:
            # The launcher reads it (CrashReporting.infoKey) and sends a report only when the player turns sending on.
            # HTTPS, or a plain-HTTP stand-in on this Mac for tests.
            if not re.fullmatch(r"https://[A-Za-z0-9]+(:[A-Za-z0-9]*)?@[^/@:\s]+(:\d+)?(/[^\s?#@]*)?/\d+", args.sentry_dsn) and \
                    not re.fullmatch(r"http://[A-Za-z0-9]+(:[A-Za-z0-9]*)?@(127\.0\.0\.1|localhost)(:\d+)?/\d+", args.sentry_dsn):
                parser.error("--sentry-dsn must look like https://<public key>@<host>/<project id>")
            info["CoD2SentryDSN"] = args.sentry_dsn
        if args.posthog_key:
            info["CoD2PostHogKey"] = args.posthog_key
        # SIL OFL 1.1 typefaces travel with their licence texts; the launcher also
        # registers them at runtime when run outside a bundle.
        fonts = root / "launcher/Resources/Fonts"
        subprocess.run([str(root / "scripts/fetch-launcher-fonts.sh"), "--check"], check=True, stdout=subprocess.DEVNULL)
        font_names = subprocess.check_output([root / "scripts/fetch-launcher-fonts.sh", "--list"], text=True).splitlines()
        expect(resources / "Fonts", *font_names)
        shutil.copytree(fonts, resources / "Fonts", ignore=shutil.ignore_patterns(".*"))
        info["ATSApplicationFontsPath"] = "Fonts"
        for policy in ["ConfigCatalog.json", "ConfigRulesets.json", "ConfigOptimizer.json", "WeaponNames.json"]:
            shutil.copy2(root / "launcher/Resources" / policy, resources / policy)
            expect(resources, policy)
        for name in ["LICENSE", "NOTICE.md", "CREDITS.md"]:
            shutil.copy2(root / name, resources / name)
            expect(resources, name)
    if campaign:
        from campaign.stage import install
        folder = resources / "Campaign"
        expect(folder, *install(args.stock_engine.parent, folder, "macos"))
        executable = folder / "campaign_client"
        commands = subprocess.check_output(["otool", "-l", executable], text=True)
        paths = re.findall(r"cmd LC_RPATH\n.*?path (.*?) \(offset", commands, re.DOTALL)
        if set(paths) != {"@executable_path/campaign", "@executable_path/../../Helpers/CoD2 Game.app/Contents/Frameworks"}:
            parser.error("Build the test campaign with CMAKE_BUILD_WITH_INSTALL_RPATH=ON.")
        for path in [executable, folder / "campaign/libcampaign_vm.dylib",
                     folder / "campaign/campaign_menu", folder / "campaign/campaign_progress"]:
            codesign(path)
    with (contents / "Info.plist").open("wb") as file:
        plistlib.dump(info, file)
    codesign(app, entitlements)
    subprocess.run(["codesign", "--verify", "--deep", "--strict", str(app)], check=True)
    if args.component_manifest:
        report_components(app, expected)
        args.component_manifest.write_text(json.dumps({"app": app.name, "files": sorted(expected)}, indent=2) + "\n")
    if destination.exists():
        previous = pathlib.Path(staging.name) / "previous.app"
        os.replace(destination, previous)
        try:
            os.replace(app, destination)
        except OSError:
            os.replace(previous, destination)
            raise
    else:
        os.replace(app, destination)
    staging.cleanup()
    print(f"Created {destination}. Launch it once to register cod2x:// links.")
    print("Build with COD2_X64=ON and COD2_FEATURE_CFLAGS=-DCOD2_CODX=1; game data stays outside the bundle.")


if __name__ == "__main__":
    main()
