# CoD2 Unbound 0.4.8 verification

Recorded on 11 December 2026 on an Apple silicon Mac running macOS 27.0.1
with the macOS 27.2 SDK. The package was built from `ee8ed7ea`. See the
[release notes](../../CHANGELOG.md#048---2026-12-11).

## Package

- Apple accepted the app (submission `a44affd6-67d5-4daf-af7f-e9637c9af9c3`)
  and the disk image (submission `f0bbf3ce-ae59-4fda-8614-ef9ca068e8ba`).
  Both were stapled. The app from each archive passed strict signature
  verification, Gatekeeper, staple validation and the bundle audit. The
  launcher and game helper reported version 0.4.8, as did the launcher's
  embedded version metadata.
- Both archives matched `SHA256SUMS`. The app had 41 components, the ZIP
  had 42 and the disk image had 47, with zero unexpected or missing
  components in each. The release-content check passed for 89 files.
- Both dedicated servers from the mounted disk image answered a status
  request on loopback with Toujane loaded, then stopped. Neither draws a
  game window.
- The package's shader generator built a private OpenGL cache from owned
  game data, then verified 834 shader and constant files with SHA-256.

## Headless checks

- The launcher core tests passed, including the bundled release news. The
  preview text in the packaged launcher identified the Original 1.3 Metal
  title change. The renderer shader-option fixture passed with
  AddressSanitizer and UndefinedBehaviorSanitizer. All 11 game-window
  helper tests passed.
- The settings catalogue matched both engines, with 673 settings in Original
  1.3 and 851 in CoD2x. The plain and CoD2x engine exports each passed a
  fresh-export check. The CoD2x export contains the engine URL-parser call.

## Packaged app

The window checks used the unmodified app from the notarized, read-only
disk image. Each run used a private home and a loopback server on Toujane.
The Servers list started from a local entry saved in that test home.
A separate process delivered the external `cod2://` links to the launcher.

| Edition and renderer | Window title | Home Launch | Servers Join with game closed | Home Join with game open | External link and Join with game open | Typed address and Join with game open |
| --- | --- | --- | --- | --- | --- | --- |
| Original 1.3, OpenGL | CoD2 Unbound | Game menu | Connected | Connected | Connected | Connected |
| Original 1.3, Metal | CoD2 Unbound | Game menu | Connected | Connected | Connected | Connected |
| CoD2x, OpenGL | Call of Duty 2x Multiplayer | Game menu | Connected | Connected | Connected | Connected |
| CoD2x, Metal | Call of Duty 2x Multiplayer | Game menu | Connected | Connected | Connected | Connected |

All 16 joins loaded Toujane. The dedicated server recorded the named test
client in its active state each time. The three running-game Join routes
kept the same game process. Screenshots, shader logs and server logs were
kept for each case.

The Original 1.3 Metal window is now titled `CoD2 Unbound`. Both Metal
editions logged the Metal layer and in-process shader compilation. Both
OpenGL editions used the verified original shader cache.
The two deliberate approximate OpenGL starts logged that path and
displayed `CoD2 Unbound (approximate shaders)` and
`Call of Duty 2x Multiplayer (approximate shaders)`.

The package smoke test separately asserted all four titles. Each client opened
the menu, loaded Toujane with original shaders and exited with code 0.

## Launcher capture suite

On the earlier 0.4.8 candidate, the full capture runner completed 17 phases.
Sixteen passed on the first run, including standard and minimum-size captures,
the accessibility appearances, the overlay and navigation checks, and Config
Studio actions. The `shell-actions` phase initially sent its new clicks to the
parent of the Connect to Address sheet. The focused rerun with the sheet actions
isolated at the end passed the whole phase, including external links, typed
addresses and a password confirmation while the game was running. Launch/setup
and server-refresh tests also passed on that candidate.

The replacement changes the bundled preview sentence. The launcher core tests
checked the release news, and the mounted-app runs exercised Launch and Join.

## Limits

These checks used windowed play on a private server. Public multiplayer,
in-app update downloads, demo playback, config files opened from Finder and
full-screen play were outside this verification run.
