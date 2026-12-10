"""Production signing on the release machine: settings, preflight, token and scrubbing.

  production.py check --settings FILE        the settings file is complete
  production.py preflight --settings FILE    and the checkout is clean and a token can be had
  production.py token --settings FILE        print a fresh token (for the release script only)

The private signing settings file is a small JSON object kept outside the
checkout. Its values are account and company details: no message here
prints them. The token is a secret: it is only ever written to stdout for
the release script to capture, and never logged.
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
from urllib.parse import urlsplit


KEYS = ("endpoint", "account", "profile", "timestamp_url", "token_resource",
        "expected_signer_organization")
TOKEN = re.compile(r"[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+")
HOST = re.compile(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?(?:\.[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?)+")


class Refused(ValueError):
    """Production signing will not start. The message never names a private value."""


def origin(value, schemes):
    url = urlsplit(value.removesuffix("/"))
    return (url.scheme in schemes and url.hostname and url.netloc == url.hostname
            and HOST.fullmatch(url.hostname) and not (url.query or url.fragment))


def load_settings(path):
    path = Path(path)
    if not path.is_file():
        raise Refused("the private signing settings file is missing")
    try:
        settings = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError):
        raise Refused("the private signing settings file is not readable JSON") from None
    if not isinstance(settings, dict) or set(settings) != set(KEYS):
        raise Refused(f"the private signing settings file must have exactly these keys: {', '.join(KEYS)}")
    if any(not isinstance(settings[key], str) or not settings[key] for key in KEYS):
        raise Refused("every signing setting must be a non-empty string")
    endpoint = settings["endpoint"].removesuffix("/")
    if not (HOST.fullmatch(endpoint) or origin(endpoint, ("https",))):
        raise Refused("endpoint must be the signing service's host name or HTTPS origin")
    for key in ("account", "profile"):
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9-]{1,99}", settings[key]):
            raise Refused(f"{key} must be a signing service resource name")
    url = urlsplit(settings["timestamp_url"])
    if url.scheme not in ("http", "https") or not url.hostname or url.username or url.password:
        raise Refused("timestamp_url must be an HTTP or HTTPS address")
    if not origin(settings["token_resource"], ("https",)):
        raise Refused("token_resource must be an HTTPS origin")
    if not re.fullmatch(r"[^\x00-\x1f\x7f]{1,128}", settings["expected_signer_organization"]):
        raise Refused("expected_signer_organization must be printable text")
    return {**settings, "endpoint": endpoint}


def clean_tree(root):
    """A release commit: HEAD exists and nothing is changed, staged or untracked."""
    try:
        subprocess.run(["git", "-C", str(root), "rev-parse", "--verify", "HEAD^{commit}"],
                       check=True, capture_output=True)
        status = subprocess.run(["git", "-C", str(root), "status", "--porcelain", "--untracked-files=all"],
                                check=True, capture_output=True, text=True).stdout
    except (OSError, subprocess.CalledProcessError):
        raise Refused("the source is not a git checkout") from None
    if status:
        count = len(status.splitlines())
        raise Refused(f"the checkout is not a clean release commit ({count} changed or untracked paths)")


def token(settings, az="az"):
    try:
        result = subprocess.run([az, "account", "get-access-token", "--resource", settings["token_resource"],
                                 "--query", "accessToken", "-o", "tsv"],
                                capture_output=True, text=True, timeout=120)
    except (OSError, subprocess.TimeoutExpired):
        raise Refused("could not run the Azure CLI to get a signing token") from None
    value = result.stdout.strip()
    # The CLI's own error text can name the account. Do not repeat it.
    if result.returncode or not TOKEN.fullmatch(value):
        raise Refused("could not get a signing token: the owner's Azure sign-in on this machine is needed")
    return value


def private_values(settings, *secrets):
    values = [value for value in secrets if value]
    for key in KEYS:
        value = settings.get(key, "")
        values.append(value)
        if key in ("endpoint", "token_resource", "timestamp_url"):
            host = urlsplit(value if "//" in value else f"https://{value}").hostname
            values.append(host or "")
    return sorted({value for value in values if len(value) >= 3}, key=len, reverse=True)


def scrub(text, settings, *secrets):
    """Replace the token and every private setting in text kept or shown."""
    for value in private_values(settings, *secrets):
        text = text.replace(value, "<private>")
    return TOKEN.sub(lambda match: "<private>" if len(match[0]) > 80 else match[0], text)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=("check", "preflight", "token"))
    parser.add_argument("--settings", type=Path, required=True)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[3])
    parser.add_argument("--az", default="az")
    args = parser.parse_args(argv)
    try:
        settings = load_settings(args.settings)
        if args.command == "check":
            print("The private signing settings file is complete.")
        elif args.command == "preflight":
            clean_tree(args.root)
            token(settings, args.az)
            print("Production signing can start: settings read, clean release commit, token available.")
        else:
            sys.stdout.write(token(settings, args.az) + "\n")
    except Refused as error:
        print(f"Production signing refused: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
