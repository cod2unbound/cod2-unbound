using System.Collections.Immutable;
using System.Text.Json;
using CoD2Unbound.Core;

namespace CoD2Unbound.Linux.Tests;

internal static class HostingProfileCases
{
    internal static async Task RunAsync()
    {
        if (!OperatingSystem.IsLinux())
            throw new PlatformNotSupportedException();
        var sandbox = Directory.CreateTempSubdirectory("launcher-hosting-profiles-");
        try
        {
            string root = Path.Join(sandbox.FullName, "hosting");
            string file = Path.Join(root, "hosted-servers.json");
            var states = ImmutableDictionary.Create<string, HostedRunState>(StringComparer.OrdinalIgnoreCase);
            LinuxHostingProfiles Open() => new(root, _ => ValueTask.FromResult(states));
            var profiles = Open();
            await profiles.ReloadAsync();
            var draft = profiles.NewDraft(GameEdition.Original) with { Id = "First", AdminPassword = "dummy" };
            Check(profiles.Servers.IsEmpty && profiles.Selected is null && !Directory.Exists(root), "unsaved draft");
            Check(draft.Engine == GameEdition.Original && draft.Port == HostedServer.DefaultPort, "first defaults");

            var first = await profiles.CreateAsync(draft with { Name = "  First; ", DownloadAddress = "  example.invalid " });
            Check(first.Name == "First" && first.DownloadAddress == "example.invalid" && profiles.Selected == first,
                "normalized create and selection");
            Check(File.GetUnixFileMode(file) == (UnixFileMode.UserRead | UnixFileMode.UserWrite), "private list");
            var secondDraft = profiles.NewDraft(GameEdition.Cod2x) with { Id = "second", AdminPassword = "" };
            Check(secondDraft.Port == first.Port + 1 && secondDraft.Engine == GameEdition.Cod2x, "unused local port");
            var second = await profiles.CreateAsync(secondDraft);
            Check(profiles.Selected == second && second.AdminPassword.Length > 0, "fresh server defaults");
            await profiles.ReloadAsync();
            Check(profiles.Selected?.Id == second.Id, "retain selection on reload");
            var other = Open();
            await other.ReloadAsync();
            Check(other.Selected?.Id == first.Id, "new session selects first");

            profiles.Select("FIRST");
            var edited = await profiles.UpdateAsync(first with
            {
                Id = "first", Name = "Practice", Maps = ["mp_toujane", "mp_burgundy"], AllowDownload = false
            });
            Check(edited.Id == first.Id && profiles.Servers[0] == edited && profiles.Selected == edited,
                "case insensitive lookup preserves Linux home and order");
            await Refused<InvalidOperationException>(() => other.UpdateAsync(first));
            await Refused<InvalidOperationException>(() => other.DeleteAsync(first.Id));
            await other.UpdateAsync(second with { Name = "Updated elsewhere" });
            Check(other.Servers[0].Name == edited.Name && other.Servers[0].Maps.SequenceEqual(edited.Maps) &&
                !other.Servers[0].AllowDownload, "merge changes to a different server");

            await Refused<InvalidOperationException>(() => profiles.CreateAsync(draft with { Id = "FIRST" }));
            await Refused<InvalidOperationException>(() => profiles.CreateAsync(draft with { Id = "../bad" }));
            await Refused<InvalidOperationException>(() => profiles.UpdateAsync(edited with { Name = " ; " }));
            await Refused<InvalidOperationException>(() => profiles.UpdateAsync(edited with { Port = 1024 }));
            await Refused<InvalidOperationException>(() => profiles.UpdateAsync(edited with { Players = 65 }));
            await Refused<InvalidOperationException>(() => profiles.UpdateAsync(edited with { JoinPassword = "two words" }));
            await Refused<OperationCanceledException>(() => profiles.DeleteAsync(edited.Id, new CancellationToken(true)));
            foreach (var phase in new[] { HostedPhase.Starting, HostedPhase.Running, HostedPhase.Stopping })
            {
                states = states.SetItem(edited.Id, new HostedRunState(phase));
                await Refused<InvalidOperationException>(() => profiles.DeleteAsync("FIRST"));
            }
            Check(profiles.Selected == edited && profiles.Servers.Length == 2, "refusals preserve selection");

            string home = Directory.CreateDirectory(Path.Join(root, "servers", edited.Id)).FullName;
            states = states.SetItem(edited.Id, new HostedRunState(HostedPhase.Stopped));
            await profiles.DeleteAsync(edited.Id);
            Check(Directory.Exists(home) && profiles.Servers.Length == 1 && profiles.Selected?.Name == "Updated elsewhere",
                "delete only profile and fall back to remaining server");
            await Refused<InvalidOperationException>(() => other.UpdateAsync(edited));
            await profiles.DeleteAsync(second.Id);
            await other.ReloadAsync();
            Check(other.Servers.IsEmpty && other.Selected is null, "empty list persists");

            var folder = new LinuxSettingsFolder(root);
            await folder.WriteAsync("hosted-servers.json", HostedServerJson.Write([first, first with { Id = "first" }]), default);
            await Refused<JsonException>(() => profiles.ReloadAsync());
            await folder.WriteAsync("hosted-servers.json", HostedServerJson.Write([first with { Id = "../bad" }]), default);
            await Refused<JsonException>(() => profiles.ReloadAsync());
            await File.WriteAllTextAsync(file, "[");
            await Refused<JsonException>(() => profiles.CreateAsync(draft));
            Check(await File.ReadAllTextAsync(file) == "[", "malformed settings preserved");
            string target = Path.Join(sandbox.FullName, "target");
            File.Move(file, target);
            File.CreateSymbolicLink(file, target);
            await Refused<IOException>(() => profiles.CreateAsync(draft));
            Check(await File.ReadAllTextAsync(target) == "[", "linked settings preserved");
        }
        finally { sandbox.Delete(recursive: true); }
        Console.WriteLine("PASS: Linux hosting profiles, selection, concurrent edits and preservation of server data");
    }

    private static async Task Refused<T>(Func<Task> action) where T : Exception
    {
        try { await action(); }
        catch (T) { return; }
        throw new InvalidOperationException($"Expected a hosting profile refusal ({typeof(T).Name}).");
    }

    private static void Check(bool success, string scenario)
    {
        if (!success) throw new InvalidOperationException($"Linux hosting profiles failed for {scenario}");
    }
}
