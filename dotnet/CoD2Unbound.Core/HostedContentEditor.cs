using System.Collections.Immutable;

namespace CoD2Unbound.Core;

public sealed record HostedReplacement(string ServerId, string Source, HostedFile File, string Message)
{
    public string Title => $"Replace “{File.Name}” on this server?";
}

public sealed record HostedFilesEdit(HostedServer Server, HostedContent Content, HostingFileProblem? Problem = null,
    HostedReplacement? Replacement = null, string? Notice = null);

// The hosting adapter holds the same lease for these edits and for server starts.
public sealed class HostedContentEditor(HostingContentStore store)
{
    public HostedFilesEdit Add(HostedServer server, string home, HostedContent content, IEnumerable<string> sources, bool running)
    {
        foreach (string source in sources)
        {
            string name = Path.GetFileName(Path.TrimEndingDirectorySeparator(source));
            if (running)
                return new(server, content, new(HostingFileProblemKind.InUse, name));
            try
            {
                var file = store.Inspect(source);
                if (content.Files.FirstOrDefault(item => item.Id == file.Id) is { } there)
                    return new(server, content, Replacement: new(server.Id, source, file,
                        HostingContentStore.ReplaceMessage(file, source, there, home)));
                content = store.Place(home, content, file, source, null);
                server = ChooseMod(server, content, file);
            }
            catch (HostingFileException error) { return new(server, content, error.Problem); }
            catch (Exception error) when (FileError(error)) { return new(server, content, Notice: $"Couldn’t copy “{name}”. {error.Message}"); }
        }
        return new(server, content);
    }

    public HostedFilesEdit Replace(HostedServer server, string home, HostedContent content, HostedReplacement replacement, bool running)
    {
        if (server.Id != replacement.ServerId)
            return new(server, content);
        if (running)
            return new(server, content, new(HostingFileProblemKind.InUse, replacement.File.Name));
        try
        {
            var file = store.Inspect(replacement.Source);
            if (file.Id != replacement.File.Id)
                return new(server, content);
            var there = content.Files.FirstOrDefault(item => item.Id == file.Id);
            var changed = store.Place(home, content, file, replacement.Source, there);
            return new(ChooseMod(server, changed, changed.Files.First(item => item.Id == file.Id)), changed);
        }
        catch (HostingFileException error) { return new(server, content, error.Problem); }
        catch (Exception error) when (FileError(error))
        {
            return new(server, content, Notice: $"Couldn’t copy “{replacement.File.Name}”. {error.Message}");
        }
    }

    public HostedFilesEdit Remove(HostedServer server, string home, HostedContent content, HostedFile file, bool running)
    {
        if (running)
            return new(server, content, new(HostingFileProblemKind.InUse, file.Name));
        if (content.Files.FirstOrDefault(item => item.Id == file.Id) is not { } current)
            return new(server, content);
        try { content = store.Remove(home, content, current); }
        catch (HostingFileException error) { return new(server, content, error.Problem); }
        catch (Exception error) when (FileError(error))
        {
            return new(server, content, Notice: $"Couldn’t remove “{file.Name}”. {error.Message}");
        }
        if (current.Kind == HostedFileKind.Mod && string.Equals(server.Mod, current.Name, StringComparison.OrdinalIgnoreCase))
            server = server with { Mod = "" };
        var playable = HostingCatalog.Maps.Concat(HostingConfig.CustomMaps(server, content).Select(item => item.Map))
            .ToHashSet(StringComparer.OrdinalIgnoreCase);
        var maps = server.Maps.Where(playable.Contains).ToImmutableArray();
        return new(server with
        {
            GameType = HostingConfig.GameTypes(server, content).Contains(server.GameType) ? server.GameType : "tdm",
            Maps = maps.IsEmpty ? ["mp_toujane"] : maps
        }, content);
    }

    /// The mod an open form keeps after a file edit, which ran against the saved server. The form's own
    /// choice stays unless it was the mod just removed (then none), or it is empty or missing and the edit
    /// added a mod (then that one, as for a saved server).
    public static string FormMod(string formMod, HostedContent before, HostedContent after)
    {
        if (formMod.Length > 0 && after.Mod(formMod) is not null)
            return formMod;
        if (formMod.Length > 0 && before.Mod(formMod) is not null)
            return "";
        return after.Mods.FirstOrDefault(mod => before.Mod(mod.Name) is null)?.Name ?? formMod;
    }

    private static HostedServer ChooseMod(HostedServer server, HostedContent content, HostedFile file) =>
        file.Kind == HostedFileKind.Mod && (server.Mod.Length == 0 || HostingConfig.ModMissing(server, content))
            ? server with { Mod = file.Name } : server;

    private static bool FileError(Exception error) => error is IOException or UnauthorizedAccessException or ArgumentException or AggregateException;
}

public sealed record HostedContentPresentation(HostedServer Server, HostedContent Content)
{
    public string Summary => HostingCustom.Summary(Content);
    public string Footer => HostingCustom.Footer(Content);
    public ImmutableArray<HostedFile> Files => Content.Files;
    public ImmutableArray<HostedFile> Mods => Content.Mods;
    public bool CanChooseMod => Server.Rules == HostedRules.Public;
    public HostedFile? ActiveMod => HostingConfig.ActiveMod(Server, Content);
    public string? MissingMod => HostingConfig.MissingModMessage(Server, Content);
    public string ModDetail => MissingMod ?? (!CanChooseMod ? HostingCustom.CompetitiveModDetail :
        Mods.IsEmpty ? "Add a mod in Custom files to choose it here." :
        Server.Mod.Length == 0 ? "The server starts without a mod." :
        "The server starts with this mod. Its game types join the list under Game type.");
    public string DownloadAddressDetail => HostingCustom.AddressDetail(Server, Content);
    public ImmutableArray<(string Id, string Title)> GameTypes => [.. HostingConfig.GameTypes(Server, Content)
        .Select(type => (type, ActiveMod?.GameTypeTitle(type) ?? HostingCatalog.GameTypeTitle(type)))];
    public ImmutableArray<(string Map, string File)> CustomMaps => HostingConfig.CustomMaps(Server, Content);
    public string MapTitle(string map) => Content.MapTitle(map);
    public bool ShowsPlayerDownloads => !Content.IsEmpty;
    public bool ShowsDownloadAddress => ShowsPlayerDownloads && Server.Rules == HostedRules.Public;
    public string DownloadsLine => HostingCustom.DownloadsLine(Server, Content);
    public HostingDownloadCheck DownloadAddress => HostingDownloads.Check(Server.DownloadAddress);
    public bool OutOfRoom => HostingCustom.OutOfRoom(Server, Content);
    public string? RunningLine => HostingCustom.RunningLine(Server, Content);

    public HostedServer SelectMod(string name)
    {
        if (!CanChooseMod || name.Length != 0 && Content.Mod(name) is null)
            return Server;
        var changed = Server with { Mod = name };
        return changed with { GameType = HostingConfig.GameType(changed, Content) };
    }
}
