using System.Collections.Immutable;
using System.IO.Compression;
using System.Runtime.InteropServices;
using System.Text;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux;

/// <summary>A local snapshot. Only an explicit save reads structured game diagnostics.
/// There is no submission service.</summary>
internal sealed class LinuxProblemReport
{
    private const string Editions = "CoD2x " + Cod2xFiles.Version + " · Original 1.3";
    private const string Renderer = "DXVK Native · Vulkan";
    private const string SettingsName = "settings/launcher.txt";
    private readonly string settingsText, archiveText;
    private readonly string? home;

    internal string Details { get; }
    internal ImmutableDictionary<ReportFact, string> Facts { get; }
    internal PlayerReport Draft => new() { Facts = Facts };

    private LinuxProblemReport(ImmutableDictionary<ReportFact, string> facts, string settings, string archives, string? home)
    {
        Facts = facts;
        settingsText = settings;
        archiveText = archives;
        this.home = home;
        Details = string.Join('\n', Enum.GetValues<ReportFact>().Where(facts.ContainsKey)
            .Select(fact => $"{PlayerReport.Title(fact)} {facts[fact]}"));
    }

    internal static LinuxProblemReport Create(string version, GameSettings settings, GameFilesResult? check = null,
        string? adapter = null, Version? kernel = null, Architecture? architecture = null, string? home = null)
    {
        kernel ??= Environment.OSVersion.Version;
        string processor = (architecture ?? RuntimeInformation.ProcessArchitecture).ToString().ToLowerInvariant();
        string system = $"Linux {kernel.ToString(kernel.Build < 0 ? 2 : 3)} · {processor}";
        string gpu = UsageFacts.SafeGraphics(adapter);
        string resolution = DisplayResolution.TryParse(settings.Resolution, out var size)
            ? LauncherText.Resolution(size.ToString()) : "Unavailable";
        string mode = settings.Fullscreen switch
        {
            "exclusive" => "full screen", "borderless" => "borderless", "windowed" => "windowed", _ => "unknown mode"
        };
        var facts = ImmutableDictionary.CreateBuilder<ReportFact, string>();
        Add(ReportFact.App, (UsageEvent.Version(version) ?? "unknown") + " for Linux");
        Add(ReportFact.Games, Editions);
        Add(ReportFact.System, system);
        Add(ReportFact.Graphics, gpu == "unknown" ? Renderer : $"{Renderer} · {gpu}");
        Add(ReportFact.Window, $"{resolution} {mode}");
        return new(facts.ToImmutable(), SelectedSettings(settings), Archives(check), home);

        void Add(ReportFact fact, string value)
        {
            if (PlayerReport.Fact(value) is { } clean)
                facts.Add(fact, clean);
        }
    }

    // Only the fact selections are editable. A pasted or stale value cannot replace a current fact.
    internal (PlayerReport Report, ImmutableDictionary<ReportWords, string> Problems) Preview(PlayerReport draft)
    {
        var selected = Facts.RemoveRange(Facts.Keys.Except(draft.Facts.Keys));
        return (draft with { Facts = selected }).Cleaned();
    }

    // This text is the entire clipboard payload. Exclude the online issue's
    // service-specific title and introduction. A local preview is never posted.
    internal (PlayerReport Clean, string? Text, ImmutableDictionary<ReportWords, string> Problems) ReviewDescription(PlayerReport draft)
    {
        var (clean, problems) = Preview(draft);
        if (!problems.IsEmpty) return (clean, null, problems);
        var parts = clean.Issue().Parts.Select(part => $"{part.Title}\n{part.Text}");
        string text = string.Join("\n\n", parts);
        if (ProblemReportBlanker.CarriesKey(text))
            return (Draft, null, problems.Add(ReportWords.What, "Remove private information before continuing."));
        return (clean, text, problems);
    }

    private static string SelectedSettings(GameSettings settings)
    {
        string edition = settings.Engine switch
        {
            GameEdition.Original => "Original 1.3", GameEdition.Cod2x => "CoD2x", _ => "Unknown"
        };
        string fps = settings.Fps switch
        {
            0 => "unlimited", > 0 and <= 1000 => FormattableString.Invariant($"{settings.Fps} fps"), _ => "unknown"
        };
        return $"Selected game  {edition}\nFrame limit  {fps}\nVertical sync  {On(settings.Vsync)}\n" +
            $"Raw mouse input  {On(settings.RawMouse)}\nMatch summaries  {On(settings.MatchSummariesEnabled)}\n";

        static string On(bool enabled) => enabled ? "on" : "off";
    }

