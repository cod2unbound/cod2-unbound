# Native launcher

Build: `scripts/build-launcher.sh output/ws28/launcher` (Xcode Swift 6, no
packages). CMake's `cod2_launcher` and `cod2_macos_app` targets and both release
scripts use the same builder. Deployment target: arm64 macOS 26, Swift language
mode 6, complete strict concurrency, warnings as errors.

Source layout:

- `Core.swift`, `Presentation.swift`: validated settings, links, key storage and the
  Foundation-only formatting rules (maps, server badges, cm/360, release notes,
  scrims). Unit-tested.
- `Network.swift`, `MapArtwork.swift`: discovery, and the player's own loading screens
  decoded into a private cache.
- `Model.swift`: the one `LauncherModel`. It keeps the stored state (in a region per
  owner), start-up, navigation, the two windows, sheets and confirmations, the menu
  commands and the game's lifecycle. Each area's methods live in an extension file:
  `ModelSetup.swift`, `ModelServers.swift`, `ModelLibrary.swift`, `ModelSettings.swift`
  and `ConfigLauncherModel.swift`, each with its review-harness states.
- `Theme.swift`: colour tokens for dark and light, the bundled typefaces, and the
  glass surfaces and buttons with their accessibility material fallback.
- `Components.swift`: the shared building blocks from the design's Foundations board:
  page header and panels, form section, group and row, sheet scaffold and confirmation
  alert, empty state, banner, toast, status label, badge, chip, key caps, ping bars,
  progress bar, toolbar pill, scope switch, search pill, symbol button, pop-up button,
  text fields, checkbox, switch and the map-art frame every loading screen goes through.
- `Artwork.swift`: original fallback art drawn from the design's vector data, icon G
  at sidebar scale and the dog tags.
- `RootView.swift` and the page files: Home, Servers, Library and Configs in the main
  window, with Setup in its place until setup is done. Config Studio's document,
  profile, history, import, rules, binding, directory and match-summary models supply
  Configs through the shared session and store.
