# CoD2 Unbound for Linux

## Which file to take

For most x86-64 computers, start with the **AppImage**. It runs from
one file and needs no administrator access. Use the archive if your
system cannot mount AppImages. On Ubuntu 24.04 the deb adds the launcher
to the application menu. Each desktop download includes both editions
and lets you host a server.

Get one file and `SHA256SUMS` from the same release. In a folder with
just those two files, run `sha256sum --ignore-missing -c SHA256SUMS`.
Check that the name you chose says **OK** before you open it.

| Download | How to start |
| --- | --- |
| `CoD2-Unbound-0.7.0-x86_64.AppImage` | Put it where you want to keep it. Run `chmod +x CoD2-Unbound-0.7.0-x86_64.AppImage` and open it. |
| `CoD2-Unbound-0.7.0-linux-x86_64.tar.gz` | Extract to a new folder without colons or semicolons. Keep the folder together and run `./bin/cod2-unbound` inside it. |
| `cod2-unbound_0.7.0_amd64.deb` | On Ubuntu 24.04 run `sudo apt install ./cod2-unbound_0.7.0_amd64.deb`. Open CoD2 Unbound from Applications. |
| `CoD2-Unbound-0.7.0-x86_64.flatpak` | With the GNOME 50 runtime and desktop portals installed, run `flatpak install --user --bundle ./CoD2-Unbound-0.7.0-x86_64.flatpak`, then `flatpak run com.cod2unbound.App`. |
| `CoD2-Unbound-0.7.0-linux-x86_64-server.tar.gz` | For a dedicated server without a launcher, extract it and follow the included server guide. |

Finish installing the game in Steam before opening the Flatpak. If the
folder is missing, select it in the folder picker or reopen the launcher.

## Before you play

On first launch choose the folder containing `main` from your licensed copy of
Call of Duty 2 version 1.3. You can skip the multiplayer key during setup.
The launcher can switch between Original 1.3 and CoD2x. The server browser
and hosting controls are under Servers. Hosting a listed server makes it public.

The x86-64 build uses the system graphics driver. It needs a Vulkan 1.3
adapter with descriptor indexing and the other features required by DXVK Native,
GTK 3, librsvg, fontconfig, OpenGL, X11 libraries, libcurl, ICU, OpenSSL,
zlib, a C++ runtime and a desktop session with audio. The archive built on Ubuntu 24.04 requires glibc 2.38
or newer. Files built on other distributions may differ. The launcher includes
the .NET runtime. CoD2x checks machine information, which can be incomplete
in a virtual machine. If you started Linux from live media, install Linux
before playing CoD2x. You can still try Original 1.3 from a live system.

On one laptop running Ubuntu, Original 1.3 joined a public match. Both
editions joined local servers on test systems with software graphics.
CoD2x needs to identify the system disk and read firmware information.
We still need to check it on an installed Linux PC. More computers,
Steam Deck and a full run of the installed Flatpak are still to come.

## Set up and join a game

The archive and AppImage offer **Install in Steam** if the game is missing.
Steam handles the installation. **Watch Steam Library** checks for a finished
copy. To reuse settings, choose **Choose Profile** during setup and review
the proposed changes. The original profile stays in its folder.

Choose **Find a Server** on the last setup screen or open **Servers**.
Choose **Refresh**, then **Filters** to select a version. **Details** shows
the selected server. **Refresh This Server** checks it again. **Join** asks
for a missing multiplayer key and reviews the connection before starting
the game. Keep your key out of chat, screenshots and reports.

**Ctrl+K** searches actions, servers and loadouts. In **Library → Screenshots**,
open **View** to zoom, step between images or copy the picture with **Ctrl+C**.

## Check the game files

Open **Settings → Game Data → Verify Game Files**. The launcher shows the
archive it’s reading and pauses the check while the game runs. **Stop Checking**
keeps the previous result. The check leaves your game files unchanged.

