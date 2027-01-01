# The launcher's screens

Home, Servers with Hosting, the Library, Configs, Settings, setup and the starting card are a
React app in this folder, built with Vite, Tailwind and shadcn-style components on Base UI,
in the same versions as the website. `dist/` holds the built page
(`index.html`, `home.css`, `home.js` and a few `home-….js`) and is committed, so building the game
needs neither Node nor these packages: CMake copies `dist/` beside the game.

The standalone game uses the same Vite project. Its engine helpers in
`src/game/start.ts` build to `../game_start.js`. Its React card in
`src/game/loading.tsx` builds to `../game_page.js`. Home and this card
share the heading, controls, type and colour tokens. The game stylesheet
`../launcher.css` combines the card's Tailwind output with the canvas and
touch rules in `src/game/controls.css`.

Keep the generated files in the commit. The build compares them on every
`pnpm check`. CMake copies them into each edition and `tools/web/pair_site.py`
includes them in each game directory. Check both exports after a change.

Keep the canvas and engine event listeners outside React. Pointer lock and
fullscreen must start on the player's gesture. A local host must give its
worker the relay address and generation before the callback returns. During a
disconnect the old route stays available for the game thread's final packets.

Configs loads when it is opened: its own script, then `ConfigCatalog.json`,
`ConfigRulesets.json` and `ConfigOptimizer.json` from `launcher/Resources`, the lists every launcher uses.
The Library loads the same way. A worker, `home-recording-worker.js`, runs the
reader of recordings (`tools/demofacts`) and the program that draws a map from above
(`tools/mapplan`). The build makes `demofacts.js`, `demofacts.wasm`, `mapplan.js` and
`mapplan.wasm` from them (`cmake/demofacts.cmake`, `cmake/mapplan.cmake`).
The build and `tools/web/pair_site.py` take every `home*` file that `dist/`
holds. A new list also belongs in `assets.cmake` and in `HOME` in that script.

Settings opens over any page. What the page keeps in the browser (files,
databases and records) is listed by name in `src/lib/remove-all.ts`, which
Remove Everything works through: a new store has to be added there. Screens
that wait for something the game or the page doesn't do yet are switched off in
`src/lib/features.ts`, and the pages in the bar are listed in `src/lib/pages.ts`.

The browser version has a number of its own, in `src/web/RELEASE_VERSION`.
`assets.cmake` puts it into the page, and About, problem reports, crash
reports, usage data and a shared loadout take it from there.
`RELEASE_VERSION` at the top of the repository is the desktop launchers'.

After changing anything under `src/`, `index.html` or `design-tokens.json`:

```sh
cd src/web/launcher
pnpm install --offline --frozen-lockfile
pnpm build                       # checks the sources, then writes dist/
pnpm check                       # checks the sources and compares dist/ with a fresh build
```

Both commands check tokens, styles, type-aware Oxlint, Oxfmt and TypeScript 7.
The same checks run when calling `node scripts/build.mjs` directly.
For individual checks use `pnpm lint`, `pnpm format:check` and `pnpm typecheck`.
Run `pnpm format` to apply Oxfmt and sort Tailwind classes against `src/styles/global.css`.

Keep `oxlint.shared.ts` identical to the file in the website repository.
It uses the plain Cloudflare config with tsrs. Both projects run their own
build tools directly. The website adds Astro’s read-only global binding.

`design-tokens.json` is a copy of the design system's token file.
`scripts/tokens.mjs` turns it into `src/styles/tokens.css`; `--check` fails
when the two differ, and the build runs that check first. Change colours,
radii or type in the design system, copy its file here, then run
`node scripts/tokens.mjs`.

The build parses every TypeScript module and declaration to reject explicit
`any` types. Use `unknown` at a boundary and check it before use. The compiler
also checks side-effect imports, switch fallthrough and missing return paths.

The token generator expresses design lengths in rem at the default root size.
Use scale utilities and named theme values in the screens. The build checks
for physical CSS edges, directional spacing and position utilities,
pixel lengths, arbitrary values and inline styles in the app, including
the generated token CSS. Keep the styles of the twelve registry components below
unchanged. Apply variants at the call site. Vite compiles the class merging
rules for this theme so a custom size can override a component default
without displacing its colour.

The build rejects JavaScript modules under `src/` and lint, format or TypeScript
suppression comments in launcher sources, registry components, build scripts
and the Vite and Oxlint configs.

