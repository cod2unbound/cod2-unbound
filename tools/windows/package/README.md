# Windows package signing

`tools/windows/release.sh` builds the installer and the dedicated-server
archive in two signing modes. Both sign the same files: every program and
library in the payload, the payload catalog, the uninstaller, Setup and the
server archive's catalog. Only the signatures differ between the two
packages; the unsigned `layout/` is the same.

## Lab mode (`test`, the default signer)

Kits and tests use it. The build makes a disposable code-signing
certificate and a local time-stamp server inside the container, signs with
Jsign and checks each file's chain with osslsigncode against that
certificate. Nothing leaves the machine.

```sh
tools/windows/release.sh test /path/to/launcher-win-x64.zip
```

## Production mode (`production`)

Signs with the project's publisher certificate through Microsoft's cloud
signing service. It needs:

- the private signing settings file, outside the checkout. Its default
  place is `~/.config/cod2-unbound/windows-signing.json`;
  `COD2_WINDOWS_SIGNING_SETTINGS` names another. It is a JSON object with
  exactly `endpoint`, `account`, `profile`, `timestamp_url`,
  `token_resource` and `expected_signer_organization`. Its values never go
  into the repository, a commit, a document or a kept log;
- the owner's Azure CLI sign-in on the release machine. The release asks it
  for a token (`az account get-access-token`) when signing starts. The
  token is passed on standard input to the signing container only, and is
  never written, printed or kept;
- a clean release commit: `git status --porcelain --untracked-files=all`
  prints nothing (no changed, staged or untracked file);
- `COD2_WINDOWS_TOOL_CACHE`, a folder holding `innosetup-7.1.1-x64.exe` and
  `jsign-7.6.jar`. Each is checked against its pinned SHA-256 before use;
- `COD2_WINDOWS_ENGINE_DEPS`, a folder with the prebuilt MinGW `curl/`
  (`curl-8.14.1-x86_64-w64-mingw32/`) and `sdl2/` entries in the layout
  `fetch-curl.sh` and `fetch-sdl2.sh` leave behind.

```sh
COD2_WINDOWS_TOOL_CACHE=/path/to/cache COD2_WINDOWS_ENGINE_DEPS=/path/to/deps \
  tools/windows/release.sh production /path/to/launcher-win-x64.zip
```

With both folders set, lab mode runs without a network too.

It refuses to start, before building anything, when the settings file is
missing or incomplete, the checkout is not clean, no token can be had or
the tool cache is not given. `production.py preflight` runs the same checks
on their own.

The build container runs with no network and never sees the token. When it
needs signatures it writes a request naming the files into the run's
`sign-queue/`. A second container, the only one with a network, runs
`sign_service.py`: it starts with a fresh token when the first request
appears, signs only programs, libraries, the uninstaller and catalogs
inside the run folder, stops at `COD2_SIGN_LIMIT` signatures (default 400;
a release needs 287) and scrubs every message it writes back. The run prints how many
signatures it made.

Each signature is then inspected field by field (`signature_fields.py`):
one SHA-256 signature, made by the key of the certificate it carries, over
the file's own digest, with an RFC 3161 time stamp that covers it, from a
certificate with the code-signing usage that names the organisation in the
settings file. The chain to Microsoft's root is not judged here: Linux
certificate stores do not carry that root. Windows judges it (`signtool
verify /pa`, `verify-publishers.ps1`, the launcher's updater).

## The launcher's publisher rule

A production Setup needs a Public launcher whose updater trusts the
publisher: published with `UpdatePublisherRules=<ROOT_SHA256>=<PROFILE_OID>`
(`tools/windows/vm-build.sh --export-x64 --publisher-rules "$(cat RULES_FILE)"`,
with `COD2_SENTRY_DSN` and `COD2_POSTHOG_KEY` set from their files so the
launcher keeps its two report questions; the wrapper refuses without them).
The profile usage is in every production signature, so read it from any
production-signed file into a private rules file outside the checkout:

```sh
python3 tools/windows/package/production.py rule \
  --settings ~/.config/cod2-unbound/windows-signing.json \
  --signed /path/to/production-signed.exe --out ~/.config/cod2-unbound/windows-publisher-rules.txt
```

The root is Microsoft's public-trust root, written in `production.py`;
`verify-publishers.ps1` checks the rule against Setup on Windows.

## One signer per release

At the end of either mode every signed file of the release is read again
and must carry the same signer: a package where some files have the lab
signature and some the publisher's is refused (`work/signature-sweep.txt`).
The release writes `work/signing-mode` (`lab` or `production`).
`tools/windows/check-package.sh` reads it: for a production package it
expects the organisation from the private signing settings file, for a lab
package the lab certificate in `work/`, so a file with the other signer
fails there too.

## Where each check runs

| Check | Mac or container | Needs Windows |
| --- | --- | --- |
| Settings, clean commit, token, cache digests | Mac | |
| Signature fields, time stamp, organisation, one signer | Container | |
| Catalog members against the signed files | Container | |
| Install, upgrade, repair, uninstall and servers (`check-package.sh`) | Container (Wine) | |
| Chain to Microsoft's root, revocation, SmartScreen | | Yes |
| Publisher rule of the updater (`verify-publishers.ps1`) | | Yes |