    private static string Archives(GameFilesResult? check)
    {
        if (check is null || check.Files.IsDefault || check.Damaged.IsDefault)
            return "No game file check result is available.\n";
        // Only the known archive names can be printed. Never print the folder or player-added names.
        var lines = new List<string> { "Last game file check" };
        foreach (string name in GameArchives.Required)
        {
            var file = check.Files.FirstOrDefault(item => StringComparer.OrdinalIgnoreCase.Equals(item.Name, name));
            string result = file is null ? "missing" : file.Bytes < 0 ? "size unavailable" :
                FormattableString.Invariant($"{file.Bytes} bytes");
            if (check.Damaged.Contains(name, StringComparer.OrdinalIgnoreCase))
                result += " · damaged";
            lines.Add($"{name}  {result}");
        }
        return string.Join('\n', lines) + "\n";
    }

    internal byte[] Gather(DateTimeOffset now) => Gather(now, []);

    private byte[] Gather(DateTimeOffset now, IReadOnlyList<(string Name, string Text)> minutes)
    {
        using var buffer = new MemoryStream();
        using (var zip = new ZipArchive(buffer, ZipArchiveMode.Create, leaveOpen: true))
        {
            Add(ProblemReportWords.AboutName,
                $"CoD2 Unbound problem report, {ProblemReportWords.Stamp(now)}\n{ProblemReportWords.Message}\n\n" +
                "facts.txt contains versions, requested display settings and the last game file check, if available.\n" +
                $"{SettingsName} lists selected launcher settings.\n" +
                $"Included {minutes.Count} of up to 5 last-minute records in logs/last-minute/.\n" +
                "These cover game start time (UTC), state, frame and network statistics, and error categories.\n" +
                "The report excludes session logs, credentials, local folder paths, player names, custom options and your written description.\n");
            Add("facts.txt", Details + "\n\n" + archiveText);
            Add(SettingsName, settingsText);
            foreach (var (name, text) in minutes) Add(name, text);

            void Add(string name, string text)
            {
                if (ProblemReportBlanker.CarriesKey(text))
                    throw new ProblemReportException("The report contains private information and could not be saved.");
                var entry = zip.CreateEntry(name);
                if (now.Year is >= 1980 and <= 2107)
                    entry.LastWriteTime = now;
                using var output = entry.Open();
                output.Write(Encoding.UTF8.GetBytes(text));
            }
        }
        return buffer.ToArray();
    }

    // The picker supplies a new local file name. Check the private copy before making it visible.
    internal async Task<int> SaveAsync(string target, DateTimeOffset now, CancellationToken cancellationToken = default)
    {
        cancellationToken.ThrowIfCancellationRequested();
        if (!Path.IsPathFullyQualified(target) || !target.EndsWith(".zip", StringComparison.OrdinalIgnoreCase))
            throw new ProblemReportException("Choose a local ZIP file for the report.");
        string name = Path.GetFileName(target);
        using var parent = LinuxGameFiles.OpenDirectory(Path.GetDirectoryName(target)!);
        string folder = LinuxGameFiles.Descriptor(parent);
        string leaf = $".problem-report-{Guid.NewGuid():N}.partial";
        string pending = Path.Join(folder, leaf);
        byte[] archive = await Task.Run(() => Gather(now, LinuxLastMinute.Read(home, cancellationToken)),
            cancellationToken).ConfigureAwait(false);
        bool owned = false;
        try
        {
            using (var output = LinuxGameFiles.CreatePrivateFile(pending, FileShare.None))
            {
                owned = true;
                await output.WriteAsync(archive, cancellationToken).ConfigureAwait(false);
                output.Flush(flushToDisk: true);
            }
            using (var input = LinuxGameFiles.Open(parent, leaf))
            {
                var saved = new byte[archive.Length];
                await input.ReadExactlyAsync(saved, cancellationToken).ConfigureAwait(false);
                if (!archive.AsSpan().SequenceEqual(saved) || input.ReadByte() != -1)
                    throw new ProblemReportException(ProblemReportWords.CheckFailed);
                using var zip = new ZipArchive(new MemoryStream(saved), ZipArchiveMode.Read);
                foreach (var entry in zip.Entries)
                {
                    using var stream = entry.Open();
                    await stream.CopyToAsync(Stream.Null, cancellationToken).ConfigureAwait(false);
                }
            }
            cancellationToken.ThrowIfCancellationRequested();
            File.Move(pending, Path.Join(folder, name), overwrite: false);
            owned = false;
            return archive.Length;
        }
        finally { if (owned) File.Delete(pending); }
    }
}
