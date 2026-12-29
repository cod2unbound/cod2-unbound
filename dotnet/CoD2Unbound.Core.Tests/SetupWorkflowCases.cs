using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void SetupWorkflowCases()
    {
        using var fixture = Fixtures("setup");
        int index = 0;
        foreach (var row in fixture.RootElement.GetProperty("keys").EnumerateArray())
            Check($"Swift CD key case {++index}", () =>
            {
                string input = row.GetProperty("input").GetString()!;
                Equal(row.GetProperty("normalized").GetString(), CdKey.Normalize(input));
                Equal(row.GetProperty("display").GetString(), CdKey.Display(input));
                Equal(row.GetProperty("valid").GetBoolean(), CdKey.IsValid(input));
                var (state, left) = CdKey.Check(input);
                Equal(row.GetProperty("state").GetString(), state.ToString());
                Equal(row.GetProperty("left").GetInt32(), left);
            });
        foreach (var row in fixture.RootElement.GetProperty("preferences").EnumerateArray())
            Check("Swift initial data-folder preference", () =>
                Equal(row.GetProperty("expected").GetString(), SetupSession.InitialDataPath(
                    row.GetProperty("found").GetString(), row.GetProperty("remembered").GetString(),
                    row.GetProperty("complete").GetBoolean())));

        Check("Swift Windows profile discovery, active ordering and backups", () =>
        {
            const string root = "volume";
            const string players = "volume/Games/Call of Duty 2/main/players";
            var files = new ProfileTree(players);
            var windows = fixture.RootElement.GetProperty("windows");
            var result = WindowsProfiles.Find(files, [root], [players]);
            Sequence(windows.GetProperty("profiles").EnumerateArray().Select(row => (
                row.GetProperty("name").GetString()!, row.GetProperty("path").GetString()!,
                row.GetProperty("active").GetBoolean(), row.GetProperty("backup").GetBoolean())),
                result.Profiles.Select(row => (
                    row.Name, row.ConfigPath[(players.Length + 1)..], row.IsActive, row.IsBackup)));
            Equal(windows.GetProperty("truncated").GetBoolean(),
                WindowsProfiles.Find(files, [root], [], maximumEntries: 0).Truncated);
        });

        Check("Setup offers only a primary profile inside the chosen game folder", () =>
        {
            const string chosen = "volume/Games/Call of Duty 2";
            var files = new ProfileTree(chosen + "/main/players");
            Equal("Tessa", WindowsProfiles.FindSetupProfile(files, chosen)?.Name);
            Equal(null, WindowsProfiles.FindSetupProfile(files, "volume"));
            Sequence(new[] { chosen + "/main/players/active.txt" }, files.ReadPaths);
        });

        Check("Setup stages a reviewed config, keeps blocked values out and applies an edited name at Ready", () =>
        {
            var platform = new MemoryPlatform("home");
            var files = new FixtureProfileFiles();
            var store = new ConfigProfileStore(files, ConfigDialect.Stock);
            var setup = new SetupSession(new ArchiveChoices(), platform, new TestSecrets(),
                "old", true, step: SetupStep.Personalize, deferWrites: true);
            store.Create("Other", "Other", new ConfigDocument("seta name \"Other player\""u8, ConfigDialect.Stock));
            store.Select("Other", null);
            var draft = SetupConfigDraft.Create(SetupConfigReview("""
                seta name "^2Player"
                seta sensitivity "2.5"
                seta password "ignored"
                """), store)!;
            Equal(false, setup.ReviewPersonalization(new(null, "windowed"), draft));
            var name = draft.Review.Rows.Single(row => row.Title == "Set name");
            Equal(false, draft.Review.SelectedIds.Contains(name.Id));
            draft.Review.Select(name.Id, true);
            Equal("^2Player", draft.Accept("Before"));
            Equal("Before", draft.RestoreName("^2Player"));
            Equal("Edited", draft.RestoreName("Edited"));
            Equal(true, setup.ReviewPersonalization(new("Edited", "windowed"), draft));
            Equal(1, store.List().Length);
            Equal(true, setup.ContinueAsync(applyReview: () => setup.ApplyReviewedConfigAsync(store)).AsTask().GetAwaiter().GetResult());
            var main = store.Read("Main");
            Equal("Edited", main.Document.EffectiveSetting("name"));
            Equal("2.5", main.Document.EffectiveSetting("sensitivity"));
            Equal(null, main.Document.EffectiveSetting("password"));
            Equal("Other", store.ActiveSelection().ProfileId);
            Equal(1, store.History("Main").Length);
        });

        Check("Setup keeps Main's locked values and activates Main when there is no active loadout", () =>
        {
            var files = new FixtureProfileFiles();
            var store = new ConfigProfileStore(files, ConfigDialect.Stock);
            store.Create("Main", "Main", new ConfigDocument("seta sensitivity 4"u8, ConfigDialect.Stock),
                new("Main") { Locks = System.Collections.Immutable.ImmutableHashSet.Create("sensitivity") });
            var setup = new SetupSession(new ArchiveChoices(), new MemoryPlatform("home"), new TestSecrets(),
                "old", true, step: SetupStep.Personalize, deferWrites: true);
            var draft = SetupConfigDraft.Create(SetupConfigReview("seta sensitivity 2.5\nbind x +reload"), store)!;
            Equal(false, draft.Review.Rows.Single(row => row.Title == "Set sensitivity").CanSelect);
            Equal("", draft.Accept(""));
            Equal(true, setup.ReviewPersonalization(new(null, "windowed"), draft));
            Equal(true, setup.ContinueAsync(applyReview: async () =>
            {
                await setup.ApplyReviewedConfigAsync(store);
                await setup.ApplyReviewedConfigAsync(store);
            }).AsTask().GetAwaiter().GetResult());
            Equal("4", store.Read("Main").Document.EffectiveSetting("sensitivity"));
            Equal("+reload", store.Read("Main").Document.EffectiveBind("x"));
            Equal("Main", store.ActiveSelection().ProfileId);
            Equal(2, store.History("Main").Length);
        });

        Check("Setup refuses a config with only blocked lines and Skip discards an accepted review", () =>
        {
            var files = new FixtureProfileFiles();
            var store = new ConfigProfileStore(files, ConfigDialect.Stock);
            var setup = new SetupSession(new ArchiveChoices(), new MemoryPlatform("home"), new TestSecrets(),
                "old", true, step: SetupStep.Personalize, deferWrites: true);
            Equal(null, SetupConfigDraft.Create(SetupConfigReview("seta password Secret"), store));
            var draft = SetupConfigDraft.Create(SetupConfigReview("seta sensitivity 2.5"), store)!;
            Equal("Before", draft.Accept("Before"));
            Equal(true, setup.ReviewPersonalization(new(null, "windowed"), draft));
            Equal(true, setup.Back());
            Equal(true, setup.ReviewPersonalization(null));
            Equal(true, setup.ContinueAsync(applyReview: () => setup.ApplyReviewedConfigAsync(store)).AsTask().GetAwaiter().GetResult());
            Equal(0, store.List().Length);
        });

        Check("Setup validates again on confirmation and rolls back only unconfirmed choices", () =>
        {
            var files = new ArchiveChoices();
            var storage = new MemoryPlatform("home");
            var secrets = new TestSecrets();
            var setup = new SetupSession(files, storage, secrets, "old", false, true, SetupStep.Data);
            Equal(SetupDataState.Damaged, setup.ChooseData("new").State);
            files.Complete = true;
            Equal(SetupDataState.Found, setup.ChooseData("new").State);
            files.Complete = false;
            Equal(false, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(SetupStep.Data, setup.Step);
            files.Complete = true;
            setup.ChooseData("new");
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(SetupStep.Key, setup.Step);
            Equal(SetupDataState.Found, setup.ChooseData("old").State);
            Equal(true, setup.Cancel());
            Equal("new", setup.DataPath);
            var saved = storage.ReadAsync(SetupSession.DataPathFile, default).AsTask().GetAwaiter().GetResult();
            Equal("new\n", Encoding.UTF8.GetString(saved!.Value.AsSpan()));
        });

        Check("Setup distinguishes explicitly picking a folder from accepting the same discovered folder", () =>
        {
            var setup = new SetupSession(new ArchiveChoices(), new MemoryPlatform("home"), new TestSecrets(),
                "old", false, step: SetupStep.Data);
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(false, setup.DataWasPicked);

            setup.Back();
            Equal(SetupDataState.Found, setup.ChooseData("old", picked: true).State);
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(true, setup.DataWasPicked);

            setup.Back();
            setup.ChooseData("old");
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(false, setup.DataWasPicked);
        });

        Check("Setup counts only the steps it shows", () =>
        {
            foreach (var (report, usage, total) in new[] { (false, false, 5), (true, false, 6), (false, true, 6), (true, true, 7) })
            {
                var setup = new SetupSession(new ArchiveChoices { Complete = true }, new MemoryPlatform("home"), new TestSecrets(),
                    "old", false, hasReportService: report, hasUsageService: usage, deferWrites: true);
                Equal(total, setup.Steps.Count);
                var seen = new List<int> { setup.StepNumber };
                Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
                seen.Add(setup.StepNumber);
                Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
                seen.Add(setup.StepNumber);
                Equal(true, setup.SkipKey());
                seen.Add(setup.StepNumber);
                Equal(true, setup.ReviewPersonalization(null));
                seen.Add(setup.StepNumber);
                while (setup.Step is SetupStep.CrashReports or SetupStep.UsageData)
                {
                    setup.ReviewPrivacy(false);
                    seen.Add(setup.StepNumber);
                }
                Equal(SetupStep.Ready, setup.Step);
                Sequence(Enumerable.Range(1, total), seen);
                Equal(true, setup.Back());
                Equal(total - 1, setup.StepNumber);
            }
        });

        Check("Canceling the Windows wizard discards confirmed folder and key drafts", () =>
        {
            var storage = new MemoryPlatform("home");
            var secrets = new TestSecrets();
            var setup = new SetupSession(new ArchiveChoices { Complete = true }, storage, secrets,
                "old", false, canCancel: true, step: SetupStep.Data, hasReportService: true,
                hasUsageService: true, deferWrites: true);
            setup.ChooseData("new");
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(true, setup.ContinueAsync("000000000000000086D3").AsTask().GetAwaiter().GetResult());
            Equal("86D3", setup.PendingKeyTail);
            Equal(true, setup.ReviewPersonalization(new("^2Morrow", "windowed")));
            setup.ReviewPrivacy(true);
            setup.ReviewPrivacy(false);
            Equal(true, setup.CrashChoice);
            Equal(false, setup.UsageChoice);
            Equal(true, setup.Cancel());
            Equal<SetupPersonalization?>(null, setup.Personalization);
            Equal<bool?>(null, setup.CrashChoice);
            Equal<bool?>(null, setup.UsageChoice);
            Equal("old", setup.DataPath);
            Equal(false, setup.HasStoredKey);
            Equal<string?>(null, secrets.Saved);
            Equal(false, storage.ReadAsync(SetupSession.DataPathFile, default).AsTask().GetAwaiter().GetResult().HasValue);
        });

        Check("Finishing the Windows wizard validates again and writes reviewed choices", () =>
        {
            var files = new ArchiveChoices { Complete = true };
            var storage = new MemoryPlatform("home");
            var secrets = new TestSecrets();
            var setup = new SetupSession(files, storage, secrets, "old", false, step: SetupStep.Data, deferWrites: true);
            setup.ChooseData("new");
            setup.ContinueAsync().AsTask().GetAwaiter().GetResult();
            setup.SkipKey();
            setup.PersonalizationSaved();
            files.Complete = false;
            Equal(false, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(SetupStep.Data, setup.Step);
            files.Complete = true;
            setup.ChooseData("new");
            setup.ContinueAsync().AsTask().GetAwaiter().GetResult();
            setup.SkipKey();
            setup.PersonalizationSaved();
            Equal(true, setup.ContinueAsync().AsTask().GetAwaiter().GetResult());
            Equal(SetupStep.Complete, setup.Step);
            Equal("new\n", Encoding.UTF8.GetString(storage.ReadAsync(SetupSession.DataPathFile, default)
                .AsTask().GetAwaiter().GetResult()!.Value.AsSpan()));
        });

        Check("The reviewed CD key and choices are applied only after archive validation", () =>
        {
            var storage = new MemoryPlatform("home");
            var secrets = new TestSecrets();
            var files = new ArchiveChoices { Complete = true };
            var setup = new SetupSession(files, storage, secrets, "new", false,
                canCancel: true, step: SetupStep.Data, deferWrites: true);
            Sync(setup.ContinueAsync());
            Sync(setup.ContinueAsync("000000000000000086D3"));
            setup.PersonalizationSaved();
            Equal<string?>(null, secrets.Saved);
            int applied = 0;
            files.Complete = false;
            Equal(false, Sync(setup.ContinueAsync(applyReview: Apply)));
            Equal(0, applied);
            Equal(true, setup.CanCancel);
            files.Complete = true;
            setup.ChooseData("new");
            Sync(setup.ContinueAsync());
            Sync(setup.ContinueAsync());
            setup.PersonalizationSaved();
            Equal(true, Sync(setup.ContinueAsync(applyReview: Apply)));
            Equal(1, applied);
            Equal("86D3", SetupSession.KeyTail(secrets.Saved));

            ValueTask Apply()
            {
                applied++;
                return ValueTask.CompletedTask;
            }
        });

        Check("A player card edit preserves other settings and does not repeat an unchanged write", () =>
        {
            var storage = new FixtureProfileFiles();
            bool running = false;
            var store = new ConfigProfileStore(storage, ConfigDialect.Stock, () => running);
            store.Create("Main", "Main", new("seta name Soldier\r\nseta sensitivity 3\r\n"u8, ConfigDialect.Stock));
            store.Select("Main", null);
            store.SavePlayerName("Main", "^3Sgt. ^7Morrow");
            store.SavePlayerName("Main", "^3Sgt. ^7Morrow");
            Equal("^3Sgt. ^7Morrow", store.Read("Main").Document.EffectiveSetting("name"));
            Equal("3", store.Read("Main").Document.EffectiveSetting("sensitivity"));
            Equal(2, store.History("Main").Length);
            running = true;
            ProfileRejects(ConfigProfileFailure.GameRunning, () => store.SavePlayerName("Main", "While playing"));
        });

        Check("Steam library discovery supports current and legacy quoted VDF paths", () =>
        {
            const string vdf = """
                "libraryfolders"
                {
                    "0"
                    {
                        "path"        "C:\\Program Files (x86)\\Steam"
                        "apps" { "2630" "3456" }
                    }
                    "1"           "D:\\Other Library"
                }
                """;
            Sequence(new[] { @"C:\Program Files (x86)\Steam", @"D:\Other Library" }, SetupDiscovery.SteamLibraryPaths(vdf));
            Equal("Call of Duty 2", SetupDiscovery.SteamInstallDirectory(""" "installdir" "Call of Duty 2" """));
            Equal<string?>(null, SetupDiscovery.SteamInstallDirectory(""" "installdir" "../Call of Duty 2" """));
        });

        Check("Setup discovery keeps unique complete copies with their source", () =>
        {
            var files = new ArchiveChoices { Complete = true };
            var known = SetupDiscovery.Complete(files, "OLD",
                [new("old", [], GameInstallSource.Disc), new("new", [], GameInstallSource.Steam),
                 new("NEW", [], GameInstallSource.Disc), new("partial", [], GameInstallSource.Steam)]);
            Sequence(new[] { ("old", GameInstallSource.Disc), ("new", GameInstallSource.Steam) },
                known.Select(copy => (copy.DataPath, copy.Source)));
            Equal(@"C:\Users\Player\AppData\Local\VirtualStore\Program Files (x86)\Activision\Call of Duty 2",
                SetupDiscovery.VirtualStoreCopy(@"C:\Users\Player\AppData\Local", @"C:\Program Files (x86)\Activision\Call of Duty 2"));
            Equal<string?>(null, SetupDiscovery.VirtualStoreCopy(@"C:\Local", @"\\server\share\Call of Duty 2"));
        });

        Check("Setup refuses game folders over 928 UTF-8 bytes and keeps the saved folder", () =>
        {
            const string message = "This folder’s path is too long for the game. Move or copy the Call of Duty 2 folder to a shorter path, such as your home folder.";
            var files = new ArchiveFiles();
            var storage = new MemoryPlatform("C:/home");
            static string AtLength(int bytes)
            {
                string root = "C:/";
                while (bytes - root.Length > 180)
                    root += new string('x', 150) + "/";
                int remaining = bytes - root.Length;
                return root + new string('é', remaining / 2) + new string('a', remaining % 2);
            }
            foreach (int length in new[] { 160, 200, 255, 400, 900 })
            {
                string path = AtLength(length);
                foreach (string archive in GameArchives.Required) files.Present.Add((path, archive));
                var candidate = new SetupSession(files, storage, storage, path, false, step: SetupStep.Data);
                Equal(SetupDataState.Found, candidate.Data.State);
            }
            string atLimit = AtLength(928);
            string overLimit = atLimit + "b";
            foreach (var edition in new[] { GameEdition.Original, GameEdition.Cod2x })
            {
                var plan = GameLaunchPlan.Client(new ClientLaunchRequest(edition, new GameSettings(), atLimit, "C:/home"));
                Equal(true, plan.Arguments.Contains("\"" + atLimit + "\""));
            }
            foreach (string archive in GameArchives.Required)
            {
                files.Present.Add((atLimit, archive));
                files.Present.Add((overLimit, archive));
            }
            var setup = new SetupSession(files, storage, storage, atLimit, false, step: SetupStep.Data);
            Equal(SetupDataState.Found, setup.Data.State);
            Equal(message, setup.ChooseData(overLimit, picked: true).Problem);
            Equal(atLimit, setup.DataPath);
            Equal(false, Sync(setup.ContinueAsync()));
            Equal(false, Sync(storage.ReadAsync(SetupSession.DataPathFile, default)).HasValue);
            Sequence(new[] { atLimit }, SetupDiscovery.Complete(files, overLimit,
                [new(overLimit, []), new(atLimit, [])]).Select(copy => copy.DataPath));
            Equal(new LaunchRecovery(LaunchRecoveryKind.Folder, message, overLimit),
                LaunchRecovery.Classify(overLimit, false, true, "Choose a complete game data folder before launching."));
        });

        Check("Setup refuses a game inside the launcher's own folder and keeps one that is in use there", () =>
        {
            var files = new ArchiveFiles();
            var storage = new MemoryPlatform("C:/home");
            foreach (string archive in GameArchives.Required)
                foreach (string root in new[] { "C:/games", "C:/home/games", "C:/home/new" })
                    files.Present.Add((root, archive));
            SetupSession Session(string initial, bool remembered) => new(files, storage, storage, initial, false, step: SetupStep.Data,
                initialDataIsRemembered: remembered, inOwnFolder: path => path.StartsWith("C:/home/", StringComparison.Ordinal));
            var setup = Session("C:/games", remembered: false);
            var refused = setup.ChooseData("C:/home/games", picked: true);
            Equal((SetupDataState.InOwnFolder, SetupSession.OwnFolderMessage), (refused.State, refused.Problem));
            Equal("C:/games", setup.DataPath);
            Equal(false, Sync(setup.ContinueAsync()));
            Equal(SetupDataState.InOwnFolder, Session("C:/home/games", remembered: false).Data.State);
            Equal(SetupDataState.Damaged, setup.ChooseData("C:/home/empty").State);
            var used = Session("C:/home/games", remembered: true);
            Equal((SetupDataState.Found, SetupDataState.InOwnFolder, SetupDataState.Found),
                (used.Data.State, used.ChooseData("C:/home/new").State, used.ChooseData("C:/home/games").State));
            Equal(true, Sync(used.ContinueAsync()));
        });

        Check("A complete remembered Steam folder stays ready after setup", () =>
        {
            var files = new MemoryPlatform("C:/game");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var saved = new MemoryPlatform("C:/home");
            Sync(saved.WriteAsync(SetupSession.DataPathFile, [.. "C:/game\n"u8], default));
            var setup = new SetupSession(files, saved, saved, "C:/game", false, step: SetupStep.Complete, unfinishedSteam: _ => true);
            Equal(SetupStep.Complete, setup.Step);
            Equal("C:/game", setup.DataPath);
            Equal(SetupDataState.Found, setup.Data.State);
            setup.RefreshSavedData();
            Equal(SetupDataState.Found, setup.Data.State);
            Sequence("C:/game\n"u8.ToArray(), Sync(saved.ReadAsync(SetupSession.DataPathFile, default))!.Value);
        });

        Check("A data refresh uses the folder saved by Settings even when it later becomes unavailable", () =>
        {
            var files = new MemoryPlatform("C:/new-game");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var setup = new SetupSession(files, files, files, "C:/old-game", false, step: SetupStep.Complete);
            setup.AdoptSavedData("C:/new-game");
            Equal(SetupDataState.Found, setup.Data.State);
            Sync(files.DeleteAsync(GameArchives.Required[^1], default));
            setup.RefreshSavedData();
            Equal(SetupDataState.Damaged, setup.Data.State);
            Equal("C:/new-game", setup.DataPath);
        });

        Check("A remembered unfinished Steam folder missing an archive still needs setup", () =>
        {
            var files = new MemoryPlatform("C:/game");
            foreach (string archive in GameArchives.Required.SkipLast(1))
                files.PutFile(archive);
            var setup = new SetupSession(files, files, files, "C:/game", false, step: SetupStep.Complete, unfinishedSteam: _ => true);
            Equal(SetupStep.Data, setup.Step);
            Equal(SetupDataState.UnfinishedSteam, setup.Data.State);
            Equal(SetupSession.SteamUnfinishedMessage, setup.Data.Problem);
        });

        Check("Review can keep accepted Steam data while a newly picked folder still needs the download to finish", () =>
        {
            var files = new MemoryPlatform("C:/game");
            foreach (string archive in GameArchives.Required)
                files.PutFile(archive);
            var review = new SetupSession(files, files, files, "C:/game", false, canCancel: true,
                step: SetupStep.Data, unfinishedSteam: _ => true, deferWrites: true, initialDataIsRemembered: true);
            Equal(SetupDataState.Found, review.Data.State);
            Equal(true, Sync(review.ContinueAsync()));
            Equal(SetupStep.Key, review.Step);
            Equal(SetupDataState.UnfinishedSteam, review.ChooseData("C:/new-game", picked: true).State);
            Equal(true, review.Cancel());
            Equal("C:/game", review.DataPath);
            Equal(SetupDataState.Found, review.Data.State);
        });

        Check("Setup does not accept preallocated Steam archives through discovery or Continue", () =>
        {
            var files = new ArchiveChoices { Complete = true };
            var storage = new MemoryPlatform("home");
            bool pending = true;
            bool Unfinished(string folder) => folder == "new" && pending &&
                SetupDiscovery.SteamDownloadPending("\"StateFlags\" \"1026\"\n");
            var alreadySelected = new SetupSession(files, storage, storage, "new", false, step: SetupStep.Data,
                unfinishedSteam: Unfinished);
            Equal(SetupDataState.UnfinishedSteam, alreadySelected.Data.State);
            Equal(false, Sync(alreadySelected.ContinueAsync()));
            Equal(SetupDataState.UnfinishedSteam, alreadySelected.ChooseData("new", picked: true).State);
            Equal(0, SetupDiscovery.Complete(files, "new", [new("new", [], GameInstallSource.Steam)], Unfinished).Length);
            pending = false;
            Equal(1, SetupDiscovery.Complete(files, "new", [new("new", [], GameInstallSource.Steam)], Unfinished).Length);
            Equal(SetupDataState.Found, alreadySelected.ChooseData("new").State);
            Equal(true, Sync(alreadySelected.ContinueAsync()));
        });

        Check("Setup identifies missing archives after Steam reports the installation complete", () =>
        {
            var files = new ArchiveChoices();
            var damaged = SetupDiscovery.Inspect(files, "new",
                _ => SetupDiscovery.SteamDownloadPending("\"StateFlags\" \"4\"\n"));
            Equal(SetupDataState.Damaged, damaged.State);
            Equal(true, damaged.Problem!.StartsWith("This folder is missing main/iw_", StringComparison.Ordinal));
            Equal(true, SetupDiscovery.SteamDownloadPending("\"StateFlags\" \"2\"\n\"BytesToDownload\" \"15\"\n\"BytesDownloaded\" \"4\""));
            Equal(false, SetupDiscovery.SteamDownloadPending("\"StateFlags\" \"6\"\n\"BytesToDownload\" \"15\"\n\"BytesDownloaded\" \"4\""));
        });

        Check("Steam watch resurvey advances only on a complete archive set", () =>
        {
            var files = new ArchiveChoices();
            int attempts = 0;
            var changed = SetupDiscovery.WaitForSteamAsync(files, _ =>
            {
                files.Complete = ++attempts == 2;
                return ValueTask.FromResult<System.Collections.Immutable.ImmutableArray<GameInstallation>>(
                    [new("old", [], GameInstallSource.Disc), new("new", [], GameInstallSource.Steam)]);
            }, TimeSpan.Zero, default).GetAwaiter().GetResult();
            Equal(2, attempts);
            Equal("new", changed.DataPath);
        });

        Check("Player name validation and recovery use portable launcher rules", () =>
        {
            Equal<string?>(null, SetupPlayer.NameProblem("^2Ranger"));
            Equal(true, SetupPlayer.NameProblem("Bad;name") is not null);
            Equal(LaunchRecoveryKind.Folder, LaunchRecovery.Classify("old", false, false, "error").Kind);
            Equal(LaunchRecoveryKind.MissingGame, LaunchRecovery.Classify("old", true, false, "error").Kind);
            var gone = LaunchRecovery.Classify("old", false, true, "error", ["main/iw_04.iwd"]);
            Equal(new LaunchRecovery(LaunchRecoveryKind.Files,
                "This file is missing: main/iw_04.iwd. Copy it from your disc or let Steam verify the game, then check again.", "old"), gone);
            Equal(LaunchRecoveryKind.Folder, LaunchRecovery.Classify("old", false, true, "error", []).Kind);
            Equal("error", LaunchRecovery.Classify("old", true, true, "error").Message);
        });

        Check("Replacing a CD key preserves the stored key until confirmation", () =>
        {
            var storage = new MemoryPlatform("home");
            var secrets = new TestSecrets();
            var setup = new SetupSession(new ArchiveChoices { Complete = true }, storage, secrets,
                "old", true, true, SetupStep.Key);
            Equal(true, setup.KeyReady(""));
            setup.ReplaceKey();
            Equal(false, setup.KeyReady(""));
            Equal(false, setup.ContinueAsync("bad").AsTask().GetAwaiter().GetResult());
            Equal<string?>(null, secrets.Saved);
            Equal(true, setup.ContinueAsync("0000-0000-0000-0000-86d3").AsTask().GetAwaiter().GetResult());
            Equal("86D3", SetupSession.KeyTail(secrets.Saved));
            Equal(SetupStep.Personalize, setup.Step);
        });
    }

    private sealed class ArchiveChoices : IGameFiles
    {
        public bool Complete { get; set; }
        public bool IsRegularFile(string root, string path) => root == "old" || (root == "new" && Complete);
    }

    private sealed class TestSecrets : ISecretStore
    {
        public string? Saved { get; private set; }
        public ValueTask<string?> ReadAsync(string name, CancellationToken cancellationToken) => ValueTask.FromResult(Saved);
        public ValueTask WriteAsync(string name, string? value, CancellationToken cancellationToken)
        {
            Saved = value;
            return ValueTask.CompletedTask;
        }
    }

    private sealed class ProfileTree(string players) : IWindowsProfileFiles
    {
        internal List<string> ReadPaths { get; } = [];
        private readonly string[] paths = [
            "Tessa/config_mp.cfg", "taylor/backup/config_mp.cfg", "taylor/config_mp.cfg",
            "Tessa/Raptr/config_mp-old.cfg.bak", "Tessa/ignored.cfg", "taylor/other/config_mp.cfg",
            "Tessa/config_sp.cfg", "active.txt"
        ];

        public bool IsDirectory(string root, string path) =>
            paths.Any(file => (players + "/" + file).StartsWith(path + "/", StringComparison.Ordinal));
        public bool IsRegularFile(string root, string path) => paths.Any(file => players + "/" + file == path);
        public IEnumerable<string> EnumerateNames(string root, string path) => paths
            .Select(file => players + "/" + file).Where(file => file.StartsWith(path + "/", StringComparison.Ordinal))
            .Select(file => file[(path.Length + 1)..].Split('/')[0]).Distinct(StringComparer.Ordinal);
        public byte[]? ReadPrefix(string root, string path, int maximumBytes)
        {
            ReadPaths.Add(path);
            return path == players + "/active.txt" ? "Tessa\n"u8.ToArray() : null;
        }
    }

    private static ConfigImportSession SetupConfigReview(string text)
    {
        var catalog = new ConfigImportCatalogAdapter(ConfigCatalog.LoadBundled());
        var bundle = new ConfigImportBundle(new(ConfigImportSourceKind.Paste), "setup.cfg",
            [new("setup.cfg", new ConfigDocument(Encoding.UTF8.GetBytes(text), ConfigDialect.Stock))], []);
        return new(bundle, ConfigDialect.Stock, catalog, "Main", ConfigImportPlatform.Windows, ConfigImportPlatform.Windows);
    }
}
