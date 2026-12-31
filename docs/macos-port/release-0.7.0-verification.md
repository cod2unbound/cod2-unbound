# CoD2 Unbound 0.7.0 verification

**31 December 2026.** The packages below were built from
[`01303b07d`](https://github.com/cod2unbound/cod2-unbound/tree/01303b07dd1a5451ea61b02f058c813f58e6be0a).
See the [changes for players](../../CHANGELOG.md#070---2026-12-31)
and the [Linux hardware checklist](../linux-quick-check.md).

## Rebuilt packages

The combined SHA-256 manifest covers ten downloads. The Linux, browser and
combined manifests each have a detached Developer ID signature. All three
signatures and the checksums of the listed files passed verification.

- **Linux.** The archive, AppImage, deb and Flatpak contained matching
  programs. The deb installed and the Flatpak repository passed its
  integrity check. Both servers answered local queries on Toujane and
  Carentan. Original 1.3 joined a private game in the container.
  CoD2x could not read enough hardware information there.
  On the Ubuntu laptop, both editions of the same archive joined a
  private game on Toujane through the launcher. The archive updated
  in place and the GNOME desktop entry passed validation. Home and
  Servers opened in both themes at 1920 × 1080. The AppImage opened
  with extract-and-run and from a separate FUSE mount.
- **Mac.** The ZIP and disk image contained the same Developer ID
  signed app. Apple accepted both the app and disk image for
  notarization. Both tickets were stapled and Gatekeeper accepted
  the results. Both servers answered local queries. Both editions
  played Toujane with Metal and OpenGL from the disk image. Launch
  started all four combinations from the signed app. The Join tests
  used a separate app identifier to isolate preferences. All four
  reached a private match. The 0.6.3 updater installed the ZIP from
  each local feed and switched to the mirror after a download failure.
  It kept 0.6.3 installed after a change to the middle or last byte.
- **Windows.** The package passed 289 publisher and timestamp checks.
  The Windows 11 guest checked 344 installed signatures, including 53
  from Microsoft. A standard user installed and removed the app.
  Upgrading from 0.6.3 preserved six player files byte for byte.
  Repair replaced a deleted reader and a damaged guide. About showed
  0.7.0 and both editions loaded Toujane through Direct3D 9.
  The What’s New row showed keyboard focus in both themes at 150%.
  At 200%, Demos search and Show in File Explorer were visible together.
  The previous updater core accepted Setup from both local feeds and on
  fallback. It rejected changes to the middle and last bytes against the
  original checksums.
  A separate Windows 11 test used the tagged 0.6.3 code with a local
  feed and the installed app identity. Install reopened the signed 0.7.0
  launcher. Two altered installers had matching altered checksums. The
  middle-byte change failed the Windows signature check. Windows reported
  a valid signature for the last-byte change, which the launcher rejected
  in its own end-of-file check. Both left 0.6.3 installed.
- **Browser.** Both editions reached the packaged game menu and passed
  navigation checks in isolated profiles with 28 local archives each.
  A first CoD2x navigation timed out. The same package passed on retry.
  All 303 package checksums matched. The Steam relay tests used a local
  stand-in. The server defaults to zero Steam downloads.

## Mac launcher review

The full window run passed 21 of 22 phases. It produced 3,952 images
and 34,800 shape checks with no layout findings. All 30 recording
accessibility reports had named controls, roles and readable elements.
The Setup interaction test failed on different buttons across runs.
The test now waits for stable button positions before clicking once.
The affected phase passed three consecutive optimized runs with the
same assertions. This test change is separate from the signed app.

## Published release

The [GitHub release](https://github.com/cod2unbound/cod2-unbound/releases/tag/v0.7.0)
and the [download mirror](https://cod2unbound.com/download) each served
all ten files and the checksum list. All 22 downloads matched the
verified copies byte for byte. Both update feeds listed 0.7.0 first.
The Home and What’s New checks found the Linux announcement and 0.7.0 notes.

- **Browser.** All 77 files served by the [browser site](https://web.cod2unbound.com/)
  matched the package. An open 0.6.3 tab detected the update, reloaded
  and kept its setup. The server list refreshed. Two isolated browsers
  tested hosting, joining and leaving in Original 1.3 and CoD2x.
  The relay recorded two successful joins and no errors.
- **Mac and Windows.** The 0.6.3 updater code used the public feeds and
  downloads in three tests. The first used GitHub directly. The second
  blocked the primary listing and the third blocked the primary download. On all three routes the Mac updater replaced an
  isolated signed 0.6.3 app with signed 0.7.0, and the Windows updater
  verified the published Setup. Both rejected copies damaged in the
  middle or at the last byte. The Windows installation and publisher
  checks above ran separately in the offline Windows 11 guest.
- **Linux.** With an older version supplied to the update check, the
  archive and AppImage offered the matching download on both feeds.
  Neither started an installation. With 0.7.0 supplied, neither offered
  an update. The deb and Flatpak showed distributor instructions without
  contacting either feed.

## Coverage limits

Windows Setup requires 64-bit Windows 10 build 19041 or newer. This
release was tested on Windows 11. Builds 19041 through 19044, a real
Steam account download, physical input and microphone tests, Steam Deck,
Linux server downloads and gameplay in an installed Flatpak remain open.
The public update checks exercised the launcher code outside the desktop
interfaces. The Windows guest had no network access.

## Earlier hardware and development checks

The following observations describe earlier revisions. They provide
hardware history and do not certify the packages above.

## One Ubuntu laptop

On Ubuntu 26.04 running from live media, Original 1.3 opened on Wayland,
loaded three maps and joined a public game from the launcher. The server
list returned 482 replies. A server link selected the right destination.
The separate AppImage opened normally. On the same laptop the launcher
went through Setup, showed the light and dark themes, started and stopped
a local server and returned after play. The Library found a new recording
and opened it at a selected point. The selected loadout reached the game
without a second profile question (through `22c315b93`).

When the laptop ran from live media, CoD2x asked for an installed
system. The earlier container tests below used simulated firmware.

On 30 December 2026 the same laptop ran Ubuntu 26.04.1 installed on
an ext4 USB drive, with GNOME on Wayland. It has a Core i5-5200U,
Intel HD 5500 and Radeon R7 M260. The archive used the launcher from
`3ad2d287b` and the engine from `574c4c79f`. The dock showed the
launcher icon and 488 servers answered. CoD2x started without the
live-media warning, joined a public CoD2x 1.4.6.7 server and spawned
on Toujane. CoD2x and Original 1.3 each joined a public Original 1.3
server on Decoy. The tester left a server that offered its own files
before checking downloads.

Server downloads on Linux, more computers, Steam Deck in both modes,
physical voice and controller checks, and play in the installed
Flatpak remain open.

## Windows on the same laptop

On 30 December 2026, under Windows 10 build 19045, both editions of
`574c4c79f` and 0.6.3 started, played a map and played a recording.
The rebuilt Windows package has not been tested on this laptop.

## Other changes since 0.6.3

| Change | Evidence and limits |
| --- | --- |
| Setup and longer paths | Mac and Windows fixtures covered two disc volumes, missing files, bad indexes, write access and setup recovery. Windows `6148221c5` published on a Windows 11 guest. Both Mac editions at `6b86fe0ea` opened a map under a 900-byte path. Real discs and a wider range of existing installations still need a check. |
| Invitations, speech and reporting | Both Mac servers revoked and renewed private invitations without stopping. Original read back voice on and CoD2x off. Recorded samples followed the monitor switch. A real pair of players, microphone selection and Windows firewall prompts remain to be checked. |
| Mac picture | At `d72ae9938` a replay and renderer logs covered scaling, HDR and smoke. Display wake and the selected refresh rate were checked separately. Comparing highlights on different displays remains open. |
| Windows display and setup | Tests used simulated graphics preferences and long writable folders. The Windows 11 guest used 150% and 200% display scales. Switching between two graphics chips still needs a real PC. |
| Recordings, votes and maps | Regression cases covered weapon angles on rewind, the first profile, vote counts and rounding. A Mac Original client joined a local server with ten extra archives. |
| Waiting and menus | The new wait was tested on Mac and Linux. On a Windows 10 PC, the same change made frame intervals less even in a test of the game loop without rendering. Windows keeps the 0.6.3 wait. Packet tests checked the opening reply and command order. |
| Browser | Both editions reached local play with simulated touch input. Page tests exercised the folded host controls, recording consent, switching large profiles and ignoring a single mouse jump. A phone or tablet, real keyboard entry and a physical mouse still need checking. |

## Earlier Linux test systems

The following tests used x86-64 Linux containers on an Apple silicon Mac. Xvfb or
Weston provided the display and Mesa lavapipe rendered in software.
Each match used a private server on the same loopback interface, a
made-up player key and local replacements for network services. The
[package checks](../linux.md#check-the-packages) describe how to run
the local sessions. A separate launcher check used the public list.

## Linux desktop registration

On `59f9ce56f` in Ubuntu 24.04, both the archive and the AppImage
in extract-and-run mode handled five requests through GIO after the
launcher reopened. A recording and a config opened their review panels.
The two server links displayed the requested editions and addresses.
A setup link showed its setup ID. Closing the launcher and removing
the desktop entries succeeded. These checks stopped at review.

A percent sign in the installation path prevented GIO from finding
either handler. A trial installer in a copy of the archive passed all
five requests from a path containing both `%` and `%U`.
At `1acdc04d3` the archive and AppImage in extract-and-run mode both
passed all five handoffs after restart from a path containing percent signs.
The updated [desktop test](../../tests/linux/desktop.py) exercises this case with
`--registered`.

The same revision's Flatpak installed twice in a temporary user account
without dependencies. The exported desktop entry, file forwarding,
permissions, icons and engine files passed inspection. Uninstall removed
the entry each time. The guest blocked cache updates in nested namespaces
and lacked the GNOME 50 runtime. Both launch attempts stopped there.

## Launcher follow-up

The figures below belong to the named development revisions. Verify
each new download against the SHA256SUMS shipped with that build.

On `edd50440c` the three desktop formats passed the 18 same-edition
joins again. From Hosting, CoD2x also joined a local Original 1.3
server. The dashboard went from zero players to one and the client
received 74 snapshots. The same path delivered 78 snapshots for
Original to Original and 69 for CoD2x to CoD2x. In two separate
two-player tests the servers rotated to Carentan after 129.1 and
129.2 seconds. Both clients resumed play on the next map each time.

The two packaged editions produced identical images at five frames
of a 1920 × 1080 Toujane replay. Against the Windows reference, mean
absolute RGB error ranged from 0.4305 to 2.0786 on a 0–255 scale.
Frame 801 showed the largest difference. Turning off glow reduced
the error there to 0.5905. The reference glow setting is unknown.

The launcher has since changed. Repeat the walkthroughs on the new
packages, including restoring a file after restart, cancelling a
file check, comparing player settings and switching loadouts with
an unsaved bind.

On `5fc5f194f` the archive, extracted AppImage and Flatpak checkout
again passed all 18 same-edition private joins on Ubuntu, Debian and
Arch. A second packaging run reproduced all four files byte for byte.
The launcher finished 12 walkthroughs including setup to Servers,
draft server export, Jump, screenshot zoom and report preview.

Separate public refreshes returned 455 responses each. The filtered
lists showed 246 Original 1.3 and 66 CoD2x entries. A selected server
answered in each edition. Both Join actions stopped at the key prompt.
This did not test authentication or public gameplay.

The `5fc5f194f` tests missed the mixed-edition Hosting path. The
launcher could reject that combination as a server change. The
`edd50440c` test above covers the fix.

## Earlier candidate after the 0.6.3 merge

Revision `eef26a555` produced these four x86-64 packages twice. The
SHA-256 digests matched on the second packaging run.

| Package | SHA-256 |
| --- | --- |
| Desktop archive | `80d3d42a58981bd2805d908d7ddbfbf086406dc1eb90271c3b33b8fc600ab4c2` |
| Server archive | `2f34b2f5d20468dff1ca4a5229a8c807b588280009290a77b8844302747b4bb6` |
| AppImage | `e152f3792137243fa1f0a6471578b262a5f4986cee3903372ab9eef3d1e0ab77` |
| Flatpak | `019ee07523dd574e2713f0936ad7a9e07396c2feeab0e864503c01055916821b` |

The [launcher match test](../../tests/linux/desktop_match.py) reached
active play in all 18 cases. Each pair shows snapshots received and
frames sampled before disconnect. Both clients and servers shut down
cleanly. The AppImage and Flatpak columns cover extracted files.

| Guest and edition | Archive | AppImage | Flatpak |
| --- | ---: | ---: | ---: |
| Ubuntu 24.04, Original 1.3 | 85 / 3 | 85 / 4 | 99 / 2 |
| Ubuntu 24.04, CoD2x | 86 / 2 | 83 / 11 | 83 / 10 |
| Debian 13.8, Original 1.3 | 85 / 4 | 84 / 4 | 83 / 3 |
| Debian 13.8, CoD2x | 84 / 10 | 84 / 10 | 83 / 11 |
| Arch Linux, Original 1.3 | 84 / 3 | 85 / 4 | 83 / 3 |
| Arch Linux, CoD2x | 83 / 10 | 82 / 10 | 84 / 9 |

On Ubuntu a new CoD2x recording of Toujane played 635 frames. The
Library imported all 26,261 bytes unchanged. Its map showed a player
trail, played and paused, and switched between places, kills and deaths.
After a five-second step, Watch From Here opened the recording in the
packaged client. The test did not measure the exact seek position.

A separate Ubuntu guest ran only the launcher with a fresh profile and
no game key. Refresh reported 470 answers and displayed a count of 470
servers. After hiding passworded and PunkBuster servers, the first
selected server answered Refresh This Server. Join asked for a CD key.
Cancel returned to the launcher, which closed normally. That run stopped before authentication
or public play.

## First desktop archive

[The match test](../../tests/linux/desktop_match.py) asked a local
Original 1.3 server for its name, map and challenge, then opened its link
in the running launcher. The launcher displayed the address, edition and
name before Join. The test checked the game executable, the server's
active-player state and the client's saved match summary. Close Both
stopped the game and launcher. The server accepted quit and exited normally.

These runs used the same first desktop archive with engine and launcher
revision `7a652320`. Its SHA-256 was
`7e19352b91168a763c5a67ea2a970c808c25c8e385f40ff3914ec2c4bfa781d8`.

| Guest | Map and mode | Snapshots in the summary | Sampled frames |
| --- | --- | ---: | ---: |
| Ubuntu 24.04 | Toujane, Deathmatch | 101 | 2 |
| Debian 13.8 | Toujane, Deathmatch | 90 | 2 |
| Arch Linux, 1 June 2026 packages | Toujane, Deathmatch | 85 | 2 |

These short runs checked the connection and shutdown. They cannot
establish frame rates, long-session stability or network play. A second
Ubuntu archive added a display probe fix. The launcher read the 1440 × 900
desktop size and the match test counted 92 snapshots and two sampled frames.

**CoD2x.** The launcher started its bundled CoD2x client on Ubuntu.
The guest lacked enough machine information to proceed. The game showed
Fatal Error and Retry or Exit. Escape closed the game and returned to the
launcher, which quit normally. The hardware requirement remains in force.
The later tests below cover play in a guest that supplied those fields.

**Dedicated servers.** Both executables from the separate server archive
answered status requests on Toujane and Carentan in Ubuntu. The
[server test](../../tests/linux/server.py) checks the reported map, hostname,
challenge and clean shutdown. It does not depend on a display.

## Two editions in the same test environment

The following runs used revision `bea7477d8`, before integrating the
0.6.2 shared launcher changes. The desktop archive had SHA-256
`097e38d6a6fe5ee0e465555e9b56da2a97746d490917b22435a4952078222e54`.
In the Ubuntu and Debian controls, missing firmware information again
produced both startup dialogs. With synthetic firmware in isolated
guests, the same CoD2x client joined a private game. No package or
client check changed. Arch lacked the window tool for the control.

The [launcher match test](../../tests/linux/desktop_match.py) used
`--edition codx` on each application tree. Each cell gives received
snapshots and sampled frames. All nine runs ended with a client
disconnect, normal launcher exit and server shutdown.

| Guest | Archive | Extracted AppImage | Extracted Flatpak |
| --- | ---: | ---: | ---: |
| Ubuntu 24.04 | 83 / 8 | 83 / 8 | 83 / 6 |
| Debian 13.8 | 119 / 2 | 122 / 2 | 119 / 2 |
| Arch Linux, 1 June 2026 packages | 118 / 2 | 115 / 2 | 97 / 2 |

A separate Ubuntu run verified the four package digests, tested the
launcher and started both dedicated servers. The Original 1.3 match
recorded 111 snapshots and two sampled frames, CoD2x 91 and two.

- Two CoD2x clients joined one local server. The server counted one,
  then two, then one player. Both scoreboards showed both players.
  After one left, the remaining scoreboard showed a single player.
- On Toujane the player spawned, switched weapons, walked to a wall,
  fired and reloaded. The pistol went from 8 / 24 to 7 / 24 to 8 / 23.
  A separate session stayed connected across a change to Carentan.
- A 12,909-byte local recording played 181 frames. A second launcher
  invocation opened that file for review. The Library kept an identical
  copy. Watch showed Toujane in spectator view and returned to the menu.
- Both editions played through a virtual audio sink. Original 1.3
  opened the virtual microphone on push-to-talk, recovered when the
  source changed and released it afterward. CoD2x keeps voice chat off.

These runs do not verify a mounted AppImage, installed Flatpak, graphics
hardware or network services. Repeat them after changes to the build.

## Desktop packages

The [desktop test](../../tests/linux/desktop.py) used a fresh home folder
and synthetic game files. It checked automatic folder discovery, skipping
the key, personalization, Ready, Home, Servers, Library, Configs, Settings,
Jump, exit and restart. A second invocation delivered a recording, a
configuration and a server link to the first window for review. The
1280 × 800 Xvfb run checked window dimensions at each step. An actual
handheld still needs input, keyboard, layout and Game Mode tests.

A separate Wayland check caught a placement problem missed by the Xvfb
size check. In a fresh 1280 × 800 Weston session the first window hid the
setup buttons below the desktop. On a 1320 × 830 desktop it hid Quit.
The revised launcher opened maximized on both. At 1280 × 800, the first
and last setup buttons were visible, and the sidebar still showed Quit
after restoring the window. To repeat, start with a fresh test profile,
inspect Welcome and Ready before resizing, then double-click the title
bar on Home and check the bottom of the sidebar again.

- **Archive.** Installing the optional launcher entries twice and removing
  them twice succeeded on Ubuntu. The desktop recognized the three server
  and setup link schemes, configuration files and recordings.
- **AppImage.** The runtime started the desktop test in extract-and-run
  mode. Its registration command installed a persistent entry pointing to
  the image, refused a competing archive registration and removed its own
  files. Mounting through FUSE still needs a desktop check.
- **Flatpak.** An unsigned bundle imported into a local OSTree repository.
  Import issued a GLib diagnostic about the missing remote. The repository
  consistency check passed. The launcher and four engine executables
  matched the archive and the extracted files passed the desktop test.
  The build container denied a nested namespace. No installed run with
  the GNOME 50 runtime, sandbox permissions or file portals is claimed.

The separate launcher tests covered discovery and settings, hosting,
links, config editing, recordings, saved matches and update decisions.
The [Linux desktop](../../dotnet/CoD2Unbound.Linux.App) uses GTK 3 and
the shared C# rules. Setup can find an existing installation or ask for
a folder. Steam performs downloads. The tests did not use a Steam login,
send a report or install an update. Full interaction coverage of each
Mac and Windows launcher question remains open.

## Picture, sound and input

These measurements used development builds during the port.

- **Graphics.** The same SDL window presented test frames with DXVK Native
  3.1.1 and 2.7.1. A test layer limiting the reported Vulkan version to
  1.3 allowed both runs. At 1.2 neither worked. The game subsequently
  showed separate messages for an old driver and a missing driver.
  Physical GPUs still need to support the required device features.
- **Reference pictures.** Five Original 1.3 frames from a Toujane recording
  at 1920 × 1080 were compared with the Windows game running through Wine
  and DXVK. The mean absolute RGB differences on a 0–255 scale were 1.108,
  0.437, 2.142, 1.072 and 1.190 at frames 197, 449, 801, 1210 and 1250.
  The largest difference was at frame 801, where 1.95% of pixels differed
  by more than 32 in at least one channel. The images are not identical.
- **Brightness.** At 640 × 480 the displayed values followed the expected
  curve at default brightness, gamma 1.8 and with hardware gamma ignored.
  Raw screenshots stayed the same. The presentation pass leaves the
  desktop gamma ramp alone.
- **Window.** The game went from 640 × 480 to 1280 × 720 borderless and
  back with Openbox and with Xwayland. On Weston at scale two the
  fullscreen drawable measured 2560 × 1440. Returning to windowed mode
  restored the initial pixels. With pekwm the window stayed decorated
  at 1276 × 696. Exclusive fullscreen remains unverified.
- **Timing.** The frame loop without rendering measured 123.17 and 124.49
  frames per second with a cap of 125, and 225.16 with a cap of 250.
  These measure scheduling in a guest. Measure pacing in play on a GPU.
- **Audio and controls.** A private PulseAudio monitor and virtual SDL
  devices exercised simultaneous playback and voice capture, reconnect,
  controller removal, relative mouse motion, focus, text and paste.
  Physical speakers, microphone quality and input latency remain open.

The [server comparison](parity.md#comparing-with-the-original-linux-13-server)
records differences in voting, shotgun impacts, tied scores and keypad
input. Expiring votes use the rounding of the original host platform.

## Steam shortcut guide

On 27 December a self-contained x86-64 launcher ran under Xvfb with
environment variables set to simulate a Steam Gamescope session.
In **Settings → General → Add to Steam**, the folder picker saved four
PNGs. The cover measured 600 × 900 pixels, the recent game tile 920 × 430,
the background 3840 × 1240 and the icon 256 × 256. Choosing the same
destination again left all four checksums unchanged. Closing the guide
returned to Settings.

Tests covered when the launcher offers a keyboard button. Steam was
closed throughout the trial. Adding a shortcut, opening the keyboard
and playing with Steam Input still need a Steam Deck.

## Further hardware checks

Repeat the [package checks](../linux.md#check-the-packages) on more
Linux PCs and in both Steam Deck modes. Check folder access in the
installed Flatpak, file and link handoff after a restart, hosting,
game audio, voice, controls, fullscreen, brightness and frame pacing.
Keep game files and private test data out of reports.
