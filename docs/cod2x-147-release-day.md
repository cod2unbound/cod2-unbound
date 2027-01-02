# Moving to the stable CoD2x 1.4.7 release

Leave `COD2_CODX_147` off until the official stable release is available. The
current default is 1.4.6.8. Allow one to two hours for a change limited to
version strings and file pins. If the protocol, menu format, script interface
or archive layout changes, keep the current release and test those changes first.

## 1. Verify the release

Compare the final tag with `v1.4.7.1-test.3`. Check the version header and
client and server handshake. Expect connect protocol 118, discovery protocol
120 and CoD2x revision 7. Check the minimum accepted revision on a new host.

Record the stable tag, public version and exact Windows ZIP name from the
official CoD2x release. Verify the published digest against the downloaded
file. In isolation, check the size and SHA-256 of each embedded archive.
These are the **test.3** values to replace or verify independently.

| File | Bytes | SHA-256 |
| --- | ---: | --- |
| CoD2x_1.4.7.1-test.3_windows.zip | 6732605 | `25669c06b3eba20a8abdff6aa0967fc3aafdd656d0b730e2460b3baad1e600a6` |
| iw_CoD2x_01.iwd | 11907 | `fcb20f972cea3ed57eb2479976626fbe34bc1a58cea2d626135e379b51c2fa16` |
| iw_CoD2x_02.iwd | 576953 | `6744682e5e2a03c9dc2c290c9650f4d03fe23966b6fc0c72acc39ba2ac19210c` |
| localized_CoD2x_01.iwd | 2118222 | `df720c0d8c64cd0ecfd291703a8d332e3ef347c61b49c5b4bd5de387241400ff` |

Keep the ZIP, DLL and archives out of the repository and all packages.
Players get them from the official release. If the first archive changes,
preserve the old digest for recognising existing installations and test the
upgrade. A matching filename alone never establishes ownership.

## 2. Change the pins together

- In `src/PC/qcommon/cod2x.h` set `COD2X_RELEASE` and check `COD2X_REVISION`.
  Update the names and digests in `src/PC/qcommon/cod2x_policy.c`.
- In `launcher/Core.swift` check `CoD2xFiles.version`, `releaseURL`,
  `releaseSize`, `releaseSHA256` and the three menu pins. Update the displayed
  download size in `launcher/SettingsPanes.swift`.
- In `dotnet/CoD2Unbound.Core/Cod2xFiles.cs` set `Version`, `ReleaseSize`
  and `ReleaseSha256`. Check `ReleaseUrl`, `ArchiveName` and `ArchiveSha256`.
  Update `Cod2xMenuSet.Release` and the size in `Cod2xMenuSession.cs`.
- Update `src/web/launcher/src/core/cod2x-files.ts`, the title in
  `src/web/launcher/vite.config.ts` and the three pins in `src/web/menu-set147.js`.
  Set the same ZIP name, tag, URL, size and digest in `tools/web/release_files.py`.
- Run `git grep -nE '1\.4\.7\.1-test\.3|1\.4\.6\.8|6_?732_?605|6\.7 MB'`.
  Update current labels, server instructions and test expectations, including
  `test_host_protocol.c`, `CoreTests.swift` and `check_menu_navigation.mjs`.
  Preserve historical recordings, saved filter identifiers and old-server tests.

## 3. Build the candidate

Use a clean build directory for each variant. Commit the engine registrations
before generating the catalogue. From the repository root run

```sh
export COD2_CODX_147=1
catalog=launcher/Resources/ConfigCatalog147.json
python3 -B tools/catalog/catalog.py generate --source-root . \
  --source-revision "$(git rev-parse HEAD)" --output "$catalog"
for mode in stock cod2x
do
  python3 -B tools/catalog/catalog.py check --source-root . --catalog "$catalog" --mode "$mode" || exit 1
done
(cd src/web/launcher && node scripts/build.mjs && node scripts/build.mjs --check)
sh tests/launcher/core_parity.sh --write
sh tests/launcher/core_parity.sh --check
```

Review the Windows timing group, both frame counter lists and the changed
fixtures. Keep the environment variable set for all candidate jobs.

- Pass `-DCOD2_CODX_147=ON -DCOD2_FEATURE_CFLAGS=-DCOD2_CODX=1` to CMake
  for CoD2x clients and dedicated servers. Check the actual Linux commands.
  The Mac release script selects both renderers and the Windows package script
  selects CoD2x targets. Leave both flags off for native Original builds.
  Pass the environment variable into the Linux and Windows packaging
  containers so they stage the recording reader from the CoD2x build.
  Check a recording that begins with script data in each packaged launcher.
- Check Swift received `-DCOD2_CODX_147`. Pass `-p:COD2_CODX_147=1` to
  .NET restore, test and publish. Verify each package has one catalogue
  named or embedded as `ConfigCatalog.json` matching the selected input.
  Never ship a second copy named `ConfigCatalog147.json`.
- Set the CMake option on both browser builds so both use `dist147`.
  Only the CoD2x engine gets the feature definition. Keep the same environment
  for `tools/web/pair_site.py` and the release proxy. Check the served title,
  download URL and local file selection.

## 4. Check what players see

Run `sh tests/cod2x/run_menu147.sh`, the host protocol tests and the Swift,
.NET and browser launcher suites. Exercise the verified ZIP in isolation.
Check fresh install, an existing first archive, cancellation, duplicates,
corrupt data, Remove and launching Original. Check menus, languages, chat,
X-ray, the Windows timer and playback of a revision 7 recording. Confirm
reporting and translation sharing each start off and work independently
against local test services.

Repeat these two checks with the final menus. Both regressions were
reproduced with test.3 data and checked in the reader and menu tests.

- Open Demos with a recording that starts with script data. Check that
  it shows the full duration and plays to the end. The test recording
  lasts 14.35 seconds and used to appear damaged at byte 7,603.
- Open the config editor and check the log for menu load errors. A
  button that names its setting before its type (line 183 in the test.3
  config menu) must load. Check that reset arrows fit their buttons.

Use private profiles, a synthetic key, loopback services and the game shader
cache for connection tests. A revision 7 client must join revision 7, 1.4.6.8
and Original 1.3 hosts. A 1.4.6.8 player joining a revision 7 host sees the
server version and “Update CoD2x to version &lt;release&gt; or above”. Verify
the final version appears in both places. An Original 1.3 player gets the
CoD2x download address. A 1.0 player is told to install 1.3 and CoD2x.

Run both source exports and the release checks before publishing.

```sh
python3 -B tools/ci/check-web-separation.py --base v0.6.3
python3 -B tests/fixes13/legacy.py --base v0.6.3 --release-gate
python3 -B tools/ci/check-platform-guards.py
python3 -B tools/ci/check-test-list.py
```

Repeat the stable build with the switch unset and compare its outputs to
the previous baseline using the same build labels. Release the verified
engines, launchers, browser pair and proxy together. If a check fails,
keep the previous set together, including its archive pins.
