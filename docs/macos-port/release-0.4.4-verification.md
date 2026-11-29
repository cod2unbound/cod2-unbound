# CoD2 Unbound 0.4.4 verification

Recorded on 29 November 2026, on the same Mac as 0.4.3: a Mac mini (Apple M6,
macOS 27, the macOS 27 SDK) with one 5K display. GitHub Actions were still
switched off, so the checks below were run on that Mac.

0.4.4 changes the engines and the launcher. The engines check what they
receive from servers, players and map files more strictly, and a LAN-only
dedicated server no longer contacts public services. The launcher's changes
are the ones listed in the [release notes](../../CHANGELOG.md#044---2026-11-29).

## What was run

- **Six engines build.** The original 1.3 game and CoD2x each build as an
  OpenGL game, a Metal game and a dedicated server, arm64, Release.
- **The input checks, with the sanitizers on.** For each edition, built with
  the address and undefined-behaviour sanitizers, all eight malformed-input
  cases pass and all 54 stock maps load.
- **Server behaviour is unchanged where it should be.** For each edition's
  dedicated server, the same recorded two-player command stream was replayed
  twice for 600 server frames on Toujane; the recordings equal those of the
  engines before this release.
- **A LAN-only server stays off public services.** With outside traffic
  blocked and recorded, a `dedicated 1` server of each edition answered on
  loopback and made no outside lookup or connection; a `dedicated 2` server
  sent its heartbeat, here to a local stand-in for the public list.
- **Setup finds a renamed Steam folder.** The first-run test has a copy under
  another folder name in a second Steam library, and a manifest that names a
  path instead of a folder; it fails on the old code and passes on the new.
- **The launcher's tests without windows**: 158 passes, no failure.
- **Every launcher screen, captured.** The full capture suite: 548 captures
  (every screen in both appearances) at full size and again at the smallest
  window, the
  increased-contrast, reduced-transparency and reduced-motion passes, the
  window-driving suites, overlays and navigation: 17 phases. Sixteen passed
  in the full run. The seventeenth, the shell accessibility pass, failed on
  its own expectation: it still looked for the old sentence of Setup's
  "not enough room" message. The expectation was corrected and that phase
  retaken on its own; it passed. The shape audit has no finding.
- **The release content check, on a Mac package for the first time.** Before
  signing, every file that ships is checked for licensed game files, key
  files, anything shaped like a CD key, and this Mac's folder names. It
  stopped the first three package builds, rightly:
  - the six engine programs, the Metal library and the shader library each
    carried the full path of the folder they were built in. The builds now
    write file names relative to the source tree and leave out the linker's
    list of object files. The packaged app was then searched again, apart
    from the check: no file names a personal folder (the launcher's sample
    account, `/Users/Player`, aside);
  - the launcher carries the all-zero sample CD key that its sample screens
    show. The check now accepts that one value, by digest, in the launcher
    only.
- **The package.** Built from `9cabb2a8`, signed with the project's Developer
  ID and notarized (submission `0227479c-6409-4d54-b55c-84d6de2f1f5d`,
  accepted). From the disk image: the checksums match, the app passes
  `codesign --verify --deep --strict`, Gatekeeper's assessment and the bundle
  audit, and reports version 0.4.4. `tests/packaging/release_smoke.py` started
  all six engines from it: both games with OpenGL and with Metal loaded
  Toujane and quit cleanly, and both dedicated servers answered.

## Known differences

- **Three things a host can see.** A second connection attempt from the same
  internet address while the first is still connecting is refused once and
  may try again; reserved slots stay empty when `sv_privateClients` is set
  without `sv_privatePassword`; `printentities` needs cheats. Each is
  recorded in [intended differences](intended-differences.md).
- **Earlier releases carry the build folder's path.** The same build steps
  made 0.3.0 to 0.4.3, so their programs are expected to name the folder they
  were built in. Those files are not replaced; this release supersedes them.
- **The sample screens are still inside the shipped launcher.** Nothing in the
  app opens them. Keeping them out of the shipped app is issue 235.

## What was not

- **A match against other people.** The engines were started, loaded a map
  and answered on loopback. Nobody joined a public server with this build.
- **A Mac game joining a Mac server through the launcher.** The recorded
  replays use the engines' own test clients.
- **An update from 0.4.3 to 0.4.4 inside the app.** The update check, the
  download and its checks are unchanged from 0.4.3 and were not run again
  against real release files.
- **Setup's "not enough room" sentence.** It reads "about 4.00 GB"; saying
  "about 4 GB" is issue 234.
