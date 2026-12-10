"""Report extra and missing package files for release review."""


def report_components(root, expected, *, optional=(), label=None):
    expected = set(expected)
    if not expected:
        raise ValueError("No components were declared for the package")
    if not root.is_dir():
        raise ValueError("Component inventory needs a staged package directory")
    found = {
        path.relative_to(root).as_posix()
        for path in root.rglob("*")
        if path.is_symlink() or path.is_file()
    }
    unexpected = sorted(found - expected - set(optional))
    missing = sorted(expected - found)
    print(f"Package components for {label or root.name}: {len(found)} found, "
          f"{len(unexpected)} unexpected, {len(missing)} missing", flush=True)
    for kind, paths in (("Unexpected", unexpected), ("Missing", missing)):
        for path in paths:
            print(f"{kind} component: {path!r}", flush=True)


def disk_image_components(manifest):
    """Return the files a release disk image must hold and those it may hold."""
    app = manifest["app"]
    expected = {"Applications", ".DS_Store", ".VolumeIcon.icns"}
    expected |= {f"{app}/{item}" for item in manifest["files"]}
    optional = {
        # The window picture, as each disk image builder stores it.
        ".background.tiff", ".background/background.png", ".background/background@2x.png",
        # hdiutil may leave filesystem metadata.
        ".fseventsd/no_log",
        # The notarization ticket, present once the app has been stapled.
        f"{app}/Contents/CodeResources",
    }
    return expected, optional
