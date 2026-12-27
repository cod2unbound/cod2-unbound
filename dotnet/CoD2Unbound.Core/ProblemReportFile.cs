using System.Collections.Immutable;
using System.IO.Compression;
using System.Text;
using System.Text.Json;

namespace CoD2Unbound.Core;

/// <summary>What the launcher knows that the gatherer can't read from a file.</summary>
/// <param name="Home">The launcher's own folder: launcher, hosting and main are in it.</param>
/// <param name="Details">What Copy Version Info copies; its first line is the release.</param>
public sealed record ProblemReportInput(string Home, ProblemReportOwner Owner, string DataPath, string Details, bool KeyStored);

/// <summary>A save that failed, for one of the sheet's three reasons.</summary>
public sealed class ProblemReportException(string message) : IOException(message);

/// <summary>
/// Save Problem Report…: gathers, blanks, writes and checks the ZIP. Files are read and blanked one at a time and only
/// blanked text is kept, so nothing unblanked is ever written anywhere. The Mac's twin is ProblemReportBuilder. The CD
/// key is in the PC's credential store and the launch file of a running game; neither is on the list of what is read.
/// </summary>
public static class ProblemReportBuilder
{
    /// <summary>The most that is read of one log: a session log's own limit.</summary>
    public const int LogLimit = GameSessionLog.FileLimit;
    private const int SettingsLimit = 4 * 1024 * 1024;

    /// <summary>Returns the saved file's size. The unfinished file is beside <paramref name="target"/> under another name and
    /// is removed on failure or cancellation; a file already at the target is replaced only by a report that read back
    /// correctly. An empty file there is the one Windows' save dialog made, and goes too.</summary>
    public static int Save(ProblemReportInput input, string target, DateTimeOffset now, Action<int>? progress = null,
        Func<string, long?>? freeSpace = null, Func<string, byte[]>? readBack = null, CancellationToken cancellationToken = default)
    {
        bool saved = false;
        try
        {
            byte[] archive = Gather(input, now, progress, cancellationToken);
            progress?.Invoke(3);
            Write(archive, target, progress, freeSpace ?? FreeSpace, readBack ?? File.ReadAllBytes, cancellationToken);
            saved = true;
            return archive.Length;
        }
        finally
        {
            if (!saved)
                Discard(target, onlyEmpty: true);
        }
    }

    private sealed record Log(string Path, string File);

