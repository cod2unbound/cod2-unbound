"""Run menu, settings and replay checks on both locally staged editions."""
import argparse
import functools
import hashlib
import http.server
import json
import os
import platform
import shutil
import signal
import subprocess
import tempfile
import threading
import time
import urllib.request
from pathlib import Path

from site_policy import HEADER, policy_for


class LoopbackSite(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        path = Path(self.translate_path(self.path))
        self.send_header(HEADER, policy_for(path / "index.html" if path.is_dir() else path, local=True))
        super().end_headers()

    def log_message(self, *args):
        pass


def stop(process):
    if process.poll() is None:
        os.killpg(process.pid, signal.SIGTERM)
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()


def probe(browser, flags, script, args, folder, timeout):
    with tempfile.TemporaryDirectory() as profile, (folder / "checker.log").open("w") as log:
        proc = subprocess.Popen([browser, *flags, "--no-first-run", "--disable-background-networking",
                                 "--disable-extensions", "--remote-debugging-port=0",
                                 "--user-data-dir=" + profile, "about:blank"],
                                stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        try:
            port_file = Path(profile, "DevToolsActivePort")
            for _ in range(150):
                if proc.poll() is not None:
                    raise RuntimeError("Browser exited during startup")
                if port_file.exists() and port_file.read_text().splitlines():
                    break
                time.sleep(.2)
            port = port_file.read_text().splitlines()[0]
            with urllib.request.urlopen(f"http://127.0.0.1:{port}/json/version", timeout=5) as response:
                (folder / "browser.json").write_bytes(response.read())
            cmd = ["node", str(Path(__file__).with_name(script)), "--port", port, *map(str, args)]
            if script == "compare_replay.mjs":
                # The Node checker starts its replay timer after provisioning.
                # Allow its archive phase and one outstanding DevTools call.
                timeout += 900 + 120
            result = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, timeout=timeout)
            if result.returncode:
                raise RuntimeError(f"Checker exited {result.returncode}")
        finally:
            stop(proc)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True, help="Contains stock, cod2x, stock-picker, cod2x-picker sites")
    parser.add_argument("--browser", required=True)
    parser.add_argument("--browser-flag", action="append", default=[])
    parser.add_argument("--install", type=Path, required=True, help="Isolated install with archives only")
    parser.add_argument("--demo", type=Path, required=True)
    parser.add_argument("--config", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--build", required=True, help="Provenance of tested game artifacts")
    parser.add_argument("--timeout", type=int, default=600)
    opts = parser.parse_args()
    opts.output.mkdir(parents=True, exist_ok=False)
    report = {"build": opts.build, "platform": platform.platform(), "results": {}}
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(LoopbackSite, directory=str(opts.root)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        for edition in ("stock", "cod2x"):
            for name in ("menu", "settings-dx7", "settings-dx9", "replay-dx7", "replay-dx9"):
                check, _, renderer = name.partition("-")
                site = edition + ("-picker" if check == "settings" else "")
                folder = opts.output / f"{edition}-{name}"
                folder.mkdir()
                required = [opts.root / site / "cod2.wasm", opts.root / site / "cod2.js", opts.root / site / "cod2.html"]
                args = ["--site", f"http://127.0.0.1:{server.server_port}/{site}/cod2.html"]
                if check == "menu":
                    script = "check_menu_navigation.mjs"
                    args += ["--edition", edition, "--check-key-storage"]
                elif check == "settings":
                    script = "check_player_settings.mjs"
                    required.append(opts.install / "main/iw_00.iwd")
                    args += ["--renderer", renderer, "--install", opts.install, "--use-test-profile"]
                else:
                    script = "compare_replay.mjs"
                    required += [opts.demo, opts.config]
                    args += ["--renderer", renderer, "--demo", opts.demo, "--config", opts.config, "--output", folder,
                             "--timeout", opts.timeout]
                if check != "settings":
                    required.append(opts.root / site / "game-data/manifest.json")
                missing = [str(p) for p in required if not p.is_file()]
                if not shutil.which(opts.browser) or not shutil.which("node"):
                    missing.append("browser or Node executable")
                result = {"status": "skip", "missing": missing}
                if not missing:
                    result = {"sha256": {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in required[:3]}}
                    try:
                        probe(opts.browser, opts.browser_flag, script, args, folder, opts.timeout)
                        result["status"] = "pass"
                    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
                        result.update(status="fail", reason=str(exc))
                (folder / "result.json").write_text(json.dumps(result, indent=2))
                report["results"][folder.name] = result
                (opts.output / "summary.json").write_text(json.dumps(report, indent=2))
                print(folder.name, result["status"], flush=True)
    finally:
        server.shutdown()
        server.server_close()
    return int(any(r["status"] != "pass" for r in report["results"].values()))


if __name__ == "__main__":
    raise SystemExit(main())
