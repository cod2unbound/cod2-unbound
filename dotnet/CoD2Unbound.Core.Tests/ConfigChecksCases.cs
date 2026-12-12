using System.Collections.Immutable;
using System.Text;

namespace CoD2Unbound.Core.Tests;

internal static partial class Program
{
    private static void ConfigChecksCases()
    {
        var catalog = ConfigCatalog.LoadBundled();
        var rules = ConfigRules.LoadBundled();
        Check("Checker masks command and assignment passwords in the preview", () =>
        {
            var input = ImportBytes("password direct-secret\nseta rcon_password \"assignment-secret\"\n");
            var report = Sync(ConfigChecker.CheckAsync(input, ConfigDialect.Cod2x, null, catalog, rules));
            Sequence(new[] { "password \"••••••••\"", "seta rcon_password \"••••••••\"" },
                report.Show(new HashSet<int>()).Select(line => line.Text));
            Sequence(input, report.Bytes);
        });
        Check("Checker masks passwords in the preview and preserves private output bytes", () =>
        {
            string unreadable = "bind F8 \"say " + new string('x', 4081) + "\"";
            string source = ("""
                password audit-direct
                "password" "audit-quoted words"
                set password audit-set
                seta "rconpassword" "audit-seta words"
                sets g_password audit-sets words
                setu password audit-setu
                bind F9 "rcon login audit-bind"
                seta loginScript "password audit-stored"
                seta carrier "password audit-embedded"
                password audit-first; seta snaps "99"; rconpassword "audit-last"
                password "audit-open-quote
                seta firstValue "audit-copied-é"
                setfromdvar nextValue firstValue
                setfromdvar password nextValue
                """ + "\n" + unreadable + "\n").Replace("\n", "\r\n", StringComparison.Ordinal);
            ImmutableArray<byte> input = [.. ConfigDocument.Encode(source)];
            foreach (var dialect in new[] { ConfigDialect.Stock, ConfigDialect.Cod2x })
            {
                var report = Sync(ConfigChecker.CheckAsync(input, dialect, null, catalog, rules));
                var copy = new ConfigCheckCopy(report);
                Sequence(input, copy.Bytes);
                var fix = report.Findings.Single(item => item.Line == 10 && item.Fix?.Replacement is not null);
                var remove = report.Findings.First(item => item.Line == 15 && item.Fix?.Label == "Remove");
                Equal(false, report.Lines.Any(line => line.Text.Contains("audit-", StringComparison.Ordinal)));
                Equal(false, report.Lines[14].Text.Contains(unreadable, StringComparison.Ordinal));
                Equal(false, report.Findings.Any(item => item.ToString().Contains("audit-", StringComparison.Ordinal)));
                Equal("Anyone you share this file with would see it.", report.Findings.First(item => item.Line == 1).Detail);
                copy.Fix(fix.Id);
                var preview = copy.Lines(markedOnly: false);
                Equal(false, preview.Any(line => line.Text.Contains("audit-", StringComparison.Ordinal)));
                Equal(true, preview[9].Text.Contains("rconpassword", StringComparison.Ordinal));
                var limit = dialect == ConfigDialect.Stock ? "30" : "40";
                Equal(true, preview[9].Text.Contains($"snaps \"{limit}\"", StringComparison.Ordinal));
                string fixedSource = source.Replace("; seta snaps \"99\"", $";seta snaps \"{limit}\"", StringComparison.Ordinal);
                ImmutableArray<byte> expected = [.. ConfigDocument.Encode(fixedSource)];
                Sequence(expected, copy.Bytes);
                Sequence(expected, ConfigDocument.Encode(Encoding.Latin1.GetString(copy.Bytes.AsSpan())));
                var review = Sync(new ConfigImportLoader(new ConfigImportCatalogAdapter(catalog))
                    .LoadAsync(new ConfigImportInput.Paste(copy.Bytes), dialect));
                Sequence(expected, review.Files.Single().Document.Serialized);
                copy.Fix(remove.Id);
                Sequence(ConfigDocument.Encode(fixedSource.Replace(unreadable + "\r\n", "", StringComparison.Ordinal)), copy.Bytes);
            }
        });
        Check("Checker shows an open quote on a numeric setting and masks an unreadable bind", () =>
        {
            var input = ImportBytes("seta sensitivity \"5\nbind invalid-key \"password audit-malformed\n");
            var report = Sync(ConfigChecker.CheckAsync(input, ConfigDialect.Stock, null, catalog, rules));
            Equal("seta sensitivity \"5", report.Lines[0].Text);
            Equal("\"••••••••\"", report.Lines[1].Text);
            Sequence(input, new ConfigCheckCopy(report).Bytes);
        });
        Check("Checker Fix All keeps custom variables and their vstr binds", () =>
        {
            const string helper = "seta sensitivty \"say ready\"\nseta kit_help \"vstr SENSITIVTY\"\nbind F5 \"vstr kit_help\"\n";
            var report = Sync(ConfigChecker.CheckAsync(ImportBytes(helper + "seta sensitivity 2\nseta sensitivity 3\n"),
                ConfigDialect.Cod2x, null, catalog, rules));
            var copy = new ConfigCheckCopy(report);
            copy.FixAll();
            Sequence(ImportBytes(helper + "seta sensitivity 3\n"), copy.Bytes);
        });
        Check("Checker leaves referenced custom assignments alone and offers manual fixes for unused names", () =>
        {
            const string input = """
                seta cl_maxpakets "vstr zoom_in"
                seta zoom_in "cg_fov 65; vstr zoom_out"
                seta zoom_out "cg_fov 80"
                bind MOUSE3 "vstr CL_MAXPAKETS"
                seta middle "1"
                toggle middle 1 2 3
                seta direct_alias "wait 1"
                vstr direct_alias
                seta alternate "weapnext"
                seta helper "alternate"
                bind F7 "toggle z_cycle 0 1"
                seta z_cycle "0"
                seta r_vsync "0"
                seta cl_maxpacets "95"
                seta snaps "99"
                """;
            foreach (var dialect in new[] { ConfigDialect.Stock, ConfigDialect.Cod2x })
            {
                var report = Sync(ConfigChecker.CheckAsync(ImportBytes(input), dialect, null, catalog, rules));
                Equal(false, report.Findings.Any(item => item.Line is 1 or 2 or 3 or 5 or 7 or 9 or 12));
                Equal("Remove", report.Findings.Single(item => item.Line == 13).Fix?.Label);
                var typo = report.Findings.Single(item => item.Line == 14);
                Equal("Rename", typo.Fix?.Label);
                var copy = new ConfigCheckCopy(report);
                copy.FixAll();
                string limit = dialect == ConfigDialect.Stock ? "30" : "40";
                Sequence(ImportBytes(input.Replace("snaps \"99\"", $"snaps \"{limit}\"", StringComparison.Ordinal)), copy.Bytes);
                copy.Undo();
                copy.Fix(typo.Id);
                Sequence(ImportBytes(input.Replace("cl_maxpacets", "cl_maxpackets", StringComparison.Ordinal)), copy.Bytes);
            }
        });
        Check("Checker stages individual and bulk edits on a copy, then undoes byte for byte", () =>
        {
            var input = ImportBytes("seta cl_maxpackets 999\r\nseta com_maxfps 333\r\n");
            var rule = rules.Rulesets.First(item => item.Id == "public-cod2x").Id;
            var report = Sync(ConfigChecker.CheckAsync(input, ConfigDialect.Cod2x, rule, catalog, rules));
            var copy = new ConfigCheckCopy(report);
            Equal(true, copy.Fixable.Length > 0);
            var fix = copy.Fixable[0];
            copy.Fix(fix.Id);
            Equal(false, copy.Findings.Contains(fix));
            Equal(true, copy.Lines(markedOnly: true).Any(item => item.Id == fix.Line));
            copy.FixAll();
            Equal(true, copy.HasEdits);
            Equal(0, copy.Fixable.Length);
            Sequence(input, report.Bytes);
            copy.Undo();
            Sequence(input, copy.Bytes);
        });
        Check("Checker refuses a stream beyond the engine limit before parsing it", () =>
        {
            using var atLimit = new MemoryStream(new byte[65_535]);
            Equal(65_535, Sync(ConfigCheckCopy.ReadAsync(atLimit)).Length);
            using var overLimit = new MemoryStream(new byte[65_536]);
            try { Sync(ConfigCheckCopy.ReadAsync(overLimit)); }
            catch (ConfigImportException error) when (error.Failure == ConfigImportFailure.TooLarge) { return; }
            throw new InvalidDataException("Oversized input was accepted.");
        });
        Check("Checker export writes exact bytes and preserves an occupied destination", () =>
        {
            var folder = Directory.CreateTempSubdirectory("cod2-check-export-");
            string path = Path.Combine(folder.FullName, "checked.cfg");
            var report = Sync(ConfigChecker.CheckAsync([.. ConfigDocument.Encode("password \"sample-é\"; seta snaps 99\r\n")],
                ConfigDialect.Stock, null, catalog, rules));
            var copy = new ConfigCheckCopy(report);
            copy.Fix(report.Fixable.Single().Id);
            var bytes = ConfigDocument.Encode("password \"sample-é\";seta snaps \"30\"\r\n");
            try
            {
                ConfigCheckCopy.ExportAsync(path, copy.Bytes).GetAwaiter().GetResult();
                Sequence(bytes, File.ReadAllBytes(path));
                bool refused = false;
                try { ConfigCheckCopy.ExportAsync(path, ImportBytes("seta sensitivity 3")).GetAwaiter().GetResult(); }
                catch (IOException) { refused = true; }
                Equal(true, refused);
                Sequence(bytes, File.ReadAllBytes(path));
                Equal(1, folder.GetFiles().Length);
            }
            finally
            {
                File.Delete(path);
                folder.Delete();
            }
        });
        Check("History records a manual snapshot without rewriting the config or companion", () =>
        {
            var files = new FixtureProfileFiles();
            bool running = false;
            var studio = new ConfigStudioSession(files, ConfigDialect.Cod2x, () => running, TimeProvider.System);
            studio.Create("Main", "Main", new ConfigDocument(ImportBytes("seta sensitivity 2\r\n").AsSpan(), ConfigDialect.Cod2x));
            studio.Focus("Main");
            var current = studio.State.Current!;
            var creation = studio.State.History.Single();
            files.FailPath = ConfigPath;
            var snapshot = studio.SaveSnapshot(current);
            files.FailPath = null;
            Equal("Saved a snapshot", snapshot.Summary);
            Equal(ConfigHistorySource.You, snapshot.Source);
            Equal(true, snapshot.Before.Matches(current.Version));
            Equal(true, snapshot.After.Matches(current.Version));
            Sequence(new[] { snapshot.Id, creation.Id }, studio.State.History.Select(item => item.Id));
            Equal(false, ConfigHistoryFilters.HasEarlierRevision(creation, studio.State.History));
            Equal(true, ConfigHistoryFilters.HasEarlierRevision(snapshot, studio.State.History));
            Equal(true, ConfigHistoryFilter.You.Includes(ConfigHistorySource.Restore));
            Equal(false, ConfigHistoryFilter.Game.Includes(ConfigHistorySource.You));
            Equal(true, ConfigHistoryFilter.Imports.Includes(ConfigHistorySource.Import));
            Equal(false, ConfigHistoryFilter.Imports.Includes(ConfigHistorySource.Migration));
            studio.Mutate("Main", store => store.Update("Main", current.Document.SetSetting("sensitivity", "3"), current.Version,
                null, "Changed mouse speed"));
            ProfileRejects(ConfigProfileFailure.Conflict, () => studio.SaveSnapshot(current));
            Equal(1, ConfigDiff.Changes(snapshot.After, studio.State.Current!.Version, studio.Dialect, catalog).Length);
            Equal(0, ConfigDiff.Changes(snapshot.After, current.Version, studio.Dialect, catalog).Length);
            running = true;
            ProfileRejects(ConfigProfileFailure.GameRunning, () => studio.SaveSnapshot(current));
        });
        Check("Check-up selects a saved match and falls back to the latest after removal", () =>
        {
            var older = new MatchSummary
            {
                SchemaVersion = 1, EndedAt = "2026-11-21T12:00:00Z", EndReason = "disconnect",
                Map = "mp_toujane", Mode = "sd", DurationSeconds = 300, ServerAddress = "127.0.0.1:28960",
                RuleHints = System.Collections.Immutable.ImmutableDictionary<string, string>.Empty,
                FrameCount = 100, FrameTimeP50MS = 4, FrameTimeP99MS = 12, FrameTimeMaxMS = 190,
                FrameTimeHistogramLimitMS = 100, CapSampleFrames = 100, FramesUnderCap = 96, CapFPS = 250,
                PingSamples = 5, PingAverageMS = 25, PingMaximumMS = 31, PacketsReceived = 49, PacketsLost = 1,
                PacketLossPercent = 2, SnapshotsReceived = 5
            };
            var latest = older with { EndedAt = "2026-11-21T13:00:00Z", Map = "mp_carentan" };
            var selected = ConfigCheckupMatch.Select([older, latest], older.Id);
            Equal(older, selected.Shown);
            Equal(latest, selected.Latest);
            Equal(false, selected.RequestedMissing);
            Equal(25d, selected.Measurements.PingMS);
            Equal("Watch", selected.Connection().Status);
            Equal("Long pauses", selected.Movement().Status);
            var removed = ConfigCheckupMatch.Select([latest], older.Id);
            Equal(latest, removed.Shown);
            Equal(true, removed.RequestedMissing);
            Equal(null, ConfigCheckupMatch.Select([], null).Measurements.PingMS);
        });
    }
}
