# The launcher's screens

Home, Servers, Settings, setup and the starting card are a small React app in
this folder, built with Vite, Tailwind and shadcn-style components on Base UI,
in the same versions as the website. `dist/` holds the built page
(`index.html`, `home.js`, `home.css`) and is committed, so building the game
needs neither Node nor these packages: CMake copies `dist/` beside the game.

After changing anything under `src/`, `index.html` or `design-tokens.json`:

```sh
cd src/web/launcher
pnpm install --offline --frozen-lockfile
node scripts/build.mjs           # checks the tokens, then writes dist/
node scripts/build.mjs --check   # fails unless dist/ is exactly a fresh build
node node_modules/typescript/bin/tsc --noEmit
```

`design-tokens.json` is a copy of the design system's token file.
`scripts/tokens.mjs` turns it into `src/styles/tokens.css`; `--check` fails
when the two differ, and the build runs that check first. Change colours,
radii or type in the design system, copy its file here, then run
`node scripts/tokens.mjs`.

The page loads the shared scripts (`game_launch.js`, `launcher_servers.js`,
`cod2_fs.js`, `player_key.js` and the others) as separate files before the
bundle, as the game page does; the bundle reads them as globals. Everything
the screens decide lives in `src/lib/`, without the page, and
`tests/browser/launcher_*.mjs` drive it there.

Fonts: SF Pro is the system font and is not shipped. Big Shoulders Stencil
Display and Courier Prime come from `launcher/Resources/Fonts`, with their
SIL Open Font Licence texts copied beside them.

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
chip on Home or in Settings › General. Launch should open Original. Join a listed CoD2x server and
quit from the game menu. Home should still show Original, with the server
in Recent once a match has actually started. Repeat with the versions reversed.
Favorites and Recent belong to this launcher. Both versions use the same
browser profile storage and take turns holding its write lock.

Both editions can report protocol 118. If a live server omits its version,
the launcher can reuse a confirmation from the past minute for the same
address and name. Otherwise the server appears as Unknown under All versions.
Join and invitation links then use the selected game version. A fresh server
version always takes precedence.

The direct test pages are `stock/cod2.html` and `cod2x/cod2.html`. Use
`python3 -B tests/browser/pair_site.py` for packaging tests with synthetic
files and `node --test --test-concurrency=1 tests/browser/*.mjs` for browser
script tests. These checks do not start a game.

## Join a listed server from a link

Append `#join=192.0.2.1:28960` to the launcher URL, replacing the example
with the listed IPv4 address and game port. To choose a player name for
this launch, append `&name=Lee%20Smith`. The launcher keeps the saved
name unchanged. Share the link without a name to use each player's own
settings.

The launcher checks the relay directory and requests a reply from just
that server. A matching reply selects the edition on paired sites. The game
checks the relay again before it starts a connection. An address or port
outside the directory gives a message instead of a connection timeout.

If the game asks you to reload after opening an invitation, **Reload**
opens the game menu. **Quit** returns to the launcher. To try that server
again, reopen its invitation or select it in Servers.

## Import a multiplayer config

Choose the config chip on Home or **Settings › Config › Choose File…**, and
select a text `.cfg` file up to 1 MiB. The counts are shown once it is read. Only recognized player settings and standard game
bindings are queued in this browser. The launcher skips player names, keys
for multiplayer access, server settings, scripts and custom commands. If a
binding is unsupported, the import skips `unbindall` to preserve other controls.
To remove a queued file, choose **Clear Pending Import**.

Launch or Join applies the selection to the active profile. Explicit display
and graphics choices in the launcher take precedence. Quit through the game
menu so the browser can finish saving. The next launch should keep any changes
made in the game. A direct visit to `cod2.html` skips the launcher import.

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

## First visit

Open the root URL without a fragment to start setup: welcome, game files,
CD key, name and config, ready. Escape closes it and opens Home. To revisit
these steps, go to **Settings › Game Data › Set Up Again…**. Direct links to
Home, Servers, Favorites and Recent open the requested page.

On the files step, choose the installation directory or its `main` folder.
You can also defer selection to launch. A site provisioned with both editions
checks each manifest during setup and loads the archives on launch. For a
local folder, the launcher prepares the browser cache once. Launch and Join
reuse that copy. To refresh after a change on disk, select the folder again.
Direct-access builds read the original folder each time.

The CD key step checks a typed key against the game's own checksum, then
stores it with the game page's encrypted key store (`player_key.js`) in this
browser. The page shows only its last four characters afterwards; Settings ›
Privacy can replace or forget it. Skip for Now leaves the key for the game to
ask for. The next step takes an optional config and player name. Continue
saves those choices. Skip for Now keeps the previously saved name and config.

## Starting the game

Launch and Join show the starting card at once: Home dimmed, one bar, and
Cancel. The game page then draws the same card by loading this page with
`?start` in a frame over itself, and reports how far the start is through
`cod2Start.update({progress, failed, noFiles})`. File names, counts and
graphics programs go to the browser console. A failed start says why on the
card with Back to Home; missing game files also offer Set Up Again. The card
closes when the game draws. The game page opened directly (`cod2.html`)
keeps its own loading panel.