The React launcher uses TypeScript throughout `src/`. The page loads shared
classic scripts such as `game_launch.js` and `cod2_fs.js` before the bundle.
Keep their launcher-facing signatures in `src/lib/env.ts`. Its getters read
bindings when a controller uses them so script retries can finish first and
errors from blocked storage reach the controller's error handling.
Run the controller tests from the repository root with
`node --test --test-concurrency=1 tests/browser/launcher_*.mjs`.
The tests of Report a Problem need this folder's packages (`pnpm install`).

Fonts: SF Pro is the system font and is not shipped. Big Shoulders Stencil
Display and Courier Prime come from `launcher/Resources/Fonts`, with their
SIL Open Font Licence texts copied beside them.

## Components from the registry

The dialog, switch, text field, progress bar, tabs and toggle group in
`src/components/ui/` are shadcn's own, in the website's style (`base-nova`),
fetched on 18 December 2026 with the `shadcn` tool this folder pins (4.23.0):
`shadcn view` for the items as published, and `shadcn add --dry-run --view`
for the files as the tool writes them into this project (its alias and icon
rewrites). Nothing else came down and no package
was installed. The segmented control is the registry's toggle group, which
needs its toggle. The form's parts (field, label, separator, textarea and
checkbox) followed in the same way on 23 December 2026.

| File               | Registry item                                                | SHA-256 at import                                                  |
| ------------------ | ------------------------------------------------------------ | ------------------------------------------------------------------ |
| `dialog.tsx`       | `https://ui.shadcn.com/r/styles/base-nova/dialog.json`       | `e1a331d1617ef6381511f537c5652b13e1f9a4d627a25d80853d6171b7e8b8a5` |
| `switch.tsx`       | `https://ui.shadcn.com/r/styles/base-nova/switch.json`       | `367ad27cfe2f4ce5648fd3941410d3c3504876ee23e4360a220f1e6cd05f5c2d` |
| `input.tsx`        | `https://ui.shadcn.com/r/styles/base-nova/input.json`        | `dab990dfefa0ba78854ab6602ad074270dba9d7d1262184d9bfbb62bd990903b` |
| `progress.tsx`     | `https://ui.shadcn.com/r/styles/base-nova/progress.json`     | `2c104695a495968e9ee426039e291abc4fb2ff32f36b5faa4e8b450c2a4cc14c` |
| `tabs.tsx`         | `https://ui.shadcn.com/r/styles/base-nova/tabs.json`         | `04c251a62bddfe55d09bf157ce150b1fc527b1fcfdbb10d51188b1e36dd3e3c0` |
| `toggle-group.tsx` | `https://ui.shadcn.com/r/styles/base-nova/toggle-group.json` | `ea72fb41374a94a1585e282cc77b4c90de0c50715f912286646ec24f4c092c2d` |
| `field.tsx`        | `https://ui.shadcn.com/r/styles/base-nova/field.json`        | `d7c372e8df76de0b4714c02497fefba29299e6baefb7c12fba289a2a374362bb` |
| `label.tsx`        | `https://ui.shadcn.com/r/styles/base-nova/label.json`        | `86232709f634da7f357a8aaec0e815f3f562604bb67202c88997fae97659b450` |
| `separator.tsx`    | `https://ui.shadcn.com/r/styles/base-nova/separator.json`    | `9a80ff8c110e0c55489509f4f82ebcc929c0174b59544047147b7134f86a54e7` |
| `textarea.tsx`     | `https://ui.shadcn.com/r/styles/base-nova/textarea.json`     | `82601c91ffc6c727d924162c78d7cb853114bcced4e2eb922a68ca12d4239c0f` |
| `checkbox.tsx`     | `https://ui.shadcn.com/r/styles/base-nova/checkbox.json`     | `d1b341a2b439da009e42388cde8a829adcf55ecb0d447449271aacad752e73ba` |
| `toggle.tsx`       | `https://ui.shadcn.com/r/styles/base-nova/toggle.json`       | `039be815aed401e7e652271040fad53286ffa734743381a65f84ac61cb2ea4db` |

The hashes above identify the original files in commits `8b7c56b5d` and
`18281ca5b`. Compare a later registry fetch with those files. The current
copies include formatting, type imports and the dialog’s focus handling.
The boards' look is given where they are used, as classes from
`src/components/controls.ts`, and the few inner parts that take no classes
(the dialog's backdrop, the switch's knob, the progress track and fill) are
styled by their `data-slot` at the end of `src/styles/global.css`. The
dialog's own button needs the registry's `ghost` and `outline` names, which
the launcher's button now has. The button, badge and dropdown menu stay the
launcher's own, following the website's.

