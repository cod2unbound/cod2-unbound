# CoD2 Unbound 0.4.6 verification

Recorded on 10 December 2026 on the same Mac as 0.4.5: a Mac mini (Apple M6,
macOS 27, the macOS 27 SDK) with one 5K display. GitHub Actions were still
switched off, so the checks below were run on that Mac.

0.4.6 changes the engines only. A saved server list that was full comes back
at the next start, and three fixes change nothing on screen or in play. The
launcher's code is the same as 0.4.5's; only the version and the line Home
shows for it changed. The [release notes](../../CHANGELOG.md#046---2026-12-10)
list every change.

## What was run

Each engine fix was run on this Mac before and after, with engines built from
the commit before the four fixes and from the commits that carry them.

- **A full server list.** Saved lists were given to the original 1.3 game at
  its menu, and the list it saved again on quitting was read back. An ordinary
  list (3 servers, 2 favorites) and a list one short of full (19,999 and 127)
  came back whole before and after. A full list (20,000 and 128) came back
  empty before and whole after, byte for byte. Lists saved by the engine before
  the fix load in the new one and are saved again unchanged. A list file cut in
  half starts an empty list before and after, and the game quits normally.
- **The colour-mixer material.** The game's only stock material that hands a
  shader a colour constant this way is the colour mixer used by two developer
  views. A test build that logged the material reader showed that the fixed
  code is reached only with approximate shaders (twice, for that material), and
  that the old and the new code route the constant the same way there: the
  word left in the reader's buffer was the constant's own name. With prepared
  shaders it is never reached, and the Metal engines compile the colour mixer
  with its constants described, so they do not reach it for that material. Twenty views from four replayed demos are
  identical before and after, with prepared and with approximate shaders, and
  so is the colour-mixer developer view.
- **The follow banner.** The game draws its interface only when a next update
  from the server has arrived, so the banner never reads a missing one. A Mac
  client joined a local server with two test players as a spectator and
  followed one: "following" and the player's name showed before and after for
  the original 1.3 game, and after for CoD2x. The server was then paused for
  five seconds; the banner stayed up beside "Connection Interrupted", and play
  went on when the server resumed.
- **Script and effect declarations.** The engines were compared function by
  function before and after this one change. The script machine and the
  generated data are unchanged. 54 functions of the game (52 in a server)
  differ, in four ways: a script function now ends in a jump to the call that
  hands back its value instead of calling it and returning a made-up zero; a
  value read as 16 or 8 bits is cut to that size by the caller instead of being
  used whole; the bone lookup's result is tested by its declared type; and two
  print commands pass the same one-letter text as a constant instead of
  formatting it. None changes what a script sees.
- **Script-heavy play.** For each edition's dedicated server, the same
  recorded two-player command stream was replayed for 600 server frames on
  Toujane, twice before and twice after: all 600 frames, all player fields and
  the final entity dump are equal. The script machine's tests pass for both
  editions (60 checks each). In the follow sessions above, each edition's
  match ran through its time limit to the round end, the scoreboard showed the
  winner, and the next round started with the scripts running.
- **The input checks, with the sanitizers on.** For each edition, all eleven
  tests pass and all 54 stock maps load.
- **The settings catalogue matches the engines**: 673 settings for the
  original 1.3 and 851 for CoD2x, no difference.
- **The launcher's tests without windows.** The core tests pass with the new
  version line.
- **Demos against the original game.** The packaged original 1.3 engines of
  0.4.5 and 0.4.6 replayed four demos on Toujane, Carentan, Burgundy and
  Breakout and captured twenty views at 1080p. With Metal and with OpenGL the
  two releases' frames are identical; against the original Windows game the
  mean difference is 0.106 of 255 with Metal and 0.100 with OpenGL, the same
  in both releases.
- **The release content check.** 88 files in the disk image, none refused.
  The component report has no unexpected and no missing component: 41 in the
  app, 46 in the disk image.
- **The package.** Built from `2c5b5c30`, signed with the project's Developer
  ID and notarized (app submission `f3317009-bd90-413f-892a-787bee545e48`,
  disk image submission `b9a73f85-6611-42a4-b98c-9d916b18adfe`, both
  accepted). From the disk image: the checksums match, the app passes
  `codesign --verify --deep --strict`, Gatekeeper's assessment, the staple
  check and the bundle audit, and reports version 0.4.6.
  `tests/packaging/release_smoke.py` started all six engines from it: both
  games with OpenGL and with Metal loaded Toujane and quit cleanly, and both
  dedicated servers answered.
- **The real-app launcher tests.** `tests/launcher/real_app.sh` against the
  packaged app: `lifecycle.py` and `cold_url.py` passed.

## Known differences

- **A full saved server list.** The original empties a saved list that is full
  at the next start; every build of this project now loads it. It is recorded
  in [intended differences](intended-differences.md) with the three other
  fixes.

## What was not

- **A match against other people.** The engines were started, played against
  test players and answered on loopback. Nobody joined a public server with
  this build.
- **`real_handoff.py`.** The third real-app test started the packaged game,
  which reached its menu, but the game could not come to the front while
  another app was in use on this Mac, so the test stopped waiting. It needs a
  run with the screen free.
- **The launcher capture suite.** The launcher's code did not change, so the
  screens were not captured again. The line Home shows for this version
  before the news file answers is new text and was not captured.
- **A server list filled from the internet.** The full list was written for
  the test; no internet server list was fetched.
- **An update from 0.4.5 to 0.4.6 inside the app.** The update check, the
  download and its checks are unchanged from 0.4.5 and were not run again
  against real release files.