If Home flags missing or damaged files, choose **Game Data…** to see which
archives need attention. For a Steam copy, open the game’s **Properties →
Installed Files** in Steam and choose **Verify integrity of game files**.
For a disc copy, follow the instructions for the affected files. Some came
with the official 1.3 update. Run **Verify Game Files** again after repairs.

## Compare player setups and edit binds

In **Configs**, choose a loadout and select **Use for Next Game** if it isn’t
already active. Open **Player Setups**, select a player and choose **Compare**.
This downloads the setup, checks it against the directory listing and shows
the differences in **Expert**. Comparing leaves your loadout unchanged.
Choose **Take Theirs** to copy one setting. **History** keeps the previous value.

In **Configs → Binds → Advanced**, choose **Preview Bind** and then **Save Bind**
to keep your edits. If the launcher asks whether to discard an unfinished
bind, choose **Cancel** to keep editing. When assigning a key, switching to
another window cancels the key capture.

## Optional desktop integration

On Wayland, register the launcher so the dock and window switcher can find
its icon. The deb and Flatpak packages do this during installation.

Run `./install-desktop.sh` from the extracted archive to register an application
entry, server and setup links, configuration files and recordings for your
account. If your desktop already has a default application for a file type,
use Open With. Remove these entries with `./uninstall-desktop.sh` before moving
or deleting the installation.

For the AppImage, run the file with `--install-desktop` from its permanent
location. Run it with `--uninstall-desktop` before moving, replacing or
deleting the image. Install only one copy’s desktop integration at a time.
Opening a link asks you to review it.

## Update or remove

Quit the launcher, games and hosted servers first. Keep your game folder
and personal files separate from the program.

- **AppImage and archive.** With automatic checks on, the launcher checks
  daily while the game is closed. You can also check in **Settings →
  Updates**. **Open Release Page** takes you to the downloads. Verify the
  new file. Before replacing an AppImage or moving an archive to a
  different folder, remove its desktop entries as shown above. If you
  replace the archive folder at the same path, run the new
  `./install-desktop.sh` to update your entries. You can also remove
  them with the new `./uninstall-desktop.sh`. To uninstall, remove the
  entries and delete the old image or extracted folder.
- **Ubuntu package.** Download the new deb and repeat the install command
  with its new name. Remove it with `sudo apt remove cod2-unbound`.
- **Flatpak.** Install the new verified bundle with your software center.
  If you installed from a repository, update there. To remove the user
  installation, run `flatpak uninstall --user com.cod2unbound.App`.

The Ubuntu package and Flatpak leave updates to you or your software
center. Uninstalling the program leaves your game and settings in place.

## Add to Steam on Steam Deck

