"""Sign files for an offline release build, from a container that has the network.

The build container has no network and never sees the token. It writes a
numbered request naming files under the shared output folder; this service
signs them with Jsign through the cloud signing service and writes back a
result. The token arrives on standard input and stays in this process and
in Jsign's environment. Every text written back is scrubbed.
"""

import json
import os
from pathlib import Path
import subprocess
import sys
import time

from production import Refused, load_settings, scrub


# Inno Setup names the uninstaller it emits for signing .e32 or .e64.
SUFFIXES = (".exe", ".dll", ".cat", ".e32", ".e64")
BATCH = 48


def write_json(path, value):
    partial = path.with_name(path.name + ".partial")
    partial.write_text(json.dumps(value))
    partial.replace(path)


def requested(request, outside):
    paths = json.loads(request.read_text())
    if not isinstance(paths, list) or not 1 <= len(paths) <= BATCH:
        raise Refused("a request names 1 to 48 files")
    checked = []
    for name in paths:
        if not isinstance(name, str):
            raise Refused("a request named a file this service does not sign")
        path = Path(name)
        if (not path.is_absolute() or path.is_symlink()
                or path.suffix.lower() not in SUFFIXES or not path.is_file()
                or outside.resolve() not in path.resolve().parents):
            raise Refused("a request named a file this service does not sign")
        checked.append(str(path))
    return checked


def options(settings):
    return ["--storetype", "TRUSTEDSIGNING", "--keystore", settings["endpoint"],
            "--storepass", "env:COD2_SIGN_TOKEN",
            "--alias", f"{settings['account']}/{settings['profile']}",
            "--tsaurl", settings["timestamp_url"], "--tsmode", "RFC3161"]


def serve(queue, jar, settings, token, limit, outside, run=subprocess.run, clock=time.monotonic):
    env = {key: value for key, value in os.environ.items() if not key.startswith("COD2_SIGN_")}
    env["COD2_SIGN_TOKEN"] = token
    used = 0
    while not (queue / "stop").exists():
        (queue / "alive").write_text(f"{clock():.0f}\n")
        for request in sorted(queue.glob("*.request")):
            result = request.with_suffix(".result")
            if result.exists():
                continue
            try:
                paths = requested(request, outside)
                if used + len(paths) > limit:
                    raise Refused(f"this run may make at most {limit} signatures")
                used += len(paths)
                (queue / "signatures").write_text(f"{used}\n")
                completed = run(["java", "-jar", str(jar), "sign", "--alg", "SHA-256", "--replace",
                                 "--name", "CoD2 Unbound", *options(settings), *paths],
                                env=env, capture_output=True, text=True, timeout=900)
                output = scrub((completed.stdout + completed.stderr)[-4000:], settings, token)
                write_json(result, {"ok": completed.returncode == 0, "output": output})
            except (Refused, OSError, ValueError, subprocess.TimeoutExpired) as error:
                write_json(result, {"ok": False, "output": scrub(str(error), settings, token)})
        time.sleep(0.5)
    return used


def main(queue, jar, settings_path, limit, outside="/out"):
    token = sys.stdin.readline().strip()
    if not token:
        print("Signing service refused: no token on standard input", file=sys.stderr)
        return 1
    from package_installer import JSIGN_SHA256
    from release import sha256
    if sha256(Path(jar)) != JSIGN_SHA256:
        print("Signing service refused: the cached Jsign does not match its pinned SHA-256", file=sys.stderr)
        return 1
    settings = load_settings(settings_path)
    used = serve(Path(queue), Path(jar), settings, token, int(limit), Path(outside))
    print(f"Signing service stopped after {used} signatures.", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:]))
