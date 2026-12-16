"""Verify WebContent cleanup around a disposable Safari archive startup test."""
import argparse
import os
import subprocess
import time
from contextlib import contextmanager
from pathlib import Path


def content_processes(rows):
    workers = {}
    for line in rows.splitlines():
        if not line.strip():
            continue
        pid, *started, cpu_time, command = line.split(None, 7)
        name = Path(command).name
        if name == "com.apple.WebKit.WebContent" or name.startswith("com.apple.WebKit.WebContent."):
            workers[int(pid), " ".join(started)] = cpu_time
    return workers


def snapshot():
    return content_processes(subprocess.check_output(
        ["/bin/ps", "-axo", "pid=,lstart=,time=,comm="], text=True, errors="replace",
        env={**os.environ, "LC_ALL": "C"}, timeout=5))


def archive_users(start):
    # Limit the query to archive directories created by new automation origins.
    base = Path.home() / "Library/Containers/com.apple.Safari/Data/tmp/SafariAutomation"
    users = set()
    for folder in base.glob("*/Origins/*/*/FileSystem/hosted-iwd-v1"):
        try:
            if folder.stat().st_birthtime < start or folder.resolve() != folder:
                continue
        except FileNotFoundError:
            continue
        result = subprocess.run(["/usr/sbin/lsof", "-nP", "-Fp", "+d", folder],
                                capture_output=True, text=True, timeout=5)
        if result.returncode not in (0, 1):
            raise RuntimeError("Cannot check Safari archive handles")
        users.update(int(row[1:]) for row in result.stdout.splitlines() if row.startswith("p"))
    return users


class WorkerCheck:
    def __init__(self):
        self.before = snapshot()
        self.start = time.time()
        self.owners = set()
        self.seen = set()

    def sample(self):
        processes = snapshot()
        users = archive_users(self.start)
        for key in processes:
            if key[0] in users and key not in self.owners:
                print(f"Safari archive worker {key[0]} started {key[1]}", flush=True)
                self.owners.add(key)
        # WebKit also keeps idle spare processes and can reuse an earlier one.
        # Neither the launch time nor a PID alone establishes ownership.
        current = {k: v for k, v in processes.items() if k not in self.before or k in self.owners}
        self.seen.update(current)
        return current

    def verify_exit(self, grace, quiet):
        deadline = time.monotonic() + grace
        previous = self.sample()
        since = time.monotonic()
        while previous:
            if time.monotonic() >= deadline:
                raise RuntimeError(f"WebContent still running after Safari test: {sorted(previous)}")
            time.sleep(0.25)
            current = self.sample()
            if current != previous:
                since = time.monotonic()
            elif self.owners and self.owners.isdisjoint(current) and time.monotonic() - since >= quiet:
                print(f"Other WebContent processes with unchanged CPU time: {sorted(current)}")
                break
            previous = current
        print(f"Safari archive workers observed {len(self.owners)}, remaining 0", flush=True)


@contextmanager
def watch_workers(grace=15, quiet=3):
    """Wrap session creation through driver shutdown, including failed starts."""
    check = WorkerCheck()
    try:
        yield check
    finally:
        check.verify_exit(grace, quiet)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", nargs="+", help="Safari acceptance command after --")
    args = parser.parse_args()
    with watch_workers() as check:
        with subprocess.Popen(args.command) as run:
            while run.poll() is None:
                check.sample()
                try:
                    run.wait(timeout=0.25)
                except subprocess.TimeoutExpired:
                    continue
    if run.returncode:
        return run.returncode
    if not check.owners:
        raise RuntimeError("No Safari archive worker identified during startup")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
