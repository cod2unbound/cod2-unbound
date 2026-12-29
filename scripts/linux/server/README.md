# CoD2 Unbound dedicated server for Linux x86-64

Choose `engine/plain/cod2_lnxded` for Original 1.3 or
`engine/codx/cod2_lnxded` for CoD2x 1.4.6.8. Both run in a terminal.
They need no launcher, graphics driver, window system or sound device.

Use a 64-bit Linux distribution with glibc, zlib and the GCC runtime
libraries. CoD2x also needs libcurl. Check `dependencies.txt` for the
library names and symbol versions required by each executable. The
distribution supplies these libraries and their dependencies.

## Check the archive

In the directory containing the archive and its matching checksum file,
replace `0.7.0` with your version if different. Compare the archive digest
with a trusted copy before extracting. A checksum alone cannot identify
the publisher. Use a new directory. Stop if a command fails.

```sh
name=CoD2-Unbound-0.7.0-linux-x86_64-server
sha256sum --check "$name.tar.gz.sha256" &&
    tar -xzf "$name.tar.gz" &&
    cd "$name" &&
    sha256sum --check SHA256SUMS
```

## Start a local server

Use an ordinary user account. Supply your own licensed Call of Duty 2
installation patched to 1.3. Its `main` directory must contain `iw_00.iwd`
through `iw_15.iwd` and your language archives. The game data can stay
read-only. Keep each server’s writable files separate from the software
and your game installation.

From the extracted directory, set `game` to the absolute path containing
`main`. Set `edition` to `plain` or `codx`. Choose short paths without
double quotes, plus signs, semicolons, backslashes or line breaks.
The inner quote characters in the command keep paths with spaces intact
when the game reads the arguments.

```sh
game="$HOME/Games/Call of Duty 2"
edition=plain
server="$PWD/engine/$edition/cod2_lnxded"
instance="$HOME/cod2-server-$edition"
```

Once per instance, create a private directory and copy the sample config.
If the directory already exists, check it before reusing it. Keep your
private copy when updating.

```sh
(umask 077 && mkdir "$instance" && mkdir "$instance/main" &&
    cp unbound_server.cfg "$instance/main/")
```

Start the server in the foreground. This example accepts connections
only on this computer and leaves the server off the public lists.
Keep the explicit `dedicated 1` and `net_ip` arguments. Running the
Linux binary without them can make the server public.

```sh
(
    umask 077
    cd "$instance" || exit 1
    HOME="$instance" "$server" \
        +set dedicated 1 +set net_ip 127.0.0.1 +set net_port 28960 \
        +set fs_basepath "\"$game\"" +set fs_homepath "\"$instance\"" \
        +exec unbound_server.cfg
)
```

Look for `Opening IP socket: 127.0.0.1:28960` in the console. If that
port is busy, the game may choose another. The sample starts a deathmatch
on Toujane. Enter `status` to see the running map and players, `map_rotate`
to advance to Carentan, and `quit` for a normal shutdown.

## Managing an instance

- Change the name, player limit and rotation in the private copy of
  `main/unbound_server.cfg`. Its final `map_rotate` starts the first map.
  The sample disables remote administration and player downloads.
  Keep credentials out of command lines and shared files.
- Give simultaneous instances separate directories and UDP ports.
  For LAN use, bind to the machine’s LAN address and keep `dedicated 1`.
  Only use `dedicated 2` if you intend public registration. Public servers
  contact master servers and can check joining players’ keys. Listed
  CoD2x servers may also check for updates.
- Keep instance logs and saved settings private. To update, stop the
  server, verify and extract the new archive, then start the new
  executable with the same game and instance paths.
