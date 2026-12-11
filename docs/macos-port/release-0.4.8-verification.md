# CoD2 Unbound 0.4.8 verification

Recorded on 11 December 2026 on an Apple silicon Mac running macOS 27.0.1
with the macOS 27.2 SDK. The package was built from `0e400432`. See the
[release notes](../../CHANGELOG.md#048---2026-12-11).

## Package

- Apple accepted the app (submission `bb0ec426-df1c-43d4-81c6-e5f8b9190b19`)
  and the disk image (submission `def95451-66b4-4405-b80a-1964f7add539`).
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

- The launcher core tests passed, including the bundled release news.
  Launch/setup and server-refresh tests passed. The renderer shader-option
  fixture passed with AddressSanitizer and UndefinedBehaviorSanitizer.
- The settings catalogue matched both engines, with 673 settings in Original
  1.3 and 851 in CoD2x. The plain and CoD2x engine exports each passed a
  fresh-export check. The CoD2x export used the engine URL parser.

## Packaged app

The window checks used the unmodified app from the notarized, read-only
disk image. Each run used a private home and a loopback server on Toujane.
The Servers list started from a local entry saved in that test home.
A separate process delivered the external `cod2://` links to the launcher.

| Edition and renderer | Home Launch | Servers Join with game closed | Home Join with game open | External link and Join with game open | Typed address and Join with game open |
| --- | --- | --- | --- | --- | --- |
| Original 1.3, OpenGL | Game menu | Connected | Connected | Connected | Connected |
| Original 1.3, Metal | Game menu | Connected | Connected | Connected | Connected |
| CoD2x, OpenGL | Game menu | Connected | Connected | Connected | Connected |
| CoD2x, Metal | Game menu | Connected | Connected | Connected | Connected |

All 16 joins reached active play. The dedicated server logged the named test
player entering active play each time. The three running-game Join routes
kept the same game process. Screenshots, shader logs and server logs were
kept for each case.

Both packaged Metal editions displayed `CoD2 Unbound` and logged the Metal
backend. Both OpenGL editions used the verified original shader cache.
Two deliberate approximate OpenGL starts displayed the ` (approximate shaders)`
suffix and logged the approximate shader path. The smoke tests separately
started all four clients, loaded Toujane and exited cleanly.

## Launcher capture suite

The full capture runner completed 17 phases. Sixteen passed on the first run,
including standard and minimum-size captures, the accessibility appearances,
the overlay and navigation checks, and Config Studio actions. The
`shell-actions` phase initially sent its new clicks to the parent of the
Connect to Address sheet. The focused rerun with the sheet actions isolated
at the end passed the whole phase, including external links, typed addresses
and a password confirmation while the game was running.

## Limits

These checks used windowed play on a private server. Public multiplayer,
in-app update downloads, demo playback, config files opened from Finder and
full-screen play were outside this verification run.
