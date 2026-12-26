using System.Collections.Immutable;
using System.Collections.ObjectModel;
using System.Collections.Specialized;
using System.Globalization;
using System.Text;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void WorkflowCases()
    {
        Check("Update rechecks game and hosting under the install lease", () =>
        {
            using var fixture = Fixtures("settings");
            var row = fixture.RootElement.GetProperty("release")[1];
            var clock = new AdvancingClock();
            var releases = new TestReleases([.. Encoding.UTF8.GetBytes(row.GetProperty("json").GetString()!)]);
            string version = row.GetProperty("latestVersion").GetString()!;
            var updates = new LauncherUpdates(releases, clock, "0.0.1",
                (item, assets) => ReleasePackage.Offer(item, $"CoD2-Unbound-{item}-macos-arm64.zip", assets), TimeZoneInfo.Utc);
            var result = updates.CheckAsync(new(), automatic: true).GetAwaiter().GetResult();
            Equal(version, result.NotifyVersion);
            Equal(version, result.State.AvailableVersion);
            Equal(true, result.State.Offer is not null);
            Equal(clock.GetUtcNow(), result.Library.DispatchesCheckedAt);
            var installer = new TestInstaller(new(false, true));
            var blocked = updates.InstallAsync(installer).GetAwaiter().GetResult();
            Equal(UpdatePhase.Ready, blocked.Phase);
            Equal(UpdateBlock.ServersRunning, blocked.Hold);
            Equal(1, installer.Downloads);
            Equal(1, installer.Verified);
            Equal(0, installer.Disposed);
            Equal(0, installer.Installed);
            Equal(false, blocked.CanCancel);
            installer.Busy = new(false, false);
            updates.RefreshInstallBlock(installer.Busy);
            Equal<UpdateBlock?>(null, updates.State.Hold);
            Equal(0, installer.Installed);
            installer.Failure = new InvalidOperationException("simulated process start failure");
            var failedInstall = updates.InstallAsync(installer).GetAwaiter().GetResult();
            Equal(UpdatePhase.Idle, failedInstall.Phase);
            Equal(UpdateFailureStage.Install, failedInstall.FailedStage);
            Equal(false, failedInstall.CanCancel);
            Equal(1, installer.Downloads);
            Equal(1, installer.Disposed);
            installer.Failure = null;
            Equal(UpdatePhase.Installing, updates.InstallAsync(installer).GetAwaiter().GetResult().Phase);
            Equal(2, installer.Downloads);
            Equal(1, installer.Installed);
            updates.RestoreInstallResult(installed: true);
            Equal(UpdatePhase.Installed, updates.State.Phase);
            updates.RestoreInstallResult(installed: false);
            Equal(UpdateFailureStage.Install, updates.State.FailedStage);
            Equal(false, LauncherUpdates.AutoCheckDue(clock.GetUtcNow(), null, result.Library.DispatchesCheckedAt, false));
            Equal(TimeSpan.FromHours(1), LauncherUpdates.WaitForAutomaticCheck(clock.GetUtcNow(), null, result.Library.DispatchesCheckedAt));
        });

        Check("A found update is offered by the next opening, and Install asks for the list first", () =>
        {
            using var fixture = Fixtures("settings");
            var row = fixture.RootElement.GetProperty("release")[1];
            string json = row.GetProperty("json").GetString()!, version = row.GetProperty("latestVersion").GetString()!;
            var releases = new TestReleases([.. Encoding.UTF8.GetBytes(json)]);
            var clock = new AdvancingClock();
            LauncherUpdates Open(string current = "0.0.1") => new(releases, clock, current,
                (item, assets) => ReleasePackage.Offer(item, MacArchive(item), assets), TimeZoneInfo.Utc);
            var files = new MemoryPlatform("C:/home");
            var first = Open();
            Sync(first.CheckAsync(new(), automatic: true).GetAwaiter().GetResult().Library.SaveAsync(files));
            LauncherLibrary Saved() => Sync(LauncherLibrary.LoadAsync(files));

            // The next opening the same day: the same offer, without a request, and no check is due.
            var second = Open();
            var library = second.RestoreFound(Saved());
            Equal(1, releases.Asked);
            Equal((UpdatePhase.Offered, version, first.State.Offer), (second.State.Phase, second.State.AvailableVersion, second.State.Offer));
            Sequence(first.State.Notes, second.State.Notes);
            Equal((first.State.ReleaseUrl, first.State.CheckedAt), (second.State.ReleaseUrl, second.State.CheckedAt));
            Equal(false, LauncherUpdates.AutoCheckDue(clock.GetUtcNow(), null, library.DispatchesCheckedAt, false));

            // Without the list nothing is fetched, and the offer stays.
            var installer = new TestInstaller(new(false, false));
            releases.Release = null;
            var offline = second.InstallAsync(installer).GetAwaiter().GetResult();
            Equal((UpdatePhase.Idle, UpdateFailureStage.Install, UpdateIssue.Unexpected, 0),
                (offline.Phase, offline.FailedStage, offline.Issue, installer.Downloads));
            Equal(true, offline.Offer is not null && offline.Message!.StartsWith("The update server didn’t answer.", StringComparison.Ordinal));
            Equal(version, second.KeepListed(library).FoundUpdate?.Version);

            // Taken back since: not installed, and forgotten.
            releases.Release = [.. "[]"u8];
            var gone = second.InstallAsync(installer).GetAwaiter().GetResult();
            Equal((null, null, UpdateFailureStage.Install, UpdateWords.Withdrawn(version), 0),
                (gone.Offer, gone.AvailableVersion, gone.FailedStage, gone.Message, installer.Downloads));
            Equal(null, second.KeepListed(library).FoundUpdate);

            // A newer one since: that is the one Install fetches.
            releases.Release = [.. Encoding.UTF8.GetBytes(json.Replace(version, "9.9.9", StringComparison.Ordinal))];
            var third = Open();
            third.RestoreFound(library);
            Equal(UpdatePhase.Installing, third.InstallAsync(installer).GetAwaiter().GetResult().Phase);
            Equal(("9.9.9", 1), (third.State.AvailableVersion, installer.Downloads));
            Equal("9.9.9", third.KeepListed(library).FoundUpdate?.Version);

            // The installed version has caught up.
            var updated = Open(version);
            Equal(null, updated.RestoreFound(library).FoundUpdate);
            Equal((UpdatePhase.Idle, false), (updated.State.Phase, updated.State.WasChecked));
        });

        Check("The launcher is called up to date only after a check of its own", () =>
        {
            using var fixture = Fixtures("settings");
            var row = fixture.RootElement.GetProperty("release")[1];
            var releases = new TestReleases([.. Encoding.UTF8.GetBytes(row.GetProperty("json").GetString()!)]);
            string version = row.GetProperty("latestVersion").GetString()!;
            LauncherUpdates Open() => new(releases, new AdvancingClock(), version, (_, _) => null, TimeZoneInfo.Utc);
            var library = Open().CheckAsync(new(), automatic: true).GetAwaiter().GetResult().Library;
            var updates = Open();
            Equal(true, library.DispatchesCheckedAt is not null);
            Equal($"CoD2 Unbound {version}", UpdateWords.Standing(version, updates.State.WasChecked));
            updates.CheckAsync(library).GetAwaiter().GetResult();
            Equal(UpdatePhase.Idle, updates.State.Phase);
            Equal($"CoD2 Unbound {version} is up to date", UpdateWords.Standing(version, updates.State.WasChecked));
        });

        Check("Settings debounce and reset preserve setup flags across saving", () =>
        {
            var clock = new AdvancingClock();
            var files = new MemoryPlatform("C:/home");
            var store = new GameSettingsStorage(files);
            var settings = new LauncherSettingsSession(new() { IntroFilmsPlayed = true, CrashReportsAsked = true }, store, clock);
            settings.Replace(settings.Working with { Sensitivity = 8 });
            settings.SaveAfterQuietAsync().GetAwaiter().GetResult();
            Equal(8.0, Sync(store.ReadAsync()).Sensitivity);
            Equal(TimeSpan.FromMilliseconds(250), clock.GetElapsedTime(0));
            settings.Reset(new());
            settings.FlushAsync().GetAwaiter().GetResult();
            Equal(true, Sync(store.ReadAsync()).IntroFilmsPlayed);
            Equal(true, Sync(store.ReadAsync()).CrashReportsAsked);
            Equal(new GameSettings().Sensitivity, Sync(store.ReadAsync()).Sensitivity);
        });

        Check("Signed Discover setup can be saved and reviewed with its published provenance", () =>
        {
            using var fixture = Fixtures("directory");
            var root = fixture.RootElement;
            var index = new Uri(root.String("indexURL")!);
            var signature = new Uri(root.String("signatureURL")!);
            var trust = new ConfigDirectoryConfiguration(index, signature, [.. root.Bytes("publicKey")]);
            var row = root.GetProperty("cases").EnumerateArray().Single(item => item.String("id") == "signed");
            var fetcher = new DirectoryFetcher();
            fetcher.Responses[index] = new([.. row.Bytes("index")], index, null);
            fetcher.Responses[signature] = new([.. row.Bytes("signature")], signature, null);
            var discover = new ConfigDiscover(new(trust, new DirectoryStorage(), fetcher), ConfigCatalog.LoadBundled());
            discover.LoadAsync().GetAwaiter().GetResult();
            Equal(ConfigDiscoverPhase.Loaded, discover.State.Phase);
            var entry = discover.Entries.Single();
            Equal(entry.Id, ConfigDiscover.Heroes(discover.Entries).Single().Id);
            Equal(entry.Id, ConfigDiscover.Setups(discover.Entries, ConfigSetupFilter.Modern, "wren", CultureInfo.InvariantCulture).Single().Id);
            Equal("Saved for later.", discover.SetSavedAsync(entry.Id, true).GetAwaiter().GetResult());
            Equal(entry.Id, discover.State.Saved.Single().Id);
            fetcher.Responses[entry.ConfigUrl] = new([.. root.Bytes("profile")], entry.ConfigUrl, "text/plain");
            var review = discover.ReviewAsync(entry.Id, ConfigDialect.Stock, null).GetAwaiter().GetResult();
            Equal(ConfigImportPlatform.Windows, review.DestinationPlatform);
            Equal(entry.SourceUrl.AbsoluteUri, review.Origin.Source);
            Equal(entry.Credit, review.Origin.Credit);
            Equal(24.7, Math.Round(ConfigDiscover.SetupTurnDistance(review, 800)!.Value, 1));
            Equal<double?>(null, ConfigDiscover.SetupTurnDistance(review, 0));
            fetcher.Responses.Clear();
            discover.LoadAsync(retry: true).GetAwaiter().GetResult();
            Equal(ConfigDiscoverPhase.Loaded, discover.State.Phase);
            Equal(true, discover.State.Problem is not null);
            Equal("Removed from Saved.", discover.SetSavedAsync(entry.Id, false).GetAwaiter().GetResult());
        });

        Check("Setup mouse distance follows the last reviewed sensitivity and the setup yaw", () =>
        {
            var catalog = new ConfigImportCatalogAdapter(ConfigCatalog.LoadBundled());
            var bundle = Sync(new ConfigImportLoader(catalog).LoadAsync(new ConfigImportInput.Paste(
                ImportBytes("seta sensitivity 2.4\nseta sensitivity 2.1\nseta m_yaw 0.011\n")), ConfigDialect.Stock));
            var review = new ConfigImportSession(bundle, ConfigDialect.Stock, catalog, "Mouse setup");
            Equal(49.5, Math.Round(ConfigDiscover.SetupTurnDistance(review, 800)!.Value, 1));
            Equal(24.7, Math.Round(ConfigDiscover.SetupTurnDistance(review, 1600)!.Value, 1));
        });

        Check("zPAM download cancellation returns the same verified offer and retries", () =>
        {
            using var archive = ZpamZip([("main/server.cfg", "text", 0), ("main/zpam336.iwd", "archive", 0)]);
            var source = new TestZpamSource(archive.ToArray(), ZpamSample(archive));
            var storage = new PackageStorage();
            var download = new ZpamDownload(source, storage);
            download.LookUpAsync(ZpamLine.Three).GetAwaiter().GetResult();
            Equal(ZpamDownloadPhase.Missing, download.State(ZpamLine.Three).Phase);
            var release = download.State(ZpamLine.Three).Release;
            using var cancellation = new CancellationTokenSource();
            source.FirstProgress = cancellation.Cancel;
            download.GetAsync(ZpamLine.Three, cancellation.Token).GetAwaiter().GetResult();
            Equal(release, download.State(ZpamLine.Three).Release);
            Equal(ZpamDownloadPhase.Missing, download.State(ZpamLine.Three).Phase);
            Equal(false, storage.Published);
            source.FirstProgress = null;
            download.GetAsync(ZpamLine.Three).GetAwaiter().GetResult();
            Equal(ZpamDownloadPhase.Ready, download.State(ZpamLine.Three).Phase);
            Equal(true, storage.Published);
        });

        Check("Browser asks cached addresses offline and scopes edition selection", () =>
        {
            var clock = new AdvancingClock();
            var udp = new BrowserUdp();
            var query = new ServerQueryClient(udp, clock, () => Guid.Empty);
            var browser = new ServerBrowser(query, clock);
            var observed = new List<ServerRefreshState>();
            var library = new LauncherLibrary { Favorites = ImmutableHashSet.Create("localhost:28960") };
            var refreshed = browser.RefreshAsync(library, [], new DirectProgress<ServerRefreshState>(observed.Add)).GetAwaiter().GetResult();
            Equal(6, udp.Count);
            Equal(1, refreshed.Cache.Length);
            Equal(true, observed[^1].MastersDidNotAnswer);
            Equal(1, observed[^1].Asked);
            Equal(TimeSpan.FromMilliseconds(15), clock.GetElapsedTime(0));
            var link = LaunchLink.Direct("LOCALHOST");
            var admission = new ServerAdmission();
            var installed = ImmutableHashSet.Create(GameEdition.Original, GameEdition.Cod2x);
            Equal(ServerAdmissionAction.LookUp, admission.Evaluate(link, null, GameEdition.Original, installed, false).Action);
            Equal(ServerAdmissionAction.CheckInProgress, admission.Evaluate(link, null, GameEdition.Original, installed, false).Action);
            admission.LookUpFinished(link.Address, false);
            var target = refreshed.Cache[0];
            Equal(ServerAdmissionAction.ConfirmVersion, admission.Evaluate(link, target, GameEdition.Original, installed, false).Action);
            admission.AcceptVersion(link.Address, GameEdition.Cod2x);
            Equal(GameEdition.Cod2x, admission.Evaluate(link, target, GameEdition.Original, installed, false).Edition);
            admission.EndGame();
            Equal(ServerAdmissionAction.MissingCod2x,
                admission.Evaluate(link, target, GameEdition.Original, ImmutableHashSet.Create(GameEdition.Original), false).Action);
        });

        Check("PunkBuster, then a missing CD key, is asked before a join; a server without an answer is not called anything", () =>
        {
            var server = new GameServer("203.0.113.112:28960", ImmutableDictionary<string, string>.Empty.Add("pb", "12962305"), 20, []);
            var open = server with { Fields = server.Fields.SetItem("pb", "12962304") };
            Equal(JoinQuestion.PunkBuster, ServerAdmission.Asks(server, hasKey: false));
            Equal(JoinQuestion.PunkBuster, ServerAdmission.Asks(server, hasKey: true));
            Equal(JoinQuestion.CdKey, ServerAdmission.Asks(server, hasKey: false, tryAnyway: true));
            Equal(JoinQuestion.None, ServerAdmission.Asks(server, hasKey: true, tryAnyway: true));
            Equal(JoinQuestion.None, ServerAdmission.Asks(open, hasKey: true));
            Equal(JoinQuestion.CdKey, ServerAdmission.Asks(open, hasKey: false));
            Equal(JoinQuestion.None, ServerAdmission.Asks(null, hasKey: true));
            Equal(JoinQuestion.CdKey, ServerAdmission.Asks(null, hasKey: false));
        });

        foreach (bool remember in new[] { false, true })
        {
            Check($"CoD2x joins Original 1.3 without a switch (saved preference: {remember})", () =>
            {
                var link = LaunchLink.Direct("127.0.0.1:28961");
                var original = new GameServer(link.Address, ImmutableDictionary<string, string>.Empty.Add("shortversion", "1.3"), 20, []);
                var installed = ImmutableHashSet.Create(GameEdition.Original, GameEdition.Cod2x);
                var admission = new ServerAdmission();
                Equal(new ServerAdmissionResult(ServerAdmissionAction.Launch, GameEdition.Cod2x),
                    admission.Evaluate(link, original, GameEdition.Cod2x, installed, remember));
                Equal(null, admission.MatchEdition);
            });
        }

        Check("Original 1.3 confirms CoD2x and clears a stale choice when the server changes edition", () =>
        {
            var link = LaunchLink.Direct("127.0.0.1:28961");
            var cod2x = new GameServer(link.Address, ImmutableDictionary<string, string>.Empty.Add("shortversion", "1.4.6.8"), 20, []);
            var original = cod2x with { Fields = ImmutableDictionary<string, string>.Empty.Add("shortversion", "1.3") };
            var installed = ImmutableHashSet.Create(GameEdition.Original, GameEdition.Cod2x);
            var admission = new ServerAdmission();
            Equal(new ServerAdmissionResult(ServerAdmissionAction.ConfirmVersion, GameEdition.Cod2x),
                admission.Evaluate(link, cod2x, GameEdition.Original, installed, false));
            var missing = admission.Evaluate(link, cod2x, GameEdition.Original, ImmutableHashSet.Create(GameEdition.Original), true);
            Equal(ServerAdmissionAction.MissingCod2x, missing.Action);
            Equal("This server runs CoD2x, which this copy of CoD2 Unbound doesn’t include. Reinstall the app to get it.", missing.Problem);
            Equal(new ServerAdmissionResult(ServerAdmissionAction.Launch, GameEdition.Cod2x),
                admission.Evaluate(link, cod2x, GameEdition.Original, installed, true));
            Equal(GameEdition.Cod2x, admission.MatchEdition);
            Equal(new ServerAdmissionResult(ServerAdmissionAction.Launch, GameEdition.Original),
                admission.Evaluate(link, original, GameEdition.Original, installed, true));
            Equal(null, admission.MatchEdition);
        });

        Check("A join link cannot force Original 1.3 and the observed server takes precedence over the link", () =>
        {
            var link = LaunchLink.Direct("127.0.0.1:28961");
            var cod2x = new GameServer(link.Address, ImmutableDictionary<string, string>.Empty.Add("shortversion", "1.4.6.8"), 20, []);
            var installed = ImmutableHashSet.Create(GameEdition.Original, GameEdition.Cod2x);
            var admission = new ServerAdmission();
            Equal(new ServerAdmissionResult(ServerAdmissionAction.Launch, GameEdition.Cod2x),
                admission.Evaluate(link, null, GameEdition.Cod2x, installed, false, advertisedEdition: GameEdition.Original));
            Equal(new ServerAdmissionResult(ServerAdmissionAction.ConfirmVersion, GameEdition.Cod2x),
                admission.Evaluate(link, cod2x, GameEdition.Original, installed, false, advertisedEdition: GameEdition.Original));
        });

        Check("Browser retains cached rows until the refresh is complete", () =>
        {
            var clock = new AdvancingClock();
            var query = new ServerQueryClient(new BrowserUdp(listServer: true), clock, () => Guid.Empty);
            var browser = new ServerBrowser(query, clock);
            var cached = new GameServer("127.0.0.2:28961", ImmutableDictionary<string, string>.Empty, 20, []);
            var library = new LauncherLibrary { Cache = [cached] };
            var observed = new List<ServerRefreshState>();
            var refreshed = browser.RefreshAsync(library, library.Cache, new DirectProgress<ServerRefreshState>(observed.Add))
                .GetAwaiter().GetResult();
            Equal(true, observed.Any(state => state.Refreshing && state.Finished > 0 && state.Servers.Contains(cached)));
            Sequence(["127.0.0.1:28960"], refreshed.Cache.Select(server => server.Address));
            Sequence(refreshed.Cache, observed[^1].Servers);
        });

        Check("Sorted server rows update in place and retain the selected row", () =>
        {
            var servers = new[] { new TestRow("a", 10), new TestRow("b", 20), new TestRow("c", 30), new TestRow("d", 40) };
            var rows = new ObservableCollection<TestRow>(servers);
            var selected = rows[2];
            var changes = new List<(NotifyCollectionChangedAction Action, string? Key)>();
            rows.CollectionChanged += (_, args) => changes.Add((args.Action, ((args.OldItems ?? args.NewItems)?[0] as TestRow)?.Key));
            var next = servers.Select(row => new TestRow(row.Key, row.Key == "a" ? 50 : row.Ping))
                .Append(new("new", 25)).OrderBy(row => row.Ping).ToArray();
            rows.Reconcile(next, row => row.Key, (existing, incoming) =>
            {
                existing.Ping = incoming.Ping;
                return existing;
            });
            Sequence(["b", "new", "c", "d", "a"], rows.Select(row => row.Key));
            Sequence<(NotifyCollectionChangedAction, string?)>(
                [(NotifyCollectionChangedAction.Remove, "a"), (NotifyCollectionChangedAction.Add, "new"),
                 (NotifyCollectionChangedAction.Add, "a")], changes);
            Equal(true, ReferenceEquals(selected, rows[2]));
            Equal(true, ReferenceEquals(servers[0], rows[^1]));
            Equal(50, rows[^1].Ping);
            changes.Clear();
            rows.Reconcile([rows[1], rows[2]], row => row.Key);
            Sequence(["new", "c"], rows.Select(row => row.Key));
            Equal(true, ReferenceEquals(selected, rows[1]));
            Equal(true, changes.All(change => change.Action == NotifyCollectionChangedAction.Remove));
            rows.Reconcile([new("x", 1), new("x", 2)], row => row.Key);
            Sequence(["x", "x"], rows.Select(row => row.Key));
            rows.Reconcile([new("y", 3)], row => row.Key);
            Sequence(["y"], rows.Select(row => row.Key));
        });

        Check("A password typed in the game's console stays out of later session log lines", () =>
        {
            const string mark = "[Private connection or key details omitted]";
            var output = new GameSessionLog([], "/fake");
            string text = Encoding.UTF8.GetString(output.Append(Encoding.UTF8.GetBytes(string.Join('\n',
                "consoleword before it was typed", "]/password consoleword", "joined with ^1console^7word", "]password let me in", "said let me in, let him in",
                "]rcon login \"abc\"", "abc alone", "abcdef stays", "]password xy", "xy stays", "")), complete: true).AsSpan());
            Equal(string.Join('\n', "consoleword before it was typed", mark, mark, mark, mark, mark, mark, "abcdef stays", mark, "xy stays", ""), text);
        });
        Check("Session log is bounded across chunk boundaries and retains only the allowed sessions", () =>
        {
            var output = new GameSessionLog(["synthetic-key"], "/fake");
            Equal(0, output.Append("syn"u8).Length);
            Sequence("[Private connection or key details omitted]\n"u8.ToArray(), output.Append("thetic-key\n"u8));
            Equal(0, output.Append(Enumerable.Repeat((byte)'x', 16_385).ToArray()).Length);
            Sequence("[Long output line omitted]\n"u8.ToArray(), output.Append("\n"u8));
            output.Protect("after-launch");
            Sequence("[Private connection or key details omitted]\n"u8.ToArray(), output.Append("reply after-launch\n"u8));
            Sequence("final line\n"u8.ToArray(), output.Append("final line"u8, complete: true));
            Equal(0, output.Append("late"u8).Length);
            var files = Enumerable.Range(0, 12).Select(index => new MediaFile($"game-{index:D2}.log", null, 4L << 20));
            Equal(7, GameSessionLog.Prune("game", "game-11.log", files).Length);
        });
    }

    private sealed class TestReleases(ImmutableArray<byte> release) : ILauncherReleaseSource
    {
        public ImmutableArray<byte>? Release { get; set; } = release;
        public int Asked { get; private set; }
        public bool Slow { get; init; }
        public async ValueTask<ReleaseFeed> ReleasesAsync(TimeZoneInfo timeZone, CancellationToken cancellationToken)
        {
            Asked++;
            if (Slow)
                await Task.Delay(20, cancellationToken).ConfigureAwait(false);
            return ReleaseNotes.Parse((Release ?? throw new HttpRequestException("offline")).AsSpan(), timeZone: timeZone, fileName: MacArchive);
        }
        public ValueTask<ImmutableArray<byte>?> NewsAsync(CancellationToken cancellationToken) => ValueTask.FromResult<ImmutableArray<byte>?>(null);
    }

    private sealed class TestInstaller(LauncherActivity activity) : IWindowsLauncherUpdate, IStagedLauncherUpdate
    {
        public LauncherActivity Busy { get; set; } = activity;
        public int Downloads { get; private set; }
        public int Verified { get; private set; }
        public int Installed { get; private set; }
        public int Disposed { get; private set; }
        public Exception? Failure { get; set; }
        public Action? BeforeDownload { get; set; }
        public void CheckInstallLocation() { }
        public ValueTask<IStagedLauncherUpdate> DownloadAsync(ReleaseOffer offer, Action<long> progress, CancellationToken cancellationToken)
        {
            Downloads++;
            BeforeDownload?.Invoke();
            return ValueTask.FromResult<IStagedLauncherUpdate>(this);
        }
        public ValueTask<IUpdateInstallLease> AcquireInstallLeaseAsync(CancellationToken cancellationToken) =>
            ValueTask.FromResult<IUpdateInstallLease>(new TestLease(Busy));
        public ValueTask VerifyAsync(CancellationToken cancellationToken) { Verified++; return ValueTask.CompletedTask; }
        public ValueTask InstallAsync(CancellationToken cancellationToken)
        {
            if (Failure is { } error)
                throw error;
            Installed++;
            return ValueTask.CompletedTask;
        }
        public ValueTask DisposeAsync() { Disposed++; return ValueTask.CompletedTask; }

        private sealed record TestLease(LauncherActivity Activity) : IUpdateInstallLease
        {
            public ValueTask DisposeAsync() => ValueTask.CompletedTask;
        }
    }

    private sealed class TestZpamSource(byte[] bytes, ZpamRelease sample) : IZpamDownloadSource
    {
        public Action? FirstProgress { get; set; }
        public ValueTask<ImmutableArray<byte>> ListAsync(CancellationToken cancellationToken)
        {
            string json = $$"""
                [{"assets":[{"name":"{{sample.Asset}}","browser_download_url":"https://github.com/eyza-cod2/zpam3/releases/download/v3.36/{{sample.Asset}}",
                "size":{{sample.Bytes}},"digest":"sha256:{{sample.Sha256}}"}]}]
                """;
            return ValueTask.FromResult<ImmutableArray<byte>>([.. Encoding.UTF8.GetBytes(json)]);
        }
        public string? InstalledVersion(ZpamLine line) => null;
        public ValueTask<Stream> DownloadAsync(ZpamRelease release, Action<long> progress, CancellationToken cancellationToken)
        {
            progress(bytes.Length / 2);
            FirstProgress?.Invoke();
            cancellationToken.ThrowIfCancellationRequested();
            progress(bytes.Length);
            return ValueTask.FromResult<Stream>(new MemoryStream(bytes));
        }
    }

    private sealed class TestRow(string key, int ping)
    {
        internal string Key { get; } = key;
        internal int Ping { get; set; } = ping;
    }

    private sealed class BrowserUdp(bool listServer = false) : IUdpTransport
    {
        public int Count { get; private set; }
        public Task<UdpReplies> ExchangeAsync(UdpExchange exchange, CancellationToken cancellationToken)
        {
            Count++;
            string command = Encoding.UTF8.GetString(exchange.Request.AsSpan()[4..]);
            if (listServer && command.StartsWith("getservers", StringComparison.Ordinal))
            {
                ImmutableArray<byte> list = [.. WireParser.Marker, .. "getserversResponse"u8, 92, 127, 0, 0, 1, 113, 32, 92, 69, 79, 84, 0, 0, 0];
                Equal(TimeSpan.FromMilliseconds(250), exchange.Quiet!(list));
                return Task.FromResult(new UdpReplies([list]));
            }
            if (exchange.Endpoint.Host != "localhost" && (!listServer || exchange.Endpoint.Host != "127.0.0.1"))
                return Task.FromResult(new UdpReplies([]));
            return Task.FromResult(command.StartsWith("getstatus", StringComparison.Ordinal)
                ? new UdpReplies([[.. WireParser.Marker, .. "statusResponse\n\\shortversion\\1.4.6.8\\mapname\\mp_toujane\n"u8]]) : new UdpReplies([]));
        }
    }
    private sealed class DirectProgress<T>(Action<T> publish) : IProgress<T> { public void Report(T value) => publish(value); }
}