    public static byte[] Gather(ProblemReportInput input, DateTimeOffset now, Action<int>? progress = null, CancellationToken cancellationToken = default)
    {
        var home = new ReportFolder(input.Home);
        progress?.Invoke(0);
        // What must be blanked is read first: every loadout's name and every password in a config.
        var servers = HostedServers(home);
        string[] profiles = home.Folders("main/players");
        var configs = profiles.Select(profile => (Profile: profile, File: $"main/players/{profile}/config_mp.cfg")).Where(entry => home.Has(entry.File)).ToArray();
        var serverConfigs = servers.Select(server => (Server: server, File: $"hosting/servers/{server.Id}/main/{HostingConfig.ConfigName}"))
            .Where(entry => home.Has(entry.File)).ToArray();
        const string settings = "launcher/" + GameSettingsStorage.FileName, serverList = "hosting/hosted-servers.json";
        List<string> names = [], secrets = [.. servers.SelectMany(server => server.Passwords)];
        foreach (string text in configs.Select(entry => entry.File).Append("main/config_mp.cfg").Select(home.Text).OfType<string>().Append(AdvancedOptions(home, settings)))
        {
            secrets.AddRange(ProblemReportBlanker.Passwords(text));
            names.AddRange(ProblemReportBlanker.Names(text));
        }
        secrets.AddRange(serverConfigs.Select(entry => home.Text(entry.File)).OfType<string>().SelectMany(ProblemReportBlanker.Passwords));

        // The logs there are now; a game or server that is running keeps writing its own.
        var gameLogs = SessionLogs(home, "launcher/logs", "logs/game/").ToArray();
        string[] updateLogs = home.Files("launcher/logs/updates", name => name.EndsWith(".log", StringComparison.OrdinalIgnoreCase));
        // What the game kept of the minute before an error, a crash or a freeze (src/PC/qcommon/last_minute.c).
        var lastMinutes = home.Files("launcher/logs", name => name.StartsWith("last-minute-", StringComparison.OrdinalIgnoreCase) && name.EndsWith(".log", StringComparison.OrdinalIgnoreCase))
            .Select(name => new Log("logs/last-minute/" + name, "launcher/logs/" + name)).ToArray();
        string[] crashes = home.Files("", WindowsCrashReport.IsReportName);
        // A log written without the launcher's filter can still hold a password that only the console saw.
        foreach (string file in gameLogs.Concat(lastMinutes).Concat(servers.SelectMany(server => SessionLogs(home, $"hosting/servers/{server.Id}/logs", ""))).Select(log => log.File)
            .Concat(updateLogs.Select(name => "launcher/logs/updates/" + name)).Concat(crashes))
        {
            cancellationToken.ThrowIfCancellationRequested();
            if (home.End(file, LogLimit) is { } end)
                secrets.AddRange(GameSessionLog.PasswordsSetIn(end.Text));
        }

        var blanker = new ProblemReportBlanker(input.Owner, secrets, names);
        List<string> files = [], shortened = [], unread = [], withheld = [];
        var used = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { ProblemReportWords.AboutName };
        using var output = new MemoryStream();
        using (var zip = new ZipArchive(output, ZipArchiveMode.Create, leaveOpen: true))
        {
            var logs = gameLogs.ToList();
            // One folder name for each server, for its logs and its config.
            var folders = new Dictionary<string, string>(StringComparer.Ordinal);
            foreach (var server in servers)
            {
                string start = blanker.Component(server.Name, "Server"), folder = start;
                for (int number = 2; folders.Values.Contains(folder, StringComparer.OrdinalIgnoreCase); number++)
                    folder = $"{start} {number}";
                folders[server.Id] = folder;
                logs.AddRange(SessionLogs(home, $"hosting/servers/{server.Id}/logs", $"logs/servers/{folder}/"));
            }
            logs.AddRange(lastMinutes);
            logs.AddRange(updateLogs.Select(name => new Log("logs/updates/" + name, "launcher/logs/updates/" + name)));

            progress?.Invoke(1);
            Add("facts.txt", blanker.Text(Facts(input)), now);
            foreach (string name in new[] { GameEdition.Cod2x, GameEdition.Original }.Select(WindowsGraphicsProbe.FileName).Where(home.Has))
                // The record's own format allows plain words and numbers only.
                AddOrList("graphics/" + name, name, bytes => WindowsGraphicsProbe.Read(new MemoryStream(bytes))?.Text);
            AddOrList("settings/" + GameSettingsStorage.FileName, settings, Json);
            foreach (var (profile, file) in configs)
                AddOrList($"settings/loadouts/{blanker.Component(profile, "Loadout")}/config_mp.cfg", file, bytes => blanker.Config(ReportFolder.Decode(bytes)));
            AddOrList("settings/hosting/hosted-servers.json", serverList, Json);
            foreach (var (server, file) in serverConfigs)
                AddOrList($"settings/hosting/{folders[server.Id]}/{HostingConfig.ConfigName}", file, bytes => blanker.ServerConfig(ReportFolder.Decode(bytes)));

            progress?.Invoke(2);
            foreach (var log in logs)
            {
                cancellationToken.ThrowIfCancellationRequested();
                if (home.End(log.File, LogLimit) is not { } end)
                {
                    unread.Add(Unique(log.Path));
                    continue;
                }
                if (Add(log.Path, blanker.Log(end.Text, cancellationToken), home.Modified(log.File)) is { } path && end.Cut)
                    shortened.Add(path);
            }
            foreach (string name in crashes)
                // Checked again as before sending one: its format has room for nothing private. An older or damaged one is blanked as a log.
                AddOrList("logs/crash/" + name, name, bytes =>
                    WindowsCrashReport.Parse([.. bytes], [input.Owner.UserName, input.Owner.ComputerName]) ??
                    blanker.Log(Encoding.UTF8.GetString(bytes), cancellationToken));

            var contents = new ProblemReportContents(blanker.Counts, [.. files])
            {
                Shortened = [.. shortened], Unread = [.. unread], Withheld = [.. withheld]
            };
            WriteEntry(ProblemReportWords.AboutName, ProblemReportWords.About(ProblemReportPlatform.Windows, ProblemReportWords.Stamp(now),
                input.Details.Split('\n')[0], "", contents), now);

            string? Json(byte[] bytes)
            {
                try { return blanker.Json(bytes); }
                catch (JsonException) { return null; }
            }

            // Two servers may share a name, and two names may blank to one.
            string Unique(string path)
            {
                string result = path;
                int dot = path.LastIndexOf('.');
                for (int number = 2; !used.Add(result); number++)
                    result = $"{path[..dot]} {number}{path[dot..]}";
                return result;
            }

            string? Add(string path, string text, DateTimeOffset modified)
            {
                cancellationToken.ThrowIfCancellationRequested();
                path = Unique(path);
                if (ProblemReportBlanker.CarriesKey(text))
                {
                    withheld.Add(path);
                    return null;
                }
                WriteEntry(path, text, modified);
                files.Add(path);
                return path;
            }

            void AddOrList(string path, string file, Func<byte[], string?> blank)
            {
                if (!home.Has(file))
                    return;
                if (home.Read(file, SettingsLimit) is { } bytes && blank(bytes) is { } text)
                    Add(path, text, home.Modified(file));
                else
                    unread.Add(Unique(path));
            }

            void WriteEntry(string path, string text, DateTimeOffset modified)
            {
                var entry = zip.CreateEntry(path);
                // A ZIP can't hold a year before 1980.
                entry.LastWriteTime = modified.Year is >= 1980 and <= 2107 ? modified : now;
                using var stream = entry.Open();
                stream.Write(Encoding.UTF8.GetBytes(text));
            }
        }
        return output.ToArray();
    }