- `RecordingFacts.swift`, `RecordingStatistics.swift` (each player's numbers and the file they are
  saved in), `RecordingModel.swift`, `RecordingView.swift`: the page of one
  recording in Library › Demos, and the facts in the list's rows. The launcher never opens a
  recording itself: it runs `demofacts` (`tools/demofacts`, in the game app's Helpers), reads
  its answer, and ends it when it takes too long. Names in the answer come from strangers and
  are shown as cleaned text only. `Resources/WeaponNames.json` names the stock weapons.
- `RecordingPlaces.swift` (who was where at any moment), `RecordingMap.swift` (the same in words, the
  time line, names and colours), `MapPlans.swift`, `RecordingMapModel.swift`,
  `RecordingMapCanvas.swift`, `RecordingMapView.swift`: the match of a recording seen from
  above. `demofacts --places` says where everyone was, and `mapplan` (`tools/mapplan`) draws the
  map from the player's own game files.
- `ConfigsHomeView.swift`: Configs · Home, the page Configs opens on: your loadouts, then
  player setups from the signed catalogue (`ConfigDirectory.swift` reads and verifies it,
  `ConfigDiscoverModel.swift` holds the page's state). With no public key in the build
  (`ConfigDirectory.productionPublicKey`) the page says player setups aren't available.
- `ConfigClean.swift`: prepares a config for other players with the import review (what
  is left out, and why). The catalogue tool (`tools/config-directory/Clean.swift`) compiles
  the same file, so the catalogue and Share Your Setup leave out the same lines.
- `ConfigShare.swift`, `ConfigShareModel.swift`, `ConfigShareView.swift`: Share Your Setup.
  The first is what is sent (the loadout's config and its advanced binds' companion file,
  cleaned, then checked against the service's own line rules), the client for
  `POST /api/configs/share` and `/api/configs/withdraw` on cod2unbound.com (or
  `COD2_SHARE_URL`), and the record of each shared loadout in `shared-setups.json` in the
  launcher's folder, which Reset Settings leaves alone. The model runs the sheet and Stop
  Sharing; the views are the sheet in each state, See What’s Sent…, Sent, and the Share Your
  Setup… button on Player Setups. `tests/launcher/config_share.sh` tests it against
  `tools/config-directory/share_standin.py` on 127.0.0.1.
- `ConfigChecker.swift` and `ConfigCheckerView.swift`: Check a Config. The first is the
  checks themselves, over the importer's parse, the settings catalogue and the rulesets,
  with no window; `tests/launcher/config_checker.sh` covers each finding and fix.
- `Hosting.swift`, `HostingModel.swift`, `HostingView.swift`: Servers › Hosting. The
  first holds what can be decided without running anything: the saved form, the
  config it becomes (`unbound_server.cfg`) (every value is cleaned where it is written, so a name can't
  carry a second command), launch arguments, the checks on zPAM's release listing and
  the export. The model runs the dedicated servers the game app carries
  (`cod2_macos_ded`, `cod2_macos_ded_stock`) as child processes, each in its own folder
  under `hosting/servers`, asks them for status over UDP on 127.0.0.1, queues admin
  commands half a second apart (the engine drops faster ones), downloads zPAM with a
  size and SHA-256 check, and stops every server before the app quits.
  `tests/launcher/hosting.sh` covers the first file and the saved list; with
  `COD2_HOSTING_LIVE` set it also starts both real servers on test ports.
- `SettingsWindow.swift` and `SettingsPanes.swift`: the Settings window, a second
  window (scene `settings`) with General, Display, Game Data, Privacy, Updates,
  Advanced and About panes. `model.openSettings(_:)` opens it at a pane; it reopens on
  the pane it was left on, ⌃Tab and ⌃⇧Tab step through the panes, and the window takes
  each pane's height. `SettingsAcknowledgements.swift` holds every shipped component's
  licence in full, checked by hand against the build scripts (its header says how).
- `AppSheets.swift` and `ServerSheets.swift`, `SettingsSheets.swift`, `ShellSheets.swift`:
  the app's sheets, one enum presented over whichever window is in front.

First-run setup (`SetupView.swift`, `ModelSetup.swift`) goes through Welcome, Game data,
CD key, Shaders, Make it yours and Ready. Crash reports and Usage data appear before
Ready when those questions are available and due. Game folders can be dropped onto the card or chosen in a
window-attached sheet; a wrong folder is explained beside it with the first missing
archive and how many others are missing. The CD key's checksum is checked as you type;
the key can be skipped, and a stored key is shown as stored so Back and Continue never
ask for it again (Replace… opens the Replace CD Key sheet). Shaders show the real count
(or an honest indeterminate bar until the first file appears), then ready, or failed with
Try Again, Choose Mac Copy… and continuing with approximate shaders. Make it yours asks
whether to use the game’s defaults or bring a `.cfg` file or a Windows player profile.
Setup can offer a profile from the chosen game folder. **Review…** shows which changes
can be brought in. A selected name fills the editable in-game name field. The accepted
changes are saved to Main when you finish setup. Skip for Now, choosing defaults, and
canceling setup discard the pending import. The display mode is set on Continue.
Ready summarises the real values; Open CoD2 Unbound opens Home and Find a Server opens
Servers. Set Up Again (Settings › Game Data) shows Cancel at every step, and Escape
presses it: nothing is kept that wasn't confirmed. A notification says the shaders
are ready only when setup is in the background.

The native menus (File, Edit, View, Server, Loadout, Window, Help; `Main.swift`) own
navigation (⌘1–4), Launch (⌘Return) to open the game menu, Rejoin Last Server
(⇧⌘Return), Jump to… (⌘K), Settings (⌘,),
config import (⌘O / ⇧⌘V) and Servers refresh (⌘R). Items are dimmed, never hidden,
when they can't run. Page commands and the Dock reopen the launcher window after it
closes. Settings, About and Check for Updates open the Settings window. Help opens the
project manual, the Keyboard Shortcuts sheet, release notes, Report a Problem and the
logs folder. Jump to… (`JumpPalette.swift`) finds servers already in memory, loadouts,
every Settings pane and row by its visible name, and menu actions. Use ↑ and ↓ to
move, Return to open a result or join a server, and Escape to close the palette.
Use **Join Selected Server** from the Server menu for the selected row. The sidebar's player plate opens
the player card (`PlayerCard.swift`): the name, edited in place with its colours shown
and saved to the next game's loadout as you type, the CD key's state and that loadout.
The Dock menu lists recent servers, Launch, Rejoin Last Server and Connect
to Address…. Opening a `.dm_1` plays it; opening or dropping a `.cfg` opens the import
review. Status messages reserve space below the page, wrap without truncation, and are
announced to assistive technology.

Launcher checks: `sh tests/launcher/run.sh`. This runs core, network, artwork,
Config Studio, directory and match-summary tests, the font checksum check, a
strict typecheck of the material branch under the current SDK, and real-window
captures, accessibility checks and actions. The shape audit checks attached app sheets separately against their own window pixels.
`capture-geometry.json` records the exact parent, child popover and captured union
frames. The image-size check requires the parent’s fixed size and checks composite
captures against that union; states without child windows keep their exact checks.
Shared desktop runs wait 60 seconds after a busy window lease, then watch for its
release so brief gaps between other agents’ runs cannot starve the review harness.
Every page is captured in both
appearances and at the minimum window size; Config Studio also covers accessibility
display variants, inactive windows and sidebar resizing. The
material-branch typecheck is compile evidence, not runtime testing on older macOS.
Public wire fixtures were captured from both masters on 2026-10-04;
`tests/launcher/fixtures/capture.json` records their provenance.
`fixtures/releases.json` is a synthetic GitHub Releases response.

Review images come from a test-only harness that is never shipped. Its core is
`tests/launcher/Snapshots.swift`; each area lists its screens, expected VoiceOver labels and
window-driving suites in its own `Snapshots*.swift` file, and `SnapshotsFoundations.swift`
draws the building-block gallery. A screen named `settings…` or `about…` renders the Settings
window; `--list` prints every screen with its window, `--list-suites` the suites, and
`--suite NAME` runs one.

```sh
scripts/build-launcher.sh output/ws28/harness --snapshots
output/ws28/harness/LauncherSnapshots output/ws28/no-data
output/ws28/harness/LauncherSnapshots output/ws28/fallback --fallback
output/ws28/harness/LauncherSnapshots output/ws28/with-data --data ~/Games/CoD2
```

It hosts the real views in a window configured like the app's, and captures it
with `CGWindowListCreateImage`, so Liquid Glass and toolbars render for real.
`with-data` images contain the player's licensed loading screens: keep them
local. Snapshot mode uses authored synthetic servers, players, keys and directory
signatures. Config Studio screens create synthetic loadouts in private temporary
homes and inspect real transactions there. No production directory is fetched,
and the harness is excluded from release builds.

Typefaces: Big Shoulders Stencil Display and Courier Prime (SIL OFL 1.1) live in
`Resources/Fonts` with their licences. `scripts/fetch-launcher-fonts.sh --check`
verifies the pinned SHA-256 of every file. Bundles register them through
`ATSApplicationFontsPath`, and development builds load them from beside the
executable. The app icon is `tools/cod2x/icon-source/CoD2 Unbound.icon`.

The outer app registers `cod2x` and `cod2` links, `cod2unbound` setup links and the demo and config document types.
A nested `CoD2 Game.app` owns the engine and its fullscreen/Game Mode eligibility. The
launcher keeps its Dock tile (and Dock menu) during play. When Hide CoD2 Unbound while
the game is running is on, it hides its windows and brings them back when the tracked
child exits. If the launcher is force-quit,
reopening it reconnects to the exact running helper (bundle ID and executable path) rather
than spawning another engine. Quitting while the game runs asks first: Quit Launcher
Only, Quit Both or Cancel; a game that doesn't start gets a sheet that says why and
offers the fix. A game crash
leaves the launcher running and offers its game session log, falling back to a native crash report.
There is one launcher window and one Settings window; Launch is guarded against duplicate children.

The game app carries two engines built from the same sources: `cod2_macos` with CoD2x and
`cod2_macos_stock`, the original 1.3 (CoD2x is compiled in, so it can't be switched at run
time). Settings › General › Game version chooses which one starts; CoD2x is the default and the choice
is saved in `launcher-settings.json`. Config Studio's dialect and settings, Check-up's rules and
the server ready check follow it. Both engines carry the app layer (link handler, bundle
arguments, freeze watcher, crash and freeze reports in the app home), so links, passworded ones
included, reach either engine the same way.

CoD2x joins servers of both versions, so a player on CoD2x is never asked and never switched.
The original 1.3 can't join a CoD2x server: joining one asks first (the Switching game version
sheet), then starts CoD2x for that match only (`matchEngine`, which `chosenEngine` follows until
the game ends). A server the original hasn't seen yet is asked for its version first. “Don’t ask
again” skips the question and always joins CoD2x servers with CoD2x; Settings › Advanced › Reset
Warnings brings it back.

A bundle without `cod2_macos_stock` (the CMake `cod2_macos_app` target)
disables the choice, and CoD2x then joins both kinds.
Both engines read and write each loadout's `config_mp.cfg`, and an engine that can't hold a
saved value keeps its own default and writes that back: CoD2x's `cl_maxpackets` above 100,
`snaps` above 30, `r_lodScale` (protected in the original) and a window position past ±4096
(`vid_xpos`, `vid_ypos`), and the original's `com_hunkMegs` (CoD2x pins 512). The list comes
from the catalogue's two modes. Before each game the launcher puts back what the other engine
replaced (one History entry per loadout) and remembers what this engine can't hold in
`main/players/.studio-engine-handoff.json`.

CoD2x's own menus and icons live in `iw_CoD2x_01.iwd`, which CoD2x carries inside its Windows
`mss32.dll`. CoD2x has no licence, so neither ships with the app. Settings › Game Data › CoD2x menus and
icons gets the archive only when the player asks: Download fetches the pinned 1.4.6.8 release from
GitHub (refused unless its size and SHA-256 match `CoD2xFiles` in `Core.swift`), and Copy From
Folder reads, without changing it, the `mss32.dll` of a Windows game folder with CoD2x. The archive is
found by the engine's rule (`Cod2x_IwdFromDll` in `cod2x_features.c`, reimplemented in Swift) and
only it is kept, in `<app home>/cod2x`. Before a CoD2x game the launcher puts it in
`<app home>/main` (the engines' `fs_homepath`, searched after `fs_basepath`), and before an
Original 1.3 game it removes that copy when it is identical to the kept one. A game data folder
that already has `main/iw_CoD2x_01.iwd` keeps its own, the game data folder is never written, and
missing files never stop a game.

Fast path:

```sh
"CoD2 Unbound.app/Contents/MacOS/CoD2Launcher" --play
"CoD2 Unbound.app/Contents/MacOS/CoD2Launcher" --play --exit-after-game -- +set r_fullscreen 0
open -a "CoD2 Unbound.app" 'cod2x://connect/127.0.0.1:28960'
```

Arguments following `--` are forwarded verbatim to the engine's command parser
for trusted CLI/developer use. Choose Launch in the launcher to open the plain
game menu. GUI settings and links always go through bounded
validators. A join link (`cod2x://host:port`, `cod2x://connect/host:port`, or `cod2://`
read the same way) opens Connect to Address with the address filled in and never starts
the game by itself; a link that arrives during setup waits until setup ends. Unattended
runs (`COD2_SETUP_NONINTERACTIVE=1`, the hand-off checks) and command-line link arguments
keep the direct join: cold links wait for the helper to finish launching, then use the same
validated Apple-event path as live links. The game answers that event once it has used the
link, and only then is the join recorded (`GameLink`; `tests/launcher/game_link.sh`). Passwords are held in memory and never put in
process arguments or cached. CD keys are validated
by WS21's native CRC routine, written using mode-600 temporary files and rename,
and removed from the child environment. The raw key is never printed.

App settings and library state live in the app home. Settings save automatically
after a short debounce and flush before quitting; invalid advanced text stays in
the editor while the last valid options remain in force. Library (Matches, Demos,
Screenshots) refreshes on appearance, app activation, the window coming forward and game
exit; demos and screenshots are ordered by modification date and match summaries by when
they ended, newest first, and each tab keeps its scroll position while the launcher runs.
The library file also records when each recent server was joined, for Home's Jump back in;
a server joined by address that no list has shown is kept with the map of its match
summary. What each recording's first message says is kept in `recording-headers.json` there
and forgotten with its file. The maps drawn for recordings lie in `map-plans-v1` there, the
newest forty. Config Studio edits the
selected loadout's `main/players/<profile>/config_mp.cfg` through the shared
profile store, with history and disk-conflict checks. The selected loadout and
the one used for the next game are separate. After migration succeeds,
`main/launcher.cfg` and startup arguments retain machine settings; personal
values come from the active profile. A failed migration keeps the previous
working launch behavior. Advanced chains use the validated launcher-owned
companion file after profile initialization. Startup dvars apply before renderer
initialization, with migrated launch settings excluding loadout-owned values.
Advanced values accept `dvar value` or `dvar=value`, optionally after `+set`, `+seta`, `set`
or `seta` as copied from a shortcut or the console, are kept as typed, reject command separators,
and the complete startup is limited to the engine's 31 commands/3900 bytes;
startup paths/credentials and upcoming renderer options are reserved. Native
Spaces sets `SDL_VIDEO_MAC_FULLSCREEN_SPACES=1`. Anisotropic filtering maps to
`r_anisotropy`. On Metal, a render scale below Full adjusts texture detail and offers
Sharper scaling (MetalFX) before the HUD. HDR uses the display’s available range.
Both switches start off. OpenGL keeps the choices for the next Metal launch.

<!-- MARK: - ship-configs -->
Deleting a loadout (Loadout › Delete Loadout…, More Actions or the row's context menu) asks
first, never applies to the loadout the next game uses or while the game runs, and moves the
whole `main/players/<profile>` folder to the Trash. Its advanced-binds companion travels inside
as `.studio-advanced-binds.cfg` and goes back to `main/` when the folder is read again, so Undo
(the banner's button or ⌘Z) and Finder's Put Back both restore it. Tests and the review harness
replace `ConfigStudioSession.trashItem` with a scratch folder and never use the Mac's Trash.
<!-- /ship-configs -->

Server discovery sends both protocols to both masters, collects multiple UDP
packets, deduplicates addresses and limits discovery to 2048 endpoints. The saved list shows at
once and its servers are asked while the masters answer; each server a master names joins as its
packet arrives, and those that stayed silent last time come last. Queries
use Network.framework with a maximum of 32 concurrent endpoints, at least 15 ms between
starts, one status and one info question sent together, timeouts, cancellation, bounded parsers and a
persistent cache, saved every two seconds during a refresh. Refresh is explicit unless Settings › General › Refresh the server list
when Servers opens is on (off by default); opening the app itself never scans the server list.
Checking for updates asks the GitHub Releases API first and falls back to
`https://cod2unbound.com/update/releases.json`. It runs on Check Now or, with
Settings › Updates › Check for updates automatically on (the default), at most once a day while
the launcher is open; an automatic check that fails says nothing, and the review harness and the
lifecycle tests (`COD2_SETUP_NONINTERACTIVE=1`) never make one. From either list it takes only
releases that carry this Mac's archive: one for the browser version or for Windows only is neither
offered nor listed in What's New. What it found is kept (`FoundUpdate` in `launcher-library.json`), so the
next opening offers it again without a request, until the installed version has caught up. The check refreshes the release notes
and What's New, which lists the newest release's Added, Changed and Fixed notes. The same check fetches
the project's news file, `docs/news.json` on the main branch, from `raw.githubusercontent.com`.
If that request fails to return 200 or 404, the launcher tries
`https://cod2unbound.com/update/news.json`. A 404 from the primary news address means there is no
news. `NewsFeed` in `Presentation.swift` reads up to 64 KiB of news with plain text and either a
`github.com` link or a place in the app to open. Future entries appear on their date.
Home's What's New card lists releases and news newest
first, always with the running version's line, and what comes next last when the card has room.
The card never runs past its edge (a title keeps two lines, a summary three, fewer lines before
any overflow); See All opens `HomeNewsSheet` with every line in full. Home keeps one row of cards at
every window size: below 980 points of page width What's New leaves the row and becomes a chip.
Before the first check has answered it holds one built-in line about this version, with no date. When a newer release carries
`CoD2-Unbound-<version>-macos-arm64.zip` and `SHA256SUMS`, Install Update (only on the player's
click) asks for the list again, installs nothing when the version is gone from it, and downloads both from the URLs in the release list. A failed request for a GitHub file from
GitHub's list retries that file once at `https://cod2unbound.com/releases/v<version>/<file>`.
The launcher stages the files on the app's volume, refuses any size or SHA-256 mismatch,
unpacks with `ditto` and checks the app inside (bundle identifier, offered version,
`codesign --verify --deep --strict`, and the running app's Team ID when it has one), swaps it into
the app's place, moves the old app to the Trash and restarts (`AppUpdate` in `Core.swift`). It
refuses while a game runs, and where the app can't replace itself (a read-only or translocated
location, or a folder it can't write) it opens the Releases page as before. Cancel stops the
download or check until the new app is about to take the old one's place.

Report a Problem opens GitHub's bug form in the browser, filled in by field id with the lines
Copy Version Info copies (app version, game versions, macOS, Mac model, shaders, display; never the
CD key or player name). Logs leave only as the file Save Problem Report… saves.

Save Problem Report… (`ProblemReport.swift`, `ProblemReportView.swift`) gathers the game's and the
hosted servers' session logs, the game's own record of its last minutes (`logs/last-minute-N.log`,
`src/PC/qcommon/last_minute.c`), crash and freeze reports, `launcher-settings.json`, each loadout's
`config_mp.cfg`, `servers.json`, each `unbound_server.cfg` and a `facts.txt` off the main actor. Each
file is blanked in memory: logs go through the session log's filter again, then every password the
configs and hosted servers hold and every in-game name a loadout sets are looked for; the launcher's
JSON is blanked value by value. A file that still holds something key-shaped is left out and listed.
The ZIP is written beside the chosen place under another name, read back, compared and unpacked, and
only then renamed. The saved preferences with the CD key are never opened for it. The words are
shared with the Windows launcher (`ProblemReportWords` in both languages).
GitHub receives the prefilled fields when the browser opens the form. Reset Settings returns
`launcher-settings.json` to its defaults and leaves loadouts, demos, screenshots and the CD key
alone. Delete Summaries removes `main/stats/matches.jsonl`.

Crash reports leave the Mac only with the corresponding Settings › Privacy switch on.
A fault in CoD2x's own code leaves `<log>.pending.json` beside CoD2x's log. With
“Send CoD2x crash reports to the CoD2x project” on when a CoD2x game starts, the
launcher sets `COD2_UNBOUND_COD2X_REPORTS=1`. CoD2x can then send errors during
play and retry pending crash and freeze reports after startup. Its error body
includes the kind, message, system details, recent CoD2x log text, and a stack
trace for fatal errors. Its crash and freeze body also includes the
time, server settings, executable and report paths, command line, loaded modules,
and the affected thread's stack, registers and memory samples. The Mac console
buffer is empty. The reporter has no populated install or hardware-ID fields and
no separate graphics or player-name fields.

Other crash and freeze reports go to the project's Sentry with “Send crash reports
to CoD2 Unbound” on and a build-time receiver (`make_macos_app.py --sentry-dsn`, or
`COD2_SENTRY_DSN` for the release scripts). The envelope includes the failure
reason, report number, report and send times, app and game versions, macOS and Mac
model, and the diagnostic file and its name. Home paths are shortened to `~`,
command-line entries are dropped, and reports that may contain a CD key stay on
this Mac. The request asks Sentry to leave out the network address. The launcher
tracks accepted logs in `crash-reports-sent.json` (`CrashReporting` in `Core.swift`).

WS21's NSAlert setup remains available in engine-only development/test bundles
(`make_macos_app.py --engine-only`). Production bundles set automatic setup off
in the helper because SwiftUI owns setup. The existing native engine URL handler
and server-facing CoD2x 1.4.6.8 identity are untouched.

Real-app checks, a release step outside `tests/launcher/run.sh` because they put
the app on the screen: `bash tests/launcher/real_app.sh APP GAME_DIR MAC_BINARY OUTPUT`
runs `lifecycle.py`, `cold_url.py` and `real_handoff.py` in that order against one
built app's launcher, each start in a private home. The first two use a synthetic
helper, public wire parser and fake game archives/key, exercise real activation
policies and Apple events, and unregister both test bundles; the third starts the
real engine with your game files through `--play`, the Launch menu action and a
`cod2x://` link. They hold the launcher to what it starts a game with: the display
and mode (`r_fullscreen`, `r_borderless`) and forwarded values on the command line,
the display size in the loadout, never a server address or password in the
arguments. Launch and `--play` start the game at its own menu with no server to
join; Join and Rejoin Last Server, and a `cod2x://` link, hand the address over as
an Apple event. Media playback lists only the engine-supported `.dm_1` format.

<!-- MARK: - ship-play -->
Display sizes use `DisplayResolutions.offered(native:modes:)` in Core.swift: native
pixels plus the engine’s standard sizes and fitting display modes, at least 640 × 480,
deduplicated and sorted by width then height. MainDisplay uses the CoreGraphics
native-mode flag, with rotation applied. If no native mode is advertised it uses
desktop coordinates conservatively, never the scaled backing or the largest mode.
Fullscreen follows the active loadout’s monitor choice; windowed uses the main display.
Screen changes, loadout changes and launch refresh the list.

The resolution and vertical sync belong to each loadout (`r_mode`, `r_swapInterval`): the
launcher sets them once, archived, for a loadout that has neither (`GameSettings.loadoutDefaults`),
and never again, so a change made in Configs or in the game's Graphics menu stays. Settings ›
Display keeps what the game has no control for: the display and the mode (`r_fullscreen`,
`r_borderless`), which are the only display values in `GameSettings.machineDvarNames`. Config
Studio's Display resolution lists this display's sizes (`ConfigStudioModel.setDisplayResolutions`).
A loadout size the display can't show is replaced by the game with the largest that fits inside
(`MacPlatform_ChooseMode`); Home and Configs say so beforehand. A new loadout starts from native
dimensions through 3840 × 2160, half the dimensions above it. Before loadouts exist (their set-up
failed), Display still shows Resolution, Vertical sync and the rest, and applies them at every start.
Trusted command-line options after `--` remain developer overrides.

`GameSessionLog` drains stdout and stderr on a serial utility queue, filtering complete
lines before any disk write. Credential labels, key checksum matches, join URLs,
command lines and supplied passwords are removed; split writes and long lines cannot
bypass filtering. The `logs` directory is mode 700 and time-named session files mode
600. Retention is ten files and 20 MiB in total, reserving a new session’s 4 MiB limit
when deleting oldest logs. After that session limit the reader continues draining;
it does not stall the game. These session files are excluded from automatic crash
report delivery. Advanced, failed-start details and the crash notice use them.
If the launcher quits while the game keeps running, the retained log ends there.

Check-up decodes optional schema-1 `hitchCount`, `hitchesOmitted`, `hitches` and
`rendererActivity`. The bounded event list provides match times and durations;
the maximum remains authoritative when a later worst event was omitted. Older
summaries use `frameTimeMaxMS` without inventing counts or times. Renderer activity
is decoded but not displayed. Shared JSON fixtures cover new and old summaries.
About keeps the canvas spacing and all five real credit rows; a bottom fade indicates
more content when scrolling is required.
<!-- /ship-play -->


## Usage data

`UsageEvents.swift` defines the closed event types and PostHog JSON. `UsageData.swift` owns the
local journals and batch sender. `ModelUsage.swift` exposes consent, preview and install-number
actions for the launcher and the model's own actions record events. Consent is saved in
`launcher-settings.json` as `usageConsent` (`notAsked`, `yes` or `no`) and survives Reset Settings.

Release builds take the public project token from `COD2_POSTHOG_KEY` and write `CoD2PostHogKey`
into the launcher's Info.plist. A build without the token has usage data unavailable.
The sender uses `https://eu.i.posthog.com/batch/`. `COD2_USAGE_URL` can name a stand-in on
`127.0.0.1` with a fixture token. To run the headless usage tests, use
`sh tests/launcher/usage_data.sh`. This starts `tools/usage/usage_standin.py` on a free local
port and checks the captured JSON. `COD2_LAUNCHER_SKIP_WINDOWS=1` runs the full launcher
suite through its headless checks.

Game ends and durations are recorded only for games the launcher recorded starting
under the same install number. Only steps reached or skipped in this setup wait in memory for a decision.
A yes in setup includes them at the time of consent. Declining or leaving setup drops them.
On upgrade it removes the old `usage-setup.json` without reading it.
`usage-data.json` is a private, versioned send journal with the install UUID,
a daily app-open marker and up to 300 typed events from the past week. The sender
discards pending game ends from older journals, which could include time before
consent. For a version 1 journal it also discards pending setup steps and app-open
events because that version mixed activity from before and after consent.
It keeps the install number and other pending events. The sender
sends up to 32 events per POST and retries with exponential backoff. Off clears the
UUID and queue. Reset Number replaces the UUID and clears the old queue. The daily
marker can remain on the Mac so a reset or re-enable cannot count the same UTC day
twice. App opens are counted only for launches where usage data is already on.

`ConfigDirectory.swift` verifies optional public popularity figures alongside the catalogue.
See [the publisher format](../tools/config-directory/README.md#optional-popularity-figures).

### What the player sees

Usage data starts with the yes, and a no sends no usage events. A yes in setup queues
events from that point and holds delivery until setup ends. The question
is asked once: as setup's Usage data step (after Crash reports, so setup has eight steps while the
question is due) or, for someone set up before 0.4.2, as a sheet after the update. Don’t Send is
remembered; a sheet closed without an answer (the app quit with it open) asks again at the next
start. In the sheet, focus starts on Send Usage Data. Return presses nothing. See What’s Sent… (from the step,
the sheet and Settings) lists what is recorded in twelve rows and shows one event, a join request from
the list, through the sender’s own encoder with this Mac’s facts and its install number
(all zeros before a yes). The heading, rows, JSON example and full privacy notice link
scroll together above fixed Copy and Done buttons. Settings › Privacy has the switch “Send usage
data to CoD2 Unbound”. After a yes it also shows the first eight characters of the install number
and Reset Number. What CoD2 Unbound contacts gains “PostHog, in the EU”. A build without the token shows none
of this. The words are in `UsageDataQuestion` (`ModelUsage.swift`), the sheets in
`UsageDataView.swift`.

Player Setups' grid has an Order pop-up: Featured First (the default), Most Imported and Most
Viewed, over the publication's period (30 days). Ordered by use, the status line says so and each
card with a figure shows “Imported 64 times in the last 30 days” instead of its source.
Every positive count ranks ahead of setups with no figure. The pop-up offers only the orders the
published figures can honour, and none at all without a figures file: Player Setups then looks
exactly as it does without the feature. Counts are plain facts: Player Setups never says where they
come from or how they are gathered.
All its words about figures are in `PopularityWording` (`ConfigDiscoverModel.swift`).

### Setup links from the website

The website's “Open in CoD2 Unbound” opens `cod2unbound://setup/<id>`. `LauncherModel.open(_:)`
routes the `cod2unbound` scheme before the server-link handler: only the host `setup` and exactly
one path part matching `[a-z0-9][a-z0-9-]{0,63}` (an optional trailing slash), never a user,
password, port, query or fragment (`setupLinkID`). On a cold or warm start it waits for the
verified catalogue and opens Configs › Player Setups at that setup; an unknown ID shows a plain
message and the list. A link never imports anything: Try This Setup and its review do. During
setup the link waits and opens when setup finishes with Open CoD2 Unbound.

## Private campaign checks

Set `COD2_UNBOUND_CAMPAIGN=1` for the test package and its launcher.
Leaving the switch unset keeps Single-player off Home. Launch still opens
the multiplayer menu. The browser has no launcher entry.

Home asks the local controller for `--campaign status` with the game
folder, client path and a private output folder. The reply contains the
installed mission order, translated titles where available, unlocked
missions, ranks and the last save time. Check that the first mission is
open on a fresh profile. Continue keeps the saved skill. A new game or a
different mission offers all four difficulties. With an active checkpoint,
cancel the warning and check Continue again before trying Start over.
A changed save time must stop the launch, even within the same second.
Display `saved` in seconds. Pass the checkpoint's integer `revision`
unchanged to `--replace` so the worker can compare the full file timestamp.
The worker checks the mission
number and unlock state again. Keep the saved game when changing folders.

Build the plain native campaign following the [campaign instructions](../tools/campaign/README.md). The staging tool copies a fixed
list of programs and controller files into a new Campaign folder. Never
point it at an installed app. Test builds use Python 3.9 or newer in
isolated mode. The controller does not need third-party packages.

- On Mac use `-DCMAKE_BUILD_WITH_INSTALL_RPATH=ON` for the plain test
  build. Build both the stock client and campaign client there. Pass
  that stock client to the app builder with a private bundle ID and
  the usual SDL frameworks. The builder checks the library paths and
  applies the local ad hoc seal. The launcher checks its own runtime
  and the developer tools for Python.
- In the offline Windows package container run
  `python3 -B /src/tools/windows/package/stage_campaign.py` with the usual
  release build values, a fresh output mount, the x64 fixture launcher,
  prepared dependencies and cached Inno Setup compiler. The test
  installer uses the separate Test identity. It is unsigned. The
  launcher checks Campaign/runtime and machine-wide Python folders
  under Program Files. A machine without Python shows the unavailable
  message. Do not distribute this installer. In a disposable Windows
  account, set the fixture launcher's `COD2_UNBOUND_TEST_HOME` to a
  short, new folder under `%LOCALAPPDATA%\CoD2 Unbound`. The client
  checks the full path, including the generated run name, against a
  159-byte limit. Verify Continue in the client after checking status.
- On Linux use `-DCMAKE_SKIP_RPATH=ON` and build the campaign in the
  plain client build. The archive script stages the program beside
  the launcher. Pass the same tree to the AppImage script. Both look
  for a private runtime first, then `/usr/bin/python3`.

Progress, options and slots live inside `campaign/window-profile`
under the player's data folder. Test an update by replacing the test
package and continuing from the same checkpoint. Keeping player files
during uninstall must leave the entire profile in place. Choosing to
remove them on Mac or Windows moves the profile with the other player
files. Removing the Linux desktop entry leaves the data folder alone.