# Two editions on one local site

Build Original 1.3 and CoD2x from the same checkout, one at a time. Use
`-DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1` for the CoD2x configuration. Run this
from the repository root with the two completed output directories and a new
destination.

```sh
python3 tools/web/pair_site.py build/web/stock build/web/cod2x build/web/site
```

Serve the resulting directory on loopback with the isolation headers described
in [the web build notes](../README.md). Only the launcher and game runtime
files are copied. The player supplies the installation at launch.

For a provisioned local fixture, use [the multiplayer testing instructions](../../../tools/web/README.md)
to provision the two subdirectories separately. Use the same relay in both
manifests. Include the supplied community IWD only under `site/cod2x`. The
launcher reads the relay setting from `site/stock/game-data/manifest.json`
on Refresh. The query options `relay` and `hostRelay` take precedence.

Open the root URL. The default is CoD2x. Choose Original 1.3 from the version
chip on Home or in Settings › General. Launch should open Original. Join a listed CoD2x
server. Cancel should leave you in the launcher. Choose Join again and
confirm to use CoD2x for this match. After quitting, Home should still show
Original, with the server in Recent once a match has actually started.
With CoD2x selected, join an Original server. CoD2x should start without a question.
Favorites and Recent belong to this launcher. Both versions use the same
browser profile storage and take turns holding its write lock.

Both editions can report protocol 118. If a live server omits its version,
the launcher can reuse a confirmation from the past minute for the same
address and name. Otherwise the server appears as Unknown under All versions.
For an unknown version, Join uses the selected game version. The list,
Connect to Address and invitation links all follow the same rule.

The direct test pages are `stock/cod2.html` and `cod2x/cod2.html`. Use
`python3 -B tests/browser/pair_site.py` for packaging tests with synthetic
files and `node --test --test-concurrency=1 tests/browser/*.mjs` for browser
script tests. These checks do not start a game.

## Choose a server with the keyboard

Tab into the list. Up and Down should change the selected row and its
details together. Home and End go to the first and last visible result.
Tab from a row to its favorite star, then to Copy address and Join.
Enter on Join should open the selected server or its version question.
In Favorites, remove the selected row. Focus should return to a remaining
server or to the Favorites link when the list is empty.

## Join a server from a link

Append `#join=192.0.2.1:28960` to the launcher URL, replacing the example
with the server's address or host name. Without a port, 28960 is used. To choose a player name for
this launch, append `&name=Lee%20Smith`. The launcher keeps the saved
name unchanged. Share the link without a name to use each player's own
settings.

The launcher asks the relay for just that server. If the server needs a
password or another version, the launcher asks first. The game checks the
relay again before it starts a connection. An address or port the relay does
not reach gives a message instead of a connection timeout.

If the game asks you to reload after opening an invitation, **Reload**
opens the game menu. **Quit** returns to the launcher. To try that server
again, reopen its invitation or select it in Servers.

## Join a server with a password

A locked server asks for its password before the game starts. **Remember for
this server, in this browser only** keeps it encrypted (`ServerPasswords` in
`player_key.js`), and the next join fills it in. Untick the box to forget it.

The launch request only names a one-time encrypted entry. The game page reads
that entry, deletes it and passes the password to the game before it starts.
A password never belongs in a link, the address bar, a launch request, the
game's command line or a message that is shown or logged. Joining a link
that carries one is possible only in **Connect to Address**, where the field
takes it out of the pasted text.

## Configs

A loadout is one of the game's own player profiles. The page reads and writes
the same files, keeps a history beside each one, and only looks while the game
is running, because the game writes them when it closes.

**Add a Config** takes a text file, a link, a folder with profiles, the
clipboard or a file dropped on the page. All of them end in the review, and
nothing is written before its button is pressed. The rules are in `src/core`;
a file with a CD key in its name is refused before it is read.

**Player Setups** come from one signed list. Its address, the mirror's and the
key are in `src/core/directory.ts`. The list, the saved setups and what the
player shared are kept in the folder `launcher` of the browser's private
storage, away from the profiles, so they can change while the game runs.