    private static IEnumerable<Log> SessionLogs(ReportFolder home, string folder, string path) =>
        home.Files(folder, name => name.StartsWith("engine-", StringComparison.OrdinalIgnoreCase) && name.EndsWith(".log", StringComparison.OrdinalIgnoreCase))
            .Take(GameSessionLog.SessionLimit).Select(name => new Log(path + name, $"{folder}/{name}"));

    /// <summary><c>facts.txt</c>: what Copy Version Info copies, then the game files as they are now.</summary>
    private static string Facts(ProblemReportInput input)
    {
        var sizes = GameArchives.Required.Select(name =>
        {
            var file = input.DataPath.Length == 0 ? null : new FileInfo(Path.Join(input.DataPath, name));
            try { return (Name: name, Size: file is { Exists: true } ? file.Length : (long?)null); }
            catch (IOException) { return (name, null); }
        }).ToArray();
        List<string> lines = [input.Details.TrimEnd('\n'), $"CD key stored: {(input.KeyStored ? "yes" : "no")}", "",
            "Game folder: " + (input.DataPath.Length == 0 ? "not chosen" : input.DataPath),
            FormattableString.Invariant($"Game archives: {sizes.Count(entry => entry.Size is not null)} of {sizes.Length}"),
            .. sizes.Select(entry => entry.Name + ": " + (entry.Size is { } size ? FormattableString.Invariant($"{size} bytes") : "missing"))];
        return string.Join('\n', lines) + "\n";
    }

    private sealed record Server(string Id, string Name, string[] Passwords);

