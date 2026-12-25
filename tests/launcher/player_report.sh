#!/bin/sh
# Report a Problem: the page's own cases, and the request to a stand-in for the service on 127.0.0.1.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cod2-player-report.XXXXXX")
service=
trap 'if [ -n "$service" ]; then kill "$service" 2>/dev/null || true; fi; rm -rf "$scratch"' EXIT INT TERM
taskpolicy -b nice -n 19 bash "$root/scripts/build-launcher.sh" "$scratch/core" --test
taskpolicy -b nice -n 19 /usr/bin/xcrun swiftc -j 1 -swift-version 6 -strict-concurrency=complete -warnings-as-errors \
    -target arm64-apple-macos26 -sdk "$(/usr/bin/xcrun --sdk macosx --show-sdk-path)" -O -parse-as-library \
    -import-objc-header "$root/launcher/NativeSetup.h" \
    "$root/launcher/Core.swift" "$root/launcher/Presentation.swift" "$root/launcher/PlayerReport.swift" "$root/tests/launcher/PlayerReportTests.swift" \
    "$scratch/core/NativeSetup.o" "$scratch/core/NativeShaders.o" "$scratch/core/URL.o" \
    -framework AppKit -lz -o "$scratch/PlayerReportTests"
python3 "$root/tests/launcher/report_service.py" "$scratch/address" "$scratch/asked.json" &
service=$!
tries=0
until [ -s "$scratch/address" ]; do tries=$((tries + 1)); [ "$tries" -lt 100 ] || exit 1; sleep 0.1; done
# Text on the Mac can't hold the half letter that one case has in it; without it the case still says the same.
python3 - "$root/tests/browser/player_report_cases.json" "$scratch/cases.json" <<'PYTHON'
import json, sys
with open(sys.argv[1], encoding="utf-8") as file: cases = json.dumps(json.load(file), ensure_ascii=False)
with open(sys.argv[2], "wb") as file: file.write(cases.encode("utf-8", "ignore"))
PYTHON
"$scratch/PlayerReportTests" "$scratch/cases.json" "$root/.github/ISSUE_TEMPLATE/bug_report.yml" "$scratch/address"
python3 - "$scratch/asked.json" <<'PYTHON'
import json, sys
asked = json.load(open(sys.argv[1], encoding="utf-8"))
for request in asked:
    assert not {"origin", "cookie", "referer"} & set(request["headers"]), request["headers"]
(sent,) = [request["body"] for request in asked if request["path"] == "/sent" and request["body"]]
assert set(sent) == {"v", "ticket", "subject", "what", "before", "expected", "place", "often", "facts"} and sent["v"] == 1 and sent["subject"] == "", sent
assert set(sent["facts"]) == {"app", "games", "browser", "system", "graphics", "window"} and sent["facts"]["browser"] is None, sent
assert "203.0.113.9" not in json.dumps(asked), "an address left the computer"
assert [request["body"]["ticket"] for request in asked if request["path"] == "/late" and request["body"]] == ["t.1", "t.2"]
print("PASS: the request is the page's, with no cookie, no origin and nothing private")
PYTHON
