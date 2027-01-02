# CoD2 Unbound launcher core

The solution contains a platform-neutral class library and a headless parity test
executable. The Windows launcher and Linux platform library reference
`CoD2Unbound.Core` directly.

## Build and test

On Linux or macOS with Linux Docker containers, run from the repository root:

```sh
sh dotnet/fetch-packages.sh output/dotnet/nuget
sh dotnet/test.sh output/dotnet/nuget
```

On Windows, run the same command in WSL with Docker integration and Linux containers.
On Windows, Linux or macOS with a local .NET 10 SDK, you can also run these commands
from the repository root in PowerShell or a POSIX shell:

```text
dotnet restore dotnet/CoD2Unbound.sln --locked-mode --source output/dotnet/nuget -p:NuGetAudit=false
dotnet build dotnet/CoD2Unbound.sln --no-restore -c Release -m:4
dotnet run --project dotnet/CoD2Unbound.Core.Tests -c Release --no-build
```

The Docker runner mounts the source and local NuGet feed read-only, restores in
locked mode, and builds and tests with networking disabled. Populate the local feed
once with the separate networked acquisition command. It checks the package's
pinned SHA-256 and verifies its NuGet signatures before publishing it. The core
has one direct dependency, `BouncyCastle.Cryptography` 2.7.0. .NET 10 lacks a
standalone Ed25519 verification API. Bouncy Castle supplies a managed verifier for
Windows and Linux with zero transitive packages. Both lock files record its content
hash and no package files are tracked. The test executable uses explicit assertions
and a failing exit status. [Ed25519 API proposal](https://github.com/dotnet/runtime/issues/63174)
[Package 2.7.0](https://www.nuget.org/packages/BouncyCastle.Cryptography/2.7.0)
[Locked restore](https://learn.microsoft.com/nuget/consume-packages/package-references-in-project-files#locking-dependencies) Both projects enable nullable checks, analyzers, warnings as errors and
deterministic compilation. The catalogue reader uses source-generated JSON metadata.
The existing bundled settings and commands catalogue is embedded directly from
`launcher/Resources/ConfigCatalog.json`.

### Windows CD check

Mount an ISO 9660 image with a nonempty `data1.cab` and a `main` directory at
its root. Synthetic files work. Set `COD2_TEST_CDFS_ROOT` to the drive root
(for example, `F:\`) for the Windows test run above. This exercises the same
handle checks as Setup on CDFS. A directory copied to NTFS misses the case
where Windows can read attributes but cannot return reparse tags.

## Linux platform checks

The container command also runs `CoD2Unbound.Linux.Tests` as an ordinary
user. This suite is separate from the portable solution because the folder
and process adapters use Linux file descriptors, file locks and `/proc`.
The SDK container runs on x86-64 or ARM64. The game target is x86-64.

The default checks use temporary folders, synthetic archives and test
processes. They cover discovery, setup and saved choices, private settings,
loadout recovery, desktop links, media, hosting and game launch reservations.
The browser and update tests use in-memory replies. The report tests inspect
the local ZIP and check that private information stays out.
They do not require a graphical desktop or a game installation.

To exercise the native desktop file dialogs, supply a Linux build
of the test executable to `bash tests/linux/portal.sh /path/to/CoD2Unbound.Linux.Tests`.
This requires a C compiler, pkg-config, GIO Unix development headers,
dbus-run-session and timeout. The fixture starts a private bus with its own
portal service. It checks paths, filters, returned file descriptors and
cancellation. A desktop session is still needed to check the system picker.

The optional client and server exercises require a disposable Linux home,
a clean read-only game folder, an isolated loopback network and the test
environment described in [the Linux checks](../docs/linux.md). Run each
in a fresh home. Place the Linux `demofacts` helper beside the test executable
for the recording check. Keep game data and recordings outside the build.

The join check starts a local dedicated server, adds it to Favorites and
opens a desktop link. The launcher must wait for confirmation before starting
the client. The check polls the hosted player list twice and verifies that
both processes stop. Use the same edition for the two executables.

```sh
suite=/absolute/CoD2Unbound.Linux.Tests
python3 -B tests/linux/launcher.py "$suite" client plain /absolute/client --data /absolute/game --output /absolute/first
python3 -B tests/linux/launcher.py "$suite" server codx /absolute/server --data /absolute/game --output /absolute/second
python3 -B tests/linux/launcher.py "$suite" join plain /absolute/client --server /absolute/server --data /absolute/game --output /absolute/third
"$suite" --check-recording /absolute/recording.dm_1 mp_toujane
```

## Toolchain checked on 2026-11-21

- .NET 10 is Microsoft's current LTS. The pinned multi-architecture Docker image used
  SDK 10.0.404 and runtime 10.0.15. [Support policy](https://dotnet.microsoft.com/en-us/platform/support/policy/dotnet-core)
- Windows App SDK 2.7.0 is the current stable release. Microsoft's WinUI 3 C#
  quickstart uses the .NET 10 SDK for the command-line workflow or Visual Studio 2026
  with the WinUI application development workload. The core targets `net10.0` so
  the future Windows project can reference it from a Windows-targeted .NET 10 app.
  [Windows App SDK release channels](https://learn.microsoft.com/windows/apps/windows-app-sdk/release-channels)
  [WinUI quickstart](https://learn.microsoft.com/en-us/windows/apps/winui/winui3/create-your-first-winui3-app)
  [Windows App SDK package 2.7.0](https://www.nuget.org/packages/Microsoft.WindowsAppSDK/2.7.0)

## Windows launcher commands

**Launch** on Home, **Ctrl+Enter**, and **Launch** in the taskbar menu open the
game’s own menu. **Find a Server** opens Servers. Use **Join** for a particular
server, or **Rejoin Last Server** (**Ctrl+Shift+Enter**) to join the most recent
address. In Jump to, Enter joins the selected server result or opens the selected
action.

## Swift reference fixtures

Both suites read `tests/launcher/fixtures/core-parity/`. On macOS with Xcode,
`sh tests/launcher/core_parity.sh --check` recompiles the Swift reference code and
compares its answers with the checked-in JSON. To refresh expectations after a
deliberate Swift change, run `sh tests/launcher/core_parity.sh --write` against
that revision and review the diff before committing. The generator writes
`swift-reference.sha256` with the source revision and the SHA-256 of each JSON
file. The .NET suite checks the full list, file contents and revision before
reading any expectations. Binary inputs and outputs use Base64, and config ranges
use zero-based, half-open byte offsets.

## Windows adapter responsibilities

See [the port map](PORT-MAP.md) for the Swift counterparts and remaining core
work. Windows adapters should supply the following services.

| Core service | Windows adapter |
| --- | --- |
| `ISettingsFolder` | Resolve a private per-user settings root. Restrict reads and writes to that root, refuse reparse-point traversal, and publish settings with atomic replacement. |
| `IConfigDirectoryStorage` | Use a user-private `FOLDERID_LocalAppData` subdirectory. Hold a cross-process `LockFileEx` lease across read, compare, discard and publish. Check every path component and final handle using `CreateFileW` with `FILE_FLAG_OPEN_REPARSE_POINT` and handle metadata. Refuse reparse points, directories in file slots and non-private paths. Stage writes on the same volume, flush them and publish with `ReplaceFileW` or a same-directory move for a new file. Test junction and symlink substitution, competing refreshes, process termination during publish, ACLs and corrupt-cache recovery as a standard user on NTFS. |
| `IConfigTextFetcher` | Use a .NET 10 `HttpClient` with manual redirect validation, response headers first and bounded streaming. Disable cookies and ambient credentials. Preserve response identity and classify cancellation, policy failures and connectivity separately. Test exact-size and oversized declared/chunked bodies, refused redirects, cancellation, timeout, and cache fallback on a Windows PC against a local stand-in. |
| `IConfigImportFiles` | Resolve the selected file or folder, then read regular files relative to that root with bounded streams. Use `CreateFileW` and handle metadata to refuse reparse-point escapes, alternate data streams and Win32 device names, including paths that change during validation. Test file selection, nested files, substituted junctions and symlinks, oversized files, inaccessible files and an NTFS root with spaces and Unicode. |
| `IConfigProfileFiles` | Scope paths to the private engine home. Hold `LockFileEx` on `main/players/.studio.lock`. Apply the same reparse-point and private-ACL rules as the directory cache. Use buffered writes followed by `FlushFileBuffers` and atomic publication. Move a completed staging directory within the same volume with `MoveFileExW`, without replacement. Test interrupted publishes of the journal, history, cfg, metadata and companion across real process restarts. Verify case-insensitive collisions, reserved filenames, read-only installs and concurrent game ownership. |
| `IConfigProfileTrash` | Use Shell `IFileOperation` with `FOFX_RECYCLEONDELETE` and capture the recycled item's identity from `PostDeleteItem`. Test Recycle Bin availability, aborted moves, exclusive restoration and restoring a profile's companion. Retain the profile if recovery cannot be guaranteed. |
| `IConfigImportStore` | Hold the launcher session's draft and engine ownership interlocks and the profile store lease during version comparison and transactional commit. Preserve `active.txt` and return the receipt of an already-published import. Test two launcher processes, a game save racing an import, an unsaved draft, and a failed write followed by retry. |
| `IConfigShareStorage` | Windows uses the private launcher folder and the verified exclusive-file lease for `shared-setups.json`. The launcher stores the receipt across settings reset, profile Recycle Bin, restart and upgrades. Withdrawal tokens stay within the core and this file. |
| `IConfigShareTransport` | Windows uses the portable `HttpConfigShareTransport` with `SocketsHttpHandler`. Public builds use `https://cod2unbound.com`. Fixture builds accept `COD2_SHARE_URL` at `127.0.0.1` and default to a closed loopback port. |
| `IZpamPackageStorage` | Accept one private staging directory per validated release. Create regular files exclusively and publish the complete directory on the same volume. Preserve a previous package if publish fails, and remove only the unpublished stage on cancellation. Test interrupted replacement, access denied and reparse-point substitution on NTFS. |
| `ISecretStore` | Use user-scoped Credential Manager entries for the CD key and remembered server passwords. Route a key to the engine through its Windows key contract and keep credentials out of logs and process arguments. |
| `IGameFiles` | Resolve validated relative paths under the selected engine home and verify readable regular files without traversing junctions or symlinks. Check the sixteen licensed archives from both Steam and retail paths as a standard user. |
| `IGameDiscovery` | Read the installer inventory for client and dedicated executables by edition. Discover licensed retail data and Steam libraries using Windows registry views and Steam's library records, then validate the archive set. |
| `IProcessSupervisor` | Use `CreateProcessW` with a fully qualified executable as `lpApplicationName`, and pass `WindowsCommandLine.Format` as the raw command line. Check the ANSI engine can represent its inputs. Use job objects for owned children, observe externally started games without taking ownership, and drain and redact stdout and stderr. |
| `IEngineProcess` | Expose the owned process ID, completion and exit status. Attempt graceful shutdown and use the job for forced cleanup when required. |
| `IUdpTransport` | Use connected UDP, bound DNS and setup separately, start the response timer at send, and retain valid packets already received on timeout. Stop at the requested packet count and honor cancellation. |
| `IExternalLinks` | Open validated external destinations with the Windows shell. |
| `IFileAssociations` | Deliver ordered launch and forwarded activations for `.cfg`, `.dm_1`, and `cod2x://`. The installer owns registration. Coordinate the protocol handler with the CoD2x engine's existing self-registration in `Win_Cod2xRegisterLinks`. |
| `IGameSessionHost` and `IGameLaunchReservation` | Use the same per-user launch/install interlock for reservation, process creation and recovery. Check installed executable identity and creation time before observing, reconnecting to, returning to, or quitting a client. Pass the ordered identities to `ConfigStudioSession`. Keep intro state and privacy flags on the intended launch only. |
| `IHostingFiles` and `IZpamDownloadSource` | Publish each server's private home; stream bounded, verified downloads and expose byte progress. Bind status and admin to the owned local endpoint. Preserve unrelated server files and use atomic creation for exports. Share the install interlock with game launch and stop. |
| `IMediaFiles` and `ICod2xFiles` | Resolve regular files under the verified game home. Compare or publish a replay alias in one operation. Refuse device paths, reparse points and alternate streams. Keep licensed base data read-only. Require the expected content identity before deleting or replacing a staged asset. |
| `ICrashReportService` and `ICrashReportLease` | Read a verified, bounded log and sidecar. Serialize the ledger and transfer to the configured DSN with the supplied deadline and with redirects, cookie storage and ambient credentials disabled. Supply fixed release/edition and validated OS version and PC model fields. Route process output through `GameSessionLog` before writing it. |
| `ILauncherReleaseSource` and `IWindowsLauncherUpdate` | Select the installer asset from the signed Windows release inventory. Check the hash and publisher during staging, then take the shared launch/install lease and recheck both game and server ownership. Handoff to the native installer and preserve user data. |


The Windows build passes raw command text to `WinMain`. The planner quotes
the executable and preserves the engine's own double quotes in the tail.
It normalizes Windows path separators in engine values so a trailing backslash
cannot escape the closing engine quote. The process adapter publishes the
generated join config with a user-private ACL before spawning. It removes the
file on a failed start and after use, with recovery for interrupted launcher
sessions. Join config contents may include a password. Engine output and crash
capture need redaction. [CreateProcessW](https://learn.microsoft.com/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessw)

The catalogue verifies the original index bytes with its configured public key.
If GitHub is unreachable or returns an HTTP error, the launcher retries both
files of the signed catalogue or popularity publication at cod2unbound.com.
The same trust, response size limits and cache rules apply to both hosts.
A network outage can use a reverified cache. A valid response may repeat a
revision only if its index bytes match. The selected profile becomes an import
bundle with signed bytes and provenance. Its script dependencies remain unresolved.
[Reparse points](https://learn.microsoft.com/windows/win32/fileio/reparse-points-and-file-operations)
[LockFileEx](https://learn.microsoft.com/windows/win32/api/fileapi/nf-fileapi-lockfileex)
[ReplaceFileW](https://learn.microsoft.com/windows/win32/api/winbase/nf-winbase-replacefilew)

Construct a `ConfigImportSession` with the setup's source platform and the
launcher's destination platform. Windows uses `ConfigImportPlatform.Windows` as
its destination. The session re-reviews the composed config and hands one
compare-and-commit request to `ConfigProfileStore`. Coordinate engine ownership
with the store's lock during replay and writes. Run blocking profile operations
off the WinUI thread. A retry after a recovered import returns the existing
receipt from history.
[MoveFileExW](https://learn.microsoft.com/windows/win32/api/winbase/nf-winbase-movefileexw)
[PostDeleteItem](https://learn.microsoft.com/windows/win32/api/shobjidl_core/nf-shobjidl_core-ifileoperationprogresssink-postdeleteitem)

`ConfigShareSession` coordinates the Configs and Player Setups share actions.
It prepares the saved loadout and companion binds for review. The dialog previews
the exact config sent and the omitted lines with their reasons. The service also
receives the typed credit name, the game and app versions, and the omitted-line
count and reason kinds. The Windows launcher saves accepted receipts under
`%LOCALAPPDATA%\CoD2 Unbound\launcher\shared-setups.json` with source-generated
JSON. If a local save fails, the current session still has the receipt for Stop
sharing. A confirmed withdrawal clears the matching receipt. The listed badge
matches the request URL and prepared config SHA-256 against the verified catalogue
already held by the launcher. The portable HTTP adapter uses a whole-request
deadline and refuses redirects. The two opt-in usage events, `setup shared` and
`setup withdrawn`, add no event-specific properties. Share and stop failures use
the two fixed kinds under Problems in the usage preview.
[HttpClient completion and deadlines](https://learn.microsoft.com/dotnet/api/system.net.http.httpcompletionoption?view=net-10.0)
[Redirect behavior](https://learn.microsoft.com/dotnet/api/system.net.http.socketshttphandler.allowautoredirect?view=net-10.0)

Hosting uses `HostedServerJson` to import the existing settings list. The server
process adapter uses `HostingConfig.Render` and the existing dedicated launch
plan. Supply the owned-process check to `HostedAdminQueue` before dispatching
commands over loopback. `ZpamPackage` checks archive size and SHA-256, selects
bounded regular files with `ZipArchive`, and publishes them through private staging.
[ZIP entry metadata](https://learn.microsoft.com/dotnet/api/system.io.compression.ziparchiveentry?view=net-10.0)

The release offer takes an expected archive name from its caller. Windows
packaging defines that name and verifies the installer publisher or server ZIP
signature before deployment. The core checks release metadata and SHA-256.


## First WinUI unit

Keep `CoD2Unbound.sln` portable. Add the approved shell under
`dotnet/CoD2Unbound.WinUI/`, put process, filesystem, credentials, activation,
installer and network adapters in `dotnet/CoD2Unbound.Windows/`, and collect
Windows-only tests in `dotnet/CoD2Unbound.Windows.Tests/`. A separate
`dotnet/CoD2Unbound.Windows.sln` can include those projects and the shared
core. Start with Setup and Game Data, then Home and Play including both
editions and the already-running path. Follow with Servers and Hosting.
Bind Config Studio, Library and Settings as their canvas flows are approved.
Build against the [view model contracts](PORT-MAP.md#view-model-contracts).

Use Windows 10 (build 19041 or later) or Windows 11 on x64, the .NET 10 SDK,
Windows SDK 10.0.26100 or a newer SDK
supported by the pinned framework, and Windows App SDK 2.7.0. Set up Visual
Studio 2026 with WinUI application development or Windows App Development CLI
0.6+ with the C# WinUI template. Use a standard-user account plus explicitly
licensed Steam and retail installations. Bring both editions' client and
dedicated executables, the shared launch/install identity, and test package
signing credentials for activation and update checks. Developer Mode applies
to the local setup described in the quickstart. [Microsoft WinUI
quickstart](https://learn.microsoft.com/en-us/windows/apps/winui/winui3/get-started-winui3-for-desktop)
[Windows App SDK stable channel](https://learn.microsoft.com/en-us/windows/apps/windows-app-sdk/release-channels)
[Windows target framework example](https://learn.microsoft.com/en-us/windows/apps/get-started/start-here?pivots=winui3-packaged-csharp)

The portable core, headless fixtures and portable view models compile and run
under the pinned Linux SDK container. macOS can regenerate the Swift fixtures
headlessly. WinUI XAML compilation, package identity and activation, native
adapter behavior and UI Automation require Windows. A physical Windows PC is
needed to accept the GPU, focus, keyboard, audio and display behavior of the
running game and launcher.

### Windows launcher updates

The launcher checks GitHub first for releases and the news on Home. It uses
cod2unbound.com when GitHub can’t be reached or the release list is unusable.
From either list it takes only releases that carry Setup: one for the browser
version or for the Mac only is neither offered nor listed in What’s New.
A missing news file on GitHub means there is no news. An unreadable news file
keeps the previous copy. If a listed GitHub download is unavailable, the
launcher tries the website once. Setup and `SHA256SUMS` use the same names at
both hosts. Size, checksum and publisher checks apply whichever host served
the file. The Privacy contacts list describes the website as a fallback for
updates, the news on Home and the Player Setups catalogue.

Set `UpdateBuildProfile=Public`, `EnableLocalUpdateFeed=false`,
`EnableLocalReportReceivers=false`, and `UpdatePublisherRules=<ROOT_SHA256>=<PUBLISHER_PROFILE_EKU_OID>` when publishing.
Use the 64 hex digits of the SHA-256 fingerprint of the root certificate
Windows accepts for the Setup signer. Use the certificate profile's unique
extended key usage OID in the private enterprise or UUID namespace. The leaf
must explicitly carry both this usage and the ordinary Code Signing usage.
Windows validates the chain, including the intermediate and timestamp. Public
updates require an available revocation result. Until a publisher is
configured, the launcher can check for releases and open the download page.

Publish release builds from their matching `vN.N.N` tag so the launcher and
Setup display the same three-field version. Checkout builds need Python 3
on PATH and include the distance from the last release tag and a short
commit ID, for example `0.4.3+42.g1234abcd`. When moving the source to an
offline Windows builder, run `python3 tools/build-version.py` in the original
checkout and pass its output to publish as `-p:UnboundBuildVersion=...`.
Source archives without an explicit build version display `N.N.N+unknown`.

Routine leaf
or intermediate rotation under the same root and profile needs no rule change.
For a root or profile change, first release a transition launcher with
`UpdatePublisherRules=<OLD_ROOT_SHA256>=<OLD_PROFILE_EKU_OID>|<NEW_ROOT_SHA256>=<NEW_PROFILE_EKU_OID>`.
Each rule matches a root and profile together. Publish only public releases with
this signing identity. Sign fixtures and prereleases with a separate identity.

Keep the exact `UpdatePublisherRules` value used for the public publish in an
untracked file outside the checkout. After signing and before distributing
Setup, run the publisher check on Windows with .NET SDK 10 on PATH and
point it at the exact signed release asset. Use a public certificate from a
different publisher on the same signing service to check for shared EKUs.

```powershell
powershell.exe -NoProfile -File tools/windows/package/verify-publishers.ps1 `
  --setup '<SIGNED_SETUP_PATH>' --rules-file '<PRIVATE_RULES_FILE>' `
  --other-publisher '<OTHER_PUBLISHER_CERTIFICATE>' --min-arcs '<MINIMUM_OID_ARCS>'
```

The minimum defaults to nine arcs. Set it to the minimum for the approved
profile. Repeat `--setup` with a signed sample for each distinct transitional
profile. Repeat `--other-publisher` to compare more reference leaves. The
check fails if any configured OID is short, missing from all supplied Setup
signer leaves, or present on any supplied reference. Keep the receipt with the
release checks. It records the OID's SHA-256, arc count, and comparison result.
Run the check with a reference when one is available. Without one, the receipt
can establish leaf membership and arc count.

An interrupted launcher update can reopen the same signed Setup in restore-only
mode if the installed launcher can still start. If the launcher cannot start
or cannot verify the staged Setup, download and run Setup again to repair the
installation.

For an offline test build, set `UpdateBuildProfile=Fixture` and
`EnableLocalUpdateFeed=true` when publishing and
set `COD2_UNBOUND_TEST_UPDATE_ORIGIN` in the launcher process environment to a
`127.0.0.1` origin. For a direct Fixture start, provide
`COD2_UNBOUND_TEST_HOME` pointing to an isolated local test directory and
`COD2_UNBOUND_TEST_KEY_SLOT` containing 1–32 lowercase ASCII letters, digits or
hyphens. An installed kit writes these settings for the current Windows user so
shell starts use the same profile and key slot. Process values take precedence.
Serve the feed at `/releases` and the exact Setup filename
and `SHA256SUMS` at `/releases/download/v<version>/`. Use a test signer trusted
by the test machine and configure its root and test profile OID in the test
launcher. The loopback feed uses cache-only revocation retrieval.

#### Install while hosting

Both surfaces use `session.Updates.GetInstallAction(activity, servers)`.
Read `activity` from `session.UpdateInstaller.Observe()` and get `servers` from
`UpdateHostedServer.FromHosting(session.Hosting.Running)`. Pass the running
entries in the saved Hosting display order for the same order in the update
card and the confirmation. Refresh the action when the update, game or
Hosting state changes.

- Settings › Updates binds `SettingsButtonTitle`, `CanInstall`,
  `Servers[].Summary` and `HostingNotice`. Home binds `HomeButtonTitle` and
  `CanInstall` to its update action. Keep the existing shell, offer and
  update-in-progress checks on both surfaces.
- On either install click, get a fresh action. When `NeedsConfirmation` is
  true, show `Confirmation.Title`, `Message`, `ActionTitle` and `CancelTitle`
  as one dialog. Cancel or dismissal drops the action. The positive button
  uses the exact action captured before the dialog. With no confirmation,
  use the fresh action directly if `CanInstall` is true.
- In the shared shell update operation, call
  `session.Updates.InstallAsync(session.UpdateInstaller, action, Observe, session.Hosting.StopAsync, request.Token)`
  on the UI thread. `Observe` returns the current `(activity, servers)` by
  reading the same sources again each time. Render `StoppingServers` as busy
  with `State.Message`, and use the existing request cancellation and
  `Installing` handoff. If the operation returns a hold, refresh the action
  so a new server can be included in a new confirmation. Keep the final
  install lease and Setup handoff on the existing path.

#### After an update, and after a server that didn't stop

The words are the Mac launcher's (`UpdateWords` in both languages, held
together by `tests/launcher/core_parity.sh`).

- Before the Setup handoff, write `UpdateInstalledRecord(From, To,
  StoppedServers)` with `Serialize()` to `UpdateInstalledRecord.FileName`
  beside the launcher's settings, with the ids of the servers the
  confirmed install stopped. At the next start read it with
  `UpdateInstalledRecord.Parse`, delete the file, and keep
  `UpdateInstalledNotice.From(record, version, release)` for the session
  (null after a first install or for another version).
- Home shows the notice in the update pill's place while no other update
  state is shown: `HomeText` (from `WithStopped(names)` with the stopped
  servers that are still stopped), `WhatsNewTitle`, `StartServersTitle`
  when not null, and a close button named `DismissTitle`. Dismiss, What's
  New or Start Server(s) hide it for the session.
- Settings › Updates uses `SettingsTitle` and `SettingsDetail(checkedLine)`
  with What's New and `CheckNowTitle` while
  `UpdateInstalledNotice.ShownIn(state)` is true.
- `session.Updates.StopFailure` is set when servers the player confirmed
  were still running when the install gave up (`State.NotStopped`).
  Settings shows `Title`, `Detail`, `TryAgainTitle` and the `Reason`
  banner; Home shows `HomeText` with `DetailsTitle`, which opens Settings ›
  Updates. A server started after the confirmation keeps the existing
  refusal.

The Windows launcher writes the record in `FlushForUpdateAsync`, just
before Setup takes over, and reads it in `InitializeAsync`
(`Platform/WindowsLauncherSession.UpdateNotice.cs`). An update installed by
a version that wrote no record still shows the notice, from Setup's own
result, without the version before. Fixture builds write a record at start
from `COD2_UNBOUND_TEST_UPDATE_INSTALLED` (the version before, then
optional hosted server ids separated by colons), and
`COD2_UNBOUND_TEST_START_PLACE=updates` opens Settings › Updates.

### Save Problem Report…

One ZIP the player saves and hands over; the launcher sends nothing. The
words are the Mac launcher's (`ProblemReportWords` in both languages, held
together by `tests/launcher/core_parity.sh`), with
`ProblemReportPlatform.Windows` for the places where Windows differs.

- The dialog's states use `InRows`, `OutRows`, `StaysIn`, `Step(0…4)`,
  `Saved(folder, size)` (null for the Desktop), and `NoSpace`, `CannotWrite`
  or `CheckFailed` as the reason. `NoSpace` takes the drive as it reads in
  the sentence: `drive C:`.
- `FileName(Stamp(DateTimeOffset.Now))` is the suggested name.
- `About(…)` is the text of `AboutName`; `ProblemReportContents` counts the
  blanked lines and lists the files that went in, those cut to their end,
  those that couldn't be read and those held back for something key-shaped.
- `ProblemReportBuilder.Save` gathers, blanks, writes and checks the ZIP, in
  the Mac's order (`launcher/ProblemReport.swift`): it reads every password
  and in-game name first, blanks each file in memory, looks for a key once
  more in every file, writes beside the chosen place, reads the file back,
  compares and unpacks it, and only then renames it. `ProblemReportBlanker`
  works line by line. The game's own record of its last minutes
  (`launcher/logs/last-minute-N.log`, `src/PC/qcommon/last_minute.c`) goes in
  as a log, under `logs/last-minute`. Neither the credential store nor a running game's
  launch file is on its list of what to read.
- Windows' save dialog leaves an empty file under the chosen name. A save
  that fails or is cancelled removes it with its own unfinished file.
- `Views/ProblemReportSaveDialog.cs` is the dialog. Fixture builds open it in
  a state that is hard to bring about with `COD2_UNBOUND_TEST_REPORT_VIEW`:
  `saving`, `space` or `check`.

### Windows reporting configuration

Pass the two MSBuild properties alongside `UpdatePublisherRules` when
publishing the launcher. A release publish always passes both:
`tools/windows/vm-build.sh` refuses a publish with publisher rules unless
`COD2_SENTRY_DSN` and `COD2_POSTHOG_KEY` are set.

| Property | Release value |
| --- | --- |
| `UsagePostHogKey` | `phc_<EU_INGESTION_KEY>` |
| `CrashReportDsn` | `https://<PUBLIC_KEY>@<SENTRY_INGEST_HOST>/<PROJECT_NUMBER>` |

Omit a property to omit that consent step and Privacy switch. Only an explicit
yes allows the relevant reports to leave this PC. Steps reached or skipped in this setup wait in
memory until the answer. A yes in Setup includes those steps at the time of
consent. Declining or leaving setup drops them. Nothing leaves during setup. Setup and
Settings › Privacy show a preview for each configured service. The usage
preview and the Settings › Privacy contacts card each have a “Read the full
privacy notice” link.

Usage requests use the PostHog EU ingestion endpoint without redirects, cookies,
or ambient credentials. The launcher records app opens at most once per UTC day,
screen opens, and setup steps reached or skipped. A confirmed game folder gets
the `own files` marker only if the player picked it in setup. The launcher
records game starts with edition, renderer and display mode, and server list
refreshes with the active tab. It records the exit type and runtime in whole
minutes only if the game’s start was recorded under the same install number.
Join attempts record method and edition when the launcher
starts the game. It also records public player setup catalogue IDs for views,
tries and imports, loadouts and config checks, hosting reach and edition,
update stages and versions, setting names and encoded choices, and error kinds.
Each event has a name, a timestamp rounded down to the minute, a random event
ID, the random install number and the launcher label. Batches carry the
project’s ingestion key.

With the app’s version and your Windows version, each event includes your PC’s
model and hardware (processor, memory and graphics card), your display, and your
system language. It includes the processor’s name and logical processor count,
the PC and launcher architectures (`x64` or `arm64`), and installed memory in
whole GB, rounded to the nearest GB. A difference in architecture indicates
emulation. For the one graphics card
Windows prefers for high performance it includes the name, dedicated memory in
whole GB rounded down, and the driver version when available. It includes the
display’s size and refresh rate. Each event asks PostHog not to build a person
profile from it and leaves the network address out of its fields. The project’s
PostHog settings discard the connection address after working out the country
from it, and a second step there blanks every finer location field, so only the
country is kept. Those are service settings, not code: check them in the
project before relying on this text. Switching
usage data off clears the install number and unsent events on this PC.

Usage data excludes your name, the PC’s name or serial numbers, the board’s UUID,
the machine GUID, your CD key, server names and addresses, chat, config contents,
file paths, disks, the number of displays, network adapters, and anything you type.
CoD2 Unbound crash reports send the launcher version, game edition, Windows
version, PC model, report file’s modification time and upload time. They include
a validated Windows text attachment with exception details, stack frame module
offsets and module versions. The report number is derived from the report
filename and contents so retries use the same number. The launcher requests that
Sentry leave the connection address out of the report and tracks reports after
Sentry accepts them. Sending requires crash reporting to be on at launch and
when the game crashes. The launcher keeps local game logs and dump files on
this PC. CoD2x handles its own error, crash and freeze reports separately. Its
switch takes effect on the next CoD2x start, when it can also try sending
pending reports from earlier runs.

Keep `UpdateBuildProfile=Public` and `EnableLocalReportReceivers=false` for
releases. Test builds additionally require `UpdateBuildProfile=Fixture` and
`EnableLocalReportReceivers=true`. Supply dummy property values and point
`COD2_USAGE_URL` and `COD2_CRASH_URL` at individual receivers on
`127.0.0.1`. A test build with missing or invalid receiver settings skips the
affected service. Public compilation and packaging reject fixture support.

## Custom maps, mods and server downloads

| Windows binding | Launcher surface |
| --- | --- |
| `WindowsHosting.RefreshContentAsync(id)` and `HostedContentPresentation(server, content)` | Hosting form. Refresh when opening a form or its Custom files sheet. `Summary` is the row value. `Files` exposes each item's `DisplayName`, `Badge`, `Detail` and `Bytes`. `Footer` describes the server's copy. |
| `WindowsHosting.AddFilesAsync`, `ReplaceFileAsync`, `RemoveFileAsync` and `DiscardDraftFilesAsync` | Maps and mods on this server. Pass `draft: true` for an unsaved form. Apply the returned `HostedFilesEdit.Server` and `Content` to the form. Show `Problem.Title` and `Problem.Message` in the sheet, `Notice` for a file-operation error and `Replacement.Title` and `Message` for the Replace alert. The Recycle Bin receives a discarded draft's server folder. |
| `HostedContentPresentation.Mods`, `ModDetail`, `CanChooseMod`, `SelectMod`, `GameTypes`, `MissingMod` | Mod and Game type menus, including the competitive-rules lock and missing-mod warning. Apply the form returned by `SelectMod` before saving. |
| `HostedContentPresentation.CustomMaps` and `MapTitle` | Add Map and the rotation. `CustomMaps` gives each map ID and its archive or mod folder. |
| `HostedServer.AllowDownload`, `DownloadAddress`, `HostedContentPresentation.ShowsPlayerDownloads`, `ShowsDownloadAddress`, `DownloadsLine`, `DownloadAddress` | Player downloads. The address field is disabled when the switch is off. `DownloadAddress.Problem` is the validation text. `HostingCatalog.CustomGuide` is the How To destination. |
| `WindowsHosting.RunningCustomLine(server)` | Running server. Uses the content and settings from the launch. |
| `WindowsLauncherSession.ReviewServerDownloadsAsync()`, `RemoveServerDownloadAsync` and `RemoveAllServerDownloadsAsync` | Settings › Game Data › Server downloads. The review holds the row `Summary`, `Items`, `Footer`, `CanReview`, `CanRemove`, `RunningMessage` and the Remove All confirmation text. The removal result carries the updated review and an optional `Notice`. |
| `GameServer.CustomContentLine` | Server details. A null value hides the line. |

For a headless Windows loopback check, use a private guest profile and the
existing offline core build. Generate the runtime fixture with
`python3 -B tests/launcher/custom_content_fixture.py --data <licensed-game-folder> <new-fixture-folder>`.
Set the three CoD2x test service addresses to the local stand-ins, then run
`dotnet CoD2Unbound.Core.Tests.dll --hosting-live <server-install> <licensed-game-folder> <fixture-folder> <new-private-output>`.
The server install contains the two dedicated editions under `original` and
`cod2x`. Use a new private output folder under `%LOCALAPPDATA%\CoD2 Unbound`
in the test account, where the dedicated engines allow a writable home. The
check starts the editions in turn, records their admin answers and stops both
within the test session.

## Windows graphics startup recovery

The game replaces `graphics-start-original.txt` or `graphics-start-cod2x.txt`
in its writable game home. A standalone start uses the same home as the rest of
its game data. Each v1 snapshot is ASCII with LF line endings, starts with
`graphics-start=1`, and ends with `end=1`. The process ID and Windows process
creation time match the record to the launcher-owned game. New diagnostic fields
can be added without changing the classifier. Keep records local.

After a game exit, bind the Windows session's `GraphicsRecovery` result.
`Failure` is `None`, `BeforeDevice`, or `AfterDevice`. For an early failure,
`Error` gives the reported cause when known and `Record` can supply a plain-text
adapter description, IDs, an Intel/AMD/NVIDIA vendor enum for fixed driver links,
and a confirmed hybrid integrated adapter flag. The flag is only set when
Windows identifies the selected adapter as hybrid integrated and a separate
physical display adapter is visible. Treat the description as plain text.

Show the alternate-mode action only while `RetryMode` has a value. Call
`RetryGraphicsAsync` to consume it once and launch the same edition. For a Join
or demo action, pass the original link or demo and any server loadout explicitly.
The session applies the successful alternate mode to settings after the trial has
presented a frame and exited normally, run beyond the 15-second startup window,
or presented a map. An explicit renderer change made during the trial takes
precedence. A failed trial produces no further automatic recovery offer.

`WindowsGraphicsMessages.For` turns a result into what Home says: a title, at
most two sentences and one or two buttons. The two-chip case comes first, then
the reported error and the maker; a stop before the device with no reported
error is named by the last stage reached. Driver buttons carry the maker's
download page, Windows Update or Windows' graphics settings as an address the
launcher opens like any link. Adapter names lose "(R)" and "(TM)" in the
message only; `Details` joins the two summary lines and the record exactly as
written. The Windows session keeps the chosen message as `GraphicsNotice`
until Home's close button, Try, or the next game start; "Now using …" is shown
once. These states are Windows only and have no Swift twin. Fixture builds take
`COD2_UNBOUND_TEST_GRAPHICS_VIEW` (a made-up record found at start) and
`COD2_UNBOUND_TEST_GRAPHICS_RETRY` (`kept` or `failed`, what Try's trial
reports instead of starting the game); see `Platform/GraphicsFixture.cs`.