    private static Server[] HostedServers(ReportFolder home)
    {
        try
        {
            if (home.Read("hosting/hosted-servers.json", SettingsLimit) is not { } bytes)
                return [];
            using var list = JsonDocument.Parse(bytes);
            return list.RootElement.ValueKind != JsonValueKind.Array ? [] :
                [.. list.RootElement.EnumerateArray().Where(server => server.ValueKind == JsonValueKind.Object && MediaName.SafeComponent(Value(server, "id")))
                    .Select(server => new Server(Value(server, "id"), Value(server, "name"),
                        // The config holds a password without its spaces and quotes, so both forms are looked for.
                        [.. new[] { Value(server, "joinPassword"), Value(server, "adminPassword") }.SelectMany(saved => new[] { saved, HostingConfig.Password(saved) })]))
                    .DistinctBy(server => server.Id, StringComparer.OrdinalIgnoreCase)];
        }
        catch (JsonException) { return []; }

        static string Value(JsonElement server, string name) =>
            server.TryGetProperty(name, out var value) && value.ValueKind == JsonValueKind.String ? value.GetString()! : "";
    }

    private static string AdvancedOptions(ReportFolder home, string settings)
    {
        try { return home.Read(settings, SettingsLimit) is { } bytes ? GameSettingsJson.Decode(bytes).Advanced : ""; }
        catch (Exception error) when (error is JsonException or FormatException or InvalidOperationException) { return ""; }
    }

    // Saving.

