# CoD2 Unbound 0.4.5 verification

Recorded on 4 December 2026, the day before the release, on the same Mac as
0.4.4: a Mac mini (Apple M6, macOS 27, the macOS 27 SDK) with one 5K display.
GitHub Actions were still switched off, so the checks below were run on that
Mac.

0.4.5 changes the launcher and the engines. In the launcher, Launch opens the
game at its own menu, joining a server is called Join, and setup asks for
your config. In the engines, three faults are fixed and more text and file
names are held inside their limits. The
[release notes](../../CHANGELOG.md#045---2026-12-05) list every change.

## What was run

- **The launcher's tests without windows**: 163 passes, no failure. They
  include new tests for this release: Launch opens the menu whatever is
  selected, pending or in the history; Rejoin Last Server works for an
  address with no saved row; setup finds a profile only inside the chosen
  game folder and reads none before it is picked; a config is reviewed before
  it is accepted, fills the name, becomes the Main loadout when setup
  finishes, and is dropped on Skip, on Back to the defaults and on a file
  with nothing to bring in.
- **Every launcher screen, captured.** The full capture suite: 558 captures
  (every screen in both appearances) at full size and again at the smallest
  window, the increased-contrast, reduced-transparency and reduced-motion
  passes, the window-driving suites, overlays and navigation: 17 phases.
  Eleven passed in the full run. Four stopped because another app on this Mac
  came to the front while they ran, and two were skipped because they read
  the output of one of those four; the six were run again and passed.
- **One finding from the shape audit, fixed.** The "Use This Profile" button
  in setup was taller than the buttons of the rows beside it, so its side and
  top insets differed. It now has their size. The phases that show that
  screen were captured again with the fix, and the audit has no finding.
- **Captures on the release commit.** The version change alters the line
  Home shows for this release, so the full-size and smallest-window phases
  were run once more on the commit that carries it. Both passed.
- **The input checks, with the sanitizers on.** For each edition, built with
  the address and undefined-behaviour sanitizers, all eleven tests pass and
  all 54 stock maps load. They include the tests added since 0.4.4: menu,
  sound and map file names, translated messages and scoreboard rows stay
  inside their buffers, and every stock string-table line and value comes out
  as it did before the limits were added.
- **The settings catalogue matches the engines**: 673 settings for the
  original 1.3 and 851 for CoD2x, no difference.
- **The three engine faults**, each reproduced on this Mac before its fix and
  run again after it, on the branch that carried them: the graphics choices
  from setup on a new profile's first start, the borderless CoD2x window on a
  Retina display, and a download from a server's web address across a map
  change, `map_restart` and `fast_restart`.
- **The release content check.** Every file that ships was checked for
  licensed game files, key files, anything shaped like a CD key and this
  Mac's folder names: 88 files in the disk image, none refused. The sample
  screens are no longer in the shipped launcher, so it no longer carries the
  sample CD key.
- **The package.** Built from `14ce91d4`, signed with the project's
  Developer ID and notarized (app submission
  `e737842a-bb22-45e5-8253-2bca4856486d`, disk image submission
  `479c3ca7-e0f0-422c-906f-417f693ad2cf`, both accepted). From the disk
  image: the checksums match, the app passes
  `codesign --verify --deep --strict`, Gatekeeper's assessment and the bundle
  audit, and reports version 0.4.5. `tests/packaging/release_smoke.py`
  started all six engines from it: both games with OpenGL and with Metal
  loaded Toujane and quit cleanly, and both dedicated servers answered.
- **The notarized launcher starting the game.** The app from the disk image
  was started with `--play --exit-after-game` and a forwarded argument, in a
  new private home with a made-up CD key. It prepared the shaders and started
  the Metal game with nothing to join: no server address among the game's
  arguments, and the forwarded argument present. The game was still running
  20 seconds later, was then stopped, and the launcher closed after it.

## Known differences

- **A web download that outlives a map change.** The original leaves a
  joining player on the connecting screen when the server changes or restarts
  its map during a download from its web address. Every build of this project
  now lets that player finish joining. It is recorded in
  [intended differences](intended-differences.md).
- **`fast_restart` during a download from the game server itself** still
  needs a reconnect. The README keeps that line.
- **The component report names two files it should expect.** The disk
  image's window picture and the notarization ticket inside the app are
  reported as unexpected. Both belong there; issue 464.
- **A copy fetched by hand with the download tool.** A complete game folder
  that still holds the tool's own `.DepotDownloader` folder is treated as an
  unfinished download, as in 0.4.4; issue 466.

## What was not

- **A match against other people.** The engines were started, loaded a map
  and answered on loopback. Nobody joined a public server with this build.
- **The Launch button clicked by hand in the packaged app.** The launch plan
  is tested without windows and the notarized app started the game through
  its direct start, which takes the same path; the button itself was not
  clicked, and nobody looked at the game's menu on screen.
- **Setup run by hand with a player's own Windows install.** The config
  question was tested with made-up files and profiles, not with a real
  install's folder.
- **An update from 0.4.4 to 0.4.5 inside the app.** The update check, the
  download and its checks are unchanged from 0.4.4 and were not run again
  against real release files.
- **The real-app launcher tests.** `tests/launcher/lifecycle.py` stops at an
  expectation from before loadouts held the display size (issue 465); it and
  the two tests beside it are not part of the suite and were not brought up
  to date for this release.
