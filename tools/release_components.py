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
