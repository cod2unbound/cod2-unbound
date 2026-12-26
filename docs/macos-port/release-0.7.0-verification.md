# CoD2 Unbound 0.7.0 verification

**Linux candidate, 26 December 2026. Release checks are incomplete.**
Original 1.3 reached a match through the packaged launcher in three Linux
environments. CoD2x stopped at its hardware check. A physical Linux PC
and Steam Deck still need to run the packages.

The tests used x86-64 Linux containers on an Apple silicon Mac. Xvfb or
Weston provided the display and Mesa lavapipe rendered in software.
Each match used a private server on the same loopback interface, a
made-up player key and local replacements for network services. No
public server, real account or online update was involved. See the
[build and test instructions](../linux.md) for the commands and inputs.

## From the desktop archive to a match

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
Menu, map, join and play still need confirmation with this edition.

**Dedicated servers.** Both executables from the separate server archive
answered status requests on Toujane and Carentan in Ubuntu. The
[server test](../../tests/linux/server.py) checks the reported map, hostname,
challenge and clean shutdown. It does not depend on a display.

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

## Before release

Repeat the [package checks](../linux.md#check-the-packages) for both
editions on a physical Linux PC. Record the package digest, distribution,
GPU and driver, window system, resolution and scale. Exercise the installed
Flatpak and mounted AppImage, folder access, file and link handoff after a
restart, hosting, game audio, voice, controls, fullscreen, brightness and
frame pacing. Repeat on Steam Deck in Desktop Mode and Game Mode. Keep
game files and private test data out of reports.

The release also needs the Mac and Windows builds and tests, browser
program and page checks, and both source exports on the final revision.
A successful Linux run alone does not establish those results.