    private static long? FreeSpace(string folder)
    {
        try { return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(folder))!).AvailableFreeSpace; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException) { return null; }
    }

    /// <summary>A failed write as the sheet says it. The full disk and quota codes are Windows' own, and Unix's for the tests' sake.</summary>
    public static ProblemReportException Failure(Exception error, string target, long bytes)
    {
        string folder = Path.GetDirectoryName(Path.GetFullPath(target))!;
        if ((error.HResult & 0xffff) is 112 or 39 or 1295 || (!OperatingSystem.IsWindows() && error.HResult is 28))
            return new(NoSpace(folder, bytes));
        return new(ProblemReportWords.CannotWrite(FolderName(folder)));
    }

    private static string NoSpace(string folder, long bytes)
    {
        string root = Path.GetPathRoot(folder)!.TrimEnd('\\');
        return ProblemReportWords.NoSpace(ProblemReportPlatform.Windows, root.EndsWith(':') ? $"drive {root}" : root, bytes);
    }

    /// <summary>A folder by its own name, a drive's top folder by its letter.</summary>
    public static string FolderName(string folder) =>
        Path.GetFileName(Path.TrimEndingDirectorySeparator(folder)) is { Length: > 0 } name ? name : folder;

    private static void Write(byte[] archive, string target, Action<int>? progress, Func<string, long?> freeSpace, Func<string, byte[]> readBack,
        CancellationToken cancellationToken)
    {
        string folder = Path.GetDirectoryName(Path.GetFullPath(target))!;
        if (freeSpace(folder) < archive.Length)
            throw new ProblemReportException(NoSpace(folder, archive.Length));
        string partial = Path.Join(folder, $".problem-report-{Guid.NewGuid():N}.partial");
        bool created = false;
        try
        {
            using (var stream = new FileStream(partial, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                created = true;
                foreach (byte[] part in archive.Chunk(1 << 20))
                {
                    cancellationToken.ThrowIfCancellationRequested();
                    stream.Write(part);
                }
                stream.Flush(flushToDisk: true);
            }
            cancellationToken.ThrowIfCancellationRequested();
            progress?.Invoke(4);
            if (!Reads(partial, archive, readBack))
                throw new ProblemReportException(ProblemReportWords.CheckFailed);
            cancellationToken.ThrowIfCancellationRequested();
            File.Move(partial, target, overwrite: true);
            created = false;
        }
        catch (Exception error) when (error is (IOException or UnauthorizedAccessException) and not ProblemReportException)
        {
            throw Failure(error, target, archive.Length);
        }
        finally
        {
            if (created)
                Discard(partial);
        }
    }

    /// <summary>The same bytes, and every entry unpacks.</summary>
    private static bool Reads(string file, byte[] archive, Func<string, byte[]> readBack)
    {
        try
        {
            byte[] saved = readBack(file);
            if (!saved.AsSpan().SequenceEqual(archive))
                return false;
            using var zip = new ZipArchive(new MemoryStream(saved), ZipArchiveMode.Read);
            foreach (var entry in zip.Entries)
            {
                using var stream = entry.Open();
                stream.CopyTo(Stream.Null);
            }
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException) { return false; }
    }

    private static void Discard(string file, bool onlyEmpty = false)
    {
        try
        {
            if (!onlyEmpty || new FileInfo(file) is { Exists: true, Length: 0 })
                File.Delete(file);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException) { }
    }

    /// <summary>The launcher's folder, read without following a link in it or leaving it.</summary>
    private sealed class ReportFolder(string root)
    {
        public bool Has(string relative)
        {
            if (Safe(relative) is not { } path)
                return false;
            return File.Exists(path);
        }

        public string[] Folders(string relative) =>
            Safe(relative) is { } path && Directory.Exists(path) ? Names(new DirectoryInfo(path).EnumerateDirectories(), _ => true) : [];

        /// <summary>The files with a name that fits, newest name first: a session log's name starts with its time.</summary>
        public string[] Files(string relative, Func<string, bool> fits) =>
            Safe(relative) is { } path && Directory.Exists(path) ? [.. Names(new DirectoryInfo(path).EnumerateFiles(), fits).Reverse()] : [];

        private static string[] Names(IEnumerable<FileSystemInfo> entries, Func<string, bool> fits)
        {
            try { return [.. entries.Where(entry => !entry.Attributes.HasFlag(FileAttributes.ReparsePoint) && fits(entry.Name)).Select(entry => entry.Name).Order(StringComparer.Ordinal)]; }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return []; }
        }

        public DateTimeOffset Modified(string relative) => File.GetLastWriteTime(Path.Join(root, relative));

        public string? Text(string relative) => Read(relative, SettingsLimit) is { } bytes ? Decode(bytes) : null;

        public byte[]? Read(string relative, int limit) => Use(relative, stream =>
        {
            if (stream.Length > limit)
                return null;
            byte[] bytes = new byte[(int)stream.Length];
            return bytes[..stream.ReadAtLeast(bytes, bytes.Length, throwOnEndOfStream: false)];
        });

        /// <summary>A log's last bytes, from a whole line on, and whether something before them was left out.</summary>
        public (string Text, bool Cut)? End(string relative, int limit)
        {
            bool cut = false;
            byte[]? bytes = Use(relative, stream =>
            {
                cut = stream.Length > limit;
                stream.Seek(cut ? stream.Length - limit : 0, SeekOrigin.Begin);
                byte[] end = new byte[(int)Math.Min(limit, stream.Length)];
                return end[..stream.ReadAtLeast(end, end.Length, throwOnEndOfStream: false)];
            });
            if (bytes is null)
                return null;
            var text = bytes.AsSpan();
            return (Encoding.UTF8.GetString(cut ? text[(text.IndexOf((byte)'\n') + 1)..] : text), cut);
        }

        /// <summary>The engine writes its configs in Windows' Latin letters; the launcher writes a server's in UTF-8.</summary>
        public static string Decode(byte[] bytes)
        {
            try { return new UTF8Encoding(false, throwOnInvalidBytes: true).GetString(bytes); }
            catch (DecoderFallbackException) { return Encoding.Latin1.GetString(bytes); }
        }

        private byte[]? Use(string relative, Func<FileStream, byte[]?> read)
        {
            if (!Has(relative))
                return null;
            try
            {
                // A running game still holds its log open.
                using var stream = new FileStream(Path.Join(root, relative), FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                return read(stream);
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException) { return null; }
        }

        private string? Safe(string relative)
        {
            string path = root;
            foreach (string part in relative.Split('/', StringSplitOptions.RemoveEmptyEntries))
            {
                path = Path.Join(path, part);
                if (!MediaName.SafeComponent(part) || (File.Exists(path) || Directory.Exists(path)) && File.GetAttributes(path).HasFlag(FileAttributes.ReparsePoint))
                    return null;
            }
            return path;
        }
    }
}
