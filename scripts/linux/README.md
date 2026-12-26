# CoD2 Unbound for Linux

For the archive, keep the directory together and run `./bin/cod2-unbound`.
Choose a directory without colons or semicolons. For the AppImage, make the
file executable and run it directly. The standalone Flatpak bundle requires
`org.gnome.Platform/x86_64/50` and desktop portals. Install the verified
bundle with your software center and run `flatpak run com.cod2unbound.App`.
To upgrade a standalone Flatpak, quit and install the new verified bundle.
Finish installing the game in Steam before opening the Flatpak. If the
folder is missing, select it in the folder picker or reopen the launcher.

On first launch choose the folder containing `main` from your licensed copy of
Call of Duty 2 version 1.3. You can skip the multiplayer key during setup.
The launcher can switch between Original 1.3 and CoD2x. The server browser
and hosting controls are under Servers. Hosting a listed server makes it public.

The x86-64 build uses the system graphics driver. It needs a Vulkan 1.3
adapter with the features required by DXVK Native, GTK 3, librsvg, fontconfig,
OpenGL, X11 libraries, libcurl, ICU, OpenSSL, zlib, a C++ runtime and a desktop
session with audio. The archive built on Ubuntu 24.04 requires glibc 2.38
or newer. Files built on other distributions may differ. The launcher includes
the .NET runtime. CoD2x checks machine information, which can be incomplete
in a virtual machine.

## Optional desktop integration

Run `./install-desktop.sh` from the extracted archive to register an application
entry, server and setup links, configuration files and recordings for your
account. If your desktop already has a default application for a file type,
use Open With. Remove these entries with `./uninstall-desktop.sh` before moving
or deleting the installation.

For the AppImage, run the file with `--install-desktop` from its permanent
location. Run it with `--uninstall-desktop` before moving, replacing or
deleting the image. Install only one copy’s desktop integration at a time.
Flatpak handles registration when you install the bundle. Opening a link
asks you to review it.

## Your files

Outside Flatpak, the launcher uses the `cod2-unbound` directories under
`XDG_CONFIG_HOME`, `XDG_DATA_HOME` and `XDG_STATE_HOME`. The usual locations
are `~/.config`, `~/.local/share` and `~/.local/state`. Keep your configuration
private. The game key and saved server passwords use owner-only files in the
configuration directory. The state directory contains logs. To upgrade an
archive, quit the game, launcher and hosted servers and extract the replacement
into a new directory. You can reuse the same data and settings.

## Notices

See LICENSE and `lib/cod2-unbound/notices` for component notices. The MIT
license covers the project's original contributions. Upstream opencod2
has no declared license. Call of Duty is a trademark of Activision. This
independent project is unaffiliated with Activision, Infinity Ward or Aspyr.
Retail game files are not included.