**Advanced binds** are lines in the profile and, for a cycle, a helper file
`main/cs_<hash>.cfg` beside the profiles. The game reads only the profile by
itself, so `shell.html` adds `+exec` for that file when the profile in use has
one.

**Check-up** reads the match summaries, the loadout and `ConfigOptimizer.json`.
A dial says what was measured or that nothing was; a suggestion comes from the
settings and the rules, never from a match.

**The ready check** holds the loadout in use against the rules a server says it
runs. It loads the lists of Configs when the first server is chosen, and only
for a player with a loadout. A fix or another loadout for one server is staged
by `ConfigProfileStore.stageConnection`: a record
`main/players/.studio-connection.json` with the player's own choice, a copy
named `csconn…` when values differ, and the launch ticket that names the
record. `Cod2Fs.settleConnection` puts the choice back and removes the copy. The
launcher calls it when it looks at the loadouts, and the game page before each
start, so a tab closed in the middle leaves nothing behind.

The game takes a recording's name as one word of letters, numbers, dots,
underscores and hyphens. Library gives it any other recording from one copy,
`main/demos/.watching/recording.dm_1`, which it doesn't list.
`Cod2Fs.settleWatched` removes it after the game and at every start that
doesn't play it.

These are all the addresses Configs asks, and only when the page needs them:

| Address                                                            | When                                         |
| ------------------------------------------------------------------ | -------------------------------------------- |
| `https://raw.githubusercontent.com/cod2unbound/cod2-configs/main/` | Player Setups, Saved or a setup is opened    |
| `https://cod2unbound.com/setups/catalogue/`                        | the first one does not answer                |
| `https://cod2unbound.com/api/configs/share` and `/withdraw`        | the player shares a loadout or takes it back |
| the link the player typed                                          | **From a Link**                              |

They are asked without cookies, a referrer or redirects. A server that does not
allow other pages to read its files can't be used by link; the page then offers
to open it in a new tab and to choose the saved file. `cod2unbound.com` has to
allow the page's address, too, for the mirror and for sharing.

## Share a recording from a league site

Append `#library/watch=` and `encodeURIComponent(recordingURL)` to the launcher's
address. For example, `#library/watch=https%3A%2F%2Fleague.example%2Ffinal.dm_1`.
The fragment stays in the browser. A link names one HTTPS file ending in
`.dm_1` on a multi-label DNS name using the standard port. IP literals,
local names, credentials, query strings, fragments and ambiguous paths are
refused. These are checks on the name. The browser resolves DNS and applies
its own network restrictions.

Library shows the site and file name. If Setup is open, it waits. Only **Open Recording**
allows a direct request to that site. It sees the player's network address,
browser request headers and the launcher's origin. The browser sends no
cookies, referrer or recordings, follows no redirects and requires CORS.
The site can allow the launcher's origin with `Access-Control-Allow-Origin`.
Settings → Privacy lists the sites asked in this tab, without file names.
The limit is 128 MiB and one minute. Library checks the recording header,
saves it as for a dropped file and opens its page. For a site that doesn't
share files across origins, download the file and drop it on Library.
There is no upload or proxy.

## Review downloaded maps and mods

After quitting the game, open **Settings → Game Data → Server downloads → Review**.
Both editions share the same browser storage. The list shows the folder, filename
and size of each installed archive, oldest modification first. Select one,
choose **Remove…** and confirm to free space immediately. The next server that needs the
file will have to supply it again. Keep files you need offline.

Review includes IWD files in the game home’s main and mod folders, including
nested mods such as `mods/league`. Check the full path when two servers use
the same filename. Imported game files, player profiles and incomplete transfers
stay separate. Close the game in other tabs before reviewing files.
**Download storage limit** defaults to **Keep all downloads**. To enable automatic
cleanup, choose a limit from 512 MiB to 16 GiB and confirm. The launcher
checks the total when you confirm and each time it opens.
It removes installed downloads in order of oldest modification until the total
fits. A single file larger than the limit will also be removed. You may need
to download maps again, and a server may no longer offer them.

The game can exceed this limit during play. If another tab holds the game
files, close the game and reopen the launcher to retry cleanup. Choosing
**Keep all downloads** stops future cleanup. It cannot restore
deleted files. Resumable partial transfers have a separate 512 MiB limit.

## Logs, crash reports and usage data