In [Desktop Mode](https://help.steampowered.com/en/faqs/view/671A-4453-E8D2-323C),
finish setup and open **Settings → General → Add to Steam…**. Choose **Save
Artwork…** and select a folder. The launcher creates a new `CoD2 Unbound Artwork`
subfolder. Choose another location if it already exists. The guide leaves
your Steam account and shortcut settings alone.

In Steam, choose **Games → [Add a Non-Steam Game…](https://help.steampowered.com/en/faqs/view/4B8B-9697-2338-40EC)**.
Select the registered CoD2 Unbound application or use **Browse**.

- **Archive** — Choose `bin/cod2-unbound` inside the extracted folder.
- **AppImage** — Choose the executable `.AppImage` in its permanent location.
- **Flatpak** — Choose the installed application. If missing, browse to
  `/usr/bin/flatpak` and set **Properties → Launch Options** to
  `run com.cod2unbound.App` after adding it.

Choose **Add Selected Programs**. Keep Proton off for this native Linux
shortcut. If you move the package, update the shortcut target.

In the Steam Library, right-click the upright tile and choose **Manage →
Set custom artwork** for `Cover.png`. After playing, repeat on the wide
Recent Games tile with `Recent.png`. Right-click the banner on the game's
page to set `Background.png` as the custom background. Select the icon in
**Properties** to use `Icon.png`.

Desktop Mode can map sticks and buttons to mouse and keyboard input, even
when the game expects a controller. Return to Gaming Mode, open the shortcut's
controller settings and choose a Steam Input gamepad layout. Use touch or
map a trackpad to mouse movement and click for the launcher. Focus a text
field and press **Steam + X** for the on-screen keyboard.

## Test a controller in Flatpak

Try a normal launch first. The bundle does not request direct access to
input devices. If the game misses stick or button input, check your host
version with `flatpak --version`. On Flatpak 1.16 or later, quit the game
and launcher before trying the optional command below.

The optional [input permission](https://docs.flatpak.org/en/latest/sandbox-permissions.html#device-access)
exposes all devices under `/dev/input` to the app for that run. Depending on
your account’s permissions, this can include keyboard events even when
another window has focus. Avoid typing private information during the test.

```sh
flatpak run --device=input com.cod2unbound.App
```

Test movement and aim on a local map. Stop any servers you started during
the test and quit the game and launcher. Your normal launch settings stay
unchanged. If your Flatpak version is older, the controller still doesn’t
work or you’d prefer to skip this test, try the extracted archive with
`./bin/cod2-unbound`.

## Review matches and recordings

On Home, **All Matches** opens **Library → Matches**, even if you last
viewed screenshots or demos. For a recording, choose **Preview** in
**Library → Demos** to see its date and size. The preview also shows the map
and length when available. Choose **Watch** to play the recording in the
game or **Done** to return to the list.

In **Library → Demos**, open the recording's details and choose **Map**.
Use **Play** to follow the action or select **Heat Map** to compare
positions, kills and deaths. The launcher draws the terrain from your
local map files. A recording only shows what the recorder knew. A hollow
marker shows a player's last known position.

With the map focused, press Space to play or pause and Left or Right to
move five seconds. Press **0** for the whole map. Choose **Watch From Here**
to continue in the game.

## Your files

Outside Flatpak, the launcher uses the `cod2-unbound` directories under
`XDG_CONFIG_HOME`, `XDG_DATA_HOME` and `XDG_STATE_HOME`. The usual locations
are `~/.config`, `~/.local/share` and `~/.local/state`. Keep your configuration
private. The game key and saved server passwords use owner-only files in the
configuration directory. The state directory contains logs. To upgrade an
archive, quit the game, launcher and hosted servers and extract the replacement
into a new directory. You can reuse the same data and settings.

### Restore files or free disk space

Close the game before moving, restoring or deleting files. Media and
downloads go to separate Trash lists in the launcher.

- **Library → Trash** holds recordings and screenshots.
- **Settings → Game Data → Server Downloads… → Trash** holds maps and mods
  the game downloaded from servers. Joining a server may download them again.

Files in these lists still use disk space, even after you empty your desktop
Trash. Choose **Restore** to put a file back. If its name is already in use,
the original stays in Trash. To free space, choose **Delete Permanently…**
and confirm the individual file. You can’t undo permanent deletion.

## Report a problem

In **Settings → About**, choose **Report a Problem** to draft a description.
Choose the details to include, preview the text and copy it if needed.
**Clear Draft** discards the preview. The launcher sends nothing automatically.
**Review Problem Report** prepares a separate diagnostics ZIP.

When you save a local problem report, the ZIP can include up to five
short records of the moments before a game error, crash or freeze. They
describe connection quality, loading and frame timing. The launcher skips
unrecognized records and keeps the ZIP on your computer. Review it before
sharing it.

## Notices

See LICENSE and `lib/cod2-unbound/notices` for component notices. This
software is based in part on the work of the Independent JPEG Group.
The notices folder includes the source for the separate vkd3d shader
library and its build script. For the AppImage runtime and its libraries,
run the image with `--appimage-help` to see the license and source links.

The MIT license covers the project's original contributions. Upstream opencod2
has no declared license. Call of Duty is a trademark of Activision. This
independent project is unaffiliated with Activision, Infinity Ward or Aspyr.
Retail game files are not included.
