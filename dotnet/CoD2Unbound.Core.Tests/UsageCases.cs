using System.Collections.Concurrent;
using System.Collections.Immutable;
using System.Text;
using System.Text.Json;
using System.Text.RegularExpressions;
using CoD2Unbound.Windows.Platform;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static readonly UsageFacts WindowsFacts = new("0.5.0", "10.0.26100", "Lenovo ThinkPad T14",
        "AMD Ryzen 7 7800X3D", 2560, 1440, 165, "en")
    {
        Hardware = new(16, "x64", "x64", 32, "NVIDIA GeForce RTX 4070", 12, "32.0.15.6614")
    };
    private static readonly UsageEndpoint LoopbackUsage = UsageEndpoint.Create("phc_fixture", "http://127.0.0.1:9")!;

    private static void UsageCases()
    {
        Check("problem numbers are unique and agree across launchers", () =>
        {
            var problems = Enum.GetValues<UsageProblem>();
            Equal(problems.Length, problems.Select(UsageEvent.ProblemCode).Distinct().Count());
            Equal("E101", UsageEvent.ProblemCode(UsageProblem.GameStart));
            Equal("Last error this session · E206 · a hosted server could not run", UsageEvent.ProblemLine(UsageProblem.Hosting));
            Equal("E404", UsageEvent.ProblemCode(UsageProblem.SaveSetup));
        });
        Usage("no persistent record or delivery before an answer", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.OpenedAsync();
            await usage.RecordAsync(UsageEvent.Page(UsagePage.Home));
            using var sample = JsonDocument.Parse((await usage.PreviewAsync())!);
            Equal(Guid.Empty, sample.RootElement.GetProperty("distinct_id").GetGuid());
            Equal<Guid?>(null, usage.InstallNumber);
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.JournalFile, default));
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.SetupFile, default));
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Data, ownFiles: true));
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Key, skipped: true));
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.SetupFile, default));
            Equal(0, usage.QueuedCount);
            Equal(0, f.Captures.Count);
        });
        Usage("yes in setup includes earlier steps only, after setup finishes", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.OpenedAsync();
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Data, ownFiles: true));
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Key, skipped: true));
            await usage.RecordAsync(UsageEvent.Page(UsagePage.Home));
            f.Clock.Now += TimeSpan.FromMinutes(3);
            Equal(true, await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Setup, f.Persist));
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Ready));
            await Task.Delay(40);
            Equal(0, f.Captures.Count);
            Equal(4, usage.QueuedCount);
            var install = usage.InstallNumber;
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            var received = Events(f.Captures);
            Sequence(new[] { "usage data turned on", "setup step reached", "setup step skipped", "setup step reached" }, received.Select(Name));
            Equal("setup", Props(received[0]).GetProperty("where").GetString());
            Equal("Ready", Props(received[3]).GetProperty("step").GetString());
            Equal("2027-01-15T08:03:00Z", received[3].GetProperty("timestamp").GetString());
            Equal(true, received.All(item => item.GetProperty("distinct_id").GetGuid() == install));
            await usage.HoldAsync(true);
        });
        Usage("yes later in Settings never sends earlier setup or a legacy pre-consent file", async () =>
        {
            var f = new UsageFixture();
            long minute = f.Clock.Now.ToUnixTimeSeconds() / 60;
            string legacy = $$"""
                {"SchemaVersion":1,"Items":[{"Minute":{{minute}},"Name":{{(int)SetupStep.Data}},"Skipped":false,"OwnFiles":true}]}
                """;
            await f.Disk.WriteAsync(UsageData.SetupFile, [.. Encoding.UTF8.GetBytes(legacy)], default);
            var setup = await f.Start();
            await setup.RecordAsync(UsageEvent.Setup(SetupStep.Key, skipped: true));
            var usage = await f.Start(setup: false);
            await usage.OpenedAsync();
            await usage.RecordAsync(UsageEvent.Page(UsagePage.Privacy));
            f.Clock.Now += TimeSpan.FromMinutes(3);
            Equal(true, await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist));
            await usage.RecordAsync(UsageEvent.Page(UsagePage.Display));
            await Until(() => usage.QueuedCount == 0);
            var received = Events(f.Captures);
            Sequence(new[] { "usage data turned on", "screen opened" }, received.Select(Name));
            Equal("settings", Props(received[0]).GetProperty("where").GetString());
            Equal("Settings › Display", Props(received[1]).GetProperty("screen").GetString());
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.SetupFile, default));
            await usage.HoldAsync(true);
        });
        Usage("no stays off across setup and restart", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.OpenedAsync();
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Welcome));
            Equal(true, await usage.SetConsentAsync(UsageConsent.No, UsageSource.Setup, f.Persist));
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Ready));
            await usage.HoldAsync(false);
            Equal(UsageConsent.No, (await f.Start()).Consent);
            Equal<Guid?>(null, usage.InstallNumber);
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.SetupFile, default));
            Equal(0, f.Captures.Count);
        });
        Usage("legacy delivery journals drop setup events whose consent cannot be determined", async () =>
        {
            var f = new UsageFixture();
            var first = await f.Start();
            Equal(true, await first.SetConsentAsync(UsageConsent.Yes, UsageSource.Setup, f.Persist));
            await first.RecordAsync(UsageEvent.Setup(SetupStep.Data, ownFiles: true));
            await first.RecordAsync(UsageEvent.Page(UsagePage.Home));
            var stored = (await f.Disk.ReadAsync(UsageData.JournalFile, default))!.Value;
            string legacy = Encoding.UTF8.GetString(stored.AsSpan())
                .Replace("\"SchemaVersion\":3", "\"SchemaVersion\":1", StringComparison.Ordinal);
            await f.Disk.WriteAsync(UsageData.JournalFile, [.. Encoding.UTF8.GetBytes(legacy)], default);

            var usage = await f.Start();
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            Sequence(new[] { "usage data turned on", "screen opened" }, Events(f.Captures).Select(Name));
            await usage.HoldAsync(true);
        });
        Usage("failed settings write and missing install stay inactive", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Welcome));
            await usage.OpenedAsync();
            bool threw = false;
            try { await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Setup, _ => throw new IOException("fixture")); }
            catch (IOException) { threw = true; }
            Equal(true, threw);
            Equal(true, usage.ShouldAsk);
            Equal<Guid?>(null, usage.InstallNumber);
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.JournalFile, default));
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.SetupFile, default));
            f.Saved = UsageConsent.Yes;
            Equal(UsageConsent.No, (await f.Start()).Consent);
            Equal(0, f.Captures.Count);
        });
        Usage("build without key cannot create a journal or offer consent", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start(available: false);
            await usage.OpenedAsync();
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Welcome));
            Equal(false, usage.Available);
            Equal(false, usage.ShouldAsk);
            Equal(false, await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, _ => throw new IOException()));
            Equal<string?>(null, await usage.PreviewAsync());
            Equal<Guid?>(null, usage.InstallNumber);
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.SetupFile, default));
            Equal(0, f.Captures.Count);
        });
        Usage("consented app opens count once per UTC day across restarts and resets", async () =>
        {
            var f = new UsageFixture();
            var first = await f.Start(setup: false);
            await first.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            await Until(() => first.QueuedCount == 0);
            await first.HoldAsync(true);
            var same = await f.Start(setup: false);
            await same.OpenedAsync();
            await same.OpenedAsync();
            await Until(() => same.QueuedCount == 0);
            Equal(0, same.QueuedCount);
            Equal(true, await same.ResetAsync());
            await same.OpenedAsync();
            Equal(0, same.QueuedCount);
            f.Clock.Now += TimeSpan.FromDays(1);
            await same.OpenedAsync();
            await same.OpenedAsync();
            await Until(() => same.QueuedCount == 0);
            Equal(2, Events(f.Captures).Count(item => Name(item) == "app opened"));
            await same.HoldAsync(true);
        });
        Usage("failed send retries the same bytes when new events arrive", async () =>
        {
            var f = new UsageFixture();
            var firstRequest = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            var release = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
            int count = 0;
            f.Send = async token =>
            {
                if (Interlocked.Increment(ref count) != 1)
                    return true;
                firstRequest.SetResult();
                await release.Task.WaitAsync(token);
                return false;
            };
            var usage = await f.Start(setup: false);
            await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            await firstRequest.Task.WaitAsync(TimeSpan.FromSeconds(5));
            await usage.RecordAsync(UsageEvent.Page(UsagePage.Home));
            release.SetResult();
            await Until(() => usage.QueuedCount == 0);
            var attempts = f.Captures.ToArray();
            Equal(3, attempts.Length);
            Sequence(attempts[0], attempts[1]);
            await usage.HoldAsync(true);
        });
        Usage("reset and off cancel an active send and re-enable generates a new number", async () =>
        {
            var f = new UsageFixture();
            int cancelled = 0;
            f.Send = async token =>
            {
                try { await Task.Delay(Timeout.InfiniteTimeSpan, token); return false; }
                catch (OperationCanceledException) { Interlocked.Increment(ref cancelled); throw; }
            };
            var usage = await f.Start(setup: false);
            await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            await Until(() => f.Captures.Count == 1);
            var old = usage.InstallNumber;
            Equal(true, await usage.ResetAsync());
            var fresh = usage.InstallNumber;
            Equal(false, old == fresh);
            Equal(0, usage.QueuedCount);
            Equal(fresh, (await f.Start()).InstallNumber);
            await Until(() => Volatile.Read(ref cancelled) == 1);
            await usage.RecordAsync(new(UsageKind.LoadoutMade));
            await Until(() => f.Captures.Count == 2);
            Equal(true, await usage.SetConsentAsync(UsageConsent.No, UsageSource.Settings, f.Persist));
            Equal<Guid?>(null, usage.InstallNumber);
            Equal(0, usage.QueuedCount);
            Equal<ImmutableArray<byte>?>(null, await f.Disk.ReadAsync(UsageData.JournalFile, default));
            await Until(() => Volatile.Read(ref cancelled) == 2);
            f.Send = _ => ValueTask.FromResult(true);
            var off = await f.Start(setup: false);
            Equal(UsageConsent.No, off.Consent);
            await off.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            Equal(false, off.InstallNumber == old || off.InstallNumber == fresh);
            await Until(() => off.QueuedCount == 0);
            await off.HoldAsync(true);
        });
        foreach (var source in Enum.GetValues<UsageSource>())
            Usage($"yes in {source} during a game sends neither start nor end", async () =>
            {
                var f = new UsageFixture();
                var usage = await f.Start(setup: source == UsageSource.Setup);
                var started = StartGame(usage);
                await started;
                Equal(true, await usage.SetConsentAsync(UsageConsent.Yes, source, f.Persist));
                f.Clock.Now += TimeSpan.FromMinutes(12);
                await usage.RecordGameEndAsync(started, false, 12);
                await usage.HoldAsync(false);
                await Until(() => usage.QueuedCount == 0);
                CheckSent(f, "usage data turned on");
                await usage.HoldAsync(true);
            });
        Usage("yes before a game sends the start and the end under one install number", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start(setup: false);
            Equal(true, await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist));
            var install = usage.InstallNumber;
            var started = StartGame(usage);
            await started;
            await Until(() => usage.QueuedCount == 0);
            f.Clock.Now += TimeSpan.FromMinutes(12);
            await usage.RecordGameEndAsync(started, true, 12);
            await Until(() => usage.QueuedCount == 0);
            var received = Events(f.Captures);
            Sequence(new[] { "usage data turned on", "game started", "game ended" }, received.Select(Name));
            Equal(true, received.All(item => item.GetProperty("distinct_id").GetGuid() == install));
            Equal(12, Props(received[2]).GetProperty("minutes").GetInt32());
            Equal("crashed", Props(received[2]).GetProperty("how").GetString());
            await usage.HoldAsync(true);
        });
        foreach (bool reset in new[] { false, true })
            Usage(reset ? "resetting the install number during a game suppresses its end"
                : "turning off and on during a game suppresses its end", async () =>
            {
                var f = new UsageFixture();
                var usage = await f.Start(setup: false);
                Equal(true, await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist));
                var install = usage.InstallNumber;
                var started = StartGame(usage);
                await started;
                await Until(() => usage.QueuedCount == 0);
                if (reset)
                    Equal(true, await usage.ResetAsync());
                else
                {
                    Equal(true, await usage.SetConsentAsync(UsageConsent.No, UsageSource.Settings, f.Persist));
                    Equal(true, await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist));
                }
                Equal(false, install == usage.InstallNumber);
                f.Clock.Now += TimeSpan.FromMinutes(12);
                await usage.RecordGameEndAsync(started, false, 12);
                await Until(() => usage.QueuedCount == 0);
                string[] expected = reset ? ["usage data turned on", "game started"]
                    : ["usage data turned on", "game started", "usage data turned on"];
                CheckSent(f, expected);
                await usage.HoldAsync(true);
            });
        Usage("legacy delivery journals drop game ends whose consent cannot be determined", async () =>
        {
            var f = new UsageFixture();
            var old = await f.Start(setup: false);
            Equal(true, await old.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist));
            var started = StartGame(old);
            await started;
            await Until(() => old.QueuedCount == 0);
            await old.HoldAsync(true);
            await old.RecordGameEndAsync(started, false, 12);
            await old.RecordAsync(UsageEvent.Page(UsagePage.Home));
            var stored = (await f.Disk.ReadAsync(UsageData.JournalFile, default))!.Value;
            string legacy = Encoding.UTF8.GetString(stored.AsSpan())
                .Replace("\"SchemaVersion\":3", "\"SchemaVersion\":2", StringComparison.Ordinal);
            await f.Disk.WriteAsync(UsageData.JournalFile, [.. Encoding.UTF8.GetBytes(legacy)], default);

            var usage = await f.Start(setup: false);
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            CheckSent(f, "usage data turned on", "game started", "screen opened");
            await usage.HoldAsync(true);
        });
        Usage("send caps, expiry, FIFO batching", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Setup, f.Persist);
            f.Clock.Now += TimeSpan.FromDays(8);
            int gameCount = UsageData.QueueLimit / 2 + 4;
            for (int i = 0; i < gameCount; i++)
                await usage.RecordGameEndAsync(StartGame(usage), false, i);
            Equal(UsageData.QueueLimit, usage.QueuedCount);
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            var received = Events(f.Captures);
            Equal(UsageData.QueueLimit, received.Length);
            Sequence(Enumerable.Range(4, gameCount - 4).SelectMany(_ => new[] { "game started", "game ended" }),
                received.Select(Name));
            Sequence(Enumerable.Range(4, gameCount - 4), received.Where(item => Name(item) == "game ended")
                .Select(item => Props(item).GetProperty("minutes").GetInt32()));
            Equal(10, f.Captures.Count);
            await usage.HoldAsync(true);
        });
        Usage("only the explicit folder pick produces an own-files marker", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Data));
            await usage.RecordAsync(new(UsageKind.SetupReached, (int)SetupStep.Data, Other: 1));
            await usage.RecordAsync(UsageEvent.Setup(SetupStep.Data, ownFiles: true));
            usage = await f.Start();
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            var dataSteps = Events(f.Captures).Where(item => Name(item) == "setup step reached").Select(Props).ToArray();
            Equal(3, dataSteps.Length);
            Equal(false, dataSteps[0].TryGetProperty("source", out _));
            Equal(false, dataSteps[1].TryGetProperty("source", out _));
            Equal("own files", dataSteps[2].GetProperty("source").GetString());
            await usage.HoldAsync(true);
        });
        Usage("Windows usage wire schema matches the disclosure table", async () =>
        {
            var events = new Dictionary<string, (string Row, string[] Properties)>(StringComparer.Ordinal)
            {
                ["app opened"] = ("Screens", []),
                ["screen opened"] = ("Screens", ["screen"]),
                ["setup step reached"] = ("Setup", ["step", "source"]),
                ["setup step skipped"] = ("Setup", ["step"]),
                ["game started"] = ("Games", ["game", "renderer", "display_mode"]),
                ["game ended"] = ("Games", ["how", "minutes"]),
                ["server list refreshed"] = ("Servers", ["list"]),
                ["server joined"] = ("Servers", ["how", "game"]),
                ["player setup viewed"] = ("Player setups", ["setup_id"]),
                ["player setup tried"] = ("Player setups", ["setup_id"]),
                ["player setup imported"] = ("Player setups", ["setup_id"]),
                ["loadout made"] = ("Player setups", []),
                ["check run"] = ("Player setups", []),
                ["setup shared"] = ("Player setups", []),
                ["setup withdrawn"] = ("Player setups", []),
                ["hosting started"] = ("Hosting", ["reach", "game"]),
                ["update offered"] = ("Updates", ["from", "to"]),
                ["update downloading"] = ("Updates", ["from", "to"]),
                ["update verifying"] = ("Updates", ["from", "to"]),
                ["update ready"] = ("Updates", ["from", "to"]),
                ["update installing"] = ("Updates", ["from", "to"]),
                ["update installed"] = ("Updates", ["from", "to"]),
                ["setting changed"] = ("Settings", ["setting", "value"]),
                ["error shown"] = ("Problems", ["kind"]),
                ["usage data turned on"] = ("With every event", ["where"])
            };
            (string Row, string[] Properties)[] shared =
            [
                ("This PC, your country", ["app", "windows", "pc_model", "processor", "processor_cores",
                    "pc_arch", "app_arch", "memory_gb", "graphics", "graphics_memory_gb", "graphics_driver",
                    "display_width", "display_height", "display_hz", "language"]),
                // Fixed PostHog metadata identifies the sender and requests no person profile.
                ("With every event", ["$lib", "$process_person_profile"])
            ];
            string[] envelope = ["event", "properties", "distinct_id", "timestamp", "uuid"]; // With every event
            string[] previewRows = ["Screens", "Setup", "Games", "Servers", "Player setups", "Hosting",
                "Updates", "Settings", "Problems", "This PC, your country", "With every event", "Never"];
            CheckFields("mapped disclosure rows", previewRows,
                events.Values.Select(entry => entry.Row).Concat(shared.Select(entry => entry.Row)).Append("Never"));

            // The WinUI assembly is Windows-only. Read the literal row list used to build the preview.
            using var source = typeof(Program).Assembly.GetManifestResourceStream("WindowsPrivacyPresentation.cs")
                ?? throw new InvalidDataException("Windows privacy presentation source is missing.");
            using var reader = new StreamReader(source);
            var rowList = Regex.Match(reader.ReadToEnd(), @"(?s)\bUsagePreviewRows\s*=\s*\[(?<rows>.*?)\];");
            var displayedRows = Regex.Matches(rowList.Groups["rows"].Value, """(?m)^\s*\("([^"]+)",""")
                .Select(row => row.Groups[1].Value).ToArray();
            if (!previewRows.SequenceEqual(displayedRows, StringComparer.Ordinal))
                throw new InvalidDataException($"Windows usage preview rows differ. Expected [{string.Join(", ", previewRows)}]. " +
                    $"Found [{string.Join(", ", displayedRows)}].");
            Equal(Enum.GetValues<UsageKind>().Length, events.Count);

            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            await usage.OpenedAsync();
            await usage.RecordGameEndAsync(StartGame(usage), false, 12);
            var signed = SignedUsageCatalogue();
            string setupId = signed.Index.Entries.Single().Id;
            foreach (var kind in Enum.GetValues<UsageKind>().Except([UsageKind.AppOpened, UsageKind.TurnedOn,
                UsageKind.GameStarted, UsageKind.GameEnded]))
            {
                var item = kind switch
                {
                    UsageKind.SetupReached => UsageEvent.Setup(SetupStep.Data, ownFiles: true),
                    UsageKind.ServerJoined => UsageEvent.Join(UsageJoin.List, GameEdition.Cod2x),
                    UsageKind.SetupViewed or UsageKind.SetupTried or UsageKind.SetupImported => UsageEvent.Catalogue(kind, signed, setupId),
                    UsageKind.UpdateOffered or UsageKind.UpdateInstalled or UsageKind.UpdateDownloading or UsageKind.UpdateVerifying or
                        UsageKind.UpdateReady or UsageKind.UpdateInstalling => UsageEvent.Update(kind, "0.4.2", "0.5.0"),
                    _ => new UsageEvent(kind)
                };
                await usage.RecordAsync(item);
            }
            await usage.RecordAsync(UsageEvent.Problem(UsageProblem.Share));
            await usage.RecordAsync(UsageEvent.Problem(UsageProblem.Withdraw));
            // Settings without a fixed choice must also pass the disclosure check.
            foreach (var setting in Enum.GetValues<UsageSetting>())
                await usage.RecordAsync(new(UsageKind.SettingChanged, (int)setting, setting == UsageSetting.TextureFiltering ? 2 : 1));
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            foreach (var request in f.Captures)
            {
                using var batch = JsonDocument.Parse(request);
                CheckFields("PostHog request wrapper", ["api_key", "batch"],
                    batch.RootElement.EnumerateObject().Select(field => field.Name));
            }
            var received = Events(f.Captures);
            var problems = received.Where(item => Name(item) == "error shown")
                .Select(item => Props(item).GetProperty("kind").GetString()).ToArray();
            Equal(true, problems.Contains("a setup could not be shared"));
            Equal(true, problems.Contains("sharing could not be stopped"));
            CheckFields("event names", events.Keys, received.Select(item => Name(item)!).Distinct());
            foreach (var group in received.GroupBy(item => Name(item)!))
            {
                var row = events[group.Key];
                foreach (var item in group)
                    CheckFields("With every event fields", envelope, item.EnumerateObject().Select(field => field.Name));
                var actual = group.SelectMany(item => Props(item).EnumerateObject().Select(field => field.Name)).Distinct();
                CheckFields($"{row.Row} fields for {group.Key}", shared.SelectMany(fields => fields.Properties).Concat(row.Properties), actual);
            }
            await usage.HoldAsync(true);

            static void CheckFields(string scope, IEnumerable<string> expected, IEnumerable<string> actual)
            {
                var names = actual.ToHashSet(StringComparer.Ordinal);
                var extra = names.Except(expected).ToArray();
                var missing = expected.Except(names).ToArray();
                if (extra.Length != 0 || missing.Length != 0)
                    throw new InvalidDataException($"Usage disclosure differs for {scope}. Unlisted: [{string.Join(", ", extra)}]. Unseen: [{string.Join(", ", missing)}].");
            }
        });
        Usage("app versions in the preview contain only the release", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            foreach (var (build, release) in new[]
            {
                ("0.4.4+972.g8fa8bae9", "0.4.4"),
                ("0.4.4", "0.4.4"),
                ("0.4.4+unknown", "0.4.4"),
                ("0.4.4+972.g8fa8bae9/private", "unknown"),
                ("0.4.4+unknown+private", "unknown"),
                ("0.4.4+0.g8fa8bae9", "unknown"),
                ("0.4.4+972.g8fa8bae9\n", "unknown")
            })
            {
                f.Facts = WindowsFacts with { App = build };
                using var sample = JsonDocument.Parse((await usage.PreviewAsync())!);
                Equal(release, Props(sample.RootElement).GetProperty("app").GetString());
            }
        });
        Usage("hostile inputs, shared facts and exact preview", async () =>
        {
            string[] hostile = ["PRIVATE-HANDLE", "000000000000000086D3", "203.0.113.97:28960",
                "C:\\Users\\PRIVATE-HANDLE\\game", "seta name \"SECRET\"", "private-slug", "S-1-5-21-8871",
                "AA-BB-CC-DD-EE-FF", "95fcdc44-36ef-49f8-9726-bce60a27bc47", "PHYSIC-SERIAL123"];
            var f = new UsageFixture();
            var usage = await f.Start();
            await usage.SetConsentAsync(UsageConsent.Yes, UsageSource.Settings, f.Persist);
            await usage.OpenedAsync();
            var signed = SignedUsageCatalogue();
            foreach (string value in hostile)
            {
                Equal<UsageEvent?>(null, UsageEvent.Catalogue(UsageKind.SetupViewed, signed, value));
                f.Facts = new(value, value, value, value, int.MaxValue, -1, int.MaxValue, value)
                {
                    Hardware = new(-1, value, value, int.MaxValue, value, -1, value)
                };
                foreach (var kind in Enum.GetValues<UsageKind>())
                    await usage.RecordAsync(new(kind, int.MaxValue, int.MinValue, -1, value, value));
                var settings = new GameSettings { Advanced = value, Resolution = value, Fullscreen = value, DismissedWarnings = [value] };
                foreach (var item in UsageEvent.Changed(new GameSettings { DismissedWarnings = ["a warning"] }, settings))
                    await usage.RecordAsync(item);
            }
            f.Facts = WindowsFacts;
            f.ForcedId = Guid.Parse("e2f92677-15c0-4f83-b336-1f0998f4b27b");
            string preview = (await usage.PreviewAsync())!;
            f.ForcedId = Guid.Parse("e2f92677-15c0-4f83-b336-1f0998f4b27b");
            await usage.RecordAsync(UsageEvent.Join(UsageJoin.List, GameEdition.Cod2x));
            await usage.HoldAsync(false);
            await Until(() => usage.QueuedCount == 0);
            var received = Events(f.Captures);
            string wire = string.Join("\n", f.Captures.Select(bytes => Encoding.UTF8.GetString(bytes)));
            Equal(false, hostile.Any(value => wire.Contains(value, StringComparison.Ordinal)));
            Equal(false, wire.Contains("$geoip_disable", StringComparison.Ordinal));
            Equal(false, wire.Contains("\"$ip\"", StringComparison.Ordinal));
            using var sample = JsonDocument.Parse(preview);
            var joined = received.Single(item => Name(item) == "server joined");
            Equal(true, JsonElement.DeepEquals(sample.RootElement, joined));
            var previewFacts = Props(sample.RootElement);
            Equal(16, previewFacts.GetProperty("processor_cores").GetInt32());
            Equal("x64", previewFacts.GetProperty("pc_arch").GetString());
            Equal("x64", previewFacts.GetProperty("app_arch").GetString());
            Equal(32, previewFacts.GetProperty("memory_gb").GetInt32());
            Equal("NVIDIA GeForce RTX 4070", previewFacts.GetProperty("graphics").GetString());
            Equal(12, previewFacts.GetProperty("graphics_memory_gb").GetInt32());
            Equal("32.0.15.6614", previewFacts.GetProperty("graphics_driver").GetString());
            Equal(true, preview.StartsWith("{\n  \"distinct_id\": ", StringComparison.Ordinal));
            Equal(true, preview.Contains("\n    \"$lib\": \"cod2unbound-launcher\",\n", StringComparison.Ordinal));
            Equal(true, sample.RootElement.EnumerateObject().Select(field => field.Name)
                .SequenceEqual(new[] { "distinct_id", "event", "properties", "timestamp", "uuid" }));
            Equal(true, Props(sample.RootElement).EnumerateObject().Select(field => field.Name)
                .SequenceEqual(Props(joined).EnumerateObject().Select(field => field.Name).Order(StringComparer.Ordinal)));
            foreach (var item in received)
            {
                var facts = Props(item);
                Equal(false, facts.GetProperty("$process_person_profile").GetBoolean());
                Equal("cod2unbound-launcher", facts.GetProperty("$lib").GetString());
                Equal(true, new[] { "app", "windows", "pc_model", "processor", "processor_cores", "pc_arch", "app_arch",
                    "memory_gb", "graphics", "graphics_memory_gb", "graphics_driver", "display_width", "display_height", "display_hz", "language" }
                    .All(name => facts.TryGetProperty(name, out _)));
                Equal(true, item.GetProperty("timestamp").GetString()!.EndsWith(":00Z", StringComparison.Ordinal));
            }
            await usage.HoldAsync(true);
        });
        Check("usage endpoint, firmware placeholders and restricted facts", () =>
        {
            foreach (var model in new[] { "", "System Product Name", "To Be Filled By O.E.M.", "Default string", "System Version", "Not Specified" })
                Equal("no model given", UsageFacts.Model("ASUS", model));
            Equal("Lenovo ThinkPad T14", UsageFacts.Model("Lenovo", "ThinkPad T14"));
            Equal("no model given", UsageFacts.Model("Dell", "PrivateHandle 666", "PrivateHandle"));
            Equal("no model given", UsageFacts.Model("Dell", "AABBCCDDEEFF"));
            Equal("AMD Ryzen 7 7800X3D", UsageFacts.SafeProcessor("  AMD Ryzen 7 7800X3D  "));
            Equal("unknown", UsageFacts.SafeProcessor("Intel(R) Core PrivateHandle 5", "PrivateHandle"));
            Equal("unknown", UsageFacts.SafeWindows("10.0.26100 Pro"));
            Equal(new Uri("http://127.0.0.1:9/batch/"), LoopbackUsage.Address);
            foreach (var address in new[] { "https://example.invalid", "http://127.0.0.1:9/?key=1", "http://u@127.0.0.1:9", "http://localhost:9" })
                Equal<UsageEndpoint?>(null, UsageEndpoint.Create("phc_fixture", address));
        });
        Check("usage accepts Windows hardware names and rejects private identifiers", () =>
        {
            foreach (string name in new[]
            {
                "Intel(R) Core(TM) i7-9750H CPU @ 2.60GHz",
                "AMD Ryzen 7 7800X3D 8-Core Processor",
                "Snapdragon(R) X Elite - X1E80100 - Qualcomm(R) Oryon(TM) CPU",
                "13th Gen Intel(R) Core(TM) i5-13400F"
            })
                Equal(name, UsageFacts.SafeProcessor("  " + name + "  "));
            foreach ((string maker, string model) in new[]
            {
                ("LENOVO", "21HM"), ("Dell Inc.", "XPS 15 9530"), ("ASUS", "ROG Strix G16"),
                ("Micro-Star International Co., Ltd.", "MS-7D25")
            })
            {
                Equal(maker + " " + model, UsageFacts.Model(maker, model));
                Equal(maker + " " + model, UsageFacts.SafeModel(maker + " " + model));
            }
            Equal("no model given", UsageFacts.Model(null, null));
            Equal("no model given", UsageFacts.Model("QEMU", "QEMU Virtual Machine"));
            Equal("unknown", UsageFacts.SafeProcessor("virt-10.0"));
            Equal("no model given", UsageFacts.Model("Dell", @"C:\Users\player\XPS15"));
            Equal("no model given", UsageFacts.Model("Dell", "PF3CK8HL"));
            Equal("no model given", UsageFacts.Model("Dell", "XPS 15 PF3CK8HL", "PF3CK8HL"));
            Equal("no model given", UsageFacts.SafeModel("Dell PC 1234567891011"));
            Equal("unknown", UsageFacts.SafeProcessor(@"Intel Core i7 C:\Users\player"));
            Equal("unknown", UsageFacts.SafeProcessor("AMD Ryzen 7 player", "player"));
            Equal("unknown", UsageFacts.SafeProcessor("AMD Ryzen 7 PF3CK8HL", "PF3CK8HL"));
        });
        Check("usage graphics only accepts recognized adapter names", () =>
        {
            foreach (string name in new[]
            {
                "NVIDIA GeForce RTX 4070 SUPER", "AMD Radeon RX 7800 XT", "Intel(R) Arc(TM) A750 Graphics",
                "Intel(R) UHD Graphics 770", "Intel(R) Iris(R) Xe Graphics", "Qualcomm(R) Adreno(TM) X1-85 GPU",
                "Microsoft Basic Render Driver", "Parallels Display Adapter (WDDM)"
            })
                Equal(name, UsageFacts.SafeGraphics(" " + name + " "));
            foreach (string value in new[]
            {
                @"NVIDIA GeForce RTX 4070 C:\Users\private", "AMD Radeon RX 7800 PRIVATE-HANDLE",
                "Intel(R) Arc(TM) AABBCCDDEEFF Graphics", "Intel(R) UHD Graphics 000000000000000086D3",
                "Qualcomm(R) Adreno(TM) X1-85\0 GPU", "Microsoft Basic Render Driver\n",
                "NVIDIA GeForce RTX 4070 " + new string('A', 65)
            })
                Equal("unknown", UsageFacts.SafeGraphics(value));
            Equal("unknown", UsageFacts.SafeGraphics("NVIDIA GeForce RTX 4070 SUPER", "super"));
            Equal("unknown", UsageFacts.SafeGraphics("Intel(R) UHD Graphics 770", "770"));
        });
        Usage("validated hardware values use only supported wire shapes", async () =>
        {
            var f = new UsageFixture();
            var usage = await f.Start();
            foreach (string value in new[]
            {
                @"C:\Users\private", "private", "1234567891011", "000000000000000086D3", "x64\n",
                "32.0.15.6614\t", new string('8', 65), "32.0.15.65536", "32..15.6614"
            })
            {
                f.Facts = WindowsFacts with { Hardware = new(0, value, value, -1, null, -1, value) };
                using var sample = JsonDocument.Parse((await usage.PreviewAsync())!);
                var invalid = Props(sample.RootElement);
                Equal(JsonValueKind.Null, invalid.GetProperty("pc_arch").ValueKind);
                Equal(JsonValueKind.Null, invalid.GetProperty("app_arch").ValueKind);
                Equal(JsonValueKind.Null, invalid.GetProperty("graphics_driver").ValueKind);
                Equal(1, invalid.GetProperty("processor_cores").GetInt32());
                Equal(1, invalid.GetProperty("memory_gb").GetInt32());
                Equal(0L, invalid.GetProperty("graphics_memory_gb").GetInt64());
            }
            f.Facts = WindowsFacts with { Hardware = new(int.MaxValue, "arm64", "x64", int.MaxValue, null,
                long.MaxValue, "65535.65535.65535.65535") };
            using var capped = JsonDocument.Parse((await usage.PreviewAsync())!);
            var props = Props(capped.RootElement);
            Equal("arm64", props.GetProperty("pc_arch").GetString());
            Equal("x64", props.GetProperty("app_arch").GetString());
            Equal(1024, props.GetProperty("processor_cores").GetInt32());
            Equal(4096, props.GetProperty("memory_gb").GetInt32());
            Equal(1L << 34, props.GetProperty("graphics_memory_gb").GetInt64());
            Equal("65535.65535.65535.65535", props.GetProperty("graphics_driver").GetString());
            Equal(7, UsageHardware.InstalledMemoryGb(7 * 1024 * 1024 + 512 * 1024 - 1));
            Equal(8, UsageHardware.InstalledMemoryGb(7 * 1024 * 1024 + 512 * 1024));
            Equal(1, UsageHardware.InstalledMemoryGb(0));
            Equal(4096, UsageHardware.InstalledMemoryGb(ulong.MaxValue));
        });
        Check("Dedicated graphics memory rounds to the nearest whole GiB", () =>
        {
            const ulong gib = 1UL << 30;
            Equal(0L, UsageHardware.DedicatedGraphicsMemoryGb(0));
            Equal(0L, UsageHardware.DedicatedGraphicsMemoryGb(gib / 2 - 1));
            Equal(1L, UsageHardware.DedicatedGraphicsMemoryGb(gib / 2));
            Equal(1L, UsageHardware.DedicatedGraphicsMemoryGb(gib - 1));
            Equal(1L, UsageHardware.DedicatedGraphicsMemoryGb(gib + 1));
            Equal(2L, UsageHardware.DedicatedGraphicsMemoryGb(2 * gib - 1));
            Equal(2L, UsageHardware.DedicatedGraphicsMemoryGb(2 * gib + 1));
            Equal(1L << 34, UsageHardware.DedicatedGraphicsMemoryGb(ulong.MaxValue));
        });
        Check("Display shows each edition’s Windows preference only with two hardware chips", () =>
        {
            string? Choices(params string[] names) => WindowsGraphicsFacts.ChipChoices(names, "Lake", "Ridge",
                [("Original 1.3", "Other=1;GpuPreference=1;"), ("CoD2x", "GpuPreference=2;")]);
            Equal<string?>(null, Choices("Lake", "lake", "Microsoft Basic Render Driver", "Microsoft Basic Display Adapter"));
            Equal("Original 1.3 · Power saving · Lake\nCoD2x · High performance · Ridge", Choices("Lake", "Ridge"));
            Equal("CoD2x · Let Windows decide", WindowsGraphicsFacts.ChipChoices(["Lake", "Ridge"], null, null, [("CoD2x", null)]));
            Equal("CoD2x · Check in Windows", WindowsGraphicsFacts.ChipChoices(["Lake", "Ridge"], null, null, [("CoD2x", "GpuPreference=9;")]));
        });
        Check("Windows usage hardware takes the first DXGI hardware adapter in performance order", () =>
        {
            var software = new WindowsGraphicsFacts.Adapter("Microsoft Basic Display Adapter", 0, null, false);
            var discrete = new WindowsGraphicsFacts.Adapter("Discrete", 2UL << 30, "1.2.3.4", false);
            var integrated = new WindowsGraphicsFacts.Adapter("Integrated", 128UL << 20, "5.6.7.8", false);
            const int notFound = unchecked((int)0x887a0002);
            Equal(discrete, WindowsGraphicsFacts.SelectAdapter(index => index switch
            {
                0 => (0, software), 1 => (0, discrete), 2 => (0, integrated), _ => (notFound, null)
            })!.Value);
            Equal(integrated, WindowsGraphicsFacts.SelectAdapter(index => index switch
            {
                0 => (0, integrated), 1 => (0, discrete), _ => (notFound, null)
            })!.Value);
            Equal(software, WindowsGraphicsFacts.SelectAdapter(index =>
                index == 0 ? (0, software) : (notFound, null))!.Value);
        });
        Usage("queued legacy events preserve display facts and add the current hardware", async () =>
        {
            var f = new UsageFixture { Facts = WindowsFacts with { Hardware = null, DisplayWidth = 1024 } };
            var old = await f.Start();
            await old.OpenedAsync();
            await old.SetConsentAsync(UsageConsent.Yes, UsageSource.Setup, f.Persist);
            await old.RecordAsync(UsageEvent.Join(UsageJoin.List, GameEdition.Cod2x));
            var stored = (await f.Disk.ReadAsync(UsageData.JournalFile, default))!.Value;
            string legacy = Encoding.UTF8.GetString(stored.AsSpan()).Replace(",\"Hardware\":null", "", StringComparison.Ordinal);
            await f.Disk.WriteAsync(UsageData.JournalFile, [.. Encoding.UTF8.GetBytes(legacy)], default);

            f.Facts = WindowsFacts;
            var restarted = await f.Start();
            await restarted.OpenedAsync();
            await restarted.HoldAsync(false);
            await Until(() => restarted.QueuedCount == 0);
            var sent = Props(Events(f.Captures).Single(item => Name(item) == "server joined"));
            Equal(1024, sent.GetProperty("display_width").GetInt32());
            Equal(16, sent.GetProperty("processor_cores").GetInt32());
            Equal("32.0.15.6614", sent.GetProperty("graphics_driver").GetString());
        });
        Check("legacy usage preference and both explicit answers survive reset", () =>
        {
            Equal(UsageConsent.NotAsked, GameSettingsJson.Decode("{}"u8.ToArray()).UsageConsent);
            Equal(UsageConsent.Yes, GameSettingsJson.Decode("{\"sendUsageData\":true}"u8.ToArray()).UsageConsent);
            foreach (var consent in Enum.GetValues<UsageConsent>())
                Equal(consent, GameSettingsJson.Decode(GameSettingsJson.Encode(new GameSettings().WithUsageConsent(consent)))
                    .Reset(new()).UsageConsent);
        });
        Check("Windows crash attachment refuses legacy and hostile reports", () =>
        {
            ImmutableArray<byte> Bytes(string input) => [.. Encoding.UTF8.GetBytes(input)];
            Equal(WindowsCrashReport.Example, WindowsCrashReport.Parse(Bytes(WindowsCrashReport.Example), []));
            foreach (var line in new[] { "Command line: +seta name private", "000000000000000086D3",
                "Frame: C:\\Users\\private\\engine.exe+0xAA", "Module: 203.0.113.12 unknown",
                "Frame: private.dll+0xAA", "MAC address: AA-BB-CC-DD-EE-FF", "chat: private", "argv=private" })
                Equal<string?>(null, WindowsCrashReport.Parse(Bytes(WindowsCrashReport.Example.Replace("End", line + "\nEnd", StringComparison.Ordinal)), ["private"]));
            Equal<string?>(null, WindowsCrashReport.Parse(Bytes("Crash: test\n"), []));
            Equal<string?>(null, WindowsCrashReport.Parse([0xc3, 0xff], []));
            const string development = "0.5.0+17.g1234abcd";
            string stamped = WindowsCrashReport.Example.Replace("Fault:", $"Build: {development}\nFault:", StringComparison.Ordinal);
            Equal(stamped, WindowsCrashReport.Parse(Bytes(stamped), []));
            Equal<string?>(null, WindowsCrashReport.Parse(Bytes(stamped.Replace(development, "unsafe", StringComparison.Ordinal)), []));
            var envelope = Encoding.UTF8.GetString(CrashReporting.WindowsPreview(
                new(development, "Windows", "10.0.26100", "Lenovo ThinkPad T14"), DateTimeOffset.UnixEpoch).AsSpan());
            using var crashEvent = System.Text.Json.JsonDocument.Parse(envelope.Split('\n')[2]);
            Equal(development, crashEvent.RootElement.GetProperty("release").GetString());
            Equal(true, envelope.Contains(WindowsCrashReport.Example, StringComparison.Ordinal));
            Equal(false, envelope.Contains("windows_arch", StringComparison.Ordinal));
            Equal(false, envelope.Contains("\"dsn\"", StringComparison.Ordinal));
        });

        static Task<UsageGameStart?> StartGame(UsageData usage) =>
            usage.RecordGameStartAsync(usage.InstallNumber, GameEdition.Cod2x, WindowsRenderMode.Direct3D9, UsageMode.Borderless);

        static void CheckSent(UsageFixture f, params string[] expected) =>
            Equal(string.Join(", ", expected), string.Join(", ", Events(f.Captures).Select(Name)));

        static void Usage(string name, Func<Task> test) => Check("usage " + name, () => test().GetAwaiter().GetResult());
    }

    private static ConfigDirectorySnapshot SignedUsageCatalogue()
    {
        using var fixture = Fixtures("directory");
        var root = fixture.RootElement;
        var index = new Uri(root.String("indexURL")!);
        var signature = new Uri(root.String("signatureURL")!);
        var row = root.GetProperty("cases").EnumerateArray().Single(item => item.String("id") == "signed");
        var source = new DirectoryFetcher();
        source.Responses[index] = new(ImmutableArray.Create(row.Bytes("index")), new Uri(row.String("finalURL")!), null);
        source.Responses[signature] = new(ImmutableArray.Create(row.Bytes("signature")), signature, null);
        var trust = new ConfigDirectoryConfiguration(index, signature, ImmutableArray.Create(root.Bytes("publicKey")));
        return Load(new ConfigDirectory(trust, new DirectoryStorage(), source)).Snapshot!;
    }

    private static string? Name(JsonElement item) => item.GetProperty("event").GetString();
    private static JsonElement Props(JsonElement item) => item.GetProperty("properties");

    private static JsonElement[] Events(IEnumerable<byte[]> requests) =>
        requests.SelectMany(body =>
        {
            using var json = JsonDocument.Parse(body);
            return json.RootElement.GetProperty("batch").EnumerateArray().Select(value => value.Clone()).ToArray();
        }).ToArray();

    private static async Task Until(Func<bool> ready)
    {
        using var deadline = new CancellationTokenSource(TimeSpan.FromSeconds(5));
        while (!ready())
            await Task.Delay(10, deadline.Token);
    }

    private sealed class UsageFixture
    {
        internal readonly MemoryPlatform Disk = new("reports");
        internal readonly UsageClock Clock = new();
        internal readonly ConcurrentQueue<byte[]> Captures = new();
        internal UsageConsent Saved;
        internal UsageFacts Facts = WindowsFacts;
        internal Guid? ForcedId;
        internal Func<CancellationToken, ValueTask<bool>> Send = _ => ValueTask.FromResult(true);

        internal async Task<UsageData> Start(bool setup = true, bool available = true)
        {
            var usage = new UsageData(Disk, available ? LoopbackUsage : null, () => ValueTask.FromResult(Facts), (_, bytes, token) =>
            {
                Captures.Enqueue(bytes);
                return Send(token);
            }, Clock, TimeSpan.FromMilliseconds(5), TimeSpan.FromMilliseconds(10), () =>
            {
                var id = ForcedId ?? Guid.NewGuid();
                ForcedId = null;
                return id;
            });
            await usage.InitializeAsync(Saved, setup);
            return usage;
        }

        internal Task Persist(UsageConsent consent) { Saved = consent; return Task.CompletedTask; }
    }

    private sealed class UsageClock : TimeProvider
    {
        internal DateTimeOffset Now = new(2027, 1, 15, 8, 0, 0, TimeSpan.Zero);
        public override DateTimeOffset GetUtcNow() => Now;
    }
}