The game page loads `home-game-record.js` when the launcher started the game. A
worker writes what the game says to `home/logs/game.log`, one file of at most
4 MB that begins anew with each game, with keys, passwords and addresses
blanked. A game that crashes leaves a short report beside it; five are kept.
The game's own record of its last minute (`src/PC/qcommon/last_minute.c`) goes
beside them at an error and after a crash, five as well.
**Save Problem Report…** packs these with the settings into one file for the
player to hand on. Nothing sends it.

Sending needs a build made with these variables in its environment, as for the
desktop launchers. They are checked by their form and never shown.

| Variable           | What it is                                                       |
| ------------------ | ---------------------------------------------------------------- |
| `COD2_SENTRY_DSN`  | the project address for crash reports                            |
| `COD2_POSTHOG_KEY` | the public key for usage data                                    |
| `COD2_USAGE_URL`   | a stand-in on 127.0.0.1 in place of the usage service, for tests |

Without them setup asks nothing, the switches in Settings › Privacy are off and
say why, and nothing is sent. With them, nothing is sent before a yes. A no
stops what is on its way and deletes what waits, in every tab. What can be
recorded is a closed list in `src/lib/usage-events.ts`: a new event or a new
value has to be added there, and in what See What's Sent… says
(`src/lib/questions.ts`). `tests/browser/launcher_sending.mjs` checks both
bodies field by field against a stand-in.

## Report a Problem

The form asks what happened, shows the issue as it will read and sends it to
`https://cod2unbound.com/api/reports`, which posts it on GitHub. The player
needs no account. `react-hook-form` and `zod` come with this part only; it
loads when the form is opened.

`src/core/player-report.ts` holds the fields, their limits, the cleaning and
the issue's text. The service runs a copy of that file and of the three it
imports, so the page shows exactly what will be posted. `tests/browser/launcher_player_report.mjs`
compares their checksums with the ones the website has. After a change, copy
the four files and `tests/browser/player_report_cases.json` to
`src/lib/report/launcher/` in the website, and write the new checksums in both.

| Address                                | When                                                                     |
| -------------------------------------- | ------------------------------------------------------------------------ |
| `https://cod2unbound.com/api/reports`  | GET when the form opens (does it take reports?), POST on **Send Report** |
| `https://api.github.com/search/issues` | **Look on GitHub**, with up to five words of the text                    |

When the form is switched off or can't load, the page offers GitHub's own form
(`.github/ISSUE_TEMPLATE/browser_bug_report.yml`) instead. The address has to
be among the website's `SHARE_ORIGINS`, as for sharing a setup.

## First visit

Open the root URL without a fragment to start setup: welcome, game files,
CD key, name and config, the two questions about crash reports and usage
data in a build that can send them, ready. Escape closes it and opens Home. To revisit
these steps, go to **Settings › Game Data › Set Up Again…**. Direct links to
Home, Servers, Favorites and Recent open the requested page.

On the files step, choose the installation directory or its `main` folder.
Once the files are there, also from an earlier visit, the step says so in a
screen of its own and offers only another folder and Continue.
You can also defer selection to launch. A site provisioned with both editions
checks each manifest during setup and loads the archives on launch. For a
local folder, the launcher prepares the browser cache once. Launch and Join
reuse that copy. To refresh after a change on disk, select the folder again.
Direct-access builds read the original folder each time.

The CD key step checks a typed key against the game's own checksum, then
stores it with the game page's encrypted key store (`player_key.js`) in this
browser. The page shows only its last four characters afterwards; Settings ›
Privacy can replace or forget it. Skip for Now leaves the key for the game to
ask for. The next step takes the player's name, how the game opens, and an
optional config: a text file, or a player profile found in the chosen game
folder. It goes through the same review as an import in Configs, and becomes
the loadout Main, in use, when setup ends. A folder without all sixteen game
archives is refused before anything is copied.

## Starting the game

Launch and Join show the starting card at once: Home dimmed, one bar, and
Cancel. The game page then draws the same card by loading this page with
`?start` in a frame over itself, and reports how far the start is through
`cod2Start.update({progress, detail, failed, offerSetup})`. On Join, the card
shows which connection step the game is waiting for. Escape does what Cancel
does until the game draws; a key pressed in the game page reaches the card
through `cod2Start.press(event)`. File names, counts and
graphics programs go to the browser console. A failed start says why on the
card with Back to Home. Missing game files and joins that require a valid CD
key also offer Set Up Again. The card closes when the game draws. The game page
opened directly (`cod2.html`)
keeps its own loading panel.
